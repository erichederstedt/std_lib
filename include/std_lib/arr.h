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

#endif // ARR_H
