#include "std_lib/darr.h"
#include "std_lib/map.h"
#include "std_lib/slice.h"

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
    if (!strcmp(name, "arr_first_empty") || !strcmp(name, "arr_last_empty"))
    {
        arr_clear(a);
        return name[4] == 'f' ? arr_first(a) : arr_last(a);
    }
    if (!strcmp(name, "arr_insert_past_end"))
    {
        arr_pop(a);
        return arr_insert(a, 2, 9);
    }
    if (!strcmp(name, "arr_remove_end"))
        return arr_remove(a, 2);
    if (!strcmp(name, "arr_swap_remove_end"))
        return arr_swap_remove(a, 2);
    if (!strcmp(name, "darr_last_empty"))
        return darr_last(unallocated);
    if (!strcmp(name, "darr_insert_past_end"))
        return darr_insert(d, 3, 9);
    if (!strcmp(name, "darr_remove_end"))
        return darr_remove(d, 2);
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
    if (!strcmp(name, "map_reserve_overflow"))
    {
        Map(int, int) m = map(arena);
        map_reserve(&m, SIZE_MAX);
        return 0;
    }
#ifdef __TINYC__ // slices need structural typing
    int c[] = {1, 2, 3};
    Slice(int) s = slice_array(c);
    if (!strcmp(name, "slice_sub_end"))
        return (int)slice_sub(s, 3, 3).length;
    if (!strcmp(name, "slice_sub_reversed"))
        return (int)slice_sub(s, 2, 1).length;
    if (!strcmp(name, "slice_sub_past_end"))
        return (int)slice_sub(s, 0, 4).length;
    if (!strcmp(name, "slice_get_last"))
        return slice_get(s, 2);
    if (!strcmp(name, "slice_get_end"))
        return slice_get(s, 3);
#endif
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
