/*
A fixed-capacity array stored inline. Only the first `length` elements are in use.

    Arr(int, 4) a = {0};
    arr_push(a, 10);
    arr_push(a, 20);
    arr_get(a, 0) += 1;
    int last = arr_pop(a);
    int value;
    if (arr_pop(a, &value))
        printf("%d %d\n", last, value); // 20 11
*/

#ifndef ARR_H
#define ARR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define Arr(type, size)    \
    struct                 \
    {                      \
        type data[(size)]; \
        size_t length;     \
    }

#define arr_capacity(A) (sizeof((A).data) / sizeof((A).data[0]))
#define arr_empty(A) ((A).length == 0)
#define arr_full(A) ((A).length >= arr_capacity(A))
#define arr_clear(A) ((void)((A).length = 0))

// Returns false when full, without evaluating the value. The value is evaluated before the
// destination is chosen, so it may use the array, as in arr_push(a, arr_pop(a) + 1). If that
// leaves the array full, the value is dropped and the push returns false.
#define arr_push(A, V)                                    \
    ({                                                    \
        __typeof__(&(A)) arr__a = &(A);                   \
        bool arr__ok = !arr_full(*arr__a);                \
        if (arr__ok)                                      \
        {                                                 \
            __typeof__(arr__a->data[0]) arr__v = (V);     \
            arr__ok = !arr_full(*arr__a);                 \
            if (arr__ok)                                  \
                arr__a->data[arr__a->length++] = arr__v;  \
        }                                                 \
        arr__ok;                                          \
    })

// A writable element. An index outside [0, length) aborts, even in release builds.
#define arr_get(A, I)                         \
    (*({                                      \
        __typeof__(&(A)) arr__a = &(A);       \
        size_t arr__i = (I);                  \
        if (arr__i >= arr__a->length)         \
            abort();                          \
        &arr__a->data[arr__i];                \
    }))

// arr_pop(a) returns the last element and aborts if empty.
// arr_pop(a, &out) returns false if empty and leaves out unchanged. Pass NULL to discard.
#define arr_pop(...) ARR__SELECT_POP(__VA_ARGS__, ARR__POP_TO, ARR__POP_VALUE, unused)(__VA_ARGS__)
#define ARR__SELECT_POP(_1, _2, F, ...) F

#define ARR__POP_VALUE(A)               \
    ({                                  \
        __typeof__(&(A)) arr__a = &(A); \
        if (arr_empty(*arr__a))         \
            abort();                    \
        arr__a->data[--arr__a->length]; \
    })

#define ARR__POP_TO(A, OUT)                               \
    ({                                                    \
        __typeof__(&(A)) arr__a = &(A);                   \
        __typeof__(&arr__a->data[0]) arr__out = (OUT);    \
        bool arr__ok = !arr_empty(*arr__a);               \
        if (arr__ok)                                      \
        {                                                 \
            --arr__a->length;                             \
            if (arr__out)                                 \
                *arr__out = arr__a->data[arr__a->length]; \
        }                                                 \
        arr__ok;                                          \
    })

// The first or last element, writable. Aborts when empty.
#define arr_first(A) arr_get(A, 0)
#define arr_last(A)                             \
    (*({                                        \
        __typeof__(&(A)) arr__l = &(A);         \
        if (arr_empty(*arr__l))                 \
            abort();                            \
        &arr__l->data[arr__l->length - 1];      \
    }))

// Move elements [index, length) up or down by one, to open or close a slot at `index`.
static inline void arr__open(void *data, size_t length, size_t index, size_t size)
{
    memmove((char *)data + (index + 1) * size, (char *)data + index * size, (length - index) * size);
}

static inline void arr__close(void *data, size_t length, size_t index, size_t size)
{
    memmove((char *)data + index * size, (char *)data + (index + 1) * size, (length - index - 1) * size);
}

// Inserts V at index I (0 <= I <= length), moving later elements up. Like arr_push, returns false
// when full without evaluating V, and evaluates V before moving anything. Aborts when I > length.
#define arr_insert(A, I, V)                                                              \
    ({                                                                                   \
        __typeof__(&(A)) arr__a = &(A);                                                  \
        size_t arr__i = (I);                                                             \
        if (arr__i > arr__a->length)                                                     \
            abort();                                                                     \
        bool arr__ok = !arr_full(*arr__a);                                               \
        if (arr__ok)                                                                     \
        {                                                                                \
            __typeof__(arr__a->data[0]) arr__v = (V);                                    \
            arr__ok = !arr_full(*arr__a) && arr__i <= arr__a->length;                    \
            if (arr__ok)                                                                 \
            {                                                                            \
                arr__open(arr__a->data, arr__a->length++, arr__i, sizeof(arr__a->data[0])); \
                arr__a->data[arr__i] = arr__v;                                           \
            }                                                                            \
        }                                                                                \
        arr__ok;                                                                         \
    })

// Removes and returns element I, moving later elements down. Aborts when I >= length.
#define arr_remove(A, I)                                                            \
    ({                                                                              \
        __typeof__(&(A)) arr__a = &(A);                                             \
        size_t arr__i = (I);                                                        \
        if (arr__i >= arr__a->length)                                               \
            abort();                                                                \
        __typeof__(arr__a->data[0]) arr__r = arr__a->data[arr__i];                  \
        arr__close(arr__a->data, arr__a->length--, arr__i, sizeof(arr__a->data[0])); \
        arr__r;                                                                     \
    })

// Removes and returns element I, moving the last element into its place. Does not keep the order.
// Aborts when I >= length.
#define arr_swap_remove(A, I)                                      \
    ({                                                             \
        __typeof__(&(A)) arr__a = &(A);                            \
        size_t arr__i = (I);                                       \
        if (arr__i >= arr__a->length)                              \
            abort();                                               \
        __typeof__(arr__a->data[0]) arr__r = arr__a->data[arr__i]; \
        arr__a->data[arr__i] = arr__a->data[--arr__a->length];     \
        arr__r;                                                    \
    })

// Appends N elements copied from P, which may point into the array itself. Returns false,
// appending nothing, when they do not all fit. P may be NULL when N is 0.
#define arr_append(A, P, N)                                                                  \
    ({                                                                                       \
        __typeof__(&(A)) arr__a = &(A);                                                      \
        const __typeof__(arr__a->data[0]) *arr__p = (P);                                     \
        size_t arr__n = (N);                                                                 \
        bool arr__ok = arr__n <= arr_capacity(*arr__a) - arr__a->length;                     \
        if (arr__ok && arr__n)                                                               \
        {                                                                                    \
            memmove(&arr__a->data[arr__a->length], arr__p, arr__n * sizeof(arr__a->data[0])); \
            arr__a->length += arr__n;                                                        \
        }                                                                                    \
        arr__ok;                                                                             \
    })

/*
Helpers that compare elements take the elements by value, like Map's callbacks:

    int compare(T a, T b); // negative, zero or positive, like strcmp
    int equal(T a, T b);   // nonzero when equal

so sv_compare and sv_eq work as they are for arrays of String_View. Passing NULL for `equal`
compares the bytes of the elements, padding included.
*/

#define arr__swap(X, Y)                       \
    do                                        \
    {                                         \
        __typeof__(X) arr__t = (X);           \
        (X) = (Y);                            \
        (Y) = arr__t;                         \
    } while (0)

#define arr_reverse(A)                                                     \
    do                                                                     \
    {                                                                      \
        __typeof__(&(A)) arr__r = &(A);                                    \
        for (size_t arr__lo = 0, arr__hi = arr__r->length; arr__lo + 1 < arr__hi; ++arr__lo) \
        {                                                                  \
            --arr__hi;                                                     \
            arr__swap(arr__r->data[arr__lo], arr__r->data[arr__hi]);       \
        }                                                                  \
    } while (0)

// Sorts in place with heapsort: O(n log n) and no allocation, but equal elements may change order.
#define arr_sort(A, COMPARE)                                                                         \
    do                                                                                               \
    {                                                                                                \
        __typeof__(&(A)) arr__s = &(A);                                                              \
        int (*arr__cmp)(__typeof__(arr__s->data[0]), __typeof__(arr__s->data[0])) = (COMPARE);       \
        __typeof__(&arr__s->data[0]) arr__d = arr__s->data;                                          \
        size_t arr__start = arr__s->length / 2, arr__end = arr__s->length;                           \
        while (arr__end > 1)                                                                         \
        {                                                                                            \
            if (arr__start > 0)                                                                      \
                --arr__start; /* build the heap */                                                   \
            else                                                                                     \
            {                                                                                        \
                --arr__end; /* move the largest element to the end */                                \
                arr__swap(arr__d[0], arr__d[arr__end]);                                              \
            }                                                                                        \
            for (size_t arr__root = arr__start, arr__child; (arr__child = 2 * arr__root + 1) < arr__end;) \
            {                                                                                        \
                if (arr__child + 1 < arr__end && arr__cmp(arr__d[arr__child], arr__d[arr__child + 1]) < 0) \
                    ++arr__child;                                                                    \
                if (arr__cmp(arr__d[arr__root], arr__d[arr__child]) >= 0)                            \
                    break;                                                                           \
                arr__swap(arr__d[arr__root], arr__d[arr__child]);                                    \
                arr__root = arr__child;                                                              \
            }                                                                                        \
        }                                                                                            \
    } while (0)

// The index of the first element equal to V, or -1.
#define arr_index_of(A, V, EQUAL)                                                                     \
    ({                                                                                                \
        __typeof__(&(A)) arr__f = &(A);                                                               \
        __typeof__(arr__f->data[0]) arr__want = (V);                                                  \
        int (*arr__eq)(__typeof__(arr__f->data[0]), __typeof__(arr__f->data[0])) = (EQUAL);           \
        long long arr__found = -1;                                                                    \
        for (size_t arr__k = 0; arr__k < arr__f->length; ++arr__k)                                    \
        {                                                                                             \
            if (arr__eq ? arr__eq(arr__f->data[arr__k], arr__want)                                    \
                        : memcmp(&arr__f->data[arr__k], &arr__want, sizeof(arr__want)) == 0)          \
            {                                                                                         \
                arr__found = (long long)arr__k;                                                       \
                break;                                                                                \
            }                                                                                         \
        }                                                                                             \
        arr__found;                                                                                   \
    })

#define arr_contains(A, V, EQUAL) (arr_index_of(A, V, EQUAL) >= 0)

#endif // ARR_H
