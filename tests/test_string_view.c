#include "std_lib/test.h"

#include <errno.h>
#include <limits.h>

TEST_CASE(bounded)
{
    char zero[] = {'0'};
    String_View one = string_view(zero, sizeof(zero));
    TEST_EXPECT_INT(string_view_to_long_long(one, 0), 0);
    TEST_EXPECT_INT(string_view_to_long_long(one, 16), 0);
    TEST_EXPECT(string_view_is_integer(one, 0));
    TEST_EXPECT(string_view_is_integer(one, 16));

    String_View partial[] = {SV("+"), SV("-"), SV("  -"), SV("0x"), SV("-0X")};
    for (size_t i = 0; i < sizeof(partial) / sizeof(*partial); ++i)
    {
        TEST_EXPECT(!string_view_is_integer(partial[i], 0));
        TEST_EXPECT_INT(string_view_to_long_long(partial[i], 0), 0);
    }
    TEST_EXPECT_INT(string_view_to_long_long(sv_slice(SV("0x123"), 0, 4), 0), 18);
    TEST_EXPECT_INT(string_view_to_long_long(SV("077"), 0), 63);
    TEST_PASS();
}

TEST_CASE(integer_limits)
{
    TEST_EXPECT_INT(string_view_to_long_long(SV("9223372036854775807"), 10), LLONG_MAX);
    TEST_EXPECT_INT(string_view_to_long_long(SV("-9223372036854775808"), 10), LLONG_MIN);
    errno = 0;
    TEST_EXPECT_INT(string_view_to_long_long(SV("9223372036854775808"), 10), LLONG_MAX);
    TEST_EXPECT_INT(errno, ERANGE);
    errno = 0;
    TEST_EXPECT_INT(string_view_to_long_long(SV("-9223372036854775809"), 10), LLONG_MIN);
    TEST_EXPECT_INT(errno, ERANGE);
    TEST_PASS();
}

TEST_CASE(empty)
{
    String_View v = SV_NULL;
    TEST_EXPECT(!sv_slice(v, 1, 2).buffer && !sv_from(v, 1).buffer);
    TEST_EXPECT(!sv_trim_space(v).buffer);
    TEST_EXPECT(sv_eq_c(v, "") && sv_eq_fold(v, SV("")));
    TEST_EXPECT(sv_starts_with(v, v) && sv_ends_with(v, v));
    TEST_EXPECT(sv_starts_with_fold(v, v) && sv_ends_with_fold(v, v));
    TEST_EXPECT_INT(sv_compare(v, SV("")), 0);
    TEST_EXPECT_INT(sv_index(v, v), 0);
    TEST_EXPECT_INT(sv_index(v, SV("x")), -1);
    TEST_EXPECT_INT(sv_index_byte(v, 'x'), -1);
    TEST_EXPECT_INT(sv_last_index_byte(v, 'x'), -1);
    TEST_EXPECT(!string_view_is_integer(v, 0));
    TEST_EXPECT_INT(string_view_to_long_long(v, 0), 0);
    TEST_EXPECT_FLOAT(string_view_to_double(v), 0.0);
    TEST_PASS();
}

TEST_CASE(bytes)
{
    String_View v = sv_trim_space(SV(" \tAb\0cd\r\n"));
    TEST_EXPECT_SV(v, SV("Ab\0cd"));
    TEST_EXPECT_INT(sv_index(v, SV("\0c")), 2);
    TEST_EXPECT_INT(sv_index_byte(v, 0), 2);
    TEST_EXPECT_INT(sv_last_index_byte(v, 'd'), 4);
    TEST_EXPECT_STR(sv_slice(v, 3, 10), "cd");
    TEST_EXPECT_STR(sv_slice(v, 3, 1), "");
    TEST_EXPECT(sv_starts_with_fold(v, SV("ab")) && sv_ends_with_fold(v, SV("CD")));
    TEST_EXPECT(sv_compare(v, SV("Ab\0ce")) < 0);
    TEST_PASS();
}

TEST_SUITE(bounded, integer_limits, empty, bytes)
