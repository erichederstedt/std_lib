#include "std_lib/str_map.h"
#include "std_lib/test.h"

static size_t get_or(const Str_Map *m, String_View key, size_t fallback)
{
    size_t value = fallback;
    str_map_get(m, key, &value);
    return value;
}

TEST_CASE(copied_keys)
{
    Str_Map m = {.arena = TEST_ARENA};
    char buffer[16];
    strcpy(buffer, "alpha");
    str_map_set(&m, string_view_s(buffer), 1);

    // Changing or reusing the caller's buffer does not affect the stored key.
    strcpy(buffer, "beta");
    str_map_set(&m, string_view_s(buffer), 2);
    memset(buffer, 'x', sizeof(buffer));
    TEST_EXPECT_UINT(get_or(&m, SV("alpha"), 0), 1);
    TEST_EXPECT_UINT(get_or(&m, SV("beta"), 0), 2);
    TEST_EXPECT(!str_map_get(&m, SV("xxxx"), NULL));
    TEST_EXPECT_UINT(m.count, 2);

    // Keys are compared by content, including embedded NULs and the empty string.
    str_map_set(&m, SV("a\0b"), 3);
    str_map_set(&m, SV("a\0c"), 4);
    str_map_set(&m, SV_NULL, 5);
    TEST_EXPECT_UINT(get_or(&m, SV("a\0b"), 0), 3);
    TEST_EXPECT_UINT(get_or(&m, SV("a\0c"), 0), 4);
    TEST_EXPECT(!str_map_get(&m, SV("a"), NULL));
    TEST_EXPECT_UINT(get_or(&m, SV(""), 0), 5);
    TEST_PASS();
}

TEST_CASE(updates)
{
    Str_Map m = {.arena = TEST_ARENA};
    size_t value = 99;
    TEST_EXPECT(!str_map_get(&m, SV("missing"), &value));
    TEST_EXPECT_UINT(value, 99);
    TEST_EXPECT(!str_map_remove(&m, SV("missing")));

    str_map_set(&m, SV("key"), 1);
    str_map_set(&m, SV("key"), 2);
    TEST_EXPECT_UINT(m.count, 1);
    TEST_EXPECT(str_map_get(&m, SV("key"), &value));
    TEST_EXPECT_UINT(value, 2);
    TEST_PASS();
}

TEST_CASE(collisions)
{
    // Pairs with equal 32-bit FNV-1a hashes.
    static const char *pairs[][2] = {{"costarring", "liquid"}, {"declinate", "macallums"}, {"altarage", "zinke"}};
    Str_Map m = {.arena = TEST_ARENA};
    for (size_t i = 0; i < 3; ++i)
    {
        str_map_set(&m, string_view_s((char *)pairs[i][0]), 2 * i);
        str_map_set(&m, string_view_s((char *)pairs[i][1]), 2 * i + 1);
    }
    TEST_EXPECT_UINT(m.count, 6);
    for (size_t i = 0; i < 3; ++i)
    {
        TEST_EXPECT_UINT(get_or(&m, string_view_s((char *)pairs[i][0]), 99), 2 * i);
        TEST_EXPECT_UINT(get_or(&m, string_view_s((char *)pairs[i][1]), 99), 2 * i + 1);
    }

    // Removing one key of a pair leaves the other reachable.
    TEST_EXPECT(str_map_remove(&m, SV("costarring")));
    TEST_EXPECT(!str_map_get(&m, SV("costarring"), NULL));
    TEST_EXPECT_UINT(get_or(&m, SV("liquid"), 99), 1);
    str_map_set(&m, SV("costarring"), 7);
    TEST_EXPECT_UINT(get_or(&m, SV("costarring"), 99), 7);
    TEST_EXPECT_UINT(m.count, 6);
    TEST_PASS();
}

TEST_CASE(remove_and_reinsert)
{
    Str_Map m = {.arena = TEST_ARENA};
    char key[32];
    for (size_t i = 0; i < 100; ++i)
    {
        snprintf(key, sizeof(key), "key%zu", i);
        str_map_set(&m, string_view_s(key), i);
    }
    for (size_t i = 0; i < 100; i += 2)
    {
        snprintf(key, sizeof(key), "key%zu", i);
        TEST_EXPECT(str_map_remove(&m, string_view_s(key)));
        TEST_EXPECT(!str_map_remove(&m, string_view_s(key)));
    }
    TEST_EXPECT_UINT(m.count, 50);
    for (size_t i = 0; i < 100; ++i)
    {
        snprintf(key, sizeof(key), "key%zu", i);
        TEST_EXPECTF(str_map_get(&m, string_view_s(key), NULL) == (i % 2 == 1), "%s", key);
    }
    for (size_t i = 0; i < 100; i += 2)
    {
        snprintf(key, sizeof(key), "key%zu", i);
        str_map_set(&m, string_view_s(key), i + 1000);
    }
    TEST_EXPECT_UINT(m.count, 100);
    for (size_t i = 0; i < 100; ++i)
    {
        snprintf(key, sizeof(key), "key%zu", i);
        TEST_EXPECT_UINT(get_or(&m, string_view_s(key), 0), i % 2 ? i : i + 1000);
    }

    // Churning through removed slots never fills the table.
    for (size_t i = 0; i < 10000; ++i)
    {
        snprintf(key, sizeof(key), "churn%zu", i);
        str_map_set(&m, string_view_s(key), i);
        TEST_ASSERT(str_map_remove(&m, string_view_s(key)));
    }
    TEST_EXPECT_UINT(m.count, 100);
    TEST_EXPECT(m.used < m.cap);
    TEST_PASS();
}

TEST_CASE(growth)
{
    Str_Map m = {.arena = TEST_ARENA};
    char key[32];
    for (size_t i = 0; i < 5000; ++i)
    {
        snprintf(key, sizeof(key), "%zu", i * 7919);
        str_map_set(&m, string_view_s(key), i);
        TEST_ASSERT(m.used * 4 <= m.cap * 3);
    }
    TEST_EXPECT_UINT(m.count, 5000);
    TEST_EXPECT((m.cap & (m.cap - 1)) == 0);
    int ok = 1;
    for (size_t i = 0; i < 5000; ++i)
    {
        snprintf(key, sizeof(key), "%zu", i * 7919);
        ok &= get_or(&m, string_view_s(key), SIZE_MAX) == i;
    }
    TEST_EXPECT(ok);
    TEST_PASS();
}

TEST_CASE(clearing)
{
    Str_Map m = {.arena = TEST_ARENA};
    str_map_clear(&m); // an empty map
    TEST_EXPECT(!str_map_get(&m, SV("a"), NULL));

    str_map_set(&m, SV("a"), 1);
    str_map_set(&m, SV("b"), 2);
    str_map_remove(&m, SV("b"));
    size_t cap = m.cap;
    Str_Map_Slot *slots = m.slots;
    str_map_clear(&m);
    TEST_EXPECT_UINT(m.count, 0);
    TEST_EXPECT_UINT(m.used, 0);
    TEST_EXPECT(m.cap == cap && m.slots == slots);
    TEST_EXPECT(!str_map_get(&m, SV("a"), NULL));

    str_map_set(&m, SV("b"), 3);
    TEST_EXPECT_UINT(get_or(&m, SV("b"), 0), 3);
    TEST_EXPECT_UINT(m.count, 1);
    TEST_PASS();
}

TEST_SUITE(copied_keys, updates, collisions, remove_and_reinsert, growth, clearing)
