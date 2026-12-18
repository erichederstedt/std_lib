#include "std_lib/arena.h"
#include "std_lib/map.h"
#include "std_lib/string_view.h"

#include <signal.h>
#include <stdlib.h>

// Give abort a distinct status so an access violation cannot pass the test.
static void aborted(int sig)
{
    _Exit(42);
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
    const char *name = argv[1];
    if (!strcmp(name, "alignment"))
    {
        void *first = arena_alloc_raw(&arena, SIZE_MAX);
        return first == arena_alloc_raw(&arena, 1) ? 2 : 3;
    }
    else if (!strcmp(name, "header"))
        arena_alloc_raw(&arena, SIZE_MAX - 15);
    else if (!strcmp(name, "block"))
    {
        arena.block_size = SIZE_MAX;
        arena_alloc_raw(&arena, 1);
    }
    else if (!strcmp(name, "realloc"))
    {
        void *data = arena_alloc(&arena, 1);
        arena_realloc(&arena, data, 1, SIZE_MAX);
    }
    else if (!strcmp(name, "array"))
        ARENA_ARRAY(&arena, uint32_t, SIZE_MAX / 4 + 1);
    else if (!strcmp(name, "string"))
        arena_strndup(&arena, "x", SIZE_MAX);
    else if (!strcmp(name, "grow"))
    {
        void *data = NULL;
        size_t cap = 0;
        arena_grow(&arena, &data, &cap, SIZE_MAX / 4 + 1, 4);
        return cap > arena.total / 4 ? 4 : 5;
    }
    else if (!strcmp(name, "double"))
    {
        void *data = NULL;
        size_t cap = SIZE_MAX / 2 + 1;
        arena_grow(&arena, &data, &cap, cap + 1, 2);
    }
    else if (!strcmp(name, "map"))
    {
        Map_Storage table = {.key_size = SIZE_MAX, .value_size = 1};
        size_t index;
        map__grow(&arena, table, 1, &index);
    }
    else if (!strcmp(name, "restore_inner_after_outer"))
    {
        arena_alloc(&arena, 1);
        Arena_Mark outer = arena_mark(&arena);
        arena_alloc(&arena, 1);
        Arena_Mark inner = arena_mark(&arena);
        arena_restore(&arena, outer);
        arena_restore(&arena, inner);
    }
    else if (!strcmp(name, "restore_newer_block"))
    {
        arena.block_size = 1024;
        Arena_Mark outer = arena_mark(&arena);
        arena_alloc(&arena, 1);
        Arena_Mark inner = arena_mark(&arena);
        arena_restore(&arena, outer);
        arena_restore(&arena, inner);
    }
    else if (!strcmp(name, "concat"))
    {
        String_View half = string_view("x", SIZE_MAX / 2 + 1);
        sv_concat(&arena, half, half);
    }
    else if (!strcmp(name, "concat_nul"))
        sv_concat(&arena, SV("x"), string_view("x", SIZE_MAX - 1));
    return 0;
}
