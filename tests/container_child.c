#include "std_lib/darr.h"

#include <signal.h>
#include <stdlib.h>
#include <string.h>

// Give abort a distinct status so an access violation cannot pass the test.
static void aborted(int sig)
{
    _Exit(42);
}

// Runs one boundary case. Valid accesses return the element's value.
static int run(const char *name, Arena *arena)
{
    Arr(int, 2) a = {{1, 2}, 2};
    DArr(int) d = darr(arena);
    DArr(int) unallocated = darr(arena);
    darr_push(d, 3);
    darr_push(d, 4);

    if (!strcmp(name, "arr_get_last"))
        return arr_get(a, 1);
    if (!strcmp(name, "arr_get_end"))
        return arr_get(a, 2);
    if (!strcmp(name, "arr_get_negative"))
        return arr_get(a, -1);
    if (!strcmp(name, "arr_get_cleared"))
    {
        arr_clear(a);
        return arr_get(a, 0);
    }
    if (!strcmp(name, "arr_pop_empty"))
    {
        arr_pop(a);
        arr_pop(a);
        return arr_pop(a);
    }
    if (!strcmp(name, "darr_get_last"))
        return darr_get(d, 1);
    if (!strcmp(name, "darr_get_end"))
        return darr_get(d, 2);
    if (!strcmp(name, "darr_get_reserved"))
    {
        darr_reserve(d, 100);
        return darr_get(d, 2);
    }
    if (!strcmp(name, "darr_get_unallocated"))
        return darr_get(unallocated, 0);
    if (!strcmp(name, "darr_pop_empty"))
    {
        darr_pop(d);
        darr_pop(d);
        return darr_pop(d);
    }
    if (!strcmp(name, "darr_pop_unallocated"))
        return darr_pop(unallocated);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;
    signal(SIGABRT, aborted);
#ifdef SIGABRT2
    signal(SIGABRT2, aborted);
#endif
    Arena arena = {0};
    int result = run(argv[1], &arena);
    arena_free(&arena); // leak checkers would change the exit status
    return result;
}
