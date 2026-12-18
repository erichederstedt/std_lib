#include "string_view.h"
#include <string.h>
#include <math.h>
#include <errno.h>
#include <limits.h>
#include <float.h>
#include <stdint.h>
#include <stdlib.h>

String_View string_view(const char *buffer, size_t length)
{
    return (String_View){buffer, length};
}
String_View string_view_s(const char *buffer)
{
    return (String_View){buffer, strlen(buffer)};
}

#define ISSPACE(c) ((c) == ' ' || (c) == '\t' || (c) == '\n' || (c) == '\r' || (c) == '\f' || (c) == '\v')
#define ISDIGIT(c) ((c) >= '0' && (c) <= '9')
#define ISALPHA(c) (((c) >= 'A' && (c) <= 'Z') || ((c) >= 'a' && (c) <= 'z'))
#define ISUPPER(c) ((c) >= 'A' && (c) <= 'Z')
#ifndef ULLONG_MAX
#define ULLONG_MAX (~(long long)0) /* 0xFFFFFFFFFFFFFFFF */
#endif
#ifndef LLONG_MAX
#define LLONG_MAX ((long long)(ULLONG_MAX >> 1)) /* 0x7FFFFFFFFFFFFFFF */
#endif
#ifndef LLONG_MIN
#define LLONG_MIN (~LLONG_MAX) /* 0x8000000000000000 */
#endif
long long string_view_to_long_long(String_View string_view, int base)
{
    if (!string_view.length)
        return 0;
    register const char *s = string_view.buffer;
    register const char *end = s + string_view.length;
    register unsigned long long acc;
    register int c;
    register unsigned long long cutoff;
    register int neg = 0, any, cutlim;

    /*
     * Skip white space and pick up leading +/- sign if any.
     * If base is 0, allow 0x for hex and 0 for octal, else
     * assume decimal; if base is already 16, allow 0x.
     */
    do
    {
        if (s >= end)
            return 0; // nothing but whitespace
        c = *s++;
    } while (ISSPACE(c));
    if (c == '-')
    {
        neg = 1;
        if (s >= end)
            return 0;
        c = *s++;
    }
    else if (c == '+')
    {
        if (s >= end)
            return 0;
        c = *s++;
    }
    if ((base == 0 || base == 16) && c == '0' && s < end && (*s == 'x' || *s == 'X'))
    {
        if (s + 1 >= end)
            return 0;
        c = s[1];
        s += 2;
        base = 16;
    }
    if (base == 0)
        base = c == '0' ? 8 : 10;

    /*
     * Compute the cutoff value between legal numbers and illegal
     * numbers.  That is the largest legal value, divided by the
     * base.  An input number that is greater than this value, if
     * followed by a legal input character, is too big.  One that
     * is equal to this value may be valid or not; the limit
     * between valid and invalid numbers is then based on the last
     * digit.  For instance, if the range for longs is
     * [-2147483648..2147483647] and the input base is 10,
     * cutoff will be set to 214748364 and cutlim to either
     * 7 (neg==0) or 8 (neg==1), meaning that if we have accumulated
     * a value > 214748364, or equal but the next digit is > 7 (or 8),
     * the number is too big, and we will return a range error.
     *
     * Set any if any `digits' consumed; make it negative to indicate
     * overflow.
     */
    cutoff = neg ? (unsigned long long)LLONG_MAX + 1 : (unsigned long long)LLONG_MAX;
    cutlim = (int)(cutoff % (unsigned long long)base);
    cutoff /= (unsigned long long)base;
    for (acc = 0, any = 0;;)
    {
        if (ISDIGIT(c))
            c -= '0';
        else if (ISALPHA(c))
            c -= ISUPPER(c) ? 'A' - 10 : 'a' - 10;
        else
            break;
        if (c >= base)
            break;
        if (any < 0 || acc > cutoff || (acc == cutoff && c > cutlim))
            any = -1;
        else
        {
            any = 1;
            acc *= (unsigned long long)base;
            acc += (unsigned long long)c;
        }

        if (s >= end)
            break;
        c = *s++;
    }
    if (any < 0)
    {
        errno = ERANGE;
        return neg ? LLONG_MIN : LLONG_MAX;
    }
    if (neg)
        return acc == (unsigned long long)LLONG_MAX + 1 ? LLONG_MIN : -(long long)acc;
    return (long long)acc;
}

// Correct rounding needs at most 768 significant digits. Later digits only matter when nonzero.
#define SV_DOUBLE_DIGITS 800
// Larger exponents saturate. Far beyond any that can still change the result.
#define SV_EXPONENT_LIMIT 1000000000000000LL
// Enough 32-bit limbs for the largest comparison (under 5000 bits).
#define SV_BIG_LIMBS 256

// An unsigned integer, least significant limb first, without leading zero limbs.
typedef struct Sv_Big
{
    uint32_t limb[SV_BIG_LIMBS];
    size_t count;
} Sv_Big;

static void big_set(Sv_Big *b, uint64_t value)
{
    b->count = 0;
    for (; value; value >>= 32)
        b->limb[b->count++] = (uint32_t)value;
}

// b = b * mul + add
static void big_mul_add(Sv_Big *b, uint32_t mul, uint32_t add)
{
    uint64_t carry = add;
    for (size_t i = 0; i < b->count; ++i)
    {
        carry += (uint64_t)b->limb[i] * mul;
        b->limb[i] = (uint32_t)carry;
        carry >>= 32;
    }
    if (carry)
    {
        if (b->count == SV_BIG_LIMBS)
            abort();
        b->limb[b->count++] = (uint32_t)carry;
    }
}

static void big_mul_pow5(Sv_Big *b, long long e)
{
    for (; e >= 13; e -= 13)
        big_mul_add(b, 1220703125, 0); // 5^13
    uint32_t rest = 1;
    for (; e > 0; --e)
        rest *= 5;
    big_mul_add(b, rest, 0);
}

static void big_shl(Sv_Big *b, long long bits)
{
    if (!b->count || !bits)
        return;
    size_t words = (size_t)bits / 32;
    unsigned shift = (unsigned)bits % 32;
    if (words > SV_BIG_LIMBS - 1 - b->count)
        abort();
    b->limb[b->count + words] = 0;
    for (size_t i = b->count; i-- > 0;)
    {
        uint64_t v = (uint64_t)b->limb[i] << shift;
        b->limb[i + words + 1] |= (uint32_t)(v >> 32);
        b->limb[i + words] = (uint32_t)v;
    }
    memset(b->limb, 0, words * sizeof(*b->limb));
    b->count += words + 1;
    while (b->count && !b->limb[b->count - 1])
        b->count--;
}

// out = a * b
static void big_mul(Sv_Big *out, const Sv_Big *a, const Sv_Big *b)
{
    if (a->count + b->count > SV_BIG_LIMBS)
        abort();
    memset(out->limb, 0, (a->count + b->count) * sizeof(*out->limb));
    for (size_t i = 0; i < a->count; ++i)
    {
        uint64_t carry = 0;
        for (size_t j = 0; j < b->count; ++j)
        {
            carry += (uint64_t)a->limb[i] * b->limb[j] + out->limb[i + j];
            out->limb[i + j] = (uint32_t)carry;
            carry >>= 32;
        }
        out->limb[i + b->count] = (uint32_t)carry;
    }
    out->count = a->count + b->count;
    while (out->count && !out->limb[out->count - 1])
        out->count--;
}

static int big_cmp(const Sv_Big *a, const Sv_Big *b)
{
    if (a->count != b->count)
        return a->count < b->count ? -1 : 1;
    for (size_t i = a->count; i-- > 0;)
    {
        if (a->limb[i] != b->limb[i])
            return a->limb[i] < b->limb[i] ? -1 : 1;
    }
    return 0;
}

static double pow10_exact(int p) // exact for p <= 22
{
    double r = 1.0;
    while (p-- > 0)
        r *= 10.0;
    return r;
}

// x * 10^p to within a few units in the last place.
static double scale_pow10(double x, long long p)
{
    double step = pow10_exact(22);
    for (; p >= 22; p -= 22)
        x *= step;
    for (; p <= -22; p += 22)
        x /= step;
    return p >= 0 ? x * pow10_exact((int)p) : x / pow10_exact((int)-p);
}

static uint64_t double_to_bits(double x)
{
    uint64_t bits;
    memcpy(&bits, &x, sizeof(bits));
    return bits;
}

static double bits_to_double(uint64_t bits)
{
    double x;
    memcpy(&x, &bits, sizeof(x));
    return x;
}

// The decimal value is num * 2^num_exp2 / (den * 2^den_exp2). Compares it with the point halfway
// between the finite, nonnegative x and the next double up.
static int compare_halfway(const Sv_Big *num, long long num_exp2, const Sv_Big *den, long long den_exp2, double x)
{
    uint64_t bits = double_to_bits(x);
    int field = (int)(bits >> 52);
    uint64_t mantissa = bits & ((1ULL << 52) - 1);
    long long exp2 = -1074;
    if (field)
    {
        mantissa |= 1ULL << 52;
        exp2 = field - 1075;
    }
    // halfway = (2 * mantissa + 1) * 2^(exp2 - 1)
    Sv_Big left = *num, right, half;
    big_set(&half, 2 * mantissa + 1);
    big_mul(&right, &half, den);
    long long left_exp2 = num_exp2, right_exp2 = exp2 - 1 + den_exp2;
    long long low = left_exp2 < right_exp2 ? left_exp2 : right_exp2;
    big_shl(&left, left_exp2 - low);
    big_shl(&right, right_exp2 - low);
    return big_cmp(&left, &right);
}

// The double nearest to digits * 10^exponent, ties to even. The first digit is nonzero, and
// the value lies within [10^-324, 10^310).
static double decimal_to_double(const char *digits, size_t count, long long exponent)
{
    uint64_t leading = 0;
    size_t used = count < 19 ? count : 19;
    for (size_t i = 0; i < used; ++i)
        leading = leading * 10 + (uint64_t)(digits[i] - '0');
    // Both operands are exact, so the one operation rounds correctly.
    if (count <= 15 && exponent >= -22 && exponent <= 22)
        return exponent >= 0 ? (double)leading * pow10_exact((int)exponent) : (double)leading / pow10_exact((int)-exponent);

    double x = scale_pow10((double)leading, exponent + (long long)(count - used));
    if (x > DBL_MAX)
        x = DBL_MAX;

    // value = num * 2^max(exponent, 0) / (den * 2^max(-exponent, 0))
    Sv_Big num, den;
    big_set(&num, 0);
    for (size_t i = 0; i < count;)
    {
        uint32_t chunk = 0, scale = 1;
        for (int n = 0; n < 9 && i < count; ++n, ++i)
        {
            chunk = chunk * 10 + (uint32_t)(digits[i] - '0');
            scale *= 10;
        }
        big_mul_add(&num, scale, chunk);
    }
    big_set(&den, 1);
    if (exponent >= 0)
        big_mul_pow5(&num, exponent);
    else
        big_mul_pow5(&den, -exponent);
    long long num_exp2 = exponent > 0 ? exponent : 0, den_exp2 = exponent < 0 ? -exponent : 0;

    // Step to the nearest double. The estimate is only a few steps away.
    for (;;)
    {
        uint64_t bits = double_to_bits(x);
        if (bits > 0)
        {
            double below = bits_to_double(bits - 1);
            int c = compare_halfway(&num, num_exp2, &den, den_exp2, below);
            if (c < 0 || (c == 0 && (bits & 1)))
            {
                x = below;
                continue;
            }
        }
        int c = compare_halfway(&num, num_exp2, &den, den_exp2, x);
        if (c > 0 || (c == 0 && (bits & 1)))
        {
            x = bits_to_double(bits + 1); // past DBL_MAX is infinity
            if (x > DBL_MAX)
                return x;
            continue;
        }
        return x;
    }
}

double string_view_to_double(String_View sv)
{
    if (!sv.length)
        return 0.0;
    const char *s = sv.buffer;
    const char *end = s + sv.length;
    int neg = 0;

    // Skip whitespace
    while (s < end && ISSPACE(*s))
        ++s;

    if (s >= end)
        return 0.0;

    // Sign
    if (*s == '-')
    {
        neg = 1;
        ++s;
    }
    else if (*s == '+')
    {
        ++s;
    }

    if (s >= end)
        return 0.0;

    // INF / INFINITY
    if (end - s >= 3 && (s[0] == 'i' || s[0] == 'I') && (s[1] == 'n' || s[1] == 'N') && (s[2] == 'f' || s[2] == 'F'))
    {
        // Don't need to distinguish INF vs INFINITY for the return value
        double result = INFINITY;
        return neg ? -result : result;
    }

    // NAN
    if (end - s >= 3 && (s[0] == 'n' || s[0] == 'N') && (s[1] == 'a' || s[1] == 'A') && (s[2] == 'n' || s[2] == 'N'))
    {
        return NAN; // NaN (sign is irrelevant)
    }

    // Significant digits, without leading zeros. value = digits * 10^exponent
    char digits[SV_DOUBLE_DIGITS + 1];
    size_t count = 0;
    long long exponent = 0;
    int any = 0, truncated = 0;
    for (; s < end && ISDIGIT(*s); ++s)
    {
        any = 1;
        if (count == 0 && *s == '0')
            continue;
        if (count < SV_DOUBLE_DIGITS)
            digits[count++] = *s;
        else
        {
            ++exponent;
            truncated |= *s != '0';
        }
    }
    if (s < end && *s == '.')
    {
        for (++s; s < end && ISDIGIT(*s); ++s)
        {
            any = 1;
            if (count == 0 && *s == '0')
                --exponent;
            else if (count < SV_DOUBLE_DIGITS)
            {
                digits[count++] = *s;
                --exponent;
            }
            else
                truncated |= *s != '0';
        }
    }
    if (!any)
        return 0.0;

    // Exponent, only when at least one digit follows
    if (s < end && (*s == 'e' || *s == 'E'))
    {
        const char *p = s + 1;
        int negative = 0;
        if (p < end && (*p == '+' || *p == '-'))
            negative = *p++ == '-';
        long long e = 0;
        for (; p < end && ISDIGIT(*p); ++p)
        {
            if (e < SV_EXPONENT_LIMIT)
                e = e * 10 + (*p - '0');
        }
        exponent += negative ? -e : e;
    }

    double result = 0.0;
    if (count)
    {
        if (truncated)
        {
            // Stands in for the dropped digits, which can only break a tie.
            digits[count++] = '1';
            --exponent;
        }
        else
        {
            for (; digits[count - 1] == '0'; --count)
                ++exponent;
        }
        // The value lies within [10^(magnitude - 1), 10^magnitude).
        long long magnitude = (long long)count + exponent;
        if (magnitude > 309)
            result = INFINITY;
        else if (magnitude >= -323)
            result = decimal_to_double(digits, count, exponent);
        if (result == 0.0 || result > DBL_MAX)
            errno = ERANGE;
    }
    return neg ? -result : result;
}

int string_view_is_integer(String_View sv, int base)
{
    if (!sv.length)
        return 0;
    const char *s = sv.buffer;
    const char *end = s + sv.length;

    while (s < end && ISSPACE(*s))
        ++s;
    if (s < end && (*s == '+' || *s == '-'))
        ++s;

    // Handle 0x prefix
    if ((base == 0 || base == 16) && end - s >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
    {
        s += 2;
        if (base == 0)
            base = 16;
    }
    else if (base == 0)
    {
        base = (s < end && *s == '0') ? 8 : 10;
    }

    if (s >= end)
        return 0;

    // Check that there's at least one valid digit and nothing invalid after
    int found_digit = 0;
    while (s < end)
    {
        int c = *s;
        int val;
        if (ISDIGIT(c))
            val = c - '0';
        else if (ISUPPER(c))
            val = c - 'A' + 10;
        else if (ISALPHA(c))
            val = c - 'a' + 10;
        else
            break;

        if (val >= base)
            break;
        found_digit = 1;
        ++s;
    }

    while (s < end && ISSPACE(*s))
        ++s;
    return found_digit && (s == end);
}

// Reads [sign][prefix]digits filling the whole view. The magnitude may not exceed POSITIVE, or
// NEGATIVE after a minus sign. A NEGATIVE of 0 rejects the minus sign.
static Error parse_integer(String_View sv, int base, uint64_t positive, uint64_t negative, int *minus,
                           uint64_t *magnitude)
{
    if ((base != 0 && (base < 2 || base > 36)) || !sv.length)
        return ERR_INVALID_ARGUMENT;
    const char *s = sv.buffer, *end = s + sv.length;
    int neg = 0;
    if (*s == '+' || *s == '-')
        neg = *s++ == '-';
    if (neg && !negative)
        return ERR_INVALID_ARGUMENT;
    if (end - s >= 2 && s[0] == '0')
    {
        char p = s[1];
        int prefix = (p == 'x' || p == 'X') ? 16 : (p == 'b' || p == 'B') ? 2 : (p == 'o' || p == 'O') ? 8 : 0;
        if (prefix && (base == 0 || base == prefix))
        {
            base = prefix;
            s += 2;
        }
    }
    if (base == 0)
        base = 10;
    if (s >= end)
        return ERR_INVALID_ARGUMENT;

    // Keep scanning after an overflow, since malformed input takes precedence.
    uint64_t limit = neg ? negative : positive, acc = 0;
    int overflow = 0;
    for (; s < end; ++s)
    {
        int c = *s, digit;
        if (ISDIGIT(c))
            digit = c - '0';
        else if (ISALPHA(c))
            digit = (ISUPPER(c) ? c - 'A' : c - 'a') + 10;
        else
            return ERR_INVALID_ARGUMENT;
        if (digit >= base)
            return ERR_INVALID_ARGUMENT;
        if (overflow || (uint64_t)digit > limit || acc > (limit - (uint64_t)digit) / (uint64_t)base)
            overflow = 1;
        else
            acc = acc * (uint64_t)base + (uint64_t)digit;
    }
    if (overflow)
        return ERR_OUT_OF_RANGE;
    *minus = neg;
    *magnitude = acc;
    return ERR_OK;
}

Error sv_parse_i64(String_View sv, int base, int64_t *out)
{
    int minus;
    uint64_t magnitude;
    Error error = parse_integer(sv, base, INT64_MAX, (uint64_t)INT64_MAX + 1, &minus, &magnitude);
    if (error == ERR_OK)
        *out = !minus ? (int64_t)magnitude : magnitude > INT64_MAX ? INT64_MIN : -(int64_t)magnitude;
    return error;
}

Error sv_parse_int(String_View sv, int base, int *out)
{
    int minus;
    uint64_t magnitude;
    Error error = parse_integer(sv, base, INT_MAX, (uint64_t)INT_MAX + 1, &minus, &magnitude);
    if (error == ERR_OK)
        *out = (int)(minus ? -(int64_t)magnitude : (int64_t)magnitude);
    return error;
}

Error sv_parse_u64(String_View sv, int base, uint64_t *out)
{
    int minus;
    uint64_t magnitude;
    Error error = parse_integer(sv, base, UINT64_MAX, 0, &minus, &magnitude);
    if (error == ERR_OK)
        *out = magnitude;
    return error;
}

// True if [s, end) is WORD, ignoring ASCII case.
static int is_word(const char *s, const char *end, const char *word)
{
    size_t length = strlen(word);
    return (size_t)(end - s) == length && sv_eq_fold(string_view(s, length), string_view(word, length));
}

Error sv_parse_double(String_View sv, double *out)
{
    if (!sv.length)
        return ERR_INVALID_ARGUMENT;
    const char *p = sv.buffer, *end = p + sv.length;
    if (*p == '+' || *p == '-')
        ++p;
    if (!is_word(p, end, "inf") && !is_word(p, end, "infinity") && !is_word(p, end, "nan"))
    {
        size_t digits = 0;
        for (; p < end && ISDIGIT(*p); ++p)
            ++digits;
        if (p < end && *p == '.')
            for (++p; p < end && ISDIGIT(*p); ++p)
                ++digits;
        if (!digits)
            return ERR_INVALID_ARGUMENT;
        if (p < end && (*p == 'e' || *p == 'E'))
        {
            if (++p < end && (*p == '+' || *p == '-'))
                ++p;
            if (p >= end || !ISDIGIT(*p))
                return ERR_INVALID_ARGUMENT;
            while (p < end && ISDIGIT(*p))
                ++p;
        }
        if (p != end)
            return ERR_INVALID_ARGUMENT;
    }

    // The view is now exactly what string_view_to_double reads, and only a range error sets errno.
    int saved = errno;
    errno = 0;
    double value = string_view_to_double(sv);
    int range = errno == ERANGE;
    errno = saved;
    if (range)
        return ERR_OUT_OF_RANGE;
    *out = value;
    return ERR_OK;
}

String_View sv_concat_n(Arena *arena, const String_View *parts, size_t count)
{
    // Check the whole length, terminator included, before copying anything.
    size_t total = 0;
    for (size_t i = 0; i < count; ++i)
        total = arena__add(total, parts[i].length);
    char *buffer = arena_alloc_raw(arena, arena__add(total, 1));
    char *at = buffer;
    for (size_t i = 0; i < count; ++i)
    {
        if (parts[i].length)
            memcpy(at, parts[i].buffer, parts[i].length);
        at += parts[i].length;
    }
    *at = '\0';
    return string_view(buffer, total);
}

String_View sv_slice(String_View sv, size_t start, size_t end)
{
    if (!sv.length)
        return sv;
    if (end > sv.length)
        end = sv.length;
    if (start > end)
        start = end;
    return string_view(sv.buffer + start, end - start);
}

String_View sv_from(String_View sv, size_t start)
{
    return sv_slice(sv, start, sv.length);
}

int sv_fputs(String_View sv, FILE *stream)
{
    if (!sv.length)
        return 0;
    return fwrite(sv.buffer, 1, sv.length, stream) == sv.length ? 0 : EOF;
}

int sv_eq(String_View a, String_View b)
{
    return a.length == b.length && (a.length == 0 || memcmp(a.buffer, b.buffer, a.length) == 0);
}

int sv_eq_c(String_View a, const char *b)
{
    return sv_eq(a, string_view_s(b));
}

char sv_lower_char(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

int sv_eq_fold(String_View a, String_View b)
{
    if (a.length != b.length)
        return 0;
    for (size_t i = 0; i < a.length; i++)
    {
        if (sv_lower_char(a.buffer[i]) != sv_lower_char(b.buffer[i]))
            return 0;
    }
    return 1;
}

int sv_starts_with(String_View sv, String_View prefix)
{
    return sv.length >= prefix.length && sv_eq(sv_slice(sv, 0, prefix.length), prefix);
}

int sv_ends_with(String_View sv, String_View suffix)
{
    return sv.length >= suffix.length && sv_eq(sv_from(sv, sv.length - suffix.length), suffix);
}

int sv_starts_with_fold(String_View sv, String_View prefix)
{
    return sv.length >= prefix.length && sv_eq_fold(sv_slice(sv, 0, prefix.length), prefix);
}

int sv_ends_with_fold(String_View sv, String_View suffix)
{
    return sv.length >= suffix.length && sv_eq_fold(sv_from(sv, sv.length - suffix.length), suffix);
}

long long sv_index_byte(String_View sv, char c)
{
    for (size_t i = 0; i < sv.length; i++)
    {
        if (sv.buffer[i] == c)
            return (long long)i;
    }
    return -1;
}

long long sv_last_index_byte(String_View sv, char c)
{
    for (size_t i = sv.length; i > 0; i--)
    {
        if (sv.buffer[i - 1] == c)
            return (long long)(i - 1);
    }
    return -1;
}

long long sv_index(String_View sv, String_View needle)
{
    if (needle.length == 0)
        return 0;
    if (needle.length > sv.length)
        return -1;
    for (size_t i = 0; i + needle.length <= sv.length; i++)
    {
        if (memcmp(sv.buffer + i, needle.buffer, needle.length) == 0)
            return (long long)i;
    }
    return -1;
}

static int sv_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

String_View sv_trim_left(String_View sv)
{
    size_t start = 0;
    while (start < sv.length && sv_is_space(sv.buffer[start]))
        start++;
    return sv_from(sv, start);
}

String_View sv_trim_right(String_View sv)
{
    size_t end = sv.length;
    while (end > 0 && sv_is_space(sv.buffer[end - 1]))
        end--;
    return sv_slice(sv, 0, end);
}

String_View sv_trim_space(String_View sv)
{
    return sv_trim_right(sv_trim_left(sv));
}

char *sv_to_cstr(Arena *arena, String_View sv)
{
    return arena_strndup(arena, sv.buffer, sv.length);
}

String_View sv_chop_left(String_View *sv, size_t n)
{
    String_View head = sv_slice(*sv, 0, n);
    *sv = sv_from(*sv, n);
    return head;
}

String_View sv_chop_right(String_View *sv, size_t n)
{
    size_t keep = n < sv->length ? sv->length - n : 0;
    String_View tail = sv_from(*sv, keep);
    *sv = sv_slice(*sv, 0, keep);
    return tail;
}

String_View sv_chop_by_delim(String_View *sv, char delim)
{
    long long i = sv_index_byte(*sv, delim);
    if (i < 0)
        return sv_chop_left(sv, sv->length);
    String_View token = sv_chop_left(sv, (size_t)i);
    *sv = sv_from(*sv, 1);
    return token;
}

int sv_split_once(String_View sv, String_View delim, String_View *before, String_View *after)
{
    long long i = sv_index(sv, delim);
    String_View head = sv, tail = sv_from(sv, sv.length);
    if (i >= 0)
    {
        head = sv_slice(sv, 0, (size_t)i);
        tail = sv_from(sv, (size_t)i + delim.length);
    }
    if (before)
        *before = head;
    if (after)
        *after = tail;
    return i >= 0;
}

int sv_compare(String_View a, String_View b)
{
    size_t n = a.length < b.length ? a.length : b.length;
    int c = n ? memcmp(a.buffer, b.buffer, n) : 0;
    if (c != 0)
        return c;
    return a.length < b.length ? -1 : (a.length > b.length ? 1 : 0);
}
