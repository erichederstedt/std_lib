#ifdef _WIN32

#include "fs_internal.h"
#include "process.h"

#define WIN32_LEAN_AND_MEAN
#include <string.h>
#include <wchar.h>
#include <windows.h>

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
        dir = fs__wide(tmp, cwd);
        if (!dir)
            return ERR_INVALID_ARGUMENT;
        DWORD attrs = GetFileAttributesW(dir);
        if (attrs == INVALID_FILE_ATTRIBUTES)
            return fs__error(GetLastError());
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
    WCHAR *command = fs__wide(tmp, line);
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
        return fs__error(GetLastError());
    return ERR_OK;
}

Error process_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output)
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
            return fs__error(GetLastError());
        if (!SetHandleInformation(reader, HANDLE_FLAG_INHERIT, 0))
        {
            Error err = fs__error(GetLastError());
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
        err = fs__read_all(arena, reader, 4095, &bytes, &count);
        if (err == ERR_OK)
            *output = string_view(bytes, count);
        CloseHandle(reader);
    }
    DWORD status;
    if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_FAILED ||
        !GetExitCodeProcess(process.hProcess, &status))
        err = fs__error(GetLastError());
    else if (exit_code)
        *exit_code = (int)status;
    CloseHandle(process.hProcess);
    return err;
}

#endif // _WIN32
