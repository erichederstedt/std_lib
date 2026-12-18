/*
A hash map from strings to `size_t`, in an arena. Keys are compared by content and copied into
the arena on insertion, so the caller's buffer may change afterwards.

    Str_Map m = {.arena = &arena};
    str_map_set(&m, SV("name"), 3);
    size_t v;
    if (str_map_get(&m, SV("name"), &v)) ...
    str_map_remove(&m, SV("name"));

A Str_Map is a Map(String_View, size_t), so map_get, map_remove and its fields work on it too.
Insert with str_map_set, which copies the key and sets the hash and equality callbacks.
*/

#ifndef STR_MAP_H
#define STR_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "map.h"

typedef Map(String_View, size_t) Str_Map;

bool str_map_get(const Str_Map *m, String_View key, size_t *value);
// Inserts or replaces. Replacing keeps the stored copy of the key.
void str_map_set(Str_Map *m, String_View key, size_t value);
bool str_map_remove(Str_Map *m, String_View key);
// Keeps the storage for reuse.
void str_map_clear(Str_Map *m);

#endif // STR_MAP_H
