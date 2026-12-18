#include "std_lib/process.h"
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
        TEST_ASSERT(process_run(TEST_ARENA, args, 2, NULL, &status, &output) == ERR_OK);
        TEST_EXPECTF(status == 42, "%s: expected abort, got status %d", cases[i], status);
    }
    TEST_PASS();
}

TEST_CASE(mark_restore)
{
    Arena arena = {.block_size = 1024};
    char *kept = arena_strdup(&arena, "kept");
    Arena_Mark mark = arena_mark(&arena);
    size_t total = arena.total;

    // Space in the current block is reused and earlier allocations are untouched.
    char *temporary = arena_alloc(&arena, 100);
    memset(temporary, 'x', 100);
    arena_restore(&arena, mark);
    TEST_EXPECT(arena_alloc_raw(&arena, 100) == temporary);
    TEST_EXPECT(strcmp(kept, "kept") == 0 && arena.total == total);

    // Blocks added since the mark are freed, ordinary and dedicated alike.
    arena_restore(&arena, mark);
    for (int i = 0; i < 40; ++i)
        arena_alloc(&arena, 200);
    void *big = arena_alloc(&arena, 5000);
    TEST_ASSERT(big && arena.total > total + 5000);
    arena_restore(&arena, mark);
    TEST_EXPECT_UINT(arena.total, total);
    TEST_EXPECT(arena_alloc_raw(&arena, 100) == temporary);
    TEST_EXPECT(strcmp(kept, "kept") == 0);

    // Restoring the same mark again is allowed.
    arena_restore(&arena, mark);
    arena_restore(&arena, mark);
    TEST_EXPECT(arena.total == total && strcmp(kept, "kept") == 0);
    arena_free(&arena);

    // A mark of an empty arena frees everything.
    Arena empty = {0};
    Arena_Mark start = arena_mark(&empty);
    arena_strdup(&empty, "temporary");
    arena_alloc(&empty, 1 << 20);
    arena_restore(&empty, start);
    TEST_EXPECT(empty.total == 0 && empty.first == NULL && empty.current == NULL);
    TEST_EXPECT(strcmp(arena_strdup(&empty, "again"), "again") == 0);
    arena_free(&empty);
    TEST_PASS();
}

TEST_CASE(nested_marks)
{
    Arena arena = {.block_size = 1024};
    int *base = ARENA_NEW(&arena, int);
    *base = 1;
    Arena_Mark outer = arena_mark(&arena);
    int *middle = ARENA_NEW(&arena, int);
    *middle = 2;
    size_t middle_total = arena.total;

    Arena_Mark inner = arena_mark(&arena);
    int *top = ARENA_NEW(&arena, int);
    for (int i = 0; i < 20; ++i)
        arena_alloc(&arena, 200);
    arena_restore(&arena, inner);
    TEST_EXPECT(*base == 1 && *middle == 2 && arena.total == middle_total);
    TEST_EXPECT(ARENA_NEW(&arena, int) == top);

    // Restoring the outer mark also discards everything after the inner one.
    inner = arena_mark(&arena);
    arena_alloc(&arena, 5000);
    arena_restore(&arena, outer);
    TEST_EXPECT(*base == 1);
    TEST_EXPECT(ARENA_NEW(&arena, int) == middle);
    arena_free(&arena);

    // Restoring a mark newer than the arena, such as an inner mark after its outer one, aborts.
    const char *cases[] = {"restore_inner_after_outer", "restore_newer_block"};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        const char *args[] = {TEST_BUILD_DIR "/arena_child", cases[i]};
        int status;
        String_View output;
        TEST_ASSERT(process_run(TEST_ARENA, args, 2, NULL, &status, &output) == ERR_OK);
        TEST_EXPECTF(status == 42, "%s: expected abort, got status %d", cases[i], status);
    }
    TEST_PASS();
}

TEST_CASE(restore_and_realloc)
{
    Arena arena = {.block_size = 1024};

    // Growth after the mark belongs to the mark. An older ordinary allocation keeps its address
    // and original size, so its grown tail is reused.
    char *older = arena_alloc(&arena, 16);
    memcpy(older, "older", 6);
    Arena_Mark mark = arena_mark(&arena);
    TEST_ASSERT(arena_realloc(&arena, older, 16, 64) == older);
    arena_restore(&arena, mark);
    TEST_EXPECT(strcmp(older, "older") == 0);
    TEST_EXPECT(arena_alloc_raw(&arena, 1) == older + 16);

    // Moved to a new copy: the copy is freed and the original still holds what it held.
    arena_restore(&arena, mark);
    char *blocker = arena_alloc(&arena, 1);
    char *copy = arena_realloc(&arena, older, 16, 128);
    TEST_ASSERT(copy != older && blocker);
    memcpy(copy, "changed", 8);
    arena_restore(&arena, mark);
    TEST_EXPECT(strcmp(older, "older") == 0);
    TEST_EXPECT(arena_alloc_raw(&arena, 1) == blocker);

    // A dedicated allocation from before the mark is resized as a whole and keeps its new size.
    arena_restore(&arena, mark);
    char *big = arena_alloc(&arena, 2000);
    memset(big, 'b', 2000);
    mark = arena_mark(&arena);
    big = arena_realloc(&arena, big, 2000, 100000);
    size_t grown = arena.total;
    arena_alloc(&arena, 3000);
    arena_restore(&arena, mark);
    TEST_EXPECT(arena.total == grown && all_bytes(big, 'b', 2000) && all_bytes(big + 2000, 0, 98000));

    // One made after the mark is freed, even after resizing.
    char *later = arena_alloc(&arena, 2000);
    later = arena_realloc(&arena, later, 2000, 50000);
    TEST_EXPECT(arena.total > grown);
    arena_restore(&arena, mark);
    TEST_EXPECT_UINT(arena.total, grown);
    arena_free(&arena);
    TEST_PASS();
}

TEST_CASE(usage)
{
    Arena arena = {.block_size = 1024};
    TEST_EXPECT(arena_used(&arena) == 0 && arena_reserved(&arena) == 0);

    // Each allocation is rounded up to 16 bytes, and an empty one still takes 16.
    arena_alloc(&arena, 1);
    TEST_EXPECT_UINT(arena_used(&arena), 16);
    TEST_EXPECT_UINT(arena_reserved(&arena), 1024);
    arena_alloc(&arena, 0);
    arena_alloc(&arena, 17);
    char *last = arena_alloc_raw(&arena, 100);
    TEST_EXPECT_UINT(arena_used(&arena), 16 + 16 + 32 + 112);

    // Growing in place adds the rounded difference.
    TEST_ASSERT(arena_realloc(&arena, last, 100, 200) == last);
    TEST_EXPECT_UINT(arena_used(&arena), 16 + 16 + 32 + 208);
    size_t ordinary = arena_used(&arena);

    // A dedicated block is used in full and reserved at exactly its rounded size.
    char *big = arena_alloc(&arena, 1000);
    TEST_EXPECT_UINT(arena_used(&arena), ordinary + 1008);
    TEST_EXPECT_UINT(arena_reserved(&arena), 1024 + 1008);
    big = arena_realloc(&arena, big, 1000, 3000);
    TEST_EXPECT_UINT(arena_used(&arena), ordinary + 3008);
    TEST_EXPECT_UINT(arena_reserved(&arena), 1024 + 3008);

    // Starting a new block leaves the rest of the old one reserved but unused.
    size_t used = arena_used(&arena);
    size_t blocks_before = arena.blocks;
    int allocations = 0;
    while (arena.blocks == blocks_before)
    {
        arena_alloc(&arena, 200);
        ++allocations;
    }
    TEST_EXPECT_UINT(arena_used(&arena), used + (size_t)allocations * 208);
    TEST_EXPECT_UINT(arena_reserved(&arena), 2 * 1024 + 3008);
    TEST_EXPECT(arena_used(&arena) < arena_reserved(&arena));

    // Restoring a mark brings both figures back.
    used = arena_used(&arena);
    size_t reserved = arena_reserved(&arena);
    Arena_Mark mark = arena_mark(&arena);
    for (int i = 0; i < 20; ++i)
        arena_alloc(&arena, 200);
    arena_alloc(&arena, 5000);
    TEST_EXPECT(arena_used(&arena) > used && arena_reserved(&arena) > reserved);
    arena_restore(&arena, mark);
    TEST_EXPECT_UINT(arena_used(&arena), used);
    TEST_EXPECT_UINT(arena_reserved(&arena), reserved);

    // Clearing keeps one empty block. Freeing keeps nothing.
    arena_clear(&arena);
    TEST_EXPECT_UINT(arena_used(&arena), 0);
    TEST_EXPECT_UINT(arena_reserved(&arena), 1024);
    arena_alloc(&arena, 1);
    TEST_EXPECT_UINT(arena_used(&arena), 16);
    arena_free(&arena);
    TEST_EXPECT(arena_used(&arena) == 0 && arena_reserved(&arena) == 0);
    TEST_PASS();
}

TEST_SUITE(alignment, zeroing, realloc_in_place, realloc_moving, dedicated_blocks, clear, reuse, overflow, mark_restore,
           nested_marks, restore_and_realloc, usage)
