#include "std_lib/process.h"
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

// Runs this executable with the given test names.
static int run_self(const char **names, int count, String_View *output)
{
    const char *args[8] = {TEST_BUILD_DIR "/test_runner"};
    for (int i = 0; i < count; ++i)
        args[i + 1] = names[i];
    int status = -1;
    if (process_run(TEST_ARENA, args, count + 1, NULL, &status, output) != ERR_OK)
        return -1;
    return status;
}

TEST_CASE(unknown_names)
{
    String_View output;
    const char *mixed[] = {"fresh_arena", "fresh_arean", "nope"};
    TEST_EXPECT(run_self(mixed, 3, &output) > 0);
    TEST_EXPECT(sv_index(output, SV("unknown test: fresh_arean")) >= 0);
    TEST_EXPECT(sv_index(output, SV("unknown test: nope")) >= 0);
    TEST_EXPECT(sv_index(output, SV("[ ok ] fresh_arena")) >= 0);

    const char *valid[] = {"fresh_arena", "custom_arena"};
    TEST_EXPECT_INT(run_self(valid, 2, &output), 0);
    TEST_EXPECT(sv_index(output, SV("unknown")) < 0);
    TEST_PASS();
}

TEST_SUITE(custom_arena, fresh_arena, unknown_names)
