#ifdef _WIN32

#include "darr.h"
#include "fs_internal.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wchar.h>

const char fs__separator = '\\';

size_t fs__root_length(const char *path, size_t length)
{
    if (length >= 3 && ((path[0] >= 'a' && path[0] <= 'z') || (path[0] >= 'A' && path[0] <= 'Z'))
        && path[1] == ':' && fs__is_separator(path[2]))
        return 3;
    if (!length || !fs__is_separator(path[0]))
        return 0;
    if (length < 3 || !fs__is_separator(path[1]) || fs__is_separator(path[2]))
        return 1;

    // A UNC path cannot have a parent above \\server\share.
    size_t root = 2;
    while (root < length && !fs__is_separator(path[root]))
        ++root;
    if (root < length)
        ++root;
    while (root < length && !fs__is_separator(path[root]))
        ++root;
    return root;
}

static Error fs_error(DWORD code)
{
    switch (code)
    {
    case ERROR_INVALID_PARAMETER:
    case ERROR_INVALID_NAME:
    case ERROR_BAD_PATHNAME:
    case ERROR_NOT_SAME_DEVICE:
    case ERROR_NO_UNICODE_TRANSLATION: return ERR_INVALID_ARGUMENT;
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_DRIVE:
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME: return ERR_NOT_FOUND;
    case ERROR_ALREADY_EXISTS:
    case ERROR_FILE_EXISTS: return ERR_ALREADY_EXISTS;
    case ERROR_PRIVILEGE_NOT_HELD:
    case ERROR_ACCESS_DENIED: return ERR_PERMISSION_DENIED;
    case ERROR_DIRECTORY: return ERR_NOT_DIR;
    case ERROR_DIR_NOT_EMPTY: return ERR_DIR_NOT_EMPTY;
    case ERROR_BUFFER_OVERFLOW:
    case ERROR_FILENAME_EXCED_RANGE: return ERR_NAME_TOO_LONG;
    case ERROR_TOO_MANY_OPEN_FILES: return ERR_TOO_MANY_OPEN_FILES;
    case ERROR_DISK_FULL:
    case ERROR_HANDLE_DISK_FULL: return ERR_NO_SPACE;
    case ERROR_WRITE_PROTECT: return ERR_READ_ONLY;
    case ERROR_SHARING_VIOLATION:
    case ERROR_LOCK_VIOLATION:
    case ERROR_BUSY: return ERR_BUSY;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY: return ERR_OUT_OF_MEMORY;
    case ERROR_BAD_FORMAT:
    case ERROR_BAD_EXE_FORMAT:
    case ERROR_EXE_MACHINE_TYPE_MISMATCH: return ERR_NOT_EXECUTABLE;
    case ERROR_READ_FAULT:
    case ERROR_WRITE_FAULT:
    case ERROR_BROKEN_PIPE:
    case ERROR_IO_DEVICE: return ERR_IO;
    default: return ERR_UNKNOWN;
    }
}

static WCHAR *wide(Arena *arena, const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (!n)
        return NULL;
    WCHAR *result = ARENA_ARRAY(arena, WCHAR, n);
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, result, n) ? result : NULL;
}

static char *utf8(Arena *arena, const WCHAR *s)
{
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, NULL, 0, NULL, NULL);
    if (!n)
        return NULL;
    char *result = arena_alloc_raw(arena, n);
    return WideCharToMultiByte(CP_UTF8, 0, s, -1, result, n, NULL, NULL) ? result : NULL;
}

#define SHARE_ALL (FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)

static uint64_t file_size(const BY_HANDLE_FILE_INFORMATION *info)
{
    return ((uint64_t)info->nFileSizeHigh << 32) | info->nFileSizeLow;
}

typedef enum Open_Mode
{
    OPEN_READ,
    OPEN_TRUNCATE, // create or overwrite
    OPEN_APPEND,   // create or append
    OPEN_NEW,      // create, failing if the file exists
} Open_Mode;

static Error open_file(const char *path, Open_Mode mode, HANDLE *file, size_t *size)
{
    Arena tmp = {0};
    WCHAR *name = wide(&tmp, path);
    if (!name)
    {
        arena_free(&tmp);
        return ERR_INVALID_ARGUMENT;
    }
    static const DWORD access[] = {GENERIC_READ, GENERIC_WRITE, FILE_APPEND_DATA, GENERIC_WRITE};
    static const DWORD disposition[] = {OPEN_EXISTING, CREATE_ALWAYS, OPEN_ALWAYS, CREATE_NEW};
    *file = CreateFileW(name, access[mode], SHARE_ALL, NULL, disposition[mode], FILE_ATTRIBUTE_NORMAL, NULL);
    Error err = ERR_OK;
    if (*file == INVALID_HANDLE_VALUE)
    {
        err = fs_error(GetLastError());
        DWORD attrs = GetFileAttributesW(name);
        if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
            err = ERR_IS_DIR;
    }
    else if (mode == OPEN_READ)
    {
        BY_HANDLE_FILE_INFORMATION info;
        if (!GetFileInformationByHandle(*file, &info))
            err = fs_error(GetLastError());
        else if (file_size(&info) > SIZE_MAX)
            err = ERR_FILE_TOO_LARGE;
        else
            *size = (size_t)file_size(&info);
        if (err != ERR_OK)
            CloseHandle(*file);
    }
    arena_free(&tmp);
    return err;
}

// Keep individual transfers within the DWORD limit even for multi-gigabyte files.
static DWORD chunk_size(size_t remaining)
{
    return remaining > 1024 * 1024 ? 1024 * 1024 : (DWORD)remaining;
}

// Reads to the end into a NUL-terminated buffer in the arena. The NUL is excluded from `size`.
static Error read_all(Arena *arena, HANDLE file, size_t expected, char **data, size_t *size)
{
    if (expected >= PTRDIFF_MAX)
        return ERR_FILE_TOO_LARGE;
    size_t cap = expected + 1, used = 0;
    char *buf = arena_alloc_raw(arena, cap);
    for (;;)
    {
        DWORD n;
        if (!ReadFile(file, buf + used, chunk_size(cap - used), &n, NULL))
        {
            DWORD code = GetLastError();
            if (code == ERROR_BROKEN_PIPE || code == ERROR_HANDLE_EOF)
                break;
            return fs_error(code);
        }
        if (!n)
            break;
        used += n;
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
    HANDLE file;
    size_t length;
    Error err = open_file(path, OPEN_READ, &file, &length);
    if (err != ERR_OK)
        return err;

    char *bytes;
    size_t count;
    err = read_all(arena, file, length, &bytes, &count);
    CloseHandle(file);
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
    HANDLE file;
    size_t length;
    Error err = open_file(path, OPEN_READ, &file, &length);
    if (err != ERR_OK)
        return err;
    if (length)
    {
        HANDLE mapping = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
        if (!mapping)
            err = fs_error(GetLastError());
        else
        {
            *data = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, length);
            if (*data)
                *size = length;
            else
                err = fs_error(GetLastError());
            CloseHandle(mapping);
        }
    }
    CloseHandle(file);
    return err;
}

void fs_unmap_file(const uint8_t *data, size_t size)
{
    if (size)
        UnmapViewOfFile(data);
}

static Error write_all(HANDLE file, const void *data, size_t size)
{
    const uint8_t *p = data;
    while (size)
    {
        DWORD n;
        if (!WriteFile(file, p, chunk_size(size), &n, NULL))
            return fs_error(GetLastError());
        if (!n)
            return ERR_IO;
        p += n;
        size -= n;
    }
    return ERR_OK;
}

static Error write_to(const char *path, Open_Mode mode, const void *data, size_t size)
{
    if (!path || (!data && size))
        return ERR_INVALID_ARGUMENT;
    HANDLE file;
    Error err = open_file(path, mode, &file, NULL);
    if (err != ERR_OK)
        return err;
    err = write_all(file, data, size);
    if (!CloseHandle(file) && err == ERR_OK)
        err = fs_error(GetLastError());
    return err;
}

Error fs_write_file(const char *path, const void *data, size_t size)
{
    return write_to(path, OPEN_TRUNCATE, data, size);
}

Error fs_append_file(const char *path, const void *data, size_t size)
{
    return write_to(path, OPEN_APPEND, data, size);
}

// The attributes of the entry itself, without following links.
static DWORD own_attributes(const WCHAR *name)
{
    return name ? GetFileAttributesW(name) : INVALID_FILE_ATTRIBUTES;
}

static int is_real_dir(DWORD attrs)
{
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

// True if both names exist and refer to the same file, whatever path leads there.
static int same_file(const WCHAR *a, const WCHAR *b)
{
    BY_HANDLE_FILE_INFORMATION info[2];
    const WCHAR *names[2] = {a, b};
    for (int i = 0; i < 2; ++i)
    {
        HANDLE file = CreateFileW(names[i], 0, SHARE_ALL, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        if (file == INVALID_HANDLE_VALUE)
            return 0;
        BOOL ok = GetFileInformationByHandle(file, &info[i]);
        CloseHandle(file);
        if (!ok)
            return 0;
    }
    return info[0].dwVolumeSerialNumber == info[1].dwVolumeSerialNumber &&
           info[0].nFileIndexHigh == info[1].nFileIndexHigh && info[0].nFileIndexLow == info[1].nFileIndexLow;
}

Error fs_write_file_atomic(const char *path, const void *data, size_t size)
{
    if (!path || (!data && size))
        return ERR_INVALID_ARGUMENT;
    Arena tmp = {0};
    WCHAR *target = wide(&tmp, path);
    if (!target)
    {
        arena_free(&tmp);
        return ERR_INVALID_ARGUMENT;
    }
    DWORD attrs = own_attributes(target);
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY))
    {
        arena_free(&tmp);
        return ERR_IS_DIR;
    }

    // A fresh name next to the file, so the rename stays on one volume.
    char *name = NULL;
    HANDLE file = INVALID_HANDLE_VALUE;
    Error err = ERR_ALREADY_EXISTS;
    DWORD seed = GetTickCount();
    for (DWORD attempt = 0; attempt < 100 && err == ERR_ALREADY_EXISTS; ++attempt)
    {
        name = arena_printf(&tmp, "%s.tmp-%lu-%lx", path, GetCurrentProcessId(), seed ^ (attempt * 2654435761u));
        err = open_file(name, OPEN_NEW, &file, NULL);
    }
    if (err != ERR_OK)
    {
        arena_free(&tmp);
        return err;
    }

    err = write_all(file, data, size);
    if (err == ERR_OK && !FlushFileBuffers(file))
        err = fs_error(GetLastError());
    if (!CloseHandle(file) && err == ERR_OK)
        err = fs_error(GetLastError());
    WCHAR *temporary = wide(&tmp, name);
    if (err == ERR_OK && !MoveFileExW(temporary, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        err = fs_error(GetLastError());
    if (err != ERR_OK)
        DeleteFileW(temporary);
    arena_free(&tmp);
    return err;
}

Error fs_copy_file(const char *from, const char *to)
{
    if (!from || !to)
        return ERR_INVALID_ARGUMENT;
    Arena tmp = {0};
    WCHAR *source = wide(&tmp, from), *target = wide(&tmp, to);
    Error err = ERR_OK;
    if (!source || !target)
        err = ERR_INVALID_ARGUMENT;
    else if (own_attributes(source) == INVALID_FILE_ATTRIBUTES)
        err = fs_error(GetLastError());
    else if (fs_is_dir(from) || fs_is_dir(to))
        err = ERR_IS_DIR;
    else if (same_file(source, target))
        err = ERR_INVALID_ARGUMENT;
    else if (!CopyFileW(source, target, FALSE))
        err = fs_error(GetLastError());
    arena_free(&tmp);
    return err;
}

Error fs_move(const char *from, const char *to)
{
    if (!from || !to)
        return ERR_INVALID_ARGUMENT;
    Arena tmp = {0};
    WCHAR *source = wide(&tmp, from), *target = wide(&tmp, to);
    Error err = ERR_OK;
    if (!source || !target)
        err = ERR_INVALID_ARGUMENT;
    else if (own_attributes(source) == INVALID_FILE_ATTRIBUTES)
        err = fs_error(GetLastError());
    else if (is_real_dir(own_attributes(target)) && !same_file(source, target))
        err = ERR_ALREADY_EXISTS;
    else if (!MoveFileExW(source, target, MOVEFILE_REPLACE_EXISTING))
        err = fs_error(GetLastError());
    arena_free(&tmp);
    return err;
}

// Follow links for predicates, including checking that the target still exists.
static DWORD attributes(const char *path)
{
    if (!path)
        return INVALID_FILE_ATTRIBUTES;
    Arena tmp = {0};
    WCHAR *name = wide(&tmp, path);
    DWORD attrs = name ? GetFileAttributesW(name) : INVALID_FILE_ATTRIBUTES;
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_REPARSE_POINT))
    {
        HANDLE file = CreateFileW(name, 0, SHARE_ALL, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
        BY_HANDLE_FILE_INFORMATION info;
        attrs = INVALID_FILE_ATTRIBUTES;
        if (file != INVALID_HANDLE_VALUE)
        {
            if (GetFileInformationByHandle(file, &info))
                attrs = info.dwFileAttributes;
            CloseHandle(file);
        }
    }
    arena_free(&tmp);
    return attrs;
}

int fs_exists(const char *path)
{
    return attributes(path) != INVALID_FILE_ATTRIBUTES;
}

int fs_is_file(const char *path)
{
    DWORD attrs = attributes(path);
    return attrs != INVALID_FILE_ATTRIBUTES && !(attrs & FILE_ATTRIBUTE_DIRECTORY);
}

int fs_is_dir(const char *path)
{
    DWORD attrs = attributes(path);
    return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY);
}

// Resolve a relative path once, before walking its components. Keep the drive or
// UNC share out of the list of directories to create or remove.
static Error directory_path(Arena *tmp, const char *path, WCHAR **full, WCHAR **first)
{
    WCHAR *name = wide(tmp, path);
    if (!name)
        return ERR_INVALID_ARGUMENT;
    if (!*name)
        return ERR_NOT_FOUND;
    DWORD cap = GetFullPathNameW(name, 0, NULL, NULL);
    if (!cap)
        return fs_error(GetLastError());
    WCHAR *s = ARENA_ARRAY(tmp, WCHAR, cap);
    DWORD n = GetFullPathNameW(name, cap, s, NULL);
    if (!n)
        return fs_error(GetLastError());
    if (n >= cap)
        return ERR_NAME_TOO_LONG;

    if (wcsncmp(s, L"\\\\.\\", 4) == 0)
        return ERR_INVALID_ARGUMENT;
    int extended = wcsncmp(s, L"\\\\?\\", 4) == 0;
    WCHAR *p = extended ? s + 4 : s;
    if (extended ? wcsncmp(p, L"UNC\\", 4) == 0 : wcsncmp(p, L"\\\\", 2) == 0)
    {
        p += extended ? 4 : 2;
        p = wcschr(p, L'\\');
        if (!p || !p[1])
            return ERR_INVALID_ARGUMENT;
        p = wcschr(p + 1, L'\\');
        p = p ? p + 1 : s + n;
    }
    else if (p[0] && p[1] == L':' && p[2] == L'\\')
        p += 3;
    else
        return ERR_INVALID_ARGUMENT;
    while (s + n > p && s[n - 1] == L'\\')
        s[--n] = 0;
    *full = s;
    *first = p;
    return ERR_OK;
}

Error fs_make_dir_all(const char *path)
{
    if (!path || !*path)
        return ERR_INVALID_ARGUMENT;
    Arena tmp = {0};
    WCHAR *full, *part;
    Error err = directory_path(&tmp, path, &full, &part);
    if (err == ERR_OK && !*part && GetFileAttributesW(full) == INVALID_FILE_ATTRIBUTES)
        err = fs_error(GetLastError());
    while (err == ERR_OK && *part)
    {
        WCHAR *end = wcschr(part, L'\\');
        if (end)
            *end = 0;
        DWORD attrs = GetFileAttributesW(full);
        if (attrs != INVALID_FILE_ATTRIBUTES)
            err = (attrs & FILE_ATTRIBUTE_DIRECTORY) ? ERR_OK : ERR_NOT_DIR;
        else if (!CreateDirectoryW(full, NULL))
        {
            err = fs_error(GetLastError());
            if (err == ERR_ALREADY_EXISTS)
            {
                attrs = GetFileAttributesW(full);
                if (attrs == INVALID_FILE_ATTRIBUTES)
                    err = fs_error(GetLastError());
                else
                    err = (attrs & FILE_ATTRIBUTE_DIRECTORY) ? ERR_OK : ERR_NOT_DIR;
            }
        }
        if (!end)
            break;
        *end = L'\\';
        part = end + 1;
    }
    arena_free(&tmp);
    return err;
}

static WCHAR *child_path(Arena *arena, const WCHAR *parent, const WCHAR *name)
{
    size_t n = wcslen(parent), m = wcslen(name);
    WCHAR *child = ARENA_ARRAY(arena, WCHAR, n + m + 2);
    memcpy(child, parent, n * sizeof(WCHAR));
    if (child[n - 1] != L'\\')
        child[n++] = L'\\';
    memcpy(child + n, name, (m + 1) * sizeof(WCHAR));
    return child;
}

static Error remove_entry(const WCHAR *path, int had_slash);

// Keep the directory open without delete sharing while enumerating it.
// Opening the reparse point itself makes junctions and symlinks leaves.
static Error open_entry(const WCHAR *path, int had_slash, HANDLE *file, BY_HANDLE_FILE_INFORMATION *info)
{
    *file = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                        FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    if (*file == INVALID_HANDLE_VALUE)
        return fs_error(GetLastError());
    Error err = ERR_OK;
    if (!GetFileInformationByHandle(*file, info))
        err = fs_error(GetLastError());
    else if (had_slash && !(info->dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
        err = ERR_NOT_DIR;
    if (err != ERR_OK)
        CloseHandle(*file);
    return err;
}

// Collect immediate children when listing, or remove each child recursively.
static Error visit_children(const WCHAR *path, Arena *arena, Fs_Entry *entry)
{
    Arena tmp = {0};
    WIN32_FIND_DATAW data;
    HANDLE search = FindFirstFileW(child_path(&tmp, path, L"*"), &data);
    if (search == INVALID_HANDLE_VALUE)
    {
        DWORD code = GetLastError();
        arena_free(&tmp);
        return code == ERROR_FILE_NOT_FOUND ? ERR_OK : fs_error(code);
    }
    Error err = ERR_OK;
    DArr(String_View) children = darr(arena);
    do
    {
        const WCHAR *name = data.cFileName;
        if (!wcscmp(name, L".") || !wcscmp(name, L".."))
            continue;
        arena_clear(&tmp);
        if (entry)
        {
            char *tail = utf8(&tmp, name);
            if (!tail)
                err = fs_error(GetLastError());
            else
            {
                char *child = fs_join(arena, entry->path.buffer, tail);
                if (!darr_push(children, string_view_s(child)))
                    err = ERR_OUT_OF_MEMORY;
            }
        }
        else
            err = remove_entry(child_path(&tmp, path, name), 0);
        if (err != ERR_OK)
            break;
    } while (FindNextFileW(search, &data));
    if (err == ERR_OK && GetLastError() != ERROR_NO_MORE_FILES)
        err = fs_error(GetLastError());
    FindClose(search);
    arena_free(&tmp);
    if (entry)
    {
        entry->children = children.data;
        entry->child_count = children.length;
    }
    return err;
}

static int trailing_slash(const char *path)
{
    size_t n = strlen(path);
    return n && (path[n - 1] == '/' || path[n - 1] == '\\');
}

Error fs_read_entry(Arena *arena, const char *path, Fs_Entry *entry)
{
    if (!arena || !path || !entry)
        return ERR_INVALID_ARGUMENT;
    *entry = (Fs_Entry){0};
    Arena tmp = {0};
    WCHAR *full, *first;
    Error err = directory_path(&tmp, path, &full, &first);
    HANDLE file;
    BY_HANDLE_FILE_INFORMATION info;
    if (err == ERR_OK)
        err = open_entry(full, trailing_slash(path), &file, &info);
    if (err == ERR_OK)
    {
        Fs_Entry result = {0};
        result.path = string_view_s(arena_strdup(arena, path));
        result.name = fs_base(result.path);
        result.size = file_size(&info);
        result.is_dir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (result.is_dir && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            err = visit_children(full, arena, &result);
        CloseHandle(file);
        if (err == ERR_OK)
            *entry = result;
    }
    arena_free(&tmp);
    return err;
}

static Error remove_entry(const WCHAR *path, int had_slash)
{
    HANDLE file;
    BY_HANDLE_FILE_INFORMATION info;
    Error err = open_entry(path, had_slash, &file, &info);
    if (err != ERR_OK)
        return err;
    int dir = (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (dir && !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        err = visit_children(path, NULL, NULL);
    CloseHandle(file);
    if (err == ERR_OK && !(dir ? RemoveDirectoryW(path) : DeleteFileW(path)))
        err = fs_error(GetLastError());
    return err;
}

Error fs_remove_all(const char *path)
{
    if (!path || !*path)
        return ERR_INVALID_ARGUMENT;
    // Reject dot components before GetFullPathNameW can resolve them to a parent.
    size_t end = strlen(path);
    while (end && (path[end - 1] == '/' || path[end - 1] == '\\'))
        --end;
    size_t base = end;
    while (base && path[base - 1] != '/' && path[base - 1] != '\\' && path[base - 1] != ':')
        --base;
    if (base == end || path[end - 1] == '.' || path[end - 1] == ' ')
        return ERR_INVALID_ARGUMENT;

    Arena tmp = {0};
    WCHAR *full, *first;
    Error err = directory_path(&tmp, path, &full, &first);
    if (err == ERR_OK)
        err = *first ? remove_entry(full, trailing_slash(path)) : ERR_INVALID_ARGUMENT;
    arena_free(&tmp);
    return err;
}

char *fs_cwd(Arena *arena)
{
    Arena tmp = {0};
    char *result = NULL;
    for (DWORD size = MAX_PATH;;)
    {
        WCHAR *buffer = ARENA_ARRAY(&tmp, WCHAR, size);
        DWORD n = GetCurrentDirectoryW(size, buffer);
        if (n == 0)
            break;
        if (n < size)
        {
            result = utf8(arena, buffer);
            break;
        }
        size = n; // the size needed, including the NUL
    }
    arena_free(&tmp);
    return result;
}

char *fs_absolute(Arena *arena, const char *path)
{
    Arena tmp = {0};
    WCHAR *name = wide(&tmp, *path ? path : ".");
    char *result = NULL;
    for (DWORD size = MAX_PATH; name;)
    {
        WCHAR *buffer = ARENA_ARRAY(&tmp, WCHAR, size);
        DWORD n = GetFullPathNameW(name, size, buffer, NULL);
        if (n == 0)
            break;
        if (n < size)
        {
            char *full = utf8(&tmp, buffer);
            result = full ? fs_normalize(arena, full) : NULL;
            break;
        }
        size = n;
    }
    arena_free(&tmp);
    return result;
}

char *fs_getenv(Arena *arena, const char *name)
{
    if (!arena || !name)
        return NULL;
    Arena tmp = {0};
    WCHAR *key = wide(&tmp, name);
    DWORD cap = key ? GetEnvironmentVariableW(key, NULL, 0) : 0;
    char *result = NULL;
    if (cap)
    {
        WCHAR *value = ARENA_ARRAY(&tmp, WCHAR, cap);
        DWORD n = GetEnvironmentVariableW(key, value, cap);
        if (n && n < cap)
            result = utf8(arena, value);
    }
    arena_free(&tmp);
    return result;
}

char *fs_temp_dir(Arena *arena)
{
    if (!arena)
        return NULL;
    DWORD cap = GetTempPathW(0, NULL);
    if (!cap)
        return NULL;
    Arena tmp = {0};
    WCHAR *path = ARENA_ARRAY(&tmp, WCHAR, cap);
    DWORD n = GetTempPathW(cap, path);
    char *result = n && n < cap ? utf8(arena, path) : NULL;
    arena_free(&tmp);
    return result;
}

// Encode one argument for the Windows C runtime. Backslashes are literal
// except immediately before a quote (including the closing quote).
static char *append_arg(char *dest, const char *arg)
{
    if (*arg && !strpbrk(arg, " \t\""))
    {
        size_t n = strlen(arg);
        memcpy(dest, arg, n);
        return dest + n;
    }
    *dest++ = '"';
    size_t slashes = 0;
    for (; *arg; ++arg)
    {
        if (*arg == '"')
        {
            memset(dest, '\\', slashes + 1);
            dest += slashes + 1;
        }
        *dest++ = *arg;
        slashes = *arg == '\\' ? slashes + 1 : 0;
    }
    memset(dest, '\\', slashes);
    dest += slashes;
    *dest++ = '"';
    return dest;
}

static Error spawn_program(Arena *tmp, const char *const *argv, int argc, const char *cwd,
                           HANDLE capture, PROCESS_INFORMATION *process)
{
    WCHAR *dir = NULL;
    if (cwd)
    {
        dir = wide(tmp, cwd);
        if (!dir)
            return ERR_INVALID_ARGUMENT;
        DWORD attrs = GetFileAttributesW(dir);
        if (attrs == INVALID_FILE_ATTRIBUTES)
            return fs_error(GetLastError());
        if (!(attrs & FILE_ATTRIBUTE_DIRECTORY))
            return ERR_NOT_DIR;
    }

    // CreateProcess resolves relative executable paths in the parent directory.
    const char *program = argv[0];
    if (cwd && strpbrk(program, "/\\") && !strchr(program, ':'))
        program = fs_join(tmp, cwd, program);
    // CreateProcess treats a name without '\' as a bare name and searches for it.
    if (strchr(program, '/'))
    {
        char *native = arena_strdup(tmp, program);
        for (char *c = native; *c; ++c)
            if (*c == '/')
                *c = '\\';
        program = native;
    }
    // At most three UTF-8 bytes per UTF-16 code unit. The quoted form
    // needs at most twice the input bytes, two quotes and a separator.
    size_t bytes = 0;
    for (int i = 0; i < argc; ++i)
    {
        size_t n = strlen(i ? argv[i] : program);
        if (n >= 3 * 32767 - bytes)
            return ERR_NAME_TOO_LONG;
        bytes += n + 1;
    }
    char *line = arena_alloc_raw(tmp, 2 * bytes + argc);
    char *p = append_arg(line, program);
    for (int i = 1; i < argc; ++i)
    {
        *p++ = ' ';
        p = append_arg(p, argv[i]);
    }
    *p = 0;
    WCHAR *command = wide(tmp, line);
    if (!command)
        return ERR_INVALID_ARGUMENT;
    if (wcslen(command) >= 32767)
        return ERR_NAME_TOO_LONG;

    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    if (capture)
    {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = startup.hStdError = capture;
    }
    if (!CreateProcessW(NULL, command, NULL, NULL, capture != NULL, 0, NULL, dir, &startup, process))
        return fs_error(GetLastError());
    return ERR_OK;
}

Error fs_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output)
{
    if (!argv || argc <= 0 || (output && !arena))
        return ERR_INVALID_ARGUMENT;
    for (int i = 0; i < argc; ++i)
        if (!argv[i])
            return ERR_INVALID_ARGUMENT;
    if (!*argv[0] || strchr(argv[0], '"'))
        return ERR_INVALID_ARGUMENT;

    HANDLE reader = NULL, writer = NULL;
    if (output)
    {
        *output = SV_NULL;
        SECURITY_ATTRIBUTES sa = {sizeof(sa), NULL, TRUE};
        if (!CreatePipe(&reader, &writer, &sa, 0))
            return fs_error(GetLastError());
        if (!SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0))
        {
            Error err = fs_error(GetLastError());
            CloseHandle(reader);
            CloseHandle(writer);
            return err;
        }
    }

    Arena tmp = {0};
    PROCESS_INFORMATION process;
    Error err = spawn_program(&tmp, argv, argc, cwd, writer, &process);
    arena_free(&tmp);
    if (writer)
        CloseHandle(writer);
    if (err != ERR_OK)
    {
        if (reader)
            CloseHandle(reader);
        return err;
    }
    CloseHandle(process.hThread);
    if (reader)
    {
        // Drain before waiting so writes larger than the pipe buffer can finish.
        char *bytes;
        size_t count;
        err = read_all(arena, reader, 4095, &bytes, &count);
        if (err == ERR_OK)
            *output = string_view(bytes, count);
        CloseHandle(reader);
    }
    DWORD status;
    if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_FAILED ||
        !GetExitCodeProcess(process.hProcess, &status))
        err = fs_error(GetLastError());
    else if (exit_code)
        *exit_code = (int)status;
    CloseHandle(process.hProcess);
    return err;
}

#endif
