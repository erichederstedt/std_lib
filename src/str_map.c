#include "str_map.h"

bool str_map_get(const Str_Map *m, String_View key, size_t *value)
{
    // Without callbacks the map has never been inserted into, so it is empty.
    return m->hash && map_get(m, key, value);
}

void str_map_set(Str_Map *m, String_View key, size_t value)
{
    m->hash = map_hash_sv;
    m->equal = sv_eq;
    if (!map_get(m, key, NULL))
        key = string_view(arena_strndup(m->arena, key.buffer ? key.buffer : "", key.length), key.length);
    map_set(m, key, value);
}

bool str_map_remove(Str_Map *m, String_View key)
{
    return m->hash && map_remove(m, key);
}

void str_map_clear(Str_Map *m)
{
    map_clear(m);
}
