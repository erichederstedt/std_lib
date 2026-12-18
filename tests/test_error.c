#include "std_lib/error.h"
#include "std_lib/test.h"

TEST_CASE(every_code)
{
    const char *unknown = error_string(ERR_COUNT);
    for (int i = 0; i < ERR_COUNT; ++i)
    {
        const char *message = error_string((Error)i);
        TEST_ASSERTF(message && *message, "code %d has no message", i);
        TEST_EXPECTF(strcmp(message, unknown) != 0, "code %d uses the fallback", i);
        for (int j = 0; j < i; ++j)
            TEST_EXPECTF(strcmp(message, error_string((Error)j)) != 0, "codes %d and %d share \"%s\"", j, i, message);
    }
    TEST_EXPECT_STR(string_view_s(error_string(ERR_OK)), "success");
    TEST_EXPECT_STR(string_view_s(error_string(ERR_NOT_FOUND)), "not found");
    TEST_PASS();
}

TEST_CASE(unknown_codes)
{
    const char *fallback = error_string(ERR_COUNT);
    TEST_ASSERT(fallback && *fallback);
    TEST_EXPECT(strcmp(fallback, error_string(ERR_UNKNOWN)) != 0);
    TEST_EXPECT(error_string((Error)-1) == fallback);
    TEST_EXPECT(error_string((Error)(ERR_COUNT + 1)) == fallback);
    TEST_EXPECT(error_string((Error)1000000) == fallback);
    TEST_PASS();
}

TEST_SUITE(every_code, unknown_codes)
