#include "std_lib/darr.h"
#include "std_lib/process.h"
#include "std_lib/test.h"

TEST_CASE(growth)
{
    DArr(int) a = darr(TEST_ARENA);
    TEST_EXPECT(darr_empty(a) && darr_full(a));
    TEST_EXPECT(!a.data && darr_capacity(a) == 0);
    for (int i = 0; i < 20000; ++i)
        TEST_ASSERT(darr_push(a, i));
    TEST_EXPECT_UINT(a.length, 20000);
    TEST_EXPECT(darr_capacity(a) >= a.length);
    darr_get(a, 0) = -1;
    for (int i = 19999; i > 0; --i)
        TEST_ASSERT(darr_pop(a) == i);

    int value;
    TEST_ASSERT(darr_pop(a, &value));
    TEST_EXPECT_INT(value, -1);
    TEST_EXPECT(!darr_pop(a, &value));
    TEST_EXPECT_INT(value, -1);
    TEST_EXPECT(darr_empty(a));
    TEST_PASS();
}

TEST_CASE(reserve_and_reuse)
{
    DArr(double) a = darr(TEST_ARENA);
    TEST_ASSERT(darr_reserve(a, 50));
    TEST_EXPECT(darr_empty(a));
    TEST_EXPECT(!darr_full(a));
    size_t cap = darr_capacity(a);
    TEST_ASSERT(cap >= 50);
    double *data = a.data;
    TEST_ASSERT(darr_push(a, 1.5));
    TEST_ASSERT(darr_reserve(a, 4));
    TEST_EXPECT_UINT(a.length, 1);
    TEST_EXPECT_FLOAT(darr_get(a, 0), 1.5);
    darr_clear(a);
    TEST_EXPECT(darr_empty(a));
    TEST_EXPECT_UINT(darr_capacity(a), cap);
    TEST_ASSERT(darr_push(a, 2.5));
    TEST_EXPECT(a.data == data);
    TEST_EXPECT_FLOAT(darr_get(a, 0), 2.5);
    TEST_EXPECT(darr_pop(a, NULL));
    TEST_EXPECT(!darr_pop(a, NULL));
    TEST_PASS();
}

TEST_CASE(push_from_self)
{
    TEST_ARENA->block_size = 128;
    DArr(String_View) words = darr(TEST_ARENA);
    TEST_ASSERT(darr_push(words, SV("first")));
    while (!darr_full(words))
        TEST_ASSERT(darr_push(words, SV("other")));
    size_t old_cap = words.cap;
    String_View *first = &darr_get(words, 0);
    TEST_ASSERT(darr_push(words, *first));
    TEST_EXPECT(words.cap > old_cap);
    String_View last = darr_pop(words);
    TEST_EXPECT_STR(last, "first");
    TEST_EXPECT_STR(darr_get(words, 0), "first");
    TEST_PASS();
}

TEST_CASE(reserve_failure)
{
    DArr(int) a = {0};
    TEST_EXPECT(!darr_push(a, 1));
    TEST_EXPECT(!a.data && !a.length && !a.cap);
    a.arena = TEST_ARENA;
    TEST_ASSERT(darr_push(a, 42));
    int *data = a.data;
    size_t cap = a.cap;
    TEST_EXPECT(!darr_reserve(a, SIZE_MAX));
    TEST_EXPECT(!darr_reserve(a, PTRDIFF_MAX / sizeof(int) + 1));
    TEST_EXPECT(a.data == data && a.cap == cap && a.length == 1);
    TEST_EXPECT_INT(darr_get(a, 0), 42);
    TEST_PASS();
}

TEST_CASE(evaluate_once)
{
    DArr(int) arrays[2] = {darr(TEST_ARENA)};
    size_t index = 0, needed = 1;
    TEST_ASSERT(darr_reserve(arrays[index++], needed++));
    TEST_ASSERT(index == 1 && needed == 2);
    index = 0;
    int value = 5;
    TEST_ASSERT(darr_push(arrays[index++], value++));
    TEST_ASSERT(index == 1 && value == 6);
    index = 0;
    TEST_EXPECT(!darr_full(arrays[index++]));
    TEST_EXPECT_UINT(index, 1);
    TEST_EXPECT_INT(darr_pop(arrays[0]), 5);
    TEST_PASS();
}

static int run_child(const char *name)
{
    const char *args[] = {TEST_BUILD_DIR "/container_child", name};
    int status = -1;
    String_View output;
    if (process_run(TEST_ARENA, args, 2, NULL, &status, &output) != ERR_OK)
        return -1;
    return status;
}

// A reproducible pseudo-random sequence.
static uint32_t next_random(uint64_t *state)
{
    *state = *state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (uint32_t)(*state >> 33);
}

TEST_CASE(boundaries)
{
    // Out-of-range access aborts in a child process, even within reserved capacity.
    TEST_EXPECT_INT(run_child("darr_get_last"), 4);
    const char *aborts[] = {"darr_get_end", "darr_get_reserved", "darr_get_unallocated", "darr_pop_empty",
                            "darr_pop_unallocated"};
    for (size_t i = 0; i < sizeof(aborts) / sizeof(*aborts); ++i)
        TEST_EXPECTF(run_child(aborts[i]) == 42, "%s should abort", aborts[i]);

    // Reserving what is already there changes nothing, and the full flag tracks capacity exactly.
    DArr(int) a = darr(TEST_ARENA);
    TEST_ASSERT(darr_reserve(a, 0));
    TEST_EXPECT(!a.data && a.cap == 0);
    TEST_ASSERT(darr_reserve(a, 3));
    size_t cap = a.cap;
    int *data = a.data;
    TEST_ASSERT(darr_reserve(a, cap));
    TEST_EXPECT(a.data == data && a.cap == cap);
    for (size_t i = 0; i < cap; ++i)
    {
        TEST_EXPECT(!darr_full(a));
        TEST_ASSERT(darr_push(a, (int)i));
    }
    TEST_EXPECT(darr_full(a) && a.data == data);
    TEST_ASSERT(darr_push(a, -1));
    TEST_EXPECT(a.cap > cap && a.length == cap + 1);
    TEST_PASS();
}

// Random operations checked against a plain array, with small blocks so growth moves the data.
TEST_CASE(randomized)
{
    enum { LIMIT = 3000 };
    static int ref[LIMIT];
    size_t length = 0;
    uint64_t seed = 0xda77;
    TEST_ARENA->block_size = 512;
    DArr(int) a = darr(TEST_ARENA);
    for (int step = 0; step < 60000; ++step)
    {
        int value = (int)next_random(&seed);
        uint32_t op = next_random(&seed) % 8;
        size_t cap = a.cap;
        int *data = a.data;
        if (op < 4 && length < LIMIT)
        {
            TEST_ASSERTF(darr_push(a, value), "step %d: push", step);
            ref[length++] = value;
        }
        else if (op == 4)
        {
            int out = 7;
            bool ok = darr_pop(a, &out);
            TEST_ASSERTF(ok == (length > 0), "step %d: pop", step);
            TEST_ASSERTF(out == (ok ? ref[--length] : 7), "step %d: popped value", step);
        }
        else if (op == 5 && length)
        {
            size_t i = next_random(&seed) % length;
            darr_get(a, i) = value;
            ref[i] = value;
        }
        else if (op == 6)
        {
            size_t n = next_random(&seed) % (2 * length + 16);
            TEST_ASSERT(darr_reserve(a, n));
            TEST_ASSERTF(a.cap >= n && (n > cap || (a.cap == cap && a.data == data)), "step %d: reserve", step);
        }
        else if (op == 7 && next_random(&seed) % 100 == 0)
        {
            darr_clear(a);
            length = 0;
            TEST_ASSERT(a.cap == cap && a.data == data);
        }
        TEST_ASSERTF(a.length == length && a.cap >= length && darr_full(a) == (length == a.cap),
                     "step %d: length %zu, want %zu", step, a.length, length);
        if (step % 500 == 0 || a.data != data)
        {
            for (size_t i = 0; i < length; ++i)
                TEST_ASSERTF(darr_get(a, i) == ref[i], "step %d: element %zu", step, i);
        }
    }
    TEST_PASS();
}

static int darr_equals(const int *data, size_t length, const int *want, size_t want_length)
{
    return length == want_length && (!length || memcmp(data, want, length * sizeof(*data)) == 0);
}
#define EXPECT_ELEMENTS(_A_, ...)                                                                           \
    do                                                                                                    \
    {                                                                                                     \
        static const int want__[] = {__VA_ARGS__};                                                        \
        TEST_EXPECTF(darr_equals((_A_).data, (_A_).length, want__, sizeof(want__) / sizeof(*want__)),     \
                     "%s has the wrong elements", #_A_);                                                  \
    } while (0)

TEST_CASE(edit)
{
    DArr(int) a = darr(TEST_ARENA);
    TEST_ASSERT(darr_insert(a, 0, 2));
    TEST_ASSERT(darr_insert(a, 0, 1));
    TEST_ASSERT(darr_insert(a, a.length, 4));
    TEST_ASSERT(darr_insert(a, 2, 3));
    EXPECT_ELEMENTS(a, 1, 2, 3, 4);
    TEST_EXPECT(darr_first(a) == 1 && darr_last(a) == 4);
    darr_last(a) = 5;

    TEST_EXPECT_INT(darr_remove(a, 1), 2);
    EXPECT_ELEMENTS(a, 1, 3, 5);
    TEST_EXPECT_INT(darr_swap_remove(a, 0), 1);
    EXPECT_ELEMENTS(a, 5, 3);

    TEST_EXPECT_INT(run_child("darr_last_empty"), 42);
    TEST_EXPECT_INT(run_child("darr_insert_past_end"), 42);
    TEST_EXPECT_INT(run_child("darr_remove_end"), 42);
    TEST_PASS();
}

TEST_CASE(insert_from_self)
{
    // Growth moves the data, so the value must be read first.
    TEST_ARENA->block_size = 128;
    DArr(int) a = darr(TEST_ARENA);
    for (int i = 0; i < 8; ++i)
        TEST_ASSERT(darr_push(a, i));
    while (!darr_full(a))
        TEST_ASSERT(darr_push(a, -1));
    arena_alloc(TEST_ARENA, 1); // so the array cannot grow in place
    int *data = a.data;
    TEST_ASSERT(darr_insert(a, 0, darr_get(a, 7)));
    TEST_EXPECT(a.data != data);
    TEST_EXPECT(darr_get(a, 0) == 7 && darr_get(a, 1) == 0 && darr_get(a, 8) == 7);
    TEST_PASS();
}

TEST_CASE(append)
{
    TEST_ARENA->block_size = 128;
    DArr(int) a = darr(TEST_ARENA);
    int more[] = {1, 2, 3};
    TEST_ASSERT(darr_append(a, more, 3));
    TEST_ASSERT(darr_append(a, NULL, 0));
    EXPECT_ELEMENTS(a, 1, 2, 3);

    // Appending the whole array to itself, with growth moving the storage.
    while (!darr_full(a))
        TEST_ASSERT(darr_push(a, 4));
    arena_alloc(TEST_ARENA, 1); // so the array cannot grow in place
    size_t length = a.length;
    int *data = a.data;
    TEST_ASSERT(darr_append(a, a.data, a.length));
    TEST_EXPECT(a.data != data && a.length == 2 * length);
    int ok = 1;
    for (size_t i = 0; i < length; ++i)
        ok &= darr_get(a, i) == darr_get(a, i + length);
    TEST_EXPECT(ok);

    // Part of the array, without growth.
    TEST_ASSERT(darr_reserve(a, a.length + 2));
    TEST_ASSERT(darr_append(a, a.data + 1, 2));
    TEST_EXPECT(darr_get(a, a.length - 2) == 2 && darr_get(a, a.length - 1) == 3);

    // Oversized appends fail and change nothing.
    length = a.length;
    TEST_EXPECT(!darr_append(a, more, SIZE_MAX));
    TEST_EXPECT_UINT(a.length, length);
    DArr(int) no_arena = {0};
    TEST_EXPECT(!darr_append(no_arena, more, 1));
    TEST_PASS();
}

static int compare_int(int a, int b)
{
    return (a > b) - (a < b);
}

TEST_CASE(reverse_sort_find)
{
    DArr(int) a = darr(TEST_ARENA);
    darr_reverse(a);
    darr_sort(a, compare_int);
    TEST_EXPECT(!darr_contains(a, 1, NULL));

    uint64_t seed = 0xab;
    for (int i = 0; i < 5000; ++i)
        TEST_ASSERT(darr_push(a, (int)(next_random(&seed) % 1000)));
    darr_sort(a, compare_int);
    int ordered = 1;
    for (size_t i = 1; i < a.length; ++i)
        ordered &= darr_get(a, i - 1) <= darr_get(a, i);
    TEST_EXPECT(ordered);
    int first = darr_first(a), last = darr_last(a);
    darr_reverse(a);
    TEST_EXPECT(darr_first(a) == last && darr_last(a) == first);

    darr_clear(a);
    TEST_ASSERT(darr_push(a, 4) && darr_push(a, 2) && darr_push(a, 9));
    TEST_EXPECT_INT(darr_index_of(a, 9, NULL), 2);
    TEST_EXPECT(darr_contains(a, 2, NULL) && !darr_contains(a, 3, NULL));

    DArr(String_View) words = darr(TEST_ARENA);
    TEST_ASSERT(darr_push(words, SV("b")) && darr_push(words, SV("a")));
    darr_sort(words, sv_compare);
    TEST_EXPECT_STR(darr_first(words), "a");
    TEST_EXPECT(darr_contains(words, SV("b"), sv_eq));
    TEST_PASS();
}

TEST_CASE(resize)
{
    DArr(int) a = darr(TEST_ARENA);
    TEST_ASSERT(darr_resize(a, 4));
    EXPECT_ELEMENTS(a, 0, 0, 0, 0);

    // Elements exposed again after a pop are zeroed too.
    darr_get(a, 1) = 7;
    darr_get(a, 3) = 9;
    TEST_EXPECT_INT(darr_pop(a), 9);
    TEST_ASSERT(darr_resize(a, 6));
    EXPECT_ELEMENTS(a, 0, 7, 0, 0, 0, 0);

    // Shrinking keeps the storage.
    size_t cap = a.cap;
    int *data = a.data;
    TEST_ASSERT(darr_resize(a, 2));
    EXPECT_ELEMENTS(a, 0, 7);
    TEST_EXPECT(a.cap == cap && a.data == data);
    TEST_ASSERT(darr_resize(a, 0));
    TEST_EXPECT(darr_empty(a));

    // A failed resize changes nothing.
    TEST_ASSERT(darr_resize(a, 3));
    TEST_EXPECT(!darr_resize(a, SIZE_MAX));
    TEST_EXPECT(a.length == 3 && a.cap == cap && a.data == data);
    DArr(int) no_arena = {0};
    TEST_EXPECT(!darr_resize(no_arena, 1));
    TEST_EXPECT(darr_resize(no_arena, 0) && darr_empty(no_arena));
    TEST_PASS();
}

TEST_CASE(clone)
{
    DArr(int) a = darr(TEST_ARENA);
    for (int i = 0; i < 100; ++i)
        TEST_ASSERT(darr_push(a, i));
    size_t source_total = TEST_ARENA->total;

    Arena other = {0};
    __typeof__(a) copy = darr_clone(a, &other);
    TEST_EXPECT(copy.arena == &other && copy.length == 100 && copy.cap >= 100);
    TEST_EXPECT(copy.data != a.data && memcmp(copy.data, a.data, 100 * sizeof(int)) == 0);
    TEST_EXPECT(other.total >= 100 * sizeof(int));
    TEST_EXPECT_UINT(TEST_ARENA->total, source_total);

    // The two arrays change independently, and the copy grows in its own arena.
    darr_get(copy, 0) = -1;
    darr_get(a, 1) = -2;
    TEST_ASSERT(darr_push(copy, 100));
    TEST_EXPECT(darr_get(a, 0) == 0 && darr_get(copy, 1) == 1 && a.length == 100 && copy.length == 101);
    TEST_EXPECT_UINT(TEST_ARENA->total, source_total);

    // Freeing the destination leaves the source intact.
    arena_free(&other);
    TEST_EXPECT(darr_get(a, 99) == 99);

    DArr(int) empty = darr(TEST_ARENA);
    __typeof__(empty) empty_copy = darr_clone(empty, TEST_ARENA);
    TEST_EXPECT(!empty_copy.data && empty_copy.length == 0 && empty_copy.arena == TEST_ARENA);
    TEST_PASS();
}

#if TEST_STRUCTURAL_TYPING
// Spells out its own DArr(int), which structural typing makes the caller's type.
static bool push_range(DArr(int) *a, int count)
{
    for (int i = 0; i < count; ++i)
        if (!darr_push(*a, i))
            return false;
    return true;
}

#endif

TEST_CASE(through_pointer)
{
#if !TEST_STRUCTURAL_TYPING
    TEST_SKIP("needs structural typing");
#else
    DArr(int) a = darr(TEST_ARENA);
    TEST_ASSERT(darr_push(a, -1));
    TEST_ASSERT(push_range(&a, 1000)); // grows, so the caller must see the new data and capacity
    TEST_EXPECT(darr_capacity(a) >= 1001);
    TEST_EXPECT_UINT(a.length, 1001);
    TEST_EXPECT_INT(darr_get(a, 0), -1);
    TEST_EXPECT_INT(darr_get(a, 1000), 999);
    TEST_PASS();
#endif
}

TEST_SUITE(growth, reserve_and_reuse, push_from_self, reserve_failure, evaluate_once, boundaries, randomized, edit,
           insert_from_self, append, reverse_sort_find, resize, clone, through_pointer)
