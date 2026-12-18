// Windows subprocess fixture for process_run. Use the same C runtime as the library.
#include <stdio.h>
#include <wchar.h>

int wmain(int argc, wchar_t **argv)
{
    if (argc == 1)
        return 1;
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
