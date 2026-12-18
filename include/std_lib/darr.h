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
#define darr_first(A) arr_first(A)
#define darr_last(A) arr_last(A)
#define darr_remove(A, I) arr_remove(A, I)
#define darr_swap_remove(A, I) arr_swap_remove(A, I)
#define darr_reverse(A) arr_reverse(A)
#define darr_sort(A, COMPARE) arr_sort(A, COMPARE)
#define darr_index_of(A, V, EQUAL) arr_index_of(A, V, EQUAL)
#define darr_contains(A, V, EQUAL) arr_contains(A, V, EQUAL)

// True when the next push needs to grow the buffer, including before the first allocation.
#define darr_full(A)                     \
    ({                                   \
        __typeof__(&(A)) darr__a = &(A); \
        darr__a->length == darr__a->cap; \
    })

// Reserve space for at least N elements without changing length. Reserve and push return
// false for a missing arena or an oversized request. Arena allocation failures abort.
#define darr_reserve(A, N)                                                           \
    ({                                                                               \
        __typeof__(&(A)) darr__r = &(A);                                             \
        size_t darr__need = (N);                                                     \
        if (darr__r->arena && darr__need > darr__r->cap)                             \
            darr__r->data = arena__try_grow(darr__r->arena, darr__r->data,        \
                &darr__r->cap, darr__need, sizeof(*darr__r->data));                  \
        darr__need <= darr__r->cap;                                                  \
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

// Inserts V at index I (0 <= I <= length), moving later elements up and growing as needed.
// Evaluates V first, since it may refer to an element. Aborts when I > length. Returns false,
// like darr_push, only for a missing arena or an oversized request.
#define darr_insert(A, I, V)                                                                     \
    ({                                                                                           \
        __typeof__(&(A)) darr__a = &(A);                                                         \
        size_t darr__i = (I);                                                                    \
        if (darr__i > darr__a->length)                                                           \
            abort();                                                                             \
        __typeof__(*darr__a->data) darr__v = (V);                                                \
        bool darr__ok = darr__i <= darr__a->length && darr_reserve(*darr__a, darr__a->length + 1); \
        if (darr__ok)                                                                            \
        {                                                                                        \
            arr__open(darr__a->data, darr__a->length++, darr__i, sizeof(*darr__a->data));        \
            darr__a->data[darr__i] = darr__v;                                                    \
        }                                                                                        \
        darr__ok;                                                                                \
    })

// Appends N elements copied from P, growing as needed. P may point into the array itself, even if
// growth moves the data. Returns false, appending nothing, for a missing arena or an oversized
// request. P may be NULL when N is 0.
#define darr_append(A, P, N)                                                                      \
    ({                                                                                            \
        __typeof__(&(A)) darr__a = &(A);                                                          \
        const __typeof__(*darr__a->data) *darr__p = (P);                                          \
        size_t darr__count = (N);                                                                 \
        /* Remember where a source inside the array is, to find it again after growth. */         \
        uintptr_t darr__from = (uintptr_t)darr__p, darr__start = (uintptr_t)darr__a->data;        \
        bool darr__inside = darr__a->data && darr__from >= darr__start &&                         \
                            darr__from < (uintptr_t)(darr__a->data + darr__a->cap);               \
        size_t darr__offset = darr__inside ? (size_t)(darr__p - darr__a->data) : 0;               \
        /* No object exceeds PTRDIFF_MAX bytes. The bound also shows compilers the copy fits. */  \
        size_t darr__max = (size_t)PTRDIFF_MAX / sizeof(*darr__a->data);                          \
        bool darr__ok = darr__a->length <= darr__max &&                                           \
                        darr__count <= darr__max - darr__a->length &&                             \
                        darr_reserve(*darr__a, darr__a->length + darr__count);                    \
        if (darr__ok && darr__count)                                                              \
        {                                                                                         \
            if (darr__inside)                                                                     \
                darr__p = darr__a->data + darr__offset;                                           \
            memmove(darr__a->data + darr__a->length, darr__p,                                     \
                    darr__count * sizeof(*darr__a->data));                                        \
            darr__a->length += darr__count;                                                       \
        }                                                                                         \
        darr__ok;                                                                                 \
    })

// Sets the length to N, growing as needed. Elements exposed by a longer length are zeroed, including
// slots that held popped elements. Shrinking keeps the capacity. Returns false, changing nothing, for
// a missing arena or an oversized request.
#define darr_resize(A, N)                                                                         \
    ({                                                                                            \
        __typeof__(&(A)) darr__z = &(A);                                                          \
        size_t darr__length = (N);                                                                \
        bool darr__ok = darr_reserve(*darr__z, darr__length);                                     \
        if (darr__ok)                                                                             \
        {                                                                                         \
            if (darr__length > darr__z->length)                                                   \
                memset(darr__z->data + darr__z->length, 0,                                        \
                       (darr__length - darr__z->length) * sizeof(*darr__z->data));                \
            darr__z->length = darr__length;                                                       \
        }                                                                                         \
        darr__ok;                                                                                 \
    })

// A copy of the array, of the same type, with its own storage in ARENA. Changes to either array do not
// affect the other. If allocation fails (or ARENA is NULL) the copy is empty, so compare lengths to
// detect that.
#define darr_clone(A, ARENA)                                                                      \
    ({                                                                                            \
        __typeof__(&(A)) darr__src = &(A);                                                        \
        __typeof__(A) darr__copy = darr(ARENA);                                                   \
        darr_append(darr__copy, darr__src->data, darr__src->length);                              \
        darr__copy;                                                                               \
    })

#endif // STD_LIB_DARR_H
