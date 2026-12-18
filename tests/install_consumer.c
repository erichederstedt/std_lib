// Built against an installed copy of the library only, by `make test-install`.
#include <std_lib/arena.h>
#include <std_lib/darr.h>
#include <std_lib/fs.h>
#include <std_lib/map.h>
#include <std_lib/str_map.h>
#include <std_lib/string_view.h>
#include <std_lib/utf8.h>

#include <stdio.h>

int main(void)
{
    Arena arena = {0};
    DArr(int) numbers = darr(&arena);
    for (int i = 0; i < 100; ++i)
        darr_push(numbers, i);
    Map(int, int) squares = map(&arena);
    map_set(&squares, 7, 49);
    Str_Map names = {.arena = &arena};
    str_map_set(&names, SV("seven"), 7);

    size_t seven = 0;
    int square = 0;
    uint32_t rune = 0;
    int ok = numbers.length == 100 && map_get(&squares, 7, &square) && square == 49 &&
             str_map_get(&names, SV("seven"), &seven) && seven == 7 && utf8_decode("\xC3\xA9", 2, &rune) == 2 &&
             rune == 0xE9 && string_view_to_long_long(SV("42"), 10) == 42 && fs_is_dir(".");
    arena_free(&arena);
    puts(ok ? "install ok" : "install broken");
    return !ok;
}
