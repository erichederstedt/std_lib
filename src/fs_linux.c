#ifdef __linux__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#define _FILE_OFFSET_BITS 64

#include "fs.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static Error fs_error(int code)
{
    switch (code)
    {
    case EINVAL:
    case ELOOP:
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
static Error read_all(Arena *arena, int fd, size_t expected, String_View *out)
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
    *out = string_view(buf, used);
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

    String_View bytes;
    Error err = read_all(arena, fd, length, &bytes);
    close(fd);
    if (err == ERR_OK)
    {
        *data = (uint8_t *)bytes.buffer;
        *size = bytes.length;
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

Error fs_write_file(const char *path, const void *data, size_t size)
{
    if (!path || (!data && size))
        return ERR_INVALID_ARGUMENT;
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0666);
    if (fd < 0)
        return fs_error(errno);

    const uint8_t *p = data;
    Error err = ERR_OK;
    while (size)
    {
        ssize_t n = write(fd, p, size);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
        {
            err = n == 0 ? ERR_IO : fs_error(errno);
            break;
        }
        p += n;
        size -= (size_t)n;
    }
    if (close(fd) < 0 && err == ERR_OK)
        err = fs_error(errno);
    return err;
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

static String_View join_path(Arena *arena, const char *a, size_t length, const char *b)
{
    if (*b == '/')
        length = 0;
    size_t tail = strlen(b);
    size_t sep = length && tail && a[length - 1] != '/';
    char *path = arena_alloc_raw(arena, length + sep + tail + 1);
    memcpy(path, a, length);
    if (sep)
        path[length++] = '/';
    memcpy(path + length, b, tail + 1);
    return string_view(path, length + tail);
}

char *fs_join(Arena *arena, const char *a, const char *b)
{
    return join_path(arena, a, strlen(a), b).buffer;
}

String_View fs_dir(String_View path)
{
    long long i = sv_last_index_byte(path, '/');
    if (i < 0)
        return SV_NULL;
    while (i > 0 && path.buffer[i - 1] == '/')
        --i;
    return sv_slice(path, 0, i == 0 ? 1 : (size_t)i);
}

String_View fs_base(String_View path)
{
    long long i = sv_last_index_byte(path, '/');
    return i < 0 ? path : sv_from(path, (size_t)i + 1);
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
    result.path = string_view_s(arena_strdup(arena, path));
    result.name = fs_base(result.path);

    size_t end = without_trailing_slashes(path, result.path.length);
    char *copy = result.path.buffer;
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
        size_t cap = 0;
        for (;;)
        {
            const char *name;
            err = next_child(dir, &name);
            if (err != ERR_OK || !name)
                break;
            String_View child = join_path(arena, path, result.path.length, name);
            *ARRAY_PUSH(arena, result.children, result.child_count, cap) = child;
        }
        closedir(dir);
        if (err != ERR_OK)
            return err;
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

static int spawn_program(const char *const *argv, int argc, const char *cwd, int capture_fd, pid_t *pid)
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
        if (cwd)
            code = posix_spawn_file_actions_addchdir_np(&actions, cwd);
        if (code == 0 && capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDOUT_FILENO);
        if (code == 0 && capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDERR_FILENO);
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
    int code = spawn_program(argv, argc, cwd, pipe_fd[1], &pid);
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
        err = read_all(arena, pipe_fd[0], 4095, output);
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
