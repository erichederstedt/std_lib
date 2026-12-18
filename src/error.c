#include "error.h"

static const char *const messages[] = {
    [ERR_OK] = "success",
    [ERR_UNKNOWN] = "unknown error",
    [ERR_INVALID_ARGUMENT] = "invalid argument",
    [ERR_NOT_FOUND] = "not found",
    [ERR_ALREADY_EXISTS] = "already exists",
    [ERR_PERMISSION_DENIED] = "permission denied",
    [ERR_NOT_DIR] = "not a directory",
    [ERR_IS_DIR] = "is a directory",
    [ERR_DIR_NOT_EMPTY] = "directory not empty",
    [ERR_NAME_TOO_LONG] = "name too long",
    [ERR_TOO_MANY_OPEN_FILES] = "too many open files",
    [ERR_FILE_TOO_LARGE] = "file too large",
    [ERR_NO_SPACE] = "no space left on device",
    [ERR_READ_ONLY] = "read-only file system",
    [ERR_BUSY] = "resource busy",
    [ERR_OUT_OF_MEMORY] = "out of memory",
    [ERR_NOT_EXECUTABLE] = "not executable",
    [ERR_IO] = "input/output error",
    [ERR_OUT_OF_RANGE] = "out of range",
};

// A new code needs a message here.
_Static_assert(sizeof(messages) / sizeof(*messages) == ERR_COUNT, "every Error needs a message");

const char *error_string(Error error)
{
    if ((unsigned)error < ERR_COUNT && messages[error])
        return messages[error];
    return "invalid error code";
}
