#include "fs.h"

#include <string.h>

#ifdef _WIN32
#define SEPARATOR '\\'
static int is_sep(char c) { return c == '/' || c == '\\'; }

static int drive_root(const char *s, size_t n)
{
    return n >= 3 && ((s[0] >= 'a' && s[0] <= 'z') || (s[0] >= 'A' && s[0] <= 'Z'))
        && s[1] == ':' && is_sep(s[2]);
}
#else
#define SEPARATOR '/'
static int is_sep(char c) { return c == '/'; }
#endif

char *fs_join(Arena *arena, const char *a, const char *b)
{
    size_t tail = strlen(b);
    int rooted = is_sep(*b);
#ifdef _WIN32
    rooted = rooted || drive_root(b, tail);
#endif
    size_t length = rooted ? 0 : strlen(a);
    size_t sep = length && tail && !is_sep(a[length - 1]);
    char *path = arena_alloc_raw(arena, length + sep + tail + 1);
    memcpy(path, a, length);
    if (sep)
        path[length++] = SEPARATOR;
    memcpy(path + length, b, tail + 1);
    return path;
}

static size_t base_offset(String_View path)
{
    size_t i = path.length;
    while (i && !is_sep(path.buffer[i - 1]))
        --i;
    return i;
}

String_View fs_dir(String_View path)
{
    size_t i = base_offset(path);
    if (!i)
        return SV_NULL;
    size_t root = 1;
#ifdef _WIN32
    if (drive_root(path.buffer, path.length))
        root = 3;
    else if (path.length > 2 && is_sep(path.buffer[0]) && is_sep(path.buffer[1]) && !is_sep(path.buffer[2]))
    {
        // A UNC path cannot have a parent above \\server\share.
        root = 2;
        while (root < path.length && !is_sep(path.buffer[root]))
            ++root;
        if (root < path.length)
            ++root;
        while (root < path.length && !is_sep(path.buffer[root]))
            ++root;
    }
#endif
    while (i > root && is_sep(path.buffer[i - 1]))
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
