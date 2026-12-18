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

// The "C:" of a drive-relative Windows path such as "C:name", which has no root.
static size_t drive_length(const char *path, size_t length, size_t root)
{
#ifdef _WIN32
    char c = path[0];
    if (!root && length >= 2 && ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) && path[1] == ':')
        return 2;
#else
    (void)path;
    (void)length;
    (void)root;
#endif
    return 0;
}

char *fs_normalize(Arena *arena, const char *path)
{
    size_t length = strlen(path);
    size_t root = fs__root_length(path, length);
    size_t prefix = root ? root : drive_length(path, length, root);
    char *out = arena_alloc_raw(arena, length + 2); // room for "." and the NUL
    for (size_t i = 0; i < prefix; ++i)
        out[i] = fs__is_separator(path[i]) ? fs__separator : path[i];
    size_t used = prefix;

    // Where each kept name starts in `out`, so ".." can drop it again.
    Arena_Mark mark = arena_mark(arena);
    size_t *starts = ARENA_ARRAY(arena, size_t, length / 2 + 1);
    size_t names = 0, climbs = 0; // climbs: leading ".." names that stay
    for (size_t i = prefix; i < length;)
    {
        size_t start = i;
        while (i < length && !fs__is_separator(path[i]))
            ++i;
        size_t size = i - start;
        while (i < length && fs__is_separator(path[i]))
            ++i;
        if (size == 0 || (size == 1 && path[start] == '.'))
            continue;
        if (size == 2 && path[start] == '.' && path[start + 1] == '.')
        {
            if (names > climbs)
            {
                used = starts[--names];
                continue;
            }
            if (root)
                continue; // nothing is above a root
            ++climbs;
        }
        starts[names++] = used;
        if (used > prefix || (root && !fs__is_separator(out[used - 1])))
            out[used++] = fs__separator;
        memcpy(out + used, path + start, size);
        used += size;
    }
    arena_restore(arena, mark);
    if (!used)
        out[used++] = '.';
    out[used] = '\0';
    return out;
}
