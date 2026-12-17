# Std Lib TODO

Start with the confirmed bugs. Add a failing test for each one before changing the implementation. Keep new API tests in the same change as the feature.

See [Future modules](docs/future-modules.md) for ideas outside the current plan.

## 1. Fix correctness issues

### Arena allocation

- [ ] Check alignment, header sizes, element counts, capacity doubling and trailing NUL arithmetic in [arena.c](src/arena.c) and [arena.h](include/std_lib/arena.h). Reject overflow before allocating, copying or zeroing memory.
- [ ] Test requests near `SIZE_MAX` in a subprocess. Verify that `arena_alloc_raw` cannot return overlapping allocations and that `arena_grow` cannot report more capacity than it allocated.
- [ ] Centralize size checks so [DArr](include/std_lib/darr.h) and [Map](include/std_lib/map.h) can reuse them. Preserve the documented failure behavior of each API.

### String views

- [ ] Bound every lookahead in [string_view.c](src/string_view.c). Test a one-byte, non-NUL-terminated buffer containing `0` with bases 0 and 16, plus incomplete signs and prefixes.
- [ ] Make slicing and trimming `SV_NULL` safe without arithmetic on a null pointer. Exercise empty inputs throughout the string view API.
- [ ] Prevent signed exponent overflow and avoid one loop iteration per exponent unit in `string_view_to_double`. Check rounding against a trusted conversion for values such as `0.3`. Test large positive and negative exponents, overflow and underflow.
- [ ] Prevent double evaluation when formatting views with [SV_ARG](include/std_lib/string_view.h). Provide a single-evaluation print helper if needed. Verify that printing a popped view removes exactly one element.

### Fixed arrays

- [ ] In [arr_push](include/std_lib/arr.h), capture the value before computing the destination, while still skipping evaluation when full. Starting with `[10, 20]`, `arr_push(a, arr_pop(a) + 1)` should produce `[10, 21]` on TinyCC, GCC and Clang.

## 2. Strengthen tests and builds

### Test runner and coverage

- [ ] Reset the entire test arena between cases in [test.h](include/std_lib/test.h). Verify that a custom `block_size` in one case cannot affect the next.
- [ ] Return a failing exit status and report unknown test names, including a mix of valid and misspelled names.
- [ ] Add `tests/test_arena.c` for alignment, zeroing, in-place and moving reallocations, dedicated blocks, clear, reuse and overflow.
- [ ] Add `tests/test_string_view.c` for bounded input, empty views, embedded NULs, slicing, searching, comparison, trimming and numeric limits.
- [ ] Add `tests/test_str_map.c` for copied keys, temporary input buffers, updates, collisions, removal, reinsertion, growth and clearing.
- [ ] Add `tests/test_utf8.c` for scalar round trips, valid U+FFFD, invalid continuations, truncation, overlong encodings, surrogates and out-of-range values.
- [ ] Extend the array and map suites with boundary tests and randomized operations checked against a simple reference implementation. Use a reproducible seed.
- [ ] Run every suite through `make test`. Use a subprocess for tests that expect an abort so the rest of the suite still runs.

### Build and documentation

- [ ] Generate and include header dependencies for library objects and test executables in the [Makefile](Makefile). TinyCC supports `-MD` and `-MF`. Verify that editing a shared header rebuilds affected targets and that `make clean` removes dependency files.
- [ ] Add `make test-sanitize` for AddressSanitizer and UndefinedBehaviorSanitizer, plus `make test-valgrind` for memory and descriptor checks. Document Valgrind's observed difference when `posix_spawnp` fails.
- [ ] Add `make install` for the public headers and static library. Verify installation into a temporary prefix by compiling a small consumer.
- [ ] Expand the [README](README.md) with compiler requirements, build and test commands, installation, module examples and ownership rules for arenas, views and containers.

## 3. Simplify existing APIs

- [ ] Build [Str_Map](include/std_lib/str_map.h) on the generic [Map](include/std_lib/map.h) implementation. Preserve string-content equality and arena-owned copies of inserted keys. Test that changing the original key buffer does not affect lookup.
- [ ] Migrate `ARRAY_PUSH` and `ARRAY_RESERVE` callers, including [fs_read_entry](src/fs_linux.c), to `DArr`. Keep `arena_grow` as the allocation primitive and retire the old macros after migration.
- [ ] Make `String_View.buffer` and read-only constructor inputs `const char *`. Update callers and remove casts that discard constness. Check that literal-backed views cannot be modified through the API.
- [ ] Add `const char *error_string(Error error)` to [error.h](include/std_lib/error.h). Cover every enum value and provide a fallback for unknown codes.

## 4. Add slices and extend containers

- [ ] Add `Slice(T)` in `include/std_lib/slice.h` with `T *data` and `size_t length`. Support non-owning views of C arrays, `Arr` and `DArr`, including half-open subranges. Document bounds and invalidation on growth or arena release.
- [ ] Test passing slices from all three sources to the same function using structural typing. Check empty slices and confirm that writable slices share their source storage.
- [ ] Add first and last element access, insertion, ordered removal, swap removal and bulk append to both array types. Test full fixed arrays and appends from the array's own storage.
- [ ] Add reverse, sort and membership helpers to both array types. Define how callers supply comparison and equality functions.
- [ ] Add `darr_resize` and `darr_clone`. Specify how newly exposed elements are initialized and verify that a clone has independent element storage in its destination arena.
- [ ] Add `map_foreach`, `map_contains`, `map_reserve`, `map_get_ptr` and `map_get_or`. Document when growth and removal invalidate pointers or iteration. Test collisions and wraparound during iteration.

## 5. Extend strings, arenas and filesystem support

### Strings

- [ ] Add `sv_concat` to [string_view.h](include/std_lib/string_view.h). Allocate the combined bytes once in the caller's arena, check the total length for overflow and append a NUL outside the view. Test empty inputs, slices and embedded NULs.
- [ ] Add `sv_to_cstr`, `sv_split_once`, `sv_chop_left`, `sv_chop_right`, `sv_chop_by_delim`, `sv_trim_left` and `sv_trim_right`. Test missing delimiters, adjacent delimiters and empty tokens.
- [ ] Add checked conversions `sv_parse_int`, `sv_parse_i64`, `sv_parse_u64` and `sv_parse_double`. Distinguish invalid input from zero, define whitespace and trailing-input rules, and leave the output unchanged on failure.

### Arenas

- [ ] Add `Arena_Mark`, `arena_mark` and `arena_restore` for temporary allocations. Define how restoration interacts with dedicated blocks and reallocations. Test nested marks and preservation of earlier allocations.
- [ ] Add `arena_used` and `arena_reserved`. Document how alignment and block headers affect each figure and verify the counts after growth, restoration and clearing.

### Filesystem and processes

- [ ] Implement the Windows backend for [fs.h](include/std_lib/fs.h). Select the backend and platform-specific tests in the build. Run shared tests on Linux and Windows for UTF-8 paths, mappings, directory traversal, links, error translation and process execution.
- [ ] Add `fs_copy_file`, `fs_move`, `fs_append_file` and `fs_write_file_atomic`. Test overwrite behavior and preservation of the original file on failed atomic writes.
- [ ] Add `fs_cwd`, `fs_absolute` and `fs_normalize`. Cover Linux roots and literal backslashes, Windows drive roots and UNC paths.
- [ ] Review moving `fs_run` to `process.h`. Define when capture finishes if descendants inherit the output pipe, and test that behavior alongside launch failures and nonzero exit codes.
