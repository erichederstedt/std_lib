#include "std_lib/process.h"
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

static uint32_t zero_hash(int key)
{
    (void)key;
    return 0;
}

static uint32_t low_bits(int key)
{
    return (uint32_t)key & 3;
}

TEST_CASE(boundaries)
{
    // The table grows when an insertion would fill more than three quarters.
    Map(int, int) m = map(TEST_ARENA);
    for (int i = 0; i < 12; ++i)
        map_set(&m, i, i);
    TEST_EXPECT_UINT(m.cap, 16);
    map_set(&m, 0, 100); // an update never grows
    TEST_EXPECT_UINT(m.cap, 16);
    map_set(&m, 12, 12);
    TEST_EXPECT_UINT(m.cap, 32);
    TEST_EXPECT_UINT(m.count, 13);

    // A hash of zero still works, although zero marks free slots.
    Map(int, int) z = map(TEST_ARENA);
    z.hash = zero_hash;
    for (int i = 0; i < 20; ++i)
        map_set(&z, i, -i);
    int value;
    for (int i = 0; i < 20; ++i)
        TEST_EXPECT(map_get(&z, i, &value) && value == -i);
    TEST_EXPECT(map_remove(&z, 0) && !map_get(&z, 0, NULL) && map_get(&z, 19, NULL));

    // Extreme keys.
    Map(int64_t, int) e = map(TEST_ARENA);
    map_set(&e, INT64_MIN, 1);
    map_set(&e, INT64_MAX, 2);
    map_set(&e, 0, 3);
    TEST_EXPECT(map_get(&e, INT64_MIN, &value) && value == 1);
    TEST_EXPECT(map_get(&e, INT64_MAX, &value) && value == 2);
    TEST_EXPECT(map_get(&e, 0, &value) && value == 3);
    TEST_PASS();
}

static uint32_t next_random(uint64_t *state)
{
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (uint32_t)(*state >> 33);
}

// Random operations checked against a presence table. The weak hashes force long clusters that
// wrap around the end of the table.
TEST_CASE(randomized)
{
    enum { KEYS = 300 };
    uint32_t (*hashes[])(int) = {NULL, low_bits, zero_hash};
    for (size_t h = 0; h < sizeof(hashes) / sizeof(*hashes); ++h)
    {
        uint64_t seed = 0x3a9 + h;
        bool present[KEYS] = {0};
        int ref[KEYS];
        size_t count = 0;
        Map(int, int) m = map(TEST_ARENA);
        m.hash = hashes[h];
        for (int step = 0; step < 30000; ++step)
        {
            int key = (int)(next_random(&seed) % KEYS);
            int value = (int)next_random(&seed);
            uint32_t op = next_random(&seed) % 10;
            if (op < 4)
            {
                map_set(&m, key, value);
                count += !present[key];
                present[key] = true;
                ref[key] = value;
            }
            else if (op < 7)
            {
                TEST_ASSERTF(map_remove(&m, key) == present[key], "hash %zu step %d: remove %d", h, step, key);
                count -= present[key];
                present[key] = false;
            }
            else if (op < 9 || next_random(&seed) % 200)
            {
                int out = 7;
                bool found = map_get(&m, key, &out);
                TEST_ASSERTF(found == present[key], "hash %zu step %d: get %d", h, step, key);
                TEST_ASSERTF(out == (found ? ref[key] : 7), "hash %zu step %d: value of %d", h, step, key);
            }
            else
            {
                map_clear(&m);
                memset(present, 0, sizeof(present));
                count = 0;
            }
            TEST_ASSERTF(m.count == count, "hash %zu step %d: count %zu, want %zu", h, step, m.count, count);
            if (step % 1000 == 0)
            {
                for (int k = 0; k < KEYS; ++k)
                {
                    int out;
                    TEST_ASSERTF(map_get(&m, k, &out) == present[k] && (!present[k] || out == ref[k]),
                                 "hash %zu step %d: key %d", h, step, k);
                }
            }
        }
    }
    TEST_PASS();
}

TEST_CASE(lookups)
{
    Map(int, String_View) m = map(TEST_ARENA);
    TEST_EXPECT(!map_contains(&m, 1));
    TEST_EXPECT(map_get_ptr(&m, 1) == NULL);
    TEST_EXPECT_STR(map_get_or(&m, 1, SV("none")), "none");

    map_set(&m, 1, SV("one"));
    TEST_EXPECT(map_contains(&m, 1) && !map_contains(&m, 2));
    String_View *one = map_get_ptr(&m, 1);
    TEST_ASSERT(one != NULL);
    TEST_EXPECT_STR(*one, "one");
    *one = SV("uno");
    TEST_EXPECT_STR(map_get_or(&m, 1, SV("none")), "uno");
    TEST_EXPECT_STR(map_get_or(&m, 2, SV("none")), "none");
    TEST_EXPECT(map_get_ptr(&m, 2) == NULL);

    // Replacing a value keeps the slot.
    map_set(&m, 1, SV("eins"));
    TEST_EXPECT(map_get_ptr(&m, 1) == one);
    TEST_EXPECT_STR(*one, "eins");
    TEST_EXPECT(map_remove(&m, 1) && !map_contains(&m, 1) && map_get_ptr(&m, 1) == NULL);

    // Every argument is evaluated once, including the default on a hit.
    Map(int, int) counts[1] = {map(TEST_ARENA)};
    int mi = 0, key = 5, defaults = 0;
    map_set(&counts[0], 5, 50);
    TEST_EXPECT_INT(map_get_or(&counts[mi++], key++, ++defaults), 50);
    TEST_EXPECT(mi == 1 && key == 6 && defaults == 1);
    TEST_EXPECT_INT(map_get_or(&counts[--mi], key++, ++defaults), 2);
    TEST_EXPECT(mi == 0 && key == 7 && defaults == 2);
    mi = 0;
    key = 5;
    int *value = map_get_ptr(&counts[mi++], key++);
    TEST_EXPECT(value && *value == 50 && mi == 1 && key == 6);
    mi = 0;
    key = 5;
    TEST_EXPECT(map_contains(&counts[mi++], key++) && mi == 1 && key == 6);
    TEST_PASS();
}

static int run_child(const char *name)
{
    const char *args[] = {TEST_BUILD_DIR "/container_child", name};
    int status = -1;
    String_View output;
    if (process_run(TEST_ARENA, args, 2, NULL, &status, &output) != ERR_OK)
        return -1;
    return status;
}

TEST_CASE(reserve)
{
    Map(int, int) m = map(TEST_ARENA);
    size_t total = TEST_ARENA->total;
    map_reserve(&m, 0);
    TEST_EXPECT(!m.cap && !m.hashes && TEST_ARENA->total == total);

    // Three quarters of the slots can be filled.
    map_reserve(&m, 12);
    TEST_EXPECT_UINT(m.cap, 16);
    map_reserve(&m, 13);
    TEST_EXPECT_UINT(m.cap, 32);
    map_reserve(&m, 1);
    TEST_EXPECT_UINT(m.cap, 32);

    // Reserved room absorbs insertions without moving entries.
    map_set(&m, 0, 100);
    int *first = map_get_ptr(&m, 0);
    total = TEST_ARENA->total;
    for (int i = 1; i < 24; ++i)
        map_set(&m, i, i);
    TEST_EXPECT(m.cap == 32 && TEST_ARENA->total == total && map_get_ptr(&m, 0) == first && *first == 100);
    map_set(&m, 24, 24);
    TEST_EXPECT_UINT(m.cap, 64);

    // Reserving rehashes the existing entries.
    map_reserve(&m, 1000);
    TEST_EXPECT(m.cap == 2048 && m.count == 25);
    for (int i = 0; i < 25; ++i)
        TEST_EXPECT_INT(map_get_or(&m, i, -1), i ? i : 100);
    total = TEST_ARENA->total;
    for (int i = 25; i < 1000; ++i)
        map_set(&m, i, i);
    TEST_EXPECT(m.cap == 2048 && TEST_ARENA->total == total);

    TEST_EXPECT_INT(run_child("map_reserve_overflow"), 42);
    TEST_PASS();
}

typedef Map(int, int) Counts;

// Each key's value is 1. Returns the number of entries visited, or -1 if one was visited twice.
static int visit_all(const Counts *m, uint8_t *seen, int keys)
{
    memset(seen, 0, (size_t)keys);
    int visited = 0;
    map_foreach(m, key, value)
    {
        if (key < 0 || key >= keys || seen[key]++ || *value != key * 3)
            return -1;
        ++visited;
    }
    return visited;
}

TEST_CASE(iteration)
{
    enum { KEYS = 200 };
    uint8_t seen[KEYS];
    Counts empty = map(TEST_ARENA);
    TEST_EXPECT_INT(visit_all(&empty, seen, KEYS), 0);

    // Clusters that wrap around the end of the table, with each kind of hash.
    uint32_t (*hashes[])(int) = {NULL, identity, low_bits, zero_hash, collide};
    for (size_t h = 0; h < sizeof(hashes) / sizeof(*hashes); ++h)
    {
        Counts m = map(TEST_ARENA);
        m.hash = hashes[h];
        for (int i = 0; i < KEYS; ++i)
            map_set(&m, i, i * 3);
        TEST_EXPECTF(visit_all(&m, seen, KEYS) == KEYS, "hash %zu", h);
        if (hashes[h] == collide)
            TEST_EXPECT(m.hashes[m.cap - 1] && m.hashes[0]);

        // Values can change in place.
        map_foreach(&m, key, value) *value += key;
        int sum = 0;
        map_foreach(&m, key, value)
        {
            TEST_ASSERTF(*value == key * 4, "hash %zu key %d", h, key);
            sum += key;
        }
        TEST_EXPECT_INT(sum, KEYS * (KEYS - 1) / 2);
        map_foreach(&m, key, value) map_set(&m, key, key * 3);
        TEST_EXPECTF(visit_all(&m, seen, KEYS) == KEYS, "hash %zu after map_set", h);

        // break and continue.
        int visited = 0;
        map_foreach(&m, key, value)
        {
            if (++visited == 10)
                break;
        }
        TEST_EXPECT_INT(visited, 10);
        visited = 0;
        map_foreach(&m, key, value)
        {
            if (key % 2)
                continue;
            ++visited;
        }
        TEST_EXPECT_INT(visited, KEYS / 2);

        map_clear(&m);
        TEST_EXPECT_INT(visit_all(&m, seen, KEYS), 0);
    }
    TEST_PASS();
}

TEST_CASE(remove_while_iterating)
{
    enum { KEYS = 300 };
    uint8_t seen[KEYS];
    uint32_t (*hashes[])(int) = {NULL, identity, low_bits, zero_hash, collide};
    for (size_t h = 0; h < sizeof(hashes) / sizeof(*hashes); ++h)
    {
        // Remove every third key as it is visited.
        Counts m = map(TEST_ARENA);
        m.hash = hashes[h];
        for (int i = 0; i < KEYS; ++i)
            map_set(&m, i, i * 3);
        memset(seen, 0, sizeof(seen));
        bool repeated = false;
        map_foreach(&m, key, value)
        {
            repeated |= seen[key]++ != 0;
            if (key % 3 == 0)
                TEST_ASSERT(map_remove(&m, key));
        }
        TEST_EXPECTF(!repeated, "hash %zu", h);
        for (int i = 0; i < KEYS; ++i)
            TEST_EXPECTF(seen[i] == 1 && map_contains(&m, i) == (i % 3 != 0), "hash %zu key %d", h, i);
        TEST_EXPECT_INT(visit_all(&m, seen, KEYS), KEYS - KEYS / 3);

        // Remove keys already visited, then empty the map from inside the loop.
        int previous = -1;
        map_foreach(&m, key, value)
        {
            if (previous >= 0)
                TEST_ASSERT(map_remove(&m, previous));
            previous = key;
        }
        TEST_ASSERT(map_remove(&m, previous));
        TEST_EXPECTF(m.count == 0, "hash %zu", h);
        map_foreach(&m, key, value)
        {
            TEST_ASSERTF(false, "visited an entry of an empty map");
        }
    }

    // The map expression is evaluated once.
    Counts maps[1] = {map(TEST_ARENA)};
    map_set(&maps[0], 1, 3);
    int mi = 0, visited = 0;
    map_foreach(&maps[mi++], key, value) visited += key == 1 && *value == 3;
    TEST_EXPECT(visited == 1 && mi == 1);
    TEST_PASS();
}

#if TEST_STRUCTURAL_TYPING
// Spells out its own Map(int, int), which structural typing makes the caller's type.
static void count_digits(Map(int, int) *counts, const char *text)
{
    for (; *text; ++text)
        map_set(counts, *text - '0', map_get_or(counts, *text - '0', 0) + 1);
}

static int lookup(const Map(int, int) *counts, int key)
{
    return map_get_or(counts, key, 0);
}

#endif

TEST_CASE(through_pointer)
{
#if !TEST_STRUCTURAL_TYPING
    TEST_SKIP("needs structural typing");
#else
    Map(int, int) m = map(TEST_ARENA);
    count_digits(&m, "3141592653589793");
    TEST_EXPECT_UINT(m.count, 9); // every digit but 0
    TEST_EXPECT_INT(lookup(&m, 9), 3);
    TEST_EXPECT_INT(lookup(&m, 5), 3);
    TEST_EXPECT_INT(lookup(&m, 0), 0);
    TEST_PASS();
#endif
}

TEST_SUITE(basic, string_keys, collisions, mixed_probes, growth, evaluate_once, boundaries, randomized,
           lookups, reserve, iteration, remove_while_iterating, through_pointer)
