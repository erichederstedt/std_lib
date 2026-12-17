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
original data. Keep referenced key data alive and unchanged while stored. Use a typedef for
a map type shared across function signatures.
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
void map__erase(Map_Storage table, size_t index);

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
                map__m->keys = map__t.keys;                                         \
                map__m->values = map__t.values;                                     \
                map__m->hashes = map__t.hashes;                                     \
                map__m->cap = map__t.cap;                                           \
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
