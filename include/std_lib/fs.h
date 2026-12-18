/*
File system access on Windows and Linux. Paths are UTF-8. Both systems accept '/' as a separator.
Windows also accepts '\', which is an ordinary filename character on Linux.

Functions returning Error return ERR_OK on success. A missing file, parent directory or program
gives ERR_NOT_FOUND on either system.
*/

#ifndef STD_LIB_FS_H
#define STD_LIB_FS_H

#include <stddef.h>
#include <stdint.h>

#include "arena.h"
#include "error.h"
#include "string_view.h"

// Reads the whole file into the arena. The trailing NUL is excluded from `size`.
Error fs_read_file(Arena *arena, const char *path, uint8_t **data, size_t *size);
// Maps the whole file read-only. An empty file gives data = NULL, size = 0.
Error fs_map_file(const char *path, const uint8_t **data, size_t *size);
// Pass both values returned by fs_map_file. Unmapping (NULL, 0) does nothing.
void fs_unmap_file(const uint8_t *data, size_t size);
// Creates or overwrites the file with exactly `size` bytes. `data` may be NULL when size is 0.
Error fs_write_file(const char *path, const void *data, size_t size);
// Appends `size` bytes, creating the file if it is missing. `data` may be NULL when size is 0.
Error fs_append_file(const char *path, const void *data, size_t size);
/*
Replaces the contents so that readers see the old file or the new one, never a mix: writes a
temporary file in the same directory, flushes it to disk and renames it over `path`. On failure
`path` is left as it was and the temporary file is removed. A link at `path` is replaced, not
followed. On Linux the file keeps its permission bits. Windows cannot replace a read-only file
or one that another handle holds open without delete sharing.
*/
Error fs_write_file_atomic(const char *path, const void *data, size_t size);
// Copies a file's contents to `to`, creating it or overwriting an existing file. Copying a file
// onto itself, under any name, gives ERR_INVALID_ARGUMENT. A failed copy may leave `to` partly
// written.
Error fs_copy_file(const char *from, const char *to);
// Renames a file or directory, replacing an existing file at `to`. An existing directory at `to`
// gives ERR_ALREADY_EXISTS rather than receiving `from`. Moving between file systems (volumes on
// Windows) is not supported and gives ERR_INVALID_ARGUMENT.
Error fs_move(const char *from, const char *to);

// Predicates return 1 for a match and 0 otherwise, including when the path cannot be queried.
int fs_exists(const char *path);
int fs_is_file(const char *path);
int fs_is_dir(const char *path);
// Creates the directory and any missing parents. Succeeds if the directory already exists.
Error fs_make_dir_all(const char *path);
// Removes a file or a directory tree. Removes links and junctions without following them.
Error fs_remove_all(const char *path);

// Joins with the native separator ('/' on Linux, '\' on Windows) unless one is already present.
// A rooted `b` replaces `a`, including drive-rooted and UNC paths on Windows.
char *fs_join(Arena *arena, const char *a, const char *b);
String_View fs_dir(String_View path);  // parent directory, preserving the root ("" when no separator)
String_View fs_base(String_View path); // after the last separator
String_View fs_stem(String_View path); // base without its last extension
String_View fs_ext(String_View path);  // the last extension with its dot (".txt"), or ""

/*
Cleans up a path without touching the file system. Repeated separators are joined, "." and
trailing separators are dropped, and ".." removes the name before it. ".." directly after a
root is dropped, while leading ".." of a relative path is kept. An empty result is ".".
Separators become the native one. The root is kept: "/" on Linux; "C:\", "\" and
"\\server\share" on Windows, plus the "C:" of a drive-relative path such as "C:name".
Links are not followed, so "link/.." may name a different directory than the system would.
*/
char *fs_normalize(Arena *arena, const char *path);
// The current directory in the arena, or NULL if it cannot be read (it may have been deleted).
char *fs_cwd(Arena *arena);
// The normalized absolute path, resolved against the current directory. On Windows a path
// rooted without a drive uses the current drive, and "C:name" uses drive C's current directory.
// NULL if the current directory is needed and cannot be read.
char *fs_absolute(Arena *arena, const char *path);

typedef struct Fs_Entry
{
    String_View path; // arena-owned copy of the supplied path
    String_View name; // fs_base(path), sharing the path buffer
    int is_dir;
    uint64_t size;
    String_View *children; // immediate child paths, NULL when child_count is 0
    size_t child_count;
} Fs_Entry;

/*
Reads one entry. For a directory, lists only its immediate children, excluding "." and "..".
Files, empty directories, links and junctions have no children. The arena owns the strings
and the child array.

The path, name and each child path have a trailing NUL excluded from their lengths.
Each child path includes the parent path, so you can pass `children[i].buffer` directly
to fs_read_entry to explore that child on demand.

    Fs_Entry dir;
    if (fs_read_entry(&arena, ".", &dir) == ERR_OK) {
        printf(SV_FMT " (%zu children)\n", SV_ARG(dir.name), dir.child_count);
        for (size_t i = 0; i < dir.child_count; ++i)
            puts(dir.children[i].buffer);
    }
*/
Error fs_read_entry(Arena *arena, const char *path, Fs_Entry *entry);

/*
Runs a program directly and waits for it. Pass `argc` UTF-8 arguments without shell quoting, including
the program as `argv[0]`. A NULL `cwd` inherits the current directory. If `output` is supplied, captures
stdout and stderr together in the arena. A nonzero program exit code still gives ERR_OK. Check `exit_code`
for the program's result.

Under Valgrind on Linux, a program that cannot be started (missing, or a missing `cwd`) gives ERR_OK and
exit code 127 instead of an error: Valgrind runs the child of posix_spawnp as a full fork, which cannot
report the failure back.
*/
Error fs_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output);

// The value of an environment variable (UTF-8, in the arena), or NULL when unset or empty.
char *fs_getenv(Arena *arena, const char *name);
// The system's temporary directory in the arena (on Linux, nonempty TMPDIR or /tmp).
char *fs_temp_dir(Arena *arena);

#endif // STD_LIB_FS_H
