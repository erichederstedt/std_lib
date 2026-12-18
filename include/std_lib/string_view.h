/*
A non-owning view of a string. Slicing creates another view of the same buffer.

    String_View line = SV("name = Ada");
    long long i = sv_index_byte(line, '=');
    if (i >= 0) {
        String_View key = sv_trim_space(sv_slice(line, 0, i));
        printf(SV_FMT "\n", SV_ARG(key)); // prints name
    }
*/

#ifndef STRING_VIEW_H
#define STRING_VIEW_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "arena.h"
#include "error.h"

// The bytes are read-only through a view, so views of literals are safe.
typedef struct String_View
{
    const char *buffer;
    size_t length;
} String_View;
String_View string_view(const char *buffer, size_t length);
String_View string_view_s(const char *buffer);

long long string_view_to_long_long(String_View string_view, int base);
// Correctly rounded, ties to even. Overflow gives +-inf and underflow +-0, both setting errno to ERANGE.
double string_view_to_double(String_View string_view);
int string_view_is_integer(String_View sv, int base);

/*
Checked conversions. The whole view must be the number: no whitespace (trim it first) and no
trailing input. They return ERR_OK, ERR_INVALID_ARGUMENT for malformed input or a bad base, or
ERR_OUT_OF_RANGE for a value that does not fit. *OUT changes only on success.

Integers take an optional sign (sv_parse_u64 rejects '-') and digits in BASE, 2 to 36, in either
case. Base 0 reads a 0x, 0b or 0o prefix and is otherwise decimal, so a leading 0 is not octal.
Bases 16, 2 and 8 also accept their prefix.

Doubles take an optional sign and decimal digits with an optional '.' and exponent ("1.5e-3",
".5", "5."), or "inf", "infinity" or "nan" in any case. Rounding is correct. A finite input that
overflows, or that is nonzero but rounds to zero, is out of range. errno is left unchanged.
*/
Error sv_parse_int(String_View sv, int base, int *out);
Error sv_parse_i64(String_View sv, int base, int64_t *out);
Error sv_parse_u64(String_View sv, int base, uint64_t *out);
Error sv_parse_double(String_View sv, double *out);

// Helpers used by the library. A view of NULL with length 0 is the empty string.
#define SV(literal) string_view((literal), sizeof(literal) - 1)
#define SV_NULL string_view(NULL, 0)
// SV_ARG evaluates `sv` twice, so pass a variable rather than an expression such as arr_pop(a).
// "%.*s" also stops at an embedded NUL. sv_fputs has neither problem.
#define SV_FMT "%.*s"
#define SV_ARG(sv) (int)(sv).length, (sv).buffer

// Writes every byte of the view, like fputs. Returns EOF on error and a nonnegative value otherwise.
int sv_fputs(String_View sv, FILE *stream);

// Copies the parts, in order, into one allocation from ARENA and returns a view of the result.
// A NUL follows the view (even an empty one), so the buffer is also a C string when the parts
// contain no NUL. Parts may be views of NULL and may point into ARENA. A total length that does
// not fit in size_t aborts, like any arena size overflow. Each argument is evaluated once.
//
//     String_View path = sv_concat(&arena, dir, SV("/"), name);
String_View sv_concat_n(Arena *arena, const String_View *parts, size_t count);
#define sv_concat(ARENA, ...)                                       \
    sv_concat_n((ARENA), (const String_View[]){__VA_ARGS__},        \
                sizeof((String_View[]){__VA_ARGS__}) / sizeof(String_View))

String_View sv_slice(String_View sv, size_t start, size_t end); // [start, end), clamped
String_View sv_from(String_View sv, size_t start);              // [start, length), clamped
int sv_eq(String_View a, String_View b);
int sv_eq_c(String_View a, const char *b);
int sv_eq_fold(String_View a, String_View b); // ASCII case-insensitive
int sv_starts_with(String_View sv, String_View prefix);
int sv_ends_with(String_View sv, String_View suffix);
int sv_starts_with_fold(String_View sv, String_View prefix);
int sv_ends_with_fold(String_View sv, String_View suffix);
long long sv_index_byte(String_View sv, char c); // -1 when absent
long long sv_last_index_byte(String_View sv, char c);
long long sv_index(String_View sv, String_View needle); // -1 when absent
String_View sv_trim_space(String_View sv);              // ' ', '\t', '\r', '\n'
String_View sv_trim_left(String_View sv);               // the same bytes, at the start only
String_View sv_trim_right(String_View sv);              // the same bytes, at the end only
int sv_compare(String_View a, String_View b);           // byte order, like strcmp
char sv_lower_char(char c);

// A NUL-terminated, writable copy of the bytes in ARENA. A view of NULL gives "".
char *sv_to_cstr(Arena *arena, String_View sv);

// Remove up to N bytes from the start or end of *SV and return them.
String_View sv_chop_left(String_View *sv, size_t n);
String_View sv_chop_right(String_View *sv, size_t n);

// Remove and return the bytes before the first DELIM, dropping the delimiter. Without a
// delimiter the whole view is taken. Adjacent delimiters give empty tokens. A loop that stops
// when the rest is empty yields no token after a trailing delimiter: use sv_split_once for that.
//
//     while (rest.length) {
//         String_View field = sv_chop_by_delim(&rest, ',');
//     }
String_View sv_chop_by_delim(String_View *sv, char delim);

// Splits around the first DELIM. Returns true if found. Otherwise *BEFORE is the whole view and
// *AFTER is empty. An empty DELIM matches at the start. Either output may be NULL or alias SV.
// Looping until it returns false yields every field, including a trailing empty one.
//
//     bool more;
//     do {
//         String_View field;
//         more = sv_split_once(rest, SV(","), &field, &rest);
//     } while (more);
int sv_split_once(String_View sv, String_View delim, String_View *before, String_View *after);

#endif // STRING_VIEW_H