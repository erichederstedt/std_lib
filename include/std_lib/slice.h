/*
A non-owning view of consecutive elements: a pointer and a length. Slices with the same element
type are interchangeable, whatever made them, so one function can take a slice of a C array, an
Arr, a DArr or another slice.

    static int sum(Slice(int) s)
    {
        int total = 0;
        for (size_t i = 0; i < s.length; ++i)
            total += s.data[i];
        return total;
    }

    int c[] = {1, 2, 3};
    Arr(int, 4) a = {{4, 5}, 2};
    int *p = c;
    sum(slice(c));                  // all three elements
    sum(slice_of(a));               // the two in use
    sum(slice_sub(slice(c), 1, 3)); // elements 1 and 2
    sum(slice_ptr(p, 2));           // two elements from a pointer

An empty slice is `Slice(T) s = {0}`. Writing through a slice writes its source, and a slice of a
const array is read-only. A slice keeps the length it was made with: later pushes and pops on the
source do not change it.

A slice is valid while its storage is:
- for a C array or an Arr, until the array goes out of scope;
- for a DArr, until the DArr grows, which may move its data, or its arena is cleared or freed.

Interchangeable slices rely on structural typing (the modified tcc).
*/

#ifndef STD_LIB_SLICE_H
#define STD_LIB_SLICE_H

#include <stddef.h>
#include <stdlib.h>

#define Slice(type)    \
    struct             \
    {                  \
        type *data;    \
        size_t length; \
    }

// A whole C array. Passing a pointer does not compile: use slice_ptr.
#define slice(A)                                                                              \
    ({                                                                                        \
        _Static_assert(!__builtin_types_compatible_p(__typeof__(A), __typeof__(&(A)[0])),     \
                       "slice needs an array, not a pointer; use slice_ptr");                 \
        slice_ptr((A), sizeof(A) / sizeof((A)[0]));                                           \
    })

// LENGTH elements starting at DATA, a pointer or an array.
#define slice_ptr(DATA, LENGTH)                                 \
    ({                                                          \
        __typeof__(&(DATA)[0]) slice__d = (DATA);               \
        (Slice(__typeof__(*slice__d))){slice__d, (LENGTH)};     \
    })

// The elements in use of an Arr or DArr variable, or of anything with `data` and `length`.
#define slice_of(A)                                                  \
    ({                                                               \
        __typeof__(&(A)) slice__a = &(A);                            \
        __typeof__(&slice__a->data[0]) slice__p = slice__a->data;    \
        (Slice(__typeof__(*slice__p))){slice__p, slice__a->length};  \
    })

// Elements [START, END) of a slice. Aborts unless START <= END <= length, even in release builds.
#define slice_sub(S, START, END)                                              \
    ({                                                                        \
        __typeof__(S) slice__s = (S);                                         \
        size_t slice__start = (START), slice__end = (END);                    \
        if (slice__start > slice__end || slice__end > slice__s.length)        \
            abort();                                                          \
        if (slice__s.data)                                                    \
            slice__s.data += slice__start;                                    \
        slice__s.length = slice__end - slice__start;                          \
        slice__s;                                                             \
    })

// A writable element of a slice variable. Aborts on an index outside [0, length).
#define slice_get(S, I)                       \
    (*({                                      \
        __typeof__(&(S)) slice__g = &(S);     \
        size_t slice__i = (I);                \
        if (slice__i >= slice__g->length)     \
            abort();                          \
        &slice__g->data[slice__i];            \
    }))

#define slice_empty(S) ((S).length == 0)

#endif // STD_LIB_SLICE_H
