#include "std_lib/fs.h"
#include "std_lib/test.h"

TEST_CASE(overflow)
{
    const char *cases[] = {"alignment", "header", "block", "realloc", "array", "string", "grow", "double", "map"};
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        const char *args[] = {"build/arena_child", cases[i]};
        int status;
        String_View output;
        TEST_ASSERT(fs_run(TEST_ARENA, args, 2, NULL, &status, &output) == ERR_OK);
        TEST_EXPECTF(status == 42, "%s: expected abort, got status %d", cases[i], status);
    }
    TEST_PASS();
}

TEST_SUITE(overflow)
