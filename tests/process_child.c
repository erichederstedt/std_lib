// Windows subprocess fixture for process_run. Use the same C runtime as the library.
#include <stdio.h>
#include <wchar.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

// Starts this program again with MODE, sharing this process's output only when INHERIT is set.
static int start_self(const wchar_t *mode, int inherit)
{
    wchar_t self[MAX_PATH], command[MAX_PATH + 32];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH))
        return 0;
    // The quoted path, a space and the mode. msvcrt's swprintf takes no size.
    wcscpy(command, L"\"");
    wcscat(command, self);
    wcscat(command, L"\" ");
    wcscat(command, mode);
    STARTUPINFOW startup = {sizeof(startup)};
    if (inherit)
    {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
        startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    }
    PROCESS_INFORMATION process;
    if (!CreateProcessW(NULL, command, NULL, NULL, inherit, inherit ? 0 : DETACHED_PROCESS, NULL, NULL, &startup,
                        &process))
        return 0;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 1;
}

int wmain(int argc, wchar_t **argv)
{
    if (argc == 1)
        return 1;
    // A descendant that keeps the output pipe open writes after this process exits.
    if (wcscmp(argv[1], L"spawn") == 0)
    {
        if (!start_self(L"late", 1))
            return 2;
        fputs("early", stdout);
        fflush(stdout);
        return 5;
    }
    if (wcscmp(argv[1], L"late") == 0)
    {
        Sleep(1000);
        fputs("late", stdout);
        return 0;
    }
    if (wcscmp(argv[1], L"detach") == 0)
    {
        if (!start_self(L"sleep", 0))
            return 2;
        fputs("done", stdout);
        return 0;
    }
    if (wcscmp(argv[1], L"sleep") == 0)
    {
        Sleep(5000);
        return 0;
    }
    if (wcscmp(argv[1], L"large") == 0)
    {
        char bytes[4096] = {0};
        for (int i = 0; i < 64; ++i)
            fwrite(bytes, 1, sizeof(bytes), stdout);
        return 0;
    }
    FILE *marker = fopen("marker", "rb");
    if (!marker)
        return 2;
    fclose(marker);
    if (wcscmp(argv[1], L"\x00e5\x2603") != 0)
        return 3;
    for (int i = 2; i < argc; ++i)
        printf("%ls|", argv[i]);
    fflush(stdout);
    fputs("err", stderr);
    return 127;
}
