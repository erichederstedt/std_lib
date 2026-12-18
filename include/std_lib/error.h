#ifndef STD_LIB_ERROR_H
#define STD_LIB_ERROR_H

// Library results, independent of errno and Win32 error numbers.
typedef enum Error
{
    ERR_OK = 0,
    ERR_UNKNOWN, // no more specific error applies
    ERR_INVALID_ARGUMENT,
    ERR_NOT_FOUND, // a file, a parent directory or a program is missing
    ERR_ALREADY_EXISTS,
    ERR_PERMISSION_DENIED,
    ERR_NOT_DIR,
    ERR_IS_DIR,
    ERR_DIR_NOT_EMPTY,
    ERR_NAME_TOO_LONG,
    ERR_TOO_MANY_OPEN_FILES,
    ERR_FILE_TOO_LARGE,
    ERR_NO_SPACE,
    ERR_READ_ONLY,
    ERR_BUSY,
    ERR_OUT_OF_MEMORY,
    ERR_NOT_EXECUTABLE,
    ERR_IO,
    ERR_OUT_OF_RANGE, // a value does not fit its type
    ERR_COUNT // the number of codes, not a code
} Error;

// A short lowercase description, such as "not found". Unknown codes give "invalid error code".
const char *error_string(Error error);

#endif // STD_LIB_ERROR_H
