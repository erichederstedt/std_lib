#include "std_lib/test.h"
#include "std_lib/utf8.h"

// Decodes the whole string and expects exactly one rune of the given length.
static int decodes_as(const char *s, size_t n, uint32_t rune, size_t length, const char *file, unsigned line)
{
    uint32_t got = 0;
    size_t got_length = utf8_decode(s, n, &got);
    if (got == rune && got_length == length)
        return 1;
    test__report(file, line, "decode of %zu bytes: got U+%04X/%zu, want U+%04X/%zu", n, (unsigned)got, got_length,
                 (unsigned)rune, length);
    return 0;
}
#define EXPECT_DECODE(_S_, _RUNE_, _LENGTH_) \
    decodes_as((_S_), sizeof(_S_) - 1, (_RUNE_), (_LENGTH_), __FILE__, __LINE__)
// A malformed sequence: one error byte, and the string is invalid.
#define EXPECT_MALFORMED(_S_) \
    (void)(EXPECT_DECODE(_S_, UTF8_RUNE_ERROR, 1) && TEST_EXPECT(!utf8_valid((_S_), sizeof(_S_) - 1)))

TEST_CASE(round_trip)
{
    int ok = 1;
    for (uint32_t r = 0; r <= 0x10FFFF && ok; ++r)
    {
        if (r >= 0xD800 && r <= 0xDFFF)
            continue;
        char buffer[4];
        size_t length = utf8_encode(r, buffer);
        size_t want = r < 0x80 ? 1 : r < 0x800 ? 2 : r < 0x10000 ? 3 : 4;
        uint32_t back;
        ok = TEST_EXPECTF(length == want, "U+%04X encodes to %zu bytes", (unsigned)r, length) &&
             TEST_EXPECTF(utf8_decode(buffer, length, &back) == length && back == r, "U+%04X", (unsigned)r) &&
             TEST_EXPECTF(utf8_valid(buffer, length), "U+%04X", (unsigned)r);
    }
    TEST_EXPECT(EXPECT_DECODE("\x7F", 0x7F, 1));
    TEST_EXPECT(EXPECT_DECODE("\xC2\x80", 0x80, 2));
    TEST_EXPECT(EXPECT_DECODE("\xF4\x8F\xBF\xBF", 0x10FFFF, 4));
    TEST_PASS();
}

TEST_CASE(replacement_character)
{
    // A real U+FFFD is valid and three bytes long, unlike the one-byte error.
    TEST_EXPECT(EXPECT_DECODE("\xEF\xBF\xBD", UTF8_RUNE_ERROR, 3));
    TEST_EXPECT(utf8_valid("a\xEF\xBF\xBD" "b", 5));
    char buffer[4];
    TEST_EXPECT_UINT(utf8_encode(UTF8_RUNE_ERROR, buffer), 3);
    TEST_EXPECT(memcmp(buffer, "\xEF\xBF\xBD", 3) == 0);
    TEST_PASS();
}

TEST_CASE(invalid_continuations)
{
    EXPECT_MALFORMED("\x80");
    EXPECT_MALFORMED("\xBF");
    EXPECT_MALFORMED("\xC3" "A");
    EXPECT_MALFORMED("\xE2\x82" "A");
    EXPECT_MALFORMED("\xE2\xC2\xAC");
    EXPECT_MALFORMED("\xF0\x9F\x98" "A");
    EXPECT_MALFORMED("\xFE");
    EXPECT_MALFORMED("\xFF");
    EXPECT_MALFORMED("\xF8\x88\x80\x80\x80");

    // Decoding resumes at the byte after an error.
    const char text[] = "\xC3" "A\xE2\x82\xAC";
    uint32_t r;
    TEST_EXPECT_UINT(utf8_decode(text, 5, &r), 1);
    TEST_EXPECT_UINT(utf8_decode(text + 1, 4, &r), 1);
    TEST_EXPECT_UINT(r, 'A');
    TEST_EXPECT_UINT(utf8_decode(text + 2, 3, &r), 3);
    TEST_EXPECT_UINT(r, 0x20AC);
    TEST_PASS();
}

TEST_CASE(truncation)
{
    uint32_t r = 0;
    TEST_EXPECT_UINT(utf8_decode("", 0, &r), 0);
    TEST_EXPECT_UINT(r, UTF8_RUNE_ERROR);
    TEST_EXPECT(utf8_valid("", 0) && utf8_valid(NULL, 0));

    // The buffer continues, but the length cuts the sequence short.
    const char *euro = "\xE2\x82\xAC";
    const char *emoji = "\xF0\x9F\x98\x80";
    for (size_t n = 1; n < 3; ++n)
    {
        TEST_EXPECT(decodes_as(euro, n, UTF8_RUNE_ERROR, 1, __FILE__, __LINE__));
        TEST_EXPECT(!utf8_valid(euro, n));
    }
    for (size_t n = 1; n < 4; ++n)
    {
        TEST_EXPECT(decodes_as(emoji, n, UTF8_RUNE_ERROR, 1, __FILE__, __LINE__));
        TEST_EXPECT(!utf8_valid(emoji, n));
    }
    TEST_EXPECT(!utf8_valid("ok\xC3", 3));
    TEST_PASS();
}

TEST_CASE(overlong)
{
    EXPECT_MALFORMED("\xC0\x80");
    EXPECT_MALFORMED("\xC1\xBF");
    EXPECT_MALFORMED("\xE0\x80\x80");
    EXPECT_MALFORMED("\xE0\x9F\xBF");
    EXPECT_MALFORMED("\xF0\x80\x80\x80");
    EXPECT_MALFORMED("\xF0\x8F\xBF\xBF");
    // The shortest forms just above each limit are fine.
    TEST_EXPECT(EXPECT_DECODE("\xE0\xA0\x80", 0x800, 3));
    TEST_EXPECT(EXPECT_DECODE("\xF0\x90\x80\x80", 0x10000, 4));
    TEST_PASS();
}

TEST_CASE(surrogates)
{
    EXPECT_MALFORMED("\xED\xA0\x80");
    EXPECT_MALFORMED("\xED\xBF\xBF");
    EXPECT_MALFORMED("\xED\xA0\xBD\xED\xB8\x80"); // a CESU-8 pair
    TEST_EXPECT(EXPECT_DECODE("\xED\x9F\xBF", 0xD7FF, 3));
    TEST_EXPECT(EXPECT_DECODE("\xEE\x80\x80", 0xE000, 3));

    char buffer[4];
    uint32_t surrogates[] = {0xD800, 0xDBFF, 0xDC00, 0xDFFF};
    for (size_t i = 0; i < 4; ++i)
    {
        TEST_EXPECT_UINT(utf8_encode(surrogates[i], buffer), 3);
        TEST_EXPECT(memcmp(buffer, "\xEF\xBF\xBD", 3) == 0);
    }
    TEST_PASS();
}

TEST_CASE(out_of_range)
{
    EXPECT_MALFORMED("\xF4\x90\x80\x80");
    EXPECT_MALFORMED("\xF5\x80\x80\x80");
    EXPECT_MALFORMED("\xF7\xBF\xBF\xBF");

    char buffer[4];
    uint32_t values[] = {0x110000, 0x7FFFFFFF, 0xFFFFFFFF};
    for (size_t i = 0; i < 3; ++i)
    {
        TEST_EXPECT_UINT(utf8_encode(values[i], buffer), 3);
        TEST_EXPECT(memcmp(buffer, "\xEF\xBF\xBD", 3) == 0);
    }
    TEST_PASS();
}

TEST_SUITE(round_trip, replacement_character, invalid_continuations, truncation, overlong, surrogates, out_of_range)
