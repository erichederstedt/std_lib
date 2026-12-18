#include "std_lib/darr.h"
#include "std_lib/process.h"
#include "std_lib/slice.h"
#include "std_lib/test.h"

// Slices from different sources are distinct anonymous structs, so these tests need structural typing.
#if TEST_STRUCTURAL_TYPING

static int sum(Slice(int) s)
{
    int total = 0;
    for (size_t i = 0; i < s.length; ++i)
        total += s.data[i];
    return total;
}

static void fill(Slice(int) s, int value)
{
    for (size_t i = 0; i < s.length; ++i)
        s.data[i] = value;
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

#define NEEDS_STRUCTURAL_TYPING()
#else
#define NEEDS_STRUCTURAL_TYPING() TEST_SKIP("needs structural typing")
#endif

TEST_CASE(sources)
{
    NEEDS_STRUCTURAL_TYPING();
#if TEST_STRUCTURAL_TYPING
    int c[] = {1, 2, 3};
    Arr(int, 8) a = {{10, 20}, 2};
    DArr(int) d = darr(TEST_ARENA);
    for (int i = 0; i < 5; ++i)
        TEST_ASSERT(darr_push(d, 100));

    // One function takes all three.
    TEST_EXPECT_INT(sum(slice_array(c)), 6);
    TEST_EXPECT_INT(sum(slice_of(a)), 30);
    TEST_EXPECT_INT(sum(slice_of(d)), 500);
    TEST_EXPECT_INT(sum(slice(c + 1, 2)), 5);

    Slice(int) from_array = slice_array(c);
    Slice(int) from_arr = slice_of(a);
    Slice(int) from_darr = slice_of(d);
    TEST_EXPECT(from_array.data == c && from_array.length == 3);
    TEST_EXPECT(from_arr.data == a.data && from_arr.length == 2);
    TEST_EXPECT(from_darr.data == d.data && from_darr.length == 5);

    // Const sources give read-only slices.
    const double weights[] = {0.5, 1.5};
    Slice(const double) w = slice_array(weights);
    TEST_EXPECT_FLOAT(w.data[1], 1.5);
#endif
    TEST_PASS();
}

TEST_CASE(subranges)
{
    NEEDS_STRUCTURAL_TYPING();
#if TEST_STRUCTURAL_TYPING
    int c[] = {1, 2, 3, 4, 5};
    Slice(int) all = slice_array(c);
    Slice(int) middle = slice_sub(all, 1, 4);
    TEST_EXPECT(middle.data == c + 1 && middle.length == 3);
    TEST_EXPECT_INT(sum(middle), 9);
    TEST_EXPECT_INT(sum(slice_sub(middle, 1, 3)), 7);
    TEST_EXPECT_INT(sum(slice_sub(all, 0, 5)), 15);

    // Subranges of each source, including at both ends.
    Arr(int, 4) a = {{1, 2, 3}, 3};
    DArr(int) d = darr(TEST_ARENA);
    TEST_ASSERT(darr_push(d, 7) && darr_push(d, 8) && darr_push(d, 9));
    TEST_EXPECT_INT(sum(slice_sub(slice_of(a), 2, 3)), 3);
    TEST_EXPECT_INT(sum(slice_sub(slice_of(d), 0, 1)), 7);
    TEST_EXPECT_INT(slice_get(middle, 2), 4);

    // Out-of-range subranges and indexes abort.
    TEST_EXPECT_INT(run_child("slice_sub_end"), 0);
    TEST_EXPECT_INT(run_child("slice_get_last"), 3);
    const char *aborts[] = {"slice_sub_reversed", "slice_sub_past_end", "slice_get_end"};
    for (size_t i = 0; i < sizeof(aborts) / sizeof(*aborts); ++i)
        TEST_EXPECTF(run_child(aborts[i]) == 42, "%s should abort", aborts[i]);
#endif
    TEST_PASS();
}

TEST_CASE(empty)
{
    NEEDS_STRUCTURAL_TYPING();
#if TEST_STRUCTURAL_TYPING
    Slice(int) none = {0};
    TEST_EXPECT(slice_empty(none) && sum(none) == 0);
    Slice(int) none_sub = slice_sub(none, 0, 0);
    TEST_EXPECT(!none_sub.data && none_sub.length == 0);

    DArr(int) d = darr(TEST_ARENA);
    Slice(int) from_darr = slice_of(d);
    TEST_EXPECT(!from_darr.data && slice_empty(from_darr));
    Arr(int, 2) a = {0};
    TEST_EXPECT(slice_empty(slice_of(a)));

    int c[] = {1, 2};
    Slice(int) end = slice_sub(slice_array(c), 2, 2);
    TEST_EXPECT(end.data == c + 2 && slice_empty(end));
#endif
    TEST_PASS();
}

TEST_CASE(shared_storage)
{
    NEEDS_STRUCTURAL_TYPING();
#if TEST_STRUCTURAL_TYPING
    int c[] = {1, 2, 3, 4};
    fill(slice_sub(slice_array(c), 1, 3), 0);
    TEST_EXPECT(c[0] == 1 && c[1] == 0 && c[2] == 0 && c[3] == 4);

    Arr(int, 4) a = {{1, 2}, 2};
    fill(slice_of(a), 9);
    TEST_EXPECT(arr_get(a, 0) == 9 && arr_get(a, 1) == 9);

    DArr(int) d = darr(TEST_ARENA);
    TEST_ASSERT(darr_push(d, 1) && darr_push(d, 2));
    Slice(int) s = slice_of(d);
    slice_get(s, 1) = 5;
    TEST_EXPECT_INT(darr_get(d, 1), 5);

    // A slice keeps the length it was made with.
    TEST_ASSERT(darr_reserve(d, d.cap + 1));
    TEST_ASSERT(darr_push(d, 3));
    TEST_EXPECT_UINT(slice_of(d).length, 3);
    TEST_EXPECT_UINT(s.length, 2);
#endif
    TEST_PASS();
}

#if TEST_STRUCTURAL_TYPING
// Moves the slice past its first element, which the caller sees.
static int pop_front(Slice(int) *s)
{
    int first = s->data[0];
    s->data++;
    s->length--;
    return first;
}

#endif

TEST_CASE(through_pointer)
{
    NEEDS_STRUCTURAL_TYPING();
#if TEST_STRUCTURAL_TYPING
    Arr(int, 4) a = {{1, 2, 3}, 3};
    __typeof__(slice_of(a)) s = slice_of(a); // the macro's own struct, not this file's Slice(int)
    TEST_EXPECT_INT(pop_front(&s), 1);
    TEST_EXPECT(s.data == a.data + 1 && s.length == 2);
    TEST_EXPECT_INT(sum(s), 5);
#endif
    TEST_PASS();
}

TEST_SUITE(sources, subranges, empty, shared_storage, through_pointer)
