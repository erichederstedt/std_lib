#include "fs_internal.h"

#include <string.h>

char *fs_join(Arena *arena, const char *a, const char *b)
{
    size_t tail = strlen(b);
    size_t length = fs__root_length(b, tail) ? 0 : strlen(a);
    size_t sep = length && tail && !fs__is_separator(a[length - 1]);
    char *path = arena_alloc_raw(arena, length + sep + tail + 1);
    memcpy(path, a, length);
    if (sep)
        path[length++] = fs__separator;
    memcpy(path + length, b, tail + 1);
    return path;
}

static size_t base_offset(String_View path)
{
    size_t i = path.length;
    while (i && !fs__is_separator(path.buffer[i - 1]))
        --i;
    return i;
}

String_View fs_dir(String_View path)
{
    size_t i = base_offset(path);
    if (!i)
        return SV_NULL;
    size_t root = fs__root_length(path.buffer, path.length);
    while (i > root && fs__is_separator(path.buffer[i - 1]))
        --i;
    return sv_slice(path, 0, i < root ? root : i);
}

String_View fs_base(String_View path)
{
    size_t i = base_offset(path);
    return i ? sv_from(path, i) : path;
}

static size_t stem_length(String_View base)
{
    long long dot = sv_last_index_byte(base, '.');
    if (dot <= 0 || sv_eq_c(base, ".."))
        return base.length;
    return (size_t)dot;
}

String_View fs_stem(String_View path)
{
    String_View base = fs_base(path);
    base.length = stem_length(base);
    return base;
}

String_View fs_ext(String_View path)
{
    String_View base = fs_base(path);
    return base.length ? sv_from(base, stem_length(base)) : base;
}
