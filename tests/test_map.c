#include "std_lib/map.h"
#include "std_lib/test.h"

TEST_CASE(basic)
{
    Map(int, String_View) m = map(TEST_ARENA);
    TEST_ASSERT(m.arena == TEST_ARENA && !m.count && !m.cap);
    TEST_ASSERT(!m.keys && !m.values && !m.hashes && !m.hash && !m.equal);
    String_View v = SV("unchanged");
    TEST_EXPECT(!map_get(&m, 3, &v));
    TEST_EXPECT_STR(v, "unchanged");
    TEST_EXPECT(!map_remove(&m, 3));
    map_clear(&m);

    map_set(&m, 3, SV("name"));
    TEST_ASSERT(map_get(&m, 3, &v));
    TEST_EXPECT_STR(v, "name");
    TEST_EXPECT(map_get(&m, 3, NULL));
    map_set(&m, 3, SV("replacement"));
    TEST_EXPECT_UINT(m.count, 1);
    TEST_ASSERT(map_get(&m, 3, &v));
    TEST_EXPECT_STR(v, "replacement");
    TEST_EXPECT(map_remove(&m, 3));
    TEST_EXPECT(!map_remove(&m, 3));
    TEST_EXPECT(!map_get(&m, 3, &v));
    TEST_EXPECT_STR(v, "replacement");
    TEST_EXPECT_UINT(m.count, 0);
    TEST_PASS();
}

TEST_CASE(string_keys)
{
    Map(String_View, int) names = map(TEST_ARENA);
    names.hash = map_hash_sv;
    names.equal = sv_eq;
    char first[] = "a\0b";
    char second[] = "a\0b";
    map_set(&names, string_view(first, 3), 1);
    map_set(&names, string_view(second, 3), 2);
    map_set(&names, SV("a"), 3);
    map_set(&names, SV_NULL, 4);
    TEST_EXPECT_UINT(names.count, 3);

    int value;
    TEST_ASSERT(map_get(&names, SV("a\0b"), &value));
    TEST_EXPECT_INT(value, 2);
    TEST_ASSERT(map_get(&names, SV(""), &value));
    TEST_EXPECT_INT(value, 4);
    TEST_EXPECT(map_remove(&names, SV("a\0b")));
    TEST_ASSERT(map_get(&names, SV("a"), &value));
    TEST_EXPECT_INT(value, 3);
    map_clear(&names);
    TEST_EXPECT_UINT(names.count, 0);
    TEST_EXPECT(!map_get(&names, SV("a"), NULL));
    map_set(&names, string_view(first, 3), 7);
    TEST_EXPECT(map_get(&names, string_view(second, 3), NULL));
    TEST_PASS();
}

static uint32_t collide(int key)
{
    (void)key;
    return UINT32_MAX; // start at the last slot at every capacity
}

TEST_CASE(collisions)
{
    Map(int, int) m = map(TEST_ARENA);
    m.hash = collide;
    for (int i = 0; i < 100; ++i)
        map_set(&m, i, i * 7);
    for (int i = 0; i < 100; i += 2)
        TEST_ASSERT(map_remove(&m, i));
    for (int i = 0; i < 100; ++i)
    {
        int value;
        TEST_ASSERT(map_get(&m, i, &value) == (i % 2));
        if (i % 2)
            TEST_EXPECT_INT(value, i * 7);
    }
    size_t allocated = TEST_ARENA->total;
    for (int i = 0; i < 1000; ++i)
    {
        map_set(&m, 100 + i, -i);
        TEST_ASSERT(map_remove(&m, 100 + i));
    }
    TEST_EXPECT_UINT(m.count, 50);
    TEST_EXPECT_UINT(TEST_ARENA->total, allocated);
    TEST_PASS();
}

static uint32_t identity(int key)
{
    return (uint32_t)key;
}

TEST_CASE(mixed_probes)
{
    Map(int, double) m = map(TEST_ARENA);
    m.hash = identity;
    map_set(&m, 0, 0.5);
    map_set(&m, 1, 1.5);
    TEST_EXPECT(map_get(&m, 0, NULL));
    TEST_EXPECT(map_remove(&m, 0));
    TEST_EXPECT(map_get(&m, 1, NULL));

    // The second key is at home. The third needs to move across it after removing the first.
    map_set(&m, 5, 5.5);
    map_set(&m, 6, 6.5);
    map_set(&m, 5 + (int)m.cap, 7.5);
    TEST_ASSERT(map_remove(&m, 5));
    double value;
    TEST_ASSERT(map_get(&m, 6, &value));
    TEST_EXPECT_FLOAT(value, 6.5);
    TEST_ASSERT(map_get(&m, 5 + (int)m.cap, &value));
    TEST_EXPECT_FLOAT(value, 7.5);
    TEST_PASS();
}

TEST_CASE(growth)
{
    Map(size_t, uint64_t) m = map(TEST_ARENA);
    for (size_t i = 0; i < 4096; ++i)
        map_set(&m, i, ((uint64_t)i << 32) + 1);
    TEST_EXPECT_UINT(m.count, 4096);
    for (size_t i = 0; i < 4096; i += 3)
        TEST_ASSERT(map_remove(&m, i));
    for (size_t i = 0; i < 4096; ++i)
    {
        uint64_t value;
        TEST_ASSERT(map_get(&m, i, &value) == (i % 3 != 0));
        if (i % 3)
            TEST_EXPECT_UINT(value, ((uint64_t)i << 32) + 1);
    }
    size_t cap = m.cap;
    size_t allocated = TEST_ARENA->total;
    map_clear(&m);
    TEST_EXPECT_UINT(m.cap, cap);
    for (size_t i = 0; i < 4096; ++i)
        map_set(&m, i, 0);
    TEST_EXPECT_UINT(TEST_ARENA->total, allocated);
    TEST_PASS();
}

typedef Map(int, const char *) Labels;

static int has_label(const Labels *labels, int key)
{
    return map_get(labels, key, NULL);
}

TEST_CASE(evaluate_once)
{
    Labels labels[2] = {map(TEST_ARENA)};
    int mi = 0, key = 3, vi = 0, oi = 0;
    const char *values[] = {"first", "second"};
    const char *out[2] = {0};
    map_set(&labels[mi++], key++, values[vi++]);
    TEST_ASSERT(mi == 1 && key == 4 && vi == 1);
    TEST_ASSERT(has_label(labels, 3));
    mi = 0;
    TEST_ASSERT(map_get(&labels[mi++], --key, &out[oi++]));
    TEST_ASSERT(mi == 1 && key == 3 && oi == 1 && out[0] == values[0]);
    mi = 0;
    TEST_ASSERT(map_remove(&labels[mi++], key++));
    TEST_ASSERT(mi == 1 && key == 4);
    TEST_PASS();
}

TEST_SUITE(basic, string_keys, collisions, mixed_probes, growth, evaluate_once)
