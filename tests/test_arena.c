#include "std_lib/fs.h"
#include "std_lib/test.h"

static int aligned(const void *p)
{
    return ((uintptr_t)p & 15) == 0;
}

static int all_bytes(const void *p, int value, size_t size)
{
    const unsigned char *bytes = (const unsigned char *)p;
    for (size_t i = 0; i < size; ++i)
    {
        if (bytes[i] != value)
            return 0;
    }
    return 1;
}

TEST_CASE(alignment)
{
    Arena arena = {.block_size = 1024};
    size_t sizes[] = {0, 1, 3, 15, 16, 17, 100, 255, 257, 1000, 5000};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(*sizes); ++i)
    {
        TEST_EXPECTF(aligned(arena_alloc(&arena, sizes[i])), "arena_alloc(%zu)", sizes[i]);
        TEST_EXPECTF(aligned(arena_alloc_raw(&arena, sizes[i])), "arena_alloc_raw(%zu)", sizes[i]);
    }
    char *p = arena_alloc(&arena, 3);
    TEST_EXPECT(aligned(arena_realloc(&arena, p, 3, 700)));
    TEST_EXPECT(aligned(arena_strdup(&arena, "x")) && aligned(arena_printf(&arena, "%d", 1)));
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(zeroing)
{
    Arena arena = {0};
    unsigned char *p = arena_alloc(&arena, 64);
    TEST_EXPECT(all_bytes(p, 0, 64));
    memset(p, 0xAA, 64);
    arena_clear(&arena);

    // Reused memory is zeroed again, except by arena_alloc_raw.
    unsigned char *q = arena_alloc(&arena, 64);
    TEST_EXPECT(q == p);
    TEST_EXPECT(all_bytes(q, 0, 64));
    memset(q, 0xAA, 64);
    arena_clear(&arena);
    TEST_EXPECT(arena_alloc_raw(&arena, 64) == p);
    arena_clear(&arena);

    q = arena_alloc(&arena, 16);
    memset(q, 0xAA, 16);
    q = arena_realloc(&arena, q, 16, 48);
    TEST_EXPECT(all_bytes(q, 0xAA, 16) && all_bytes(q + 16, 0, 32));
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(realloc_in_place)
{
    Arena arena = {0};
    char *p = arena_alloc(&arena, 20);
    memcpy(p, "0123456789abcdefghi", 20);
    char *q = arena_realloc(&arena, p, 20, 100);
    TEST_EXPECT(q == p);
    TEST_EXPECT(memcmp(q, "0123456789abcdefghi", 20) == 0 && all_bytes(q + 20, 0, 80));

    // The next allocation starts after the grown one.
    char *next = arena_alloc(&arena, 1);
    TEST_EXPECT(next >= q + 100);

    // Shrinking keeps the allocation.
    TEST_EXPECT(arena_realloc(&arena, q, 100, 10) == q);
    TEST_EXPECT(memcmp(q, "0123456789", 10) == 0);
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(realloc_moving)
{
    Arena arena = {0};
    char *p = arena_alloc(&arena, 16);
    memcpy(p, "abcdefghijklmno", 16);
    char *blocker = arena_alloc(&arena, 16);
    memset(blocker, 0x55, 16);
    char *q = arena_realloc(&arena, p, 16, 64);
    TEST_EXPECT(q != p);
    TEST_EXPECT(memcmp(q, "abcdefghijklmno", 16) == 0 && all_bytes(q + 16, 0, 48));
    TEST_EXPECT(all_bytes(blocker, 0x55, 16));

    // NULL behaves like a fresh allocation.
    char *fresh = arena_realloc(&arena, NULL, 0, 32);
    TEST_EXPECT(fresh && aligned(fresh) && all_bytes(fresh, 0, 32));

    // A full block moves the allocation to a new block.
    Arena small = {.block_size = 256};
    char *a = arena_alloc(&small, 48);
    memset(a, 1, 48);
    char *b = arena_realloc(&small, a, 48, 300);
    TEST_EXPECT(b != a && all_bytes(b, 1, 48) && all_bytes(b + 48, 0, 252));
    arena_free(&small);
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(dedicated_blocks)
{
    Arena arena = {.block_size = 1024};
    char *small = arena_alloc(&arena, 16);
    TEST_EXPECT_UINT(arena.total, 1024);

    // More than a quarter of a block gets its own block.
    char *big = arena_alloc(&arena, 300);
    TEST_EXPECT_UINT(arena.total, 1024 + 304);
    char *after = arena_alloc(&arena, 16);
    TEST_EXPECT(after == small + 16);

    memset(big, 7, 300);
    char *grown = arena_realloc(&arena, big, 300, 5000);
    TEST_EXPECT(all_bytes(grown, 7, 300) && all_bytes(grown + 300, 0, 4700));
    TEST_EXPECT_UINT(arena.total, 1024 + 5008);

    // Reallocating blocks in the middle and at the head of the list keeps it linked.
    char *d1 = arena_alloc(&arena, 400), *d2 = arena_alloc(&arena, 400), *d3 = arena_alloc(&arena, 400);
    memset(d1, 1, 400);
    memset(d2, 2, 400);
    memset(d3, 3, 400);
    d2 = arena_realloc(&arena, d2, 400, 3000);
    d3 = arena_realloc(&arena, d3, 400, 2000);
    TEST_EXPECT(all_bytes(d1, 1, 400) && all_bytes(d2, 2, 400) && all_bytes(d3, 3, 400));
    TEST_EXPECT_UINT(arena.total, 1024 + 5008 + 400 + 3008 + 2000);
    arena_free(&arena);
    TEST_EXPECT(!arena.first && !arena.current && arena.total == 0);
    TEST_PASS();
}

TEST_CASE(clear)
{
    Arena arena = {.block_size = 1024};
    for (int i = 0; i < 200; ++i)
        arena_alloc(&arena, 100);
    arena_alloc(&arena, 4000);
    TEST_EXPECT(arena.total > 1024);

    // Keeps one ordinary block and starts it over.
    arena_clear(&arena);
    TEST_EXPECT_UINT(arena.total, 1024);
    TEST_EXPECT(arena.first && arena.first == arena.current);
    char *again = arena_alloc(&arena, 16);
    for (int i = 0; i < 9; ++i)
        arena_alloc(&arena, 100);
    TEST_EXPECT_UINT(arena.total, 1024);
    arena_clear(&arena);
    TEST_EXPECT(arena_alloc(&arena, 16) == again);

    // An arena with only dedicated blocks keeps nothing.
    Arena only_big = {.block_size = 1024};
    arena_alloc(&only_big, 2000);
    arena_clear(&only_big);
    TEST_EXPECT(!only_big.first && !only_big.current && only_big.total == 0);
    TEST_EXPECT(aligned(arena_alloc(&only_big, 1)));
    arena_free(&only_big);
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(reuse)
{
    Arena arena = {0};
    arena_free(&arena); // a zero arena frees nothing
    arena_clear(&arena);
    TEST_EXPECT(!arena.first && arena.total == 0);

    for (int round = 0; round < 3; ++round)
    {
        char *s = arena_printf(&arena, "round %d", round);
        TEST_EXPECT(strcmp(s, round == 0 ? "round 0" : round == 1 ? "round 1" : "round 2") == 0);
        char *copy = arena_copy(&arena, "abc", 3);
        TEST_EXPECT(memcmp(copy, "abc", 3) == 0);
        char *dup = arena_strndup(&arena, "hello", 4);
        TEST_EXPECT(strcmp(dup, "hell") == 0);
        arena_free(&arena);
        TEST_EXPECT(!arena.first && arena.total == 0);
    }

    // arena_grow keeps the elements, zeroes new ones and at least doubles the capacity.
    int *items = NULL;
    size_t cap = 0;
    for (int i = 0; i < 1000; ++i)
    {
        size_t old = cap;
        arena_grow(&arena, (void **)&items, &cap, (size_t)i + 1, sizeof(*items));
        TEST_ASSERT(cap > (size_t)i && (cap == old || cap >= 2 * old));
        TEST_ASSERT(items[i] == 0);
        items[i] = i;
    }
    TEST_EXPECT(cap >= 1000 && cap < 2000);
    int ok = 1;
    for (int i = 0; i < 1000; ++i)
        ok &= items[i] == i;
    TEST_EXPECT(ok);
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(overflow)
{
    const char *cases[] = {"alignment", "header", "block", "realloc", "array", "string", "grow", "double", "map",
                           "concat", "concat_nul"};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        const char *args[] = {TEST_BUILD_DIR "/arena_child", cases[i]};
        int status;
        String_View output;
        TEST_ASSERT(fs_run(TEST_ARENA, args, 2, NULL, &status, &output) == ERR_OK);
        TEST_EXPECTF(status == 42, "%s: expected abort, got status %d", cases[i], status);
    }
    TEST_PASS();
}

TEST_SUITE(alignment, zeroing, realloc_in_place, realloc_moving, dedicated_blocks, clear, reuse, overflow)
