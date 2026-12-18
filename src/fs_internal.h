#ifndef STD_LIB_FS_INTERNAL_H
#define STD_LIB_FS_INTERNAL_H

#include "fs.h"

extern const char fs__separator;
size_t fs__root_length(const char *path, size_t length);

static inline int fs__is_separator(char c)
{
    return c == '/' || c == fs__separator;
}

#endif
