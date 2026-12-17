#include "map.h"

#include <stdlib.h>

uint32_t map_hash_bytes(const void *data, size_t size)
{
    const uint8_t *bytes = data;
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < size; ++i)
    {
        hash ^= bytes[i];
        hash *= 16777619u;
    }
    return hash;
}

uint32_t map_hash_sv(String_View key)
{
    return map_hash_bytes(key.buffer, key.length);
}

static size_t empty_slot(const Map_Storage *table, uint32_t hash)
{
    size_t mask = table->cap - 1;
    size_t i = hash & mask;
    while (table->hashes[i])
        i = (i + 1) & mask;
    return i;
}

static void move_slot(Map_Storage *dst, size_t to, const Map_Storage *src, size_t from)
{
    dst->hashes[to] = src->hashes[from];
    memcpy((uint8_t *)dst->keys + to * dst->key_size,
           (uint8_t *)src->keys + from * src->key_size, src->key_size);
    memcpy((uint8_t *)dst->values + to * dst->value_size,
           (uint8_t *)src->values + from * src->value_size, src->value_size);
}

// Reuse cached hashes when growing and locate the pending insertion in the new table.
Map_Storage map__grow(Arena *arena, Map_Storage old, uint32_t hash, size_t *index)
{
    Map_Storage table = old;
    table.cap = old.cap ? old.cap * 2 : 16;
    if (table.cap < old.cap || table.cap > PTRDIFF_MAX / sizeof(*table.hashes) ||
        table.cap > PTRDIFF_MAX / table.key_size || table.cap > PTRDIFF_MAX / table.value_size)
        abort();

    table.hashes = ARENA_ARRAY(arena, uint32_t, table.cap);
    table.keys = arena_alloc_raw(arena, table.cap * table.key_size);
    table.values = arena_alloc_raw(arena, table.cap * table.value_size);
    for (size_t i = 0; i < old.cap; ++i)
    {
        if (old.hashes[i])
            move_slot(&table, empty_slot(&table, old.hashes[i]), &old, i);
    }
    *index = empty_slot(&table, hash);
    return table;
}

void map__erase(Map_Storage table, size_t hole)
{
    size_t mask = table.cap - 1;
    for (size_t i = (hole + 1) & mask; table.hashes[i]; i = (i + 1) & mask)
    {
        // Move a key back only when its probe sequence crosses the hole, including wraparound.
        size_t home = table.hashes[i] & mask;
        if (((hole - home) & mask) < ((i - home) & mask))
        {
            move_slot(&table, hole, &table, i);
            hole = i;
        }
    }
    table.hashes[hole] = 0;
}
