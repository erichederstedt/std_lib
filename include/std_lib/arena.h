/*
Allocate related data in one arena and free it all at once.

    Arena arena = {0};
    char *name = arena_strdup(&arena, "Ada");
    char *greeting = arena_printf(&arena, "Hello, %s!", name);
    puts(greeting);
    arena_free(&arena); // frees both strings
*/

#ifndef ARENA_H
#define ARENA_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef struct Arena_Block Arena_Block;

/*
Allocations come from blocks of `block_size` bytes (64 KiB if 0). An allocation bigger than a quarter of a block
gets a block of its own, so that `arena_realloc` can grow it in place (big buffers, growing arrays) instead of
copying. Memory is returned zeroed (`arena_alloc_raw` skips that) and aligned to 16 bytes.

A zero `Arena` is ready to use. Allocation failures and size overflows abort.
*/
typedef struct Arena
{
    Arena_Block *current; // the block small allocations come from
    Arena_Block *first;   // all blocks, linked through `next`
    size_t block_size;
    size_t total; // bytes requested from the system
} Arena;

void *arena_alloc(Arena *arena, size_t size);
void *arena_alloc_raw(Arena *arena, size_t size);

// Grows (or shrinks) an allocation, keeping its contents. `old` may be NULL. New bytes are zeroed.
void *arena_realloc(Arena *arena, void *old, size_t old_size, size_t new_size);

void *arena_copy(Arena *arena, const void *data, size_t size);
char *arena_strndup(Arena *arena, const char *s, size_t length); // NUL-terminated copy
char *arena_strdup(Arena *arena, const char *s);
char *arena_printf(Arena *arena, const char *format, ...);

// Frees everything but the first block, which is kept for reuse.
void arena_clear(Arena *arena);
// Frees everything.
void arena_free(Arena *arena);

size_t arena__add(size_t a, size_t b);
size_t arena__array_size(size_t count, size_t elem_size);

#define ARENA_NEW(arena, T) ((T *)arena_alloc((arena), sizeof(T)))
#define ARENA_ARRAY(arena, T, n) ((T *)arena_alloc((arena), arena__array_size((n), sizeof(T))))

/*
Makes room for at least `needed` elements of `elem_size` bytes in `*data`, which holds `*cap`
elements (`*data` may be NULL when `*cap` is 0). Growth at least doubles the capacity, keeps the
contents and zeroes the new elements. A size overflow aborts. DArr (darr.h) builds on this.
*/
void arena_grow(Arena *arena, void **data, size_t *cap, size_t needed, size_t elem_size);
// For DArr, leave the original buffer and capacity unchanged on size overflow.
void *arena__try_grow(Arena *arena, void *data, size_t *cap, size_t needed, size_t elem_size);

#endif // ARENA_H
