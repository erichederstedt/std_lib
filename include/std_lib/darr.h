/*
A dynamic array that grows in an arena.

    Arena arena = {0};
    DArr(int) a = darr(&arena);
    darr_push(a, 10);
    darr_push(a, 20);
    darr_get(a, 0) += 1;
    int last = darr_pop(a);
    int value;
    if (darr_pop(a, &value))
        printf("%d %d\n", last, value); // 20 11
    arena_free(&arena);

Growth can move the data and invalidate pointers to elements. Clearing the array keeps its
storage for reuse. Clearing or freeing the arena invalidates the array.
*/

#ifndef STD_LIB_DARR_H
#define STD_LIB_DARR_H

#include <stdint.h>

#include "arena.h"
#include "arr.h"

#define DArr(type)     \
    struct             \
    {                  \
        Arena *arena;  \
        type *data;    \
        size_t length; \
        size_t cap;    \
    }

#define darr(A) { .arena = (A) }

#define darr_capacity(A) ((A).cap)
#define darr_empty(A) arr_empty(A)
#define darr_clear(A) arr_clear(A)
#define darr_get(A, I) arr_get(A, I)
#define darr_pop(...) arr_pop(__VA_ARGS__)

// True when the next push needs to grow the buffer, including before the first allocation.
#define darr_full(A)                     \
    ({                                   \
        __typeof__(&(A)) darr__a = &(A); \
        darr__a->length == darr__a->cap; \
    })

static inline void *darr__grow(Arena *arena, void *data, size_t *cap, size_t needed, size_t elem_size)
{
    // arena_grow allocates at least eight slots initially and doubles existing capacity.
    size_t limit = PTRDIFF_MAX / elem_size;
    if (!arena || needed > limit || (*cap ? *cap > limit / 2 : limit < 8))
        return data;

    arena_grow(arena, &data, cap, needed, elem_size);
    return data;
}

// Reserve space for at least N elements without changing length. Reserve and push return
// false for a missing arena or an oversized request. Arena allocation failures abort.
#define darr_reserve(A, N)                                                           \
    ({                                                                               \
        __typeof__(&(A)) darr__r = &(A);                                             \
        size_t darr__n = (N);                                                        \
        if (darr__n > darr__r->cap)                                                  \
            darr__r->data = darr__grow(darr__r->arena, darr__r->data, &darr__r->cap, \
                                       darr__n, sizeof(*darr__r->data));             \
        darr__n <= darr__r->cap;                                                     \
    })

// Copy the value before growing, since it may refer to an element of this array.
#define darr_push(A, V)                                              \
    ({                                                               \
        __typeof__(&(A)) darr__a = &(A);                             \
        __typeof__(*darr__a->data) darr__v = (V);                    \
        bool darr__ok = darr_reserve(*darr__a, darr__a->length + 1); \
        if (darr__ok)                                                \
            darr__a->data[darr__a->length++] = darr__v;              \
        darr__ok;                                                    \
    })

#endif // STD_LIB_DARR_H
