# Std Lib

A small standard library for C programs built with
[this TinyCC fork](https://github.com/erichederstedt/tinycc), which adds structural typing for
anonymous structs. It provides arena allocation, string views, fixed and dynamic arrays, hash
maps, UTF-8 decoding, filesystem access and a test framework, on Windows and Linux.

## Requirements

- **Compiler:** the modified `tcc`. Two anonymous structs with the same fields are the same type
  there, so `Arr(int, 4)` written in two places names one type and can cross function
  boundaries, by value or through a pointer. The headers also use GNU statement expressions and
  `__typeof__`.
- **GCC and Clang** compile the library and its tests, which is how `make test-sanitize` works.
  Code that relies on structural typing, such as passing an `Arr(int, 4)` or a pointer to one to
  a function that declares its own `Arr(int, 4)` parameter, needs the modified `tcc`. With GCC
  and Clang, use a typedef for a container type shared across function signatures.
- **GNU Make.** On Windows, use the native Windows builds of `tcc` and Make. The Makefile runs
  its recipes with `cmd.exe`, so you can start it from PowerShell, Command Prompt or Git Bash.
- **Platforms:** Windows and Linux, on x86-64.

## Building and testing

Run these from the project root.

```sh
tcc -v       # check that the modified compiler is on PATH
make         # build/libstd_lib.a
make test    # build and run every suite
```

`make` selects the Windows or Linux filesystem backend. Run `make clean` before switching
platforms in the same checkout, or give each platform its own `BUILD` directory. Each suite is one executable, which you
can also run directly with test names to run only those:

```sh
build/test_map basic growth
```

An unknown test name is reported and fails the run. The exit status is the number of failures,
capped at 125.

| Command | What it does |
| --- | --- |
| `make CC=path/to/tcc` | Builds with a particular compiler. |
| `make BUILD=build/other` | Builds in another directory, keeping builds with different compilers or flags apart. |
| `make test-sanitize` | Builds in `build/sanitize` with AddressSanitizer and UndefinedBehaviorSanitizer, then runs every suite. Uses Clang on Windows and GCC on Linux. Override with `SAN_CC`, `SAN_AR` and `SAN_FLAGS`. |
| `make test-valgrind` | Linux only. Runs every suite under Valgrind's Memcheck, failing on leaks and on file descriptors left open. Set `VALGRIND` to use a particular Valgrind. |
| `make test-install` | Installs into `build/install-test` and builds a program that sees only the installed copy. |
| `make clean` | Removes the build outputs for the selected `BUILD` directory. |

Editing a header rebuilds only the targets that include it.

The Windows filesystem tests create a temporary directory junction under `build`, so the
checkout must be on a filesystem that supports junctions, such as NTFS.

## Installing

```sh
make install PREFIX=/usr/local        # Linux; PREFIX defaults to /usr/local
make install PREFIX=C:/libs/std_lib   # Windows, where PREFIX is required
```

This copies the headers to `PREFIX/include/std_lib` and `libstd_lib.a` to `PREFIX/lib`. Set
`DESTDIR` to stage the files under another root. Build a program against the installed copy like
this:

```sh
tcc -I/usr/local/include main.c /usr/local/lib/libstd_lib.a -o main
```

To use the library from the source tree instead, pass `-Iinclude` and `build/libstd_lib.a`.

## A first program

Save this as `main.c` in the project root.

```c
#include "std_lib/arr.h"
#include "std_lib/fs.h"

static int first(Arr(int, 2) a)
{
    return arr_get(a, 0);
}

int main(void)
{
    Arr(int, 2) a = {0};
    arr_push(a, 42);
    return first(a) == 42 && fs_is_file("build/libstd_lib.a") ? 0 : 1;
}
```

The parameter and the local variable spell out separate anonymous structs with the same fields,
which only structural typing accepts. Build and run it:

```sh
tcc -Iinclude main.c build/libstd_lib.a -o build/example.exe
build/example.exe
```

## Modules

Each header begins with a usage example. In brief:

| Header | Provides |
| --- | --- |
| `arena.h` | `Arena`, a region allocator. Every allocation is zeroed (except `arena_alloc_raw`), 16-byte aligned, and freed together. |
| `string_view.h` | `String_View`, a pointer and a length into someone else's bytes, with slicing, searching, comparison, trimming, concatenation into an arena and number parsing. |
| `arr.h` | `Arr(T, N)`, a fixed-capacity array stored inline. |
| `darr.h` | `DArr(T)`, a dynamic array that grows in an arena. |
| `slice.h` | `Slice(T)`, a non-owning pointer and length over part of a C array, `Arr` or `DArr`, so one function can take any of them. |
| `map.h` | `Map(K, V)`, a generic hash map in an arena, with optional hash and equality callbacks. |
| `str_map.h` | `Str_Map`, a `Map(String_View, size_t)` that compares keys by content and copies them into its arena. |
| `utf8.h` | Decoding, encoding and validating UTF-8. |
| `fs.h` | Whole-file reads, writes, appends and atomic replacement, copying and moving, memory mapping, directories, path helpers and environment variables. |
| `process.h` | `process_run`, which runs a program and optionally captures its output. |
| `error.h` | `Error`, the result codes returned by `fs.h`, `process.h` and the `sv_parse_*` functions, and `error_string` to describe one. |
| `test.h` | The test framework used by `tests/`. |

### Arenas

```c
#include "std_lib/arena.h"
#include <stdio.h>

int main(void)
{
    Arena arena = {0};
    char *name = arena_strdup(&arena, "Ada");
    char *greeting = arena_printf(&arena, "Hello, %s!", name);
    puts(greeting);
    arena_free(&arena); // frees both strings
    return 0;
}
```

A zero `Arena` is ready to use. Allocation failures and size overflows abort. `arena_clear`
keeps one block for reuse, and `arena_free` releases everything. `arena_used` reports the bytes
allocations took (rounded up to 16 each) and `arena_reserved` the block storage obtained from the
system.

For temporary allocations, `arena_mark` records the arena's state and `arena_restore` frees
everything allocated since, keeping earlier allocations. Marks nest. An older array or map that
grows while a mark is active loses that growth on restore. [arena.h](include/std_lib/arena.h)
gives the exact rules.

```c
Arena_Mark mark = arena_mark(&arena);
char *message = arena_printf(&arena, "%d files", count);
puts(message);
arena_restore(&arena, mark); // message is gone, earlier allocations remain
```

### String views

```c
#include "std_lib/string_view.h"

int main(void)
{
    String_View line = SV("width = 640"), key, value;
    if (!sv_split_once(line, SV("="), &key, &value))
        return 1;
    key = sv_trim_right(key);
    value = sv_trim_left(value);
    int width;
    if (sv_parse_int(value, 10, &width) != ERR_OK) // rejects "", "64x" and out-of-range values
        return 1;
    printf(SV_FMT " is %d\n", SV_ARG(key), width);
    sv_fputs(value, stdout); // writes every byte, including embedded NULs
    putchar('\n');

    Arena arena = {0};
    String_View setting = sv_concat(&arena, key, SV("="), value);
    puts(setting.buffer); // width=640: the copy ends with a NUL
    arena_free(&arena);
    return 0;
}
```

`SV_ARG` evaluates its argument twice, so pass it a variable. `sv_fputs` evaluates its view once.
`sv_parse_int`, `sv_parse_i64`, `sv_parse_u64` and `sv_parse_double` require the whole view to be
the number and report malformed input and overflow separately, leaving the output unchanged on
failure. The older `string_view_to_long_long` and `string_view_to_double` work like `strtoll` and
`strtod`, skipping leading whitespace and ignoring trailing input. Both double parsers are
correctly rounded.

`sv_concat` copies any number of views into one allocation from the arena, and `sv_to_cstr`
copies one view into a writable C string.

For tokenizing, `sv_chop_left`, `sv_chop_right` and `sv_chop_by_delim` remove a prefix, suffix or
delimited token from a view and return it. `sv_split_once` splits around a delimiter and reports
whether it was found, so a loop over it also yields a trailing empty field.

### Arrays

```c
#include "std_lib/darr.h"
#include <stdio.h>

int main(void)
{
    Arr(int, 4) fixed = {0};
    arr_push(fixed, 10);
    if (!arr_push(fixed, 20))
        return 1; // false when full

    Arena arena = {0};
    DArr(int) dynamic = darr(&arena);
    for (int i = 0; i < 1000; ++i)
        darr_push(dynamic, i);
    darr_get(dynamic, 0) = arr_pop(fixed);
    printf("%d %zu\n", darr_get(dynamic, 0), dynamic.length); // 20 1000
    arena_free(&arena);
    return 0;
}
```

`arr_get` and `darr_get` abort on an index outside `[0, length)`, even in release builds. `arr_pop`
aborts on an empty array. `arr_pop(a, &out)` returns false instead.

Both array types also have `first`, `last`, `insert`, `remove` (keeping order), `swap_remove`,
`append`, `reverse`, `sort`, `index_of` and `contains`, as `arr_*` and `darr_*`. Comparison and
equality functions take elements by value, `int compare(T a, T b)` and `int equal(T a, T b)`, so
`sv_compare` and `sv_eq` work directly on arrays of views.

`darr_resize(a, n)` sets the length to `n`, zero-filling any new elements, and keeps the storage
when shrinking. It returns false and changes nothing if growing fails. `darr_clone(a, arena)`
returns a copy with its own storage in `arena`. Its type is `__typeof__(a)`, so declare the result
that way unless the compiler has structural typing.

### Maps

```c
#include "std_lib/map.h"
#include "std_lib/str_map.h"
#include <stdio.h>

int main(void)
{
    Arena arena = {0};
    Map(int, double) prices = map(&arena);
    map_set(&prices, 7, 1.5);
    double price;
    if (map_get(&prices, 7, &price))
        map_remove(&prices, 7);

    Map(String_View, int) ids = map(&arena);
    ids.hash = map_hash_sv; // compare views by content, not by pointer
    ids.equal = sv_eq;
    map_set(&ids, SV("ada"), 1);
    map_set(&ids, SV("alan"), 2);
    ++*map_get_ptr(&ids, SV("ada"));
    printf("%d\n", map_get_or(&ids, SV("grace"), -1)); // -1
    map_foreach(&ids, name, id)
        printf("%.*s %d\n", SV_ARG(name), *id); // ada 2 and alan 2, in either order

    Str_Map counts = {.arena = &arena};
    str_map_set(&counts, SV("ada"), 3); // copies the key into the arena
    arena_free(&arena);
    return 0;
}
```

`map_contains`, `map_get_ptr` and `map_get_or` cover the other lookups. `map_reserve(&m, n)` makes
room for `n` keys so inserting them never grows the table. `map_foreach(&m, key, value)` visits each
entry with a copy of the key and a pointer to the value. Its body may change values and remove the
current key. Growth and removal move entries. [map.h](include/std_lib/map.h) lists what keeps
pointers and iteration valid.

### UTF-8

```c
#include "std_lib/utf8.h"
#include <stdio.h>

int main(void)
{
    const char text[] = "A\xC3\xA9";
    for (size_t i = 0; i < sizeof(text) - 1;)
    {
        uint32_t rune;
        i += utf8_decode(text + i, sizeof(text) - 1 - i, &rune);
        printf("U+%04X\n", (unsigned)rune); // U+0041, then U+00E9
    }
    return utf8_valid(text, sizeof(text) - 1) ? 0 : 1;
}
```

A malformed sequence decodes as `UTF8_RUNE_ERROR` (U+FFFD) with a length of 1. A real U+FFFD in
the input decodes with a length of 3.

### Files and programs

```c
#include "std_lib/fs.h"
#include "std_lib/process.h"
#include <stdio.h>

int main(void)
{
    Arena arena = {0};
    char *path = fs_join(&arena, fs_temp_dir(&arena), "std_lib-example.txt");
    if (fs_write_file(path, "hello", 5) != ERR_OK)
        return 1;

    uint8_t *data;
    size_t size;
    if (fs_read_file(&arena, path, &data, &size) == ERR_OK)
        printf("%.*s\n", (int)size, (char *)data);

    const char *args[] = {"tcc", "-v"};
    int status;
    String_View output;
    if (process_run(&arena, args, 2, NULL, &status, &output) == ERR_OK)
        printf("tcc exited with %d\n", status);
    fs_remove_all(path);
    arena_free(&arena);
    return 0;
}
```

Paths are UTF-8, and both systems accept `/`. Functions that can fail return an `Error`, with
`ERR_NOT_FOUND` for a missing file, directory or program on either system.

`fs_append_file` adds to a file. `fs_write_file_atomic` replaces one through a temporary file and a
rename, so a failed or interrupted write leaves the old contents in place. `fs_copy_file` and
`fs_move` overwrite an existing file at the destination but refuse to replace a directory.

`fs_normalize` cleans up a path lexically ("a/./b/../c" becomes "a/c", with native separators),
keeping roots such as `/`, `C:\` and `\\server\share`. `fs_absolute` resolves a path against
`fs_cwd`, the current directory.

`process_run` captures output until every process sharing it has closed it, so a background process
started by the program, still holding its output, is waited for. `fs_run` remains as the old name.

## Ownership and lifetimes

- **Arenas own memory.** Everything allocated from an arena, including strings returned by `fs.h`
  and container storage, lives until `arena_clear` or `arena_free`. Neither frees individual
  allocations.
- **Views own nothing.** A `String_View` is valid while the bytes it points into are. Slicing makes
  another view of the same bytes. Its `buffer` is `const char *`, so views of literals stay read-only.
- **`Arr` is a value.** Its elements live inside the struct, so assigning or passing an `Arr` copies
  them.
- **`DArr` and `Map` store their elements in their arena.** Growth can move the storage, which
  invalidates pointers to elements. Clearing the container keeps the storage for reuse. Clearing or
  freeing the arena invalidates the container.
- **Maps copy keys and values by assignment.** A `Map` keyed by `String_View` or by a pointer keeps
  referring to the caller's data, which must stay alive and unchanged while stored. `Str_Map` copies
  each new key into its arena, so the caller's buffer can change afterwards.
- **Mapped files** from `fs_map_file` are not arena memory. Release them with `fs_unmap_file`.
