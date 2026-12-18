#include "std_lib/test.h"

// The runner keeps suite order, so this case runs right before fresh_arena.
TEST_CASE(custom_arena)
{
    TEST_ARENA->block_size = 1024;
    TEST_ASSERT(arena_alloc(TEST_ARENA, 1));
    TEST_PASS();
}

TEST_CASE(fresh_arena)
{
    TEST_EXPECT_UINT(TEST_ARENA->block_size, 0);
    TEST_EXPECT(!TEST_ARENA->first && !TEST_ARENA->current);
    TEST_EXPECT_UINT(TEST_ARENA->total, 0);
    TEST_PASS();
}

TEST_SUITE(custom_arena, fresh_arena)
