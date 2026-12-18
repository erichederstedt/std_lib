#ifdef __linux__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _FILE_OFFSET_BITS 64

#include "darr.h"
#include "fs_internal.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

const char fs__separator = '/';

size_t fs__root_length(const char *path, size_t length)
{
    return length && path[0] == '/';
}

static Error fs_error(int code)
{
    switch (code)
    {
    case EINVAL:
    case ELOOP:
    case EXDEV:
    case E2BIG: return ERR_INVALID_ARGUMENT;
    case ENOENT: return ERR_NOT_FOUND;
    case EEXIST: return ERR_ALREADY_EXISTS;
    case EACCES:
    case EPERM: return ERR_PERMISSION_DENIED;
    case ENOTDIR: return ERR_NOT_DIR;
    case EISDIR: return ERR_IS_DIR;
    case ENOTEMPTY: return ERR_DIR_NOT_EMPTY;
    case ENAMETOOLONG: return ERR_NAME_TOO_LONG;
    case EMFILE:
    case ENFILE: return ERR_TOO_MANY_OPEN_FILES;
    case EFBIG:
    case EOVERFLOW: return ERR_FILE_TOO_LARGE;
    case EDQUOT:
    case ENOSPC: return ERR_NO_SPACE;
    case EROFS: return ERR_READ_ONLY;
    case ETXTBSY:
    case EAGAIN:
    case EBUSY: return ERR_BUSY;
    case ENOMEM: return ERR_OUT_OF_MEMORY;
    case ENOEXEC: return ERR_NOT_EXECUTABLE;
    case EINTR:
    case EPIPE:
    case ENODEV:
    case ENXIO:
    case EIO: return ERR_IO;
    default: return ERR_UNKNOWN;
    }
}

static int open_file(const char *path, size_t *size)
{
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;

    struct stat st;
    int code;
    if (fstat(fd, &st) < 0)
        code = errno;
    else if (S_ISDIR(st.st_mode))
        code = EISDIR;
    else if ((uintmax_t)st.st_size > SIZE_MAX)
        code = EOVERFLOW;
    else
    {
        *size = (size_t)st.st_size;
        return fd;
    }
    close(fd);
    errno = code;
    return -1;
}

// st_size is a hint. Pipes, /proc files and files that grow while reading can deliver more.
// Reads to the end into a NUL-terminated buffer in the arena. The NUL is excluded from `size`.
static Error read_all(Arena *arena, int fd, size_t expected, char **data, size_t *size)
{
    if (expected >= PTRDIFF_MAX)
        return ERR_FILE_TOO_LARGE;
    size_t cap = expected + 1;
    size_t used = 0;
    char *buf = arena_alloc_raw(arena, cap);
    for (;;)
    {
        ssize_t n = read(fd, buf + used, cap - used);
        if (n < 0)
        {
            if (errno == EINTR)
                continue;
            return fs_error(errno);
        }
        if (n == 0)
            break;
        used += (size_t)n;
        if (used == cap)
        {
            if (cap > PTRDIFF_MAX / 2)
                return ERR_FILE_TOO_LARGE;
            size_t next = cap < 4096 ? 4096 : cap * 2;
            buf = arena_realloc(arena, buf, cap, next);
            cap = next;
        }
    }
    buf[used] = 0;
    *data = buf;
    *size = used;
    return ERR_OK;
}

Error fs_read_file(Arena *arena, const char *path, uint8_t **data, size_t *size)
{
    if (!arena || !path || !data || !size)
        return ERR_INVALID_ARGUMENT;
    *data = NULL;
    *size = 0;
    size_t length;
    int fd = open_file(path, &length);
    if (fd < 0)
        return fs_error(errno);

    char *bytes;
    size_t count;
    Error err = read_all(arena, fd, length, &bytes, &count);
    close(fd);
    if (err == ERR_OK)
    {
        *data = (uint8_t *)bytes;
        *size = count;
    }
    return err;
}

Error fs_map_file(const char *path, const uint8_t **data, size_t *size)
{
    if (!path || !data || !size)
        return ERR_INVALID_ARGUMENT;
    *data = NULL;
    *size = 0;
    size_t length;
    int fd = open_file(path, &length);
    if (fd < 0)
        return fs_error(errno);
    Error err = ERR_OK;
    if (length)
    {
        void *mapping = mmap(NULL, length, PROT_READ, MAP_PRIVATE, fd, 0);
        if (mapping == MAP_FAILED)
            err = fs_error(errno);
        else
        {
            *data = mapping;
            *size = length;
        }
    }
    close(fd);
    return err;
}

void fs_unmap_file(const uint8_t *data, size_t size)
{
    if (size)
        munmap((void *)data, size);
}

static Error write_all(int fd, const void *data, size_t size)
{
    const uint8_t *p = data;
    while (size)
    {
        ssize_t n = write(fd, p, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return n == 0 ? ERR_IO : fs_error(errno);
        p += n;
        size -= (size_t)n;
    }
    return ERR_OK;
}

static Error write_to(const char *path, int flags, const void *data, size_t size)
{
    if (!path || (!data && size))
        return ERR_INVALID_ARGUMENT;
    int fd = open(path, O_WRONLY | O_CREAT | O_CLOEXEC | flags, 0666);
    if (fd < 0)
        return fs_error(errno);
    Error err = write_all(fd, data, size);
    if (close(fd) < 0 && err == ERR_OK)
        err = fs_error(errno);
    return err;
}

Error fs_write_file(const char *path, const void *data, size_t size)
{
    return write_to(path, O_TRUNC, data, size);
}

Error fs_append_file(const char *path, const void *data, size_t size)
{
    return write_to(path, O_APPEND, data, size);
}

// Flush a rename to disk. Failure only weakens durability, so it is ignored.
static void sync_parent(const char *path)
{
    String_View dir = fs_dir(string_view_s(path));
    Arena tmp = {0};
    int fd = open(dir.length ? arena_strndup(&tmp, dir.buffer, dir.length) : ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (fd >= 0)
    {
        fsync(fd);
        close(fd);
    }
    arena_free(&tmp);
}

Error fs_write_file_atomic(const char *path, const void *data, size_t size)
{
    if (!path || (!data && size))
        return ERR_INVALID_ARGUMENT;
    struct stat st;
    int exists = stat(path, &st) == 0;
    if (exists && S_ISDIR(st.st_mode))
        return ERR_IS_DIR;

    // A fresh name next to the file, so the rename stays on one file system.
    Arena tmp = {0};
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    char *name = NULL;
    int fd = -1;
    for (unsigned attempt = 0; attempt < 100 && fd < 0; ++attempt)
    {
        name = arena_printf(&tmp, "%s.tmp-%ld-%lx", path, (long)getpid(),
                            (unsigned long)now.tv_nsec ^ (attempt * 2654435761u));
        fd = open(name, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
        if (fd < 0 && errno != EEXIST)
            break;
    }
    if (fd < 0)
    {
        Error err = fs_error(errno);
        arena_free(&tmp);
        return err;
    }

    Error err = ERR_OK;
    if (exists && fchmod(fd, st.st_mode & 07777) < 0)
        err = fs_error(errno);
    if (err == ERR_OK)
        err = write_all(fd, data, size);
    if (err == ERR_OK && fsync(fd) < 0)
        err = fs_error(errno);
    if (close(fd) < 0 && err == ERR_OK)
        err = fs_error(errno);
    if (err == ERR_OK && rename(name, path) < 0)
        err = fs_error(errno);
    if (err == ERR_OK)
        sync_parent(path);
    else
        unlink(name);
    arena_free(&tmp);
    return err;
}

Error fs_copy_file(const char *from, const char *to)
{
    if (!from || !to)
        return ERR_INVALID_ARGUMENT;
    size_t size;
    int in = open_file(from, &size);
    if (in < 0)
        return fs_error(errno);
    struct stat source, target;
    Error err = ERR_OK;
    int out = -1;
    if (fstat(in, &source) < 0 || (out = open(to, O_WRONLY | O_CREAT | O_CLOEXEC, source.st_mode & 0777)) < 0 ||
        fstat(out, &target) < 0)
        err = fs_error(errno);
    // Check before truncating, since `to` may name the source through another path.
    else if (source.st_dev == target.st_dev && source.st_ino == target.st_ino)
        err = ERR_INVALID_ARGUMENT;
    else if (ftruncate(out, 0) < 0)
        err = fs_error(errno);

    char buffer[64 * 1024];
    while (err == ERR_OK)
    {
        ssize_t n = read(in, buffer, sizeof(buffer));
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            err = fs_error(errno);
        else if (n == 0)
            break;
        else
            err = write_all(out, buffer, (size_t)n);
    }
    close(in);
    if (out >= 0 && close(out) < 0 && err == ERR_OK)
        err = fs_error(errno);
    return err;
}

Error fs_move(const char *from, const char *to)
{
    if (!from || !to)
        return ERR_INVALID_ARGUMENT;
    struct stat source, target;
    if (lstat(from, &source) < 0)
        return fs_error(errno);
    // rename would replace an empty directory, and Windows replaces none.
    if (lstat(to, &target) == 0 && S_ISDIR(target.st_mode) &&
        (source.st_dev != target.st_dev || source.st_ino != target.st_ino))
        return ERR_ALREADY_EXISTS;
    return rename(from, to) < 0 ? fs_error(errno) : ERR_OK;
}

int fs_exists(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0;
}

int fs_is_file(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int fs_is_dir(const char *path)
{
    struct stat st;
    return path && stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static Error make_dir(const char *path)
{
    if (mkdir(path, 0777) == 0)
        return ERR_OK;
    if (errno != EEXIST)
        return fs_error(errno);
    struct stat st;
    if (stat(path, &st) < 0)
        return fs_error(errno);
    return S_ISDIR(st.st_mode) ? ERR_OK : ERR_NOT_DIR;
}

Error fs_make_dir_all(const char *path)
{
    if (!path || !*path)
        return ERR_INVALID_ARGUMENT;
    char *copy = strdup(path);
    if (!copy)
        return ERR_OUT_OF_MEMORY;

    Error err = ERR_OK;
    for (char *end = copy; *end && err == ERR_OK;)
    {
        while (*end == '/')
            ++end;
        if (!*end)
            break;
        while (*end && *end != '/')
            ++end;
        char saved = *end;
        *end = 0;
        err = make_dir(copy);
        *end = saved;
    }
    free(copy);
    return err;
}

// A final slash makes even lstat and O_NOFOLLOW follow a directory symlink.
static size_t without_trailing_slashes(const char *path, size_t length)
{
    while (length > 1 && path[length - 1] == '/')
        --length;
    return length;
}

static Error entry_stat(const char *path, int had_slash, struct stat *st)
{
    if (lstat(path, st) < 0)
        return fs_error(errno);
    if (had_slash && !S_ISDIR(st->st_mode) && !S_ISLNK(st->st_mode))
        return ERR_NOT_DIR;
    return ERR_OK;
}

static DIR *open_directory(int parent, const char *path)
{
    int fd = openat(parent, path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    DIR *dir = fdopendir(fd);
    if (!dir)
    {
        int code = errno;
        close(fd);
        errno = code;
    }
    return dir;
}

static int is_dot_entry(const char *name)
{
    return strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
}

static Error next_child(DIR *dir, const char **name)
{
    for (;;)
    {
        errno = 0;
        struct dirent *entry = readdir(dir);
        if (!entry)
        {
            *name = NULL;
            return errno ? fs_error(errno) : ERR_OK;
        }
        if (!is_dot_entry(entry->d_name))
        {
            *name = entry->d_name;
            return ERR_OK;
        }
    }
}

Error fs_read_entry(Arena *arena, const char *path, Fs_Entry *entry)
{
    if (!arena || !path || !entry)
        return ERR_INVALID_ARGUMENT;
    *entry = (Fs_Entry){0};
    Fs_Entry result = {0};
    char *copy = arena_strdup(arena, path);
    result.path = string_view_s(copy);
    result.name = fs_base(result.path);

    // Stat without the trailing slashes, then put them back.
    size_t end = without_trailing_slashes(path, result.path.length);
    copy[end] = 0;
    struct stat st;
    Error err = entry_stat(copy, path[end] == '/', &st);
    if (err != ERR_OK)
        return err;
    result.is_dir = S_ISDIR(st.st_mode);
    result.size = (uint64_t)st.st_size;

    if (result.is_dir)
    {
        DIR *dir = open_directory(AT_FDCWD, copy);
        if (!dir)
            return fs_error(errno);
        DArr(String_View) children = darr(arena);
        for (;;)
        {
            const char *name;
            err = next_child(dir, &name);
            if (err != ERR_OK || !name)
                break;
            if (!darr_push(children, string_view_s(fs_join(arena, path, name))))
            {
                err = ERR_OUT_OF_MEMORY;
                break;
            }
        }
        closedir(dir);
        if (err != ERR_OK)
            return err;
        result.children = children.data;
        result.child_count = children.length;
    }
    copy[end] = path[end];
    *entry = result;
    return ERR_OK;
}

// Keep each directory open while visiting its children. Resolve names relative to that
// descriptor so a renamed directory or replacement symlink cannot redirect the traversal.
static Error remove_at(int parent, const char *name)
{
    if (unlinkat(parent, name, 0) == 0)
        return ERR_OK;
    if (errno != EISDIR)
        return fs_error(errno);

    DIR *dir = open_directory(parent, name);
    if (!dir)
        return fs_error(errno);
    int fd = dirfd(dir);
    if (fd < 0)
    {
        Error err = fs_error(errno);
        closedir(dir);
        return err;
    }
    Error err;
    do
    {
        const char *child;
        err = next_child(dir, &child);
        if (err != ERR_OK || !child)
            break;
        err = remove_at(fd, child);
    } while (err == ERR_OK);
    closedir(dir);
    if (err == ERR_OK && unlinkat(parent, name, AT_REMOVEDIR) < 0)
        err = fs_error(errno);
    return err;
}

Error fs_remove_all(const char *path)
{
    if (!path || !*path)
        return ERR_INVALID_ARGUMENT;
    size_t len = without_trailing_slashes(path, strlen(path));
    char *copy = strndup(path, len);
    if (!copy)
        return ERR_OUT_OF_MEMORY;
    const char *base = strrchr(copy, '/');
    base = base ? base + 1 : copy;
    // Reject root, "." and ".." before touching any of their contents.
    Error err = ERR_OK;
    if (!*base || is_dot_entry(base))
        err = ERR_INVALID_ARGUMENT;
    else if (path[len] == '/')
    {
        struct stat st;
        err = entry_stat(copy, 1, &st);
    }
    if (err == ERR_OK)
        err = remove_at(AT_FDCWD, copy);
    free(copy);
    return err;
}

char *fs_cwd(Arena *arena)
{
    for (size_t size = 256; size <= PTRDIFF_MAX / 2; size *= 2)
    {
        Arena_Mark mark = arena_mark(arena);
        char *buffer = arena_alloc_raw(arena, size);
        if (getcwd(buffer, size))
            return buffer;
        arena_restore(arena, mark);
        if (errno != ERANGE)
            return NULL;
    }
    return NULL;
}

char *fs_absolute(Arena *arena, const char *path)
{
    if (path[0] == '/')
        return fs_normalize(arena, path);
    char *cwd = fs_cwd(arena);
    return cwd ? fs_normalize(arena, fs_join(arena, cwd, path)) : NULL;
}

char *fs_getenv(Arena *arena, const char *name)
{
    if (!arena || !name)
        return NULL;
    const char *value = getenv(name);
    return value && *value ? arena_strdup(arena, value) : NULL;
}

char *fs_temp_dir(Arena *arena)
{
    char *path = fs_getenv(arena, "TMPDIR");
    return path ? path : arena_strdup(arena, "/tmp");
}

// `capture_fd` receives stdout and stderr when not -1. The child closes both pipe ends after
// redirecting, rather than relying on close-on-exec, so even a failed exec leaves only std streams.
static int spawn_program(const char *const *argv, int argc, const char *cwd, int capture_fd, int read_fd, pid_t *pid)
{
    char **args = calloc((size_t)argc + 1, sizeof(*args));
    if (!args)
        return ENOMEM;
    for (int i = 0; i < argc; ++i)
        args[i] = (char *)argv[i];

    posix_spawn_file_actions_t actions;
    int code = posix_spawn_file_actions_init(&actions);
    if (code == 0)
    {
        if (capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDOUT_FILENO);
        if (code == 0 && capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDERR_FILENO);
        if (code == 0 && capture_fd > STDERR_FILENO)
            code = posix_spawn_file_actions_addclose(&actions, capture_fd);
        if (code == 0 && read_fd > STDERR_FILENO)
            code = posix_spawn_file_actions_addclose(&actions, read_fd);
        if (code == 0 && cwd)
            code = posix_spawn_file_actions_addchdir_np(&actions, cwd);
        if (code == 0)
            code = posix_spawnp(pid, args[0], &actions, NULL, args, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    free(args);
    return code;
}

Error fs_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output)
{
    if (!argv || argc <= 0 || (output && !arena))
        return ERR_INVALID_ARGUMENT;
    for (int i = 0; i < argc; ++i)
        if (!argv[i])
            return ERR_INVALID_ARGUMENT;

    int pipe_fd[2] = {-1, -1};
    if (output)
    {
        *output = SV_NULL;
        if (pipe2(pipe_fd, O_CLOEXEC) < 0)
            return fs_error(errno);
    }

    pid_t pid;
    int code = spawn_program(argv, argc, cwd, pipe_fd[1], pipe_fd[0], &pid);
    if (output)
        close(pipe_fd[1]);
    if (code != 0)
    {
        if (output)
            close(pipe_fd[0]);
        return fs_error(code);
    }
    Error err = ERR_OK;
    if (output)
    {
        // Drain before waiting so a child writing more than a pipeful can finish.
        char *bytes;
        size_t count;
        err = read_all(arena, pipe_fd[0], 4095, &bytes, &count);
        if (err == ERR_OK)
            *output = string_view(bytes, count);
        close(pipe_fd[0]);
    }

    int status;
    while (waitpid(pid, &status, 0) < 0)
    {
        if (errno != EINTR)
            return fs_error(errno);
    }
    if (exit_code)
        *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return err;
}

#endif // __linux__
