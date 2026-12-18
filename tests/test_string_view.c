#include "std_lib/arr.h"
#include "std_lib/fs.h"
#include "std_lib/test.h"

#include <errno.h>
#include <float.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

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

static uint64_t double_bits(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

static int expect_double(String_View text, uint64_t want, const char *file, unsigned line)
{
    uint64_t got = double_bits(string_view_to_double(text));
    if (got == want)
        return 1;
    test__report(file, line, "\"%.*s\": got 0x%016llx, want 0x%016llx", text.length > 60 ? 60 : (int)text.length,
                 text.buffer, (unsigned long long)got, (unsigned long long)want);
    return 0;
}
#define EXPECT_DOUBLE(_TEXT_, _BITS_) expect_double((_TEXT_), (_BITS_), __FILE__, __LINE__)

// Expected bits from a correctly rounded conversion (Python's float).
TEST_CASE(double_rounding)
{
    static const struct
    {
        const char *text;
        uint64_t bits;
    } cases[] = {
        {"0.3", 0x3fd3333333333333ULL},
        {"0.1", 0x3fb999999999999aULL},
        {"-2.5", 0xc004000000000000ULL},
        {"1.5e2", 0x4062c00000000000ULL},
        {"123456789012345678", 0x437b69b4ba630f35ULL},
        {"1e22", 0x4480f0cf064dd592ULL},
        {"1e23", 0x44b52d02c7e14af6ULL},
        {"8.98846567431158e307", 0x7fe0000000000000ULL},
        {"9007199254740993", 0x4340000000000000ULL},
        {"9007199254740995", 0x4340000000000002ULL},
        {"9007199254740993.00000000000000000000000000000001", 0x4340000000000001ULL},
        {"0.1000000000000000055511151231257827021181583404541015625", 0x3fb999999999999aULL},
        {"1.7976931348623157e308", 0x7fefffffffffffffULL},
        {"1.7976931348623158e308", 0x7fefffffffffffffULL},
        {"2.2250738585072011e-308", 0x000fffffffffffffULL},
        {"2.2250738585072012e-308", 0x0010000000000000ULL},
        {"4.9e-324", 0x0000000000000001ULL},
        {"2.4703282292062328e-324", 0x0000000000000001ULL},
        {"2.4703282292062327e-324", 0x0000000000000000ULL},
        {"0.00000000000000000000000000000000000000000000000000001e53", 0x3ff0000000000000ULL},
        {"100000000000000000000000000000000000000000000000000000e-53", 0x3ff0000000000000ULL},
        {"  -0", 0x8000000000000000ULL},
        {".5", 0x3fe0000000000000ULL},
        {"5.", 0x4014000000000000ULL},
        {"1e", 0x3ff0000000000000ULL},
        {"1e+", 0x3ff0000000000000ULL},
        {".", 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        EXPECT_DOUBLE(string_view_s(cases[i].text), cases[i].bits);

    // Digits beyond those needed for rounding still decide a tie.
    char *tie = arena_printf(TEST_ARENA, "9007199254740993.%01000d", 0);
    EXPECT_DOUBLE(string_view_s(tie), 0x4340000000000000ULL);
    tie = arena_printf(TEST_ARENA, "9007199254740993.%01000d1", 0);
    EXPECT_DOUBLE(string_view_s(tie), 0x4340000000000001ULL);
    tie = arena_printf(TEST_ARENA, "9007199254740993%01000d1e-1001", 0);
    EXPECT_DOUBLE(string_view_s(tie), 0x4340000000000001ULL);
    TEST_PASS();
}

TEST_CASE(double_limits)
{
    static const struct
    {
        const char *text;
        uint64_t bits;
        int range_error;
    } cases[] = {
        {"1.7976931348623159e308", 0x7ff0000000000000ULL, 1},
        {"1e400", 0x7ff0000000000000ULL, 1},
        {"-1e400", 0xfff0000000000000ULL, 1},
        {"1e-400", 0, 1},
        {"-1e-400", 0x8000000000000000ULL, 1},
        {"1e999999999", 0x7ff0000000000000ULL, 1},
        {"1e-999999999", 0, 1},
        {"1e99999999999999999999999999", 0x7ff0000000000000ULL, 1},
        {"-1e-99999999999999999999999999", 0x8000000000000000ULL, 1},
        {"0e99999999999999999999999999", 0, 0},
        {"inf", 0x7ff0000000000000ULL, 0},
        {"-Infinity", 0xfff0000000000000ULL, 0},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
    {
        errno = 0;
        EXPECT_DOUBLE(string_view_s(cases[i].text), cases[i].bits);
        TEST_EXPECTF((errno == ERANGE) == cases[i].range_error, "%s: errno %d", cases[i].text, errno);
    }
    TEST_EXPECT(isnan(string_view_to_double(SV("nan"))));

    // The fraction's leading zeros cancel the exponent.
    char *small = arena_printf(TEST_ARENA, "0.%0400d1e401", 0);
    EXPECT_DOUBLE(string_view_s(small), 0x3ff0000000000000ULL);
    TEST_PASS();
}

#ifndef _WIN32
// glibc's strtod is correctly rounded. Windows' C runtime is not, for subnormals.
TEST_CASE(double_matches_strtod)
{
    uint64_t state = 12345;
    for (int i = 0; i < 20000; ++i)
    {
        char text[64];
        int length = 0;
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        int digits = 1 + (int)((state >> 33) % 25);
        for (int d = 0; d < digits; ++d)
        {
            state = state * 6364136223846793005ULL + 1442695040888963407ULL;
            text[length++] = (char)('0' + (state >> 33) % 10);
        }
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        snprintf(text + length, sizeof(text) - length, "e%d", (int)((state >> 33) % 700) - 360);
        if (!EXPECT_DOUBLE(string_view_s(text), double_bits(strtod(text, NULL))))
            break;
    }
    TEST_PASS();
}
#define DOUBLE_MATCHES_STRTOD , double_matches_strtod
#else
#define DOUBLE_MATCHES_STRTOD
#endif

TEST_CASE(print_once)
{
    Arr(String_View, 3) words = {0};
    TEST_ASSERT(arr_push(words, SV("one")) && arr_push(words, SV("two\0")) && arr_push(words, SV("three")));
    const char *path = TEST_BUILD_DIR "/test_string_view_print.txt";
    FILE *file = fopen(path, "wb");
    TEST_ASSERT(file);
    TEST_EXPECT(sv_fputs(arr_pop(words), file) >= 0);
    TEST_EXPECT_UINT(words.length, 2);
    TEST_EXPECT(sv_fputs(arr_pop(words), file) >= 0);
    TEST_EXPECT(sv_fputs(SV_NULL, file) >= 0);
    TEST_EXPECT_UINT(words.length, 1);
    fclose(file);

    uint8_t *data;
    size_t size;
    TEST_ASSERT(fs_read_file(TEST_ARENA, path, &data, &size) == ERR_OK);
    remove(path);
    TEST_EXPECT_SV(string_view((const char *)data, size), SV("threetwo\0"));
    TEST_PASS();
}

// 1 when the expression is a pointer to const char, so that writing through it does not compile.
#define IS_CONST_BUFFER(_E_) _Generic((_E_), const char *: 1, default: 0)

TEST_CASE(read_only)
{
    const char text[] = "constant";
    String_View literal = SV("literal");
    TEST_EXPECT(IS_CONST_BUFFER(literal.buffer));
    TEST_EXPECT(IS_CONST_BUFFER(string_view(text, 3).buffer));
    TEST_EXPECT(IS_CONST_BUFFER(string_view_s(text).buffer));
    TEST_EXPECT(IS_CONST_BUFFER(sv_slice(literal, 1, 3).buffer));
    TEST_EXPECT(IS_CONST_BUFFER(sv_trim_space(literal).buffer));
    TEST_EXPECT_STR(string_view_s(text), "constant");
    TEST_PASS();
}

// A NUL follows the view, inside the same allocation.
static int nul_terminated(String_View v)
{
    return v.buffer && v.buffer[v.length] == '\0';
}

TEST_CASE(concat)
{
    String_View joined = sv_concat(TEST_ARENA, SV("key"), SV(" = "), SV("value"));
    TEST_EXPECT_STR(joined, "key = value");
    TEST_EXPECT(nul_terminated(joined) && strcmp(joined.buffer, "key = value") == 0);

    // Slices are copied up to their end, not to the NUL of the underlying string.
    String_View line = SV("name = Ada Lovelace");
    String_View first = sv_slice(line, 7, 10), rest = sv_from(line, 10);
    String_View name = sv_concat(TEST_ARENA, first, SV(","), rest);
    TEST_EXPECT_STR(name, "Ada, Lovelace");
    TEST_EXPECT(nul_terminated(name) && name.buffer != line.buffer + 7);

    // Embedded NULs are kept, with the terminator after them.
    String_View bytes = sv_concat(TEST_ARENA, SV("a\0b"), SV("\0"), SV("c"));
    TEST_EXPECT_SV(bytes, SV("a\0b\0c"));
    TEST_EXPECT(nul_terminated(bytes));

    // Empty inputs, including views of NULL, give an empty C string.
    String_View empty = sv_concat(TEST_ARENA, SV_NULL, SV(""), SV_NULL);
    TEST_EXPECT(empty.length == 0 && nul_terminated(empty));
    String_View none = sv_concat_n(TEST_ARENA, NULL, 0);
    TEST_EXPECT(none.length == 0 && nul_terminated(none));
    TEST_EXPECT_STR(sv_concat(TEST_ARENA, SV_NULL, SV("x"), SV("")), "x");
    String_View one = sv_concat(TEST_ARENA, first);
    TEST_EXPECT(sv_eq(one, first) && one.buffer != first.buffer && nul_terminated(one));

    // The result owns its bytes, so it can be built from a buffer that then changes.
    char buffer[] = "abc";
    String_View copy = sv_concat(TEST_ARENA, string_view(buffer, 3), string_view(buffer, 1));
    buffer[0] = 'x';
    TEST_EXPECT_STR(copy, "abca");

    // A part may be an earlier result in the same arena, and each part is evaluated once.
    String_View parts[] = {SV("x"), SV("y")};
    int i = 0;
    String_View twice = sv_concat(TEST_ARENA, copy, parts[i++], copy);
    TEST_EXPECT(i == 1);
    TEST_EXPECT_STR(twice, "abcaxabca");
    TEST_PASS();
}

TEST_CASE(to_cstr)
{
    String_View hello = sv_slice(SV("hello world"), 0, 5);
    char *copy = sv_to_cstr(TEST_ARENA, hello);
    TEST_EXPECT(strcmp(copy, "hello") == 0 && copy != hello.buffer);
    copy[0] = 'j';
    TEST_EXPECT_STR(hello, "hello");

    char *empty = sv_to_cstr(TEST_ARENA, SV_NULL);
    TEST_EXPECT(empty && empty[0] == '\0');
    char *bytes = sv_to_cstr(TEST_ARENA, SV("a\0b"));
    TEST_EXPECT(memcmp(bytes, "a\0b", 4) == 0);
    TEST_PASS();
}

TEST_CASE(trim_sides)
{
    String_View v = SV(" \t\r\na b\n \r\t");
    TEST_EXPECT_STR(sv_trim_left(v), "a b\n \r\t");
    TEST_EXPECT_STR(sv_trim_right(v), " \t\r\na b");
    TEST_EXPECT(sv_trim_right(v).buffer == v.buffer);
    TEST_EXPECT_STR(sv_trim_right(sv_trim_left(v)), "a b");

    // Only the four whitespace bytes of sv_trim_space are removed.
    TEST_EXPECT_SV(sv_trim_left(SV("\v\f\0x")), SV("\v\f\0x"));
    TEST_EXPECT_SV(sv_trim_right(SV("x\0 ")), SV("x\0"));

    String_View blank = SV(" \n\t ");
    TEST_EXPECT(sv_trim_left(blank).length == 0 && sv_trim_right(blank).length == 0);
    TEST_EXPECT(sv_trim_right(blank).buffer == blank.buffer);
    TEST_EXPECT(sv_trim_left(SV_NULL).length == 0 && sv_trim_right(SV_NULL).length == 0);
    TEST_EXPECT_STR(sv_trim_left(SV("x")), "x");
    TEST_PASS();
}

TEST_CASE(chop)
{
    String_View text = SV("abcdef");
    String_View v = text;
    TEST_EXPECT_STR(sv_chop_left(&v, 2), "ab");
    TEST_EXPECT_STR(v, "cdef");
    TEST_EXPECT_STR(sv_chop_right(&v, 1), "f");
    TEST_EXPECT(sv_eq_c(v, "cde") && v.buffer == text.buffer + 2);
    TEST_EXPECT_STR(sv_chop_left(&v, 0), "");
    TEST_EXPECT_STR(sv_chop_right(&v, 0), "");
    TEST_EXPECT_STR(v, "cde");

    // Asking for more than there is takes everything.
    TEST_EXPECT_STR(sv_chop_right(&v, 10), "cde");
    TEST_EXPECT(v.length == 0);
    v = text;
    TEST_EXPECT_STR(sv_chop_left(&v, 10), "abcdef");
    TEST_EXPECT(v.length == 0);
    TEST_EXPECT(sv_chop_left(&v, 1).length == 0 && sv_chop_right(&v, 1).length == 0 && v.length == 0);

    v = SV_NULL;
    TEST_EXPECT(sv_chop_left(&v, 3).length == 0 && sv_chop_right(&v, 3).length == 0 && v.length == 0);
    TEST_PASS();
}

TEST_CASE(chop_by_delim)
{
    // Leading, adjacent and trailing delimiters give empty tokens. Once the rest is empty a
    // `while (rest.length)` loop stops, so a trailing delimiter gives no final empty token.
    String_View rest = SV(",a,,b,");
    const char *want[] = {"", "a", "", "b"};
    size_t n = 0;
    while (rest.length)
    {
        String_View token = sv_chop_by_delim(&rest, ',');
        TEST_ASSERT(n < 4);
        TEST_EXPECTF(sv_eq_c(token, want[n]), "token %zu", n);
        ++n;
    }
    TEST_EXPECT_UINT(n, 4);

    // A missing delimiter takes everything.
    rest = SV("abc");
    TEST_EXPECT_STR(sv_chop_by_delim(&rest, ','), "abc");
    TEST_EXPECT(rest.length == 0);
    TEST_EXPECT(sv_chop_by_delim(&rest, ',').length == 0 && rest.length == 0);
    rest = SV_NULL;
    TEST_EXPECT(sv_chop_by_delim(&rest, ',').length == 0 && rest.length == 0);

    // Any byte works as a delimiter, NUL included.
    rest = SV("a\0b");
    TEST_EXPECT_STR(sv_chop_by_delim(&rest, '\0'), "a");
    TEST_EXPECT_STR(rest, "b");
    rest = SV("x,");
    TEST_EXPECT_STR(sv_chop_by_delim(&rest, ','), "x");
    TEST_EXPECT(rest.length == 0);
    TEST_PASS();
}

TEST_CASE(split_once)
{
    String_View before = SV("unchanged"), after = SV("unchanged");
    TEST_EXPECT(sv_split_once(SV("key=value=x"), SV("="), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "key") && sv_eq_c(after, "value=x"));
    TEST_EXPECT(sv_split_once(SV("a::::b"), SV("::"), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "a") && sv_eq_c(after, "::b"));

    // A delimiter at either end gives an empty side, and a missing one gives the whole view.
    TEST_EXPECT(sv_split_once(SV("key="), SV("="), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "key") && after.length == 0);
    TEST_EXPECT(sv_split_once(SV("=value"), SV("="), &before, &after));
    TEST_EXPECT(before.length == 0 && sv_eq_c(after, "value"));
    TEST_EXPECT(!sv_split_once(SV("novalue"), SV("="), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "novalue") && after.length == 0);
    TEST_EXPECT(!sv_split_once(SV_NULL, SV("="), &before, &after));
    TEST_EXPECT(before.length == 0 && after.length == 0);
    TEST_EXPECT(!sv_split_once(SV("ab"), SV("abc"), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "ab") && after.length == 0);

    // An empty delimiter matches at the start.
    TEST_EXPECT(sv_split_once(SV("ab"), SV(""), &before, &after));
    TEST_EXPECT(before.length == 0 && sv_eq_c(after, "ab"));
    TEST_EXPECT(sv_split_once(SV("a\0b"), SV("\0"), &before, &after));
    TEST_EXPECT(sv_eq_c(before, "a") && sv_eq_c(after, "b"));

    // Either output may be NULL, and the input may be one of the outputs.
    TEST_EXPECT(sv_split_once(SV("k=v"), SV("="), NULL, &after) && sv_eq_c(after, "v"));
    TEST_EXPECT(sv_split_once(SV("k=v"), SV("="), &before, NULL) && sv_eq_c(before, "k"));

    // The found flag keeps a trailing empty field.
    String_View rest = SV("a,,b,");
    const char *want[] = {"a", "", "b", ""};
    size_t n = 0;
    bool found;
    do
    {
        String_View field;
        found = sv_split_once(rest, SV(","), &field, &rest);
        TEST_ASSERT(n < 4);
        TEST_EXPECTF(sv_eq_c(field, want[n]), "field %zu", n);
        ++n;
    } while (found);
    TEST_EXPECT_UINT(n, 4);
    TEST_PASS();
}

// Each failure leaves the output as it was.
#define EXPECT_I64(_TEXT_, _BASE_, _RESULT_, _VALUE_)                                                       \
    do                                                                                                      \
    {                                                                                                       \
        int64_t got = 77;                                                                                   \
        Error result = sv_parse_i64(string_view_s(_TEXT_), (_BASE_), &got);                                 \
        TEST_EXPECTF(result == (_RESULT_) && got == ((_RESULT_) == ERR_OK ? (int64_t)(_VALUE_) : 77),       \
                     "\"%s\" base %d: result %d, value %lld", _TEXT_, _BASE_, (int)result, (long long)got); \
    } while (0)

TEST_CASE(parse_i64)
{
    EXPECT_I64("0", 10, ERR_OK, 0);
    EXPECT_I64("-0", 10, ERR_OK, 0);
    EXPECT_I64("123", 10, ERR_OK, 123);
    EXPECT_I64("+42", 10, ERR_OK, 42);
    EXPECT_I64("-17", 10, ERR_OK, -17);
    EXPECT_I64("007", 10, ERR_OK, 7);
    EXPECT_I64("9223372036854775807", 10, ERR_OK, INT64_MAX);
    EXPECT_I64("-9223372036854775808", 10, ERR_OK, INT64_MIN);
    EXPECT_I64("9223372036854775808", 10, ERR_OUT_OF_RANGE, 0);
    EXPECT_I64("-9223372036854775809", 10, ERR_OUT_OF_RANGE, 0);
    EXPECT_I64("99999999999999999999999", 10, ERR_OUT_OF_RANGE, 0);

    // The whole view must be the number: no whitespace, signs alone or trailing input.
    const char *invalid[] = {"", " 1", "1 ", "\t1", "1\n", "+", "-", "--1", "+-1", "1x", "1.0", "1_000", "0x",
                             "99999999999999999999x", "1e3"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
        EXPECT_I64(invalid[i], 10, ERR_INVALID_ARGUMENT, 0);
    int64_t got = 77;
    TEST_EXPECT(sv_parse_i64(SV_NULL, 10, &got) == ERR_INVALID_ARGUMENT && got == 77);
    TEST_EXPECT(sv_parse_i64(SV("1\0"), 10, &got) == ERR_INVALID_ARGUMENT && got == 77);
    TEST_EXPECT(sv_parse_i64(sv_slice(SV("12x"), 0, 2), 10, &got) == ERR_OK && got == 12);

    // Bases from 2 to 36. Base 0 reads a 0x, 0b or 0o prefix and is otherwise decimal.
    EXPECT_I64("ff", 16, ERR_OK, 255);
    EXPECT_I64("0xff", 16, ERR_OK, 255);
    EXPECT_I64("0XfF", 0, ERR_OK, 255);
    EXPECT_I64("-0x10", 0, ERR_OK, -16);
    EXPECT_I64("0b101", 0, ERR_OK, 5);
    EXPECT_I64("0B11", 2, ERR_OK, 3);
    EXPECT_I64("0o17", 0, ERR_OK, 15);
    EXPECT_I64("0o17", 8, ERR_OK, 15);
    EXPECT_I64("017", 0, ERR_OK, 17);
    EXPECT_I64("017", 8, ERR_OK, 15);
    EXPECT_I64("0b1", 16, ERR_OK, 0xb1);
    EXPECT_I64("zZ", 36, ERR_OK, 35 * 36 + 35);
    EXPECT_I64("0x7fffffffffffffff", 0, ERR_OK, INT64_MAX);
    EXPECT_I64("-0x8000000000000000", 0, ERR_OK, INT64_MIN);
    EXPECT_I64("0x8000000000000000", 0, ERR_OUT_OF_RANGE, 0);
    EXPECT_I64("2", 2, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("0x", 0, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("0b", 0, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("0x1", 10, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("0xg", 16, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("1", 1, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("1", 37, ERR_INVALID_ARGUMENT, 0);
    EXPECT_I64("1", -1, ERR_INVALID_ARGUMENT, 0);
    TEST_PASS();
}

TEST_CASE(parse_int_u64)
{
    int i = 77;
    TEST_EXPECT(sv_parse_int(SV("2147483647"), 10, &i) == ERR_OK && i == INT_MAX);
    TEST_EXPECT(sv_parse_int(SV("-2147483648"), 10, &i) == ERR_OK && i == INT_MIN);
    i = 77;
    TEST_EXPECT(sv_parse_int(SV("2147483648"), 10, &i) == ERR_OUT_OF_RANGE && i == 77);
    TEST_EXPECT(sv_parse_int(SV("-2147483649"), 10, &i) == ERR_OUT_OF_RANGE && i == 77);
    TEST_EXPECT(sv_parse_int(SV("x"), 10, &i) == ERR_INVALID_ARGUMENT && i == 77);
    TEST_EXPECT(sv_parse_int(SV("-0x2a"), 0, &i) == ERR_OK && i == -42);

    uint64_t u = 77;
    TEST_EXPECT(sv_parse_u64(SV("18446744073709551615"), 10, &u) == ERR_OK && u == UINT64_MAX);
    TEST_EXPECT(sv_parse_u64(SV("0xffffffffffffffff"), 0, &u) == ERR_OK && u == UINT64_MAX);
    TEST_EXPECT(sv_parse_u64(SV("+5"), 10, &u) == ERR_OK && u == 5);
    u = 77;
    TEST_EXPECT(sv_parse_u64(SV("18446744073709551616"), 10, &u) == ERR_OUT_OF_RANGE && u == 77);
    TEST_EXPECT(sv_parse_u64(SV("-1"), 10, &u) == ERR_INVALID_ARGUMENT && u == 77);
    TEST_EXPECT(sv_parse_u64(SV("-0"), 10, &u) == ERR_INVALID_ARGUMENT && u == 77);
    TEST_EXPECT(sv_parse_u64(SV(""), 10, &u) == ERR_INVALID_ARGUMENT && u == 77);
    TEST_EXPECT(sv_parse_u64(SV("0"), 10, &u) == ERR_OK && u == 0);
    TEST_PASS();
}

TEST_CASE(parse_double)
{
    struct { const char *text; double value; } valid[] = {
        {"0", 0.0}, {"1.5", 1.5}, {"-0.25", -0.25}, {"+3", 3.0}, {".5", 0.5}, {"5.", 5.0}, {"1e3", 1000.0},
        {"1E-3", 0.001}, {"2.5e+2", 250.0}, {"0e99999", 0.0}, {"1.7976931348623157e308", DBL_MAX},
        {"4.9e-324", 4.9e-324}, {"inf", INFINITY}, {"-INFINITY", -INFINITY}, {"Infinity", INFINITY},
    };
    for (size_t i = 0; i < sizeof(valid) / sizeof(*valid); ++i)
    {
        double got = 77.0;
        Error result = sv_parse_double(string_view_s(valid[i].text), &got);
        TEST_EXPECTF(result == ERR_OK && got == valid[i].value, "\"%s\": result %d, value %g", valid[i].text,
                     (int)result, got);
    }
    double got = 77.0;
    TEST_EXPECT(sv_parse_double(SV("-0"), &got) == ERR_OK && got == 0.0 && signbit(got));
    TEST_EXPECT(sv_parse_double(SV("NaN"), &got) == ERR_OK && isnan(got));

    const char *invalid[] = {"", ".", "-", "+.", "e5", ".e5", "1e", "1e+", "1e-", " 1", "1 ", "1.5x", "0x10",
                             "inf ", "infin", "infinit", "--1", "1..2", "1.2.3", "nan(1)", "1e5.5", "1,5"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(*invalid); ++i)
    {
        got = 77.0;
        Error result = sv_parse_double(string_view_s(invalid[i]), &got);
        TEST_EXPECTF(result == ERR_INVALID_ARGUMENT && got == 77.0, "\"%s\": result %d", invalid[i], (int)result);
    }
    TEST_EXPECT(sv_parse_double(SV_NULL, &got) == ERR_INVALID_ARGUMENT && got == 77.0);
    TEST_EXPECT(sv_parse_double(SV("1\0"), &got) == ERR_INVALID_ARGUMENT && got == 77.0);

    // Finite input that overflows, or that is nonzero but rounds to zero, is out of range. errno is kept.
    const char *range[] = {"1e309", "-1e309", "1e-400", "-2e-324", "1e99999999999999999999"};
    for (size_t i = 0; i < sizeof(range) / sizeof(*range); ++i)
    {
        errno = EDOM;
        got = 77.0;
        Error result = sv_parse_double(string_view_s(range[i]), &got);
        TEST_EXPECTF(result == ERR_OUT_OF_RANGE && got == 77.0, "\"%s\": result %d", range[i], (int)result);
        TEST_EXPECTF(errno == EDOM, "\"%s\": errno %d", range[i], errno);
    }
    errno = EDOM;
    TEST_EXPECT(sv_parse_double(SV("2.5"), &got) == ERR_OK && got == 2.5 && errno == EDOM);
    TEST_PASS();
}

TEST_SUITE(bounded, integer_limits, empty, bytes, read_only, print_once, double_rounding, double_limits, concat,
           to_cstr, trim_sides, chop, chop_by_delim, split_once, parse_i64, parse_int_u64, parse_double
               DOUBLE_MATCHES_STRTOD)
