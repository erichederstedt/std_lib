#ifndef STD_LIB_FS_INTERNAL_H
#define STD_LIB_FS_INTERNAL_H

#include "fs.h"

extern const char fs__separator;
size_t fs__root_length(const char *path, size_t length);

// Shared with process_*.c. Reads to the end into a NUL-terminated buffer, excluding the NUL from `size`.
#ifdef _WIN32
#include <wchar.h>
// Win32 types without <windows.h>: DWORD is unsigned long, HANDLE is void * and WCHAR is wchar_t.
Error fs__error(unsigned long code);
wchar_t *fs__wide(Arena *arena, const char *s);
Error fs__read_all(Arena *arena, void *file, size_t expected, char **data, size_t *size);
#else
Error fs__error(int code);
Error fs__read_all(Arena *arena, int fd, size_t expected, char **data, size_t *size);
#endif

static inline int fs__is_separator(char c)
{
    return c == '/' || c == fs__separator;
}

#endif
