/*
An arena-backed hash map with linear probing.

    Map(int, String_View) m = map(&arena);
    map_set(&m, 3, SV("name"));
    String_View v;
    if (map_get(&m, 3, &v)) puts(v.buffer);
    map_remove(&m, 3);
    map_clear(&m);

By default keys are hashed and compared byte for byte, including padding. For other equality
rules set the callbacks before inserting. Equal keys must have equal hashes.

    Map(String_View, int) names = map(&arena);
    names.hash = map_hash_sv;
    names.equal = sv_eq;
    map_set(&names, SV("name"), 3);

The map copies keys and values by assignment. Pointers and string views still refer to the
original data. Keep referenced key data alive and unchanged while stored. With structural
typing (the modified tcc) a function can take its own `Map(K, V) *`; with other compilers, use a
typedef for a map type shared across function signatures.

Iteration visits each entry once, in no particular order. KEY is a copy of the key and VALUE
points at the stored value.

    map_foreach(&m, key, value)
        printf("%d %.*s\n", key, SV_ARG(*value));

Entries move when the table grows or when a removal closes a gap:

- A pointer from map_get_ptr stays valid while values change and while new keys fit without
  growing (map_reserve makes room in advance). Any removal, a growing insertion, map_reserve,
  map_clear, and clearing or freeing the arena invalidate it.
- Inside map_foreach the body may change values, replace existing keys' values with map_set
  and remove the current key or keys already visited. After removing the current key, VALUE
  no longer refers to its value. Inserting new keys, map_reserve or removing keys not yet
  visited may skip entries or visit them twice.
*/

#ifndef STD_LIB_MAP_H
#define STD_LIB_MAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "arena.h"
#include "string_view.h"

#define Map(K, V)            \
    struct                   \
    {                        \
        Arena *arena;        \
        K *keys;             \
        V *values;           \
        uint32_t *hashes;    \
        size_t count, cap;   \
        uint32_t (*hash)(K); \
        int (*equal)(K, K);  \
    }

// Initializer for any Map(K, V). Storage is allocated on the first insertion.
#define map(A) { .arena = (A) }

uint32_t map_hash_bytes(const void *data, size_t size);
uint32_t map_hash_sv(String_View key);

// Pass the arrays to the untyped helpers without casting the anonymous map struct.
typedef struct Map_Storage
{
    void *keys, *values;
    uint32_t *hashes;
    size_t cap, key_size, value_size;
} Map_Storage;

#define MAP__STORAGE(m) \
    ((Map_Storage){(m)->keys, (m)->values, (m)->hashes, (m)->cap, sizeof(*(m)->keys), sizeof(*(m)->values)})

Map_Storage map__grow(Arena *arena, Map_Storage old, uint32_t hash, size_t *index);
Map_Storage map__reserve(Arena *arena, Map_Storage old, size_t count);
size_t map__free_slot(const uint32_t *hashes, size_t cap);
void map__erase(Map_Storage table, size_t index);

#define MAP__ADOPT(m, t)            \
    do                              \
    {                               \
        (m)->keys = (t).keys;       \
        (m)->values = (t).values;   \
        (m)->hashes = (t).hashes;   \
        (m)->cap = (t).cap;         \
    } while (0)

// Stop at the matching key or the first free slot. Zero in the hash array marks a free slot.
#define MAP__PROBE(m, k)                                                             \
    uint32_t map__hash = (m)->hash ? (m)->hash(k) : map_hash_bytes(&(k), sizeof(k)); \
    if (!map__hash)                                                                  \
        map__hash = 1;                                                               \
    size_t map__mask = (m)->cap - 1;                                                 \
    size_t map__i = map__hash & map__mask;                                           \
    bool map__found = false;                                                         \
    while ((m)->cap && (m)->hashes[map__i])                                          \
    {                                                                                \
        if ((m)->hashes[map__i] == map__hash &&                                      \
            ((m)->equal ? (m)->equal((m)->keys[map__i], (k))                         \
                        : memcmp(&(m)->keys[map__i], &(k), sizeof(k)) == 0))         \
        {                                                                            \
            map__found = true;                                                       \
            break;                                                                   \
        }                                                                            \
        map__i = (map__i + 1) & map__mask;                                           \
    }

// Insert or replace. Updating an existing key keeps its original key object.
#define map_set(M, K, V)                                                            \
    do                                                                              \
    {                                                                               \
        __typeof__(M) map__m = (M);                                                 \
        __typeof__(*map__m->keys) map__k = (K);                                     \
        __typeof__(*map__m->values) map__v = (V);                                   \
        MAP__PROBE(map__m, map__k);                                                 \
        if (!map__found)                                                            \
        {                                                                           \
            if (map__m->count >= map__m->cap - map__m->cap / 4)                     \
            {                                                                       \
                Map_Storage map__t = map__grow(map__m->arena, MAP__STORAGE(map__m), \
                                               map__hash, &map__i);                 \
                MAP__ADOPT(map__m, map__t);                                         \
            }                                                                       \
            map__m->hashes[map__i] = map__hash;                                     \
            map__m->keys[map__i] = map__k;                                          \
            ++map__m->count;                                                        \
        }                                                                           \
        map__m->values[map__i] = map__v;                                            \
    } while (0)

// Returns true on a hit. Pass NULL to test membership. A miss leaves *OUT unchanged.
#define map_get(M, K, OUT)                           \
    ({                                               \
        __typeof__(M) map__m = (M);                  \
        __typeof__(*map__m->keys) map__k = (K);      \
        __typeof__(map__m->values) map__out = (OUT); \
        MAP__PROBE(map__m, map__k);                  \
        if (map__found && map__out)                  \
            *map__out = map__m->values[map__i];      \
        map__found;                                  \
    })

// True if the key is present.
#define map_contains(M, K) map_get(M, K, NULL)

// A pointer to the key's value, or NULL on a miss. See the header for how long it stays valid.
#define map_get_ptr(M, K)                                        \
    ({                                                           \
        __typeof__(M) map__m = (M);                              \
        __typeof__(*map__m->keys) map__k = (K);                  \
        MAP__PROBE(map__m, map__k);                              \
        map__found ? &map__m->values[map__i] : NULL;             \
    })

// The key's value, or DEFAULT on a miss. DEFAULT is evaluated once either way.
#define map_get_or(M, K, DEFAULT)                                \
    ({                                                           \
        __typeof__(M) map__m = (M);                              \
        __typeof__(*map__m->keys) map__k = (K);                  \
        __typeof__(*map__m->values) map__d = (DEFAULT);          \
        MAP__PROBE(map__m, map__k);                              \
        map__found ? map__m->values[map__i] : map__d;            \
    })

// Make room for N keys in total, so inserting up to N keys never grows the table. Never shrinks.
// A size overflow aborts.
#define map_reserve(M, N)                                                                 \
    do                                                                                    \
    {                                                                                     \
        __typeof__(M) map__m = (M);                                                       \
        Map_Storage map__t = map__reserve(map__m->arena, MAP__STORAGE(map__m), (N));      \
        MAP__ADOPT(map__m, map__t);                                                       \
    } while (0)

// Runs the statement that follows once per entry, with KEY a copy of the key and VALUE a pointer
// to its value. Either may go unused. break and continue work as in any loop. The walk goes down from a free slot, so a
// removal only shifts entries into slots already visited.
#define map_foreach(M, KEY, VALUE)                                                                 \
    for (__typeof__(M) map__f = (M); map__f; map__f = NULL)                                        \
        for (size_t map__n = map__f->cap, map__mask = map__n - 1,                                  \
                    map__j = map__free_slot(map__f->hashes, map__n), map__go = 1;                  \
             map__go && map__n; --map__n, map__j = (map__j - 1) & map__mask)                       \
            if (!map__f->hashes[map__j] || (map__go = 0))                                          \
            {                                                                                      \
            }                                                                                      \
            else                                                                                   \
                for (__typeof__(*map__f->keys) KEY = map__f->keys[map__j], *map__key = &KEY;       \
                     map__key; map__key = NULL)                                                    \
                    for (__typeof__(&map__f->values[0]) VALUE = &map__f->values[map__j];          \
                         (void)VALUE, !map__go; map__go = 1)

// Returns true if the key was present.
#define map_remove(M, K)                              \
    ({                                                \
        __typeof__(M) map__m = (M);                   \
        __typeof__(*map__m->keys) map__k = (K);       \
        MAP__PROBE(map__m, map__k);                   \
        if (map__found)                               \
        {                                             \
            map__erase(MAP__STORAGE(map__m), map__i); \
            --map__m->count;                          \
        }                                             \
        map__found;                                   \
    })

// Retain the allocated arrays and callbacks for reuse.
#define map_clear(M)                                                          \
    do                                                                        \
    {                                                                         \
        __typeof__(M) map__m = (M);                                           \
        if (map__m->cap)                                                      \
            memset(map__m->hashes, 0, map__m->cap * sizeof(*map__m->hashes)); \
        map__m->count = 0;                                                    \
    } while (0)

#endif // STD_LIB_MAP_H
