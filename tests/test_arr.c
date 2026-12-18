#include "std_lib/arr.h"
#include "std_lib/process.h"
#include "std_lib/test.h"

TEST_CASE(push_pop)
{
    Arr(int, 3) a = {0};
    TEST_EXPECT_UINT(arr_capacity(a), 3);
    TEST_EXPECT(arr_empty(a));
    TEST_EXPECT(arr_push(a, 10));
    TEST_EXPECT(arr_push(a, 20));
    TEST_EXPECT(arr_push(a, 30));
    TEST_EXPECT(arr_full(a));
    TEST_EXPECT(!arr_push(a, 40));
    TEST_EXPECT_UINT(a.length, 3);

    arr_get(a, 0) += 1;
    TEST_EXPECT_INT(arr_pop(a), 30);
    TEST_EXPECT(!arr_full(a));
    int value;
    TEST_ASSERT(arr_pop(a, &value));
    TEST_EXPECT_INT(value, 20);
    TEST_ASSERT(arr_pop(a, &value));
    TEST_EXPECT_INT(value, 11);
    TEST_EXPECT(!arr_pop(a, &value));
    TEST_EXPECT_INT(value, 11);
    TEST_EXPECT_UINT(a.length, 0);
    TEST_PASS();
}

TEST_CASE(clear_and_reuse)
{
    Arr(double, 1) a = {0};
    TEST_ASSERT(arr_push(a, 1.5));
    arr_clear(a);
    TEST_EXPECT(arr_empty(a));
    TEST_ASSERT(arr_push(a, 2.5));
    TEST_EXPECT_FLOAT(arr_get(a, 0), 2.5);
    TEST_EXPECT(arr_pop(a, NULL));
    TEST_EXPECT(!arr_pop(a, NULL));
    TEST_EXPECT(arr_empty(a));
    TEST_PASS();
}

TEST_CASE(struct_elements)
{
    Arr(String_View, 2) words = {0};
    TEST_ASSERT(arr_push(words, SV("first")));
    TEST_ASSERT(arr_push(words, SV("second")));
    String_View value = arr_pop(words);
    TEST_EXPECT_STR(value, "second");
    TEST_ASSERT(arr_pop(words, &value));
    TEST_EXPECT_STR(value, "first");
    TEST_PASS();
}

TEST_CASE(evaluate_once)
{
    Arr(int, 1) arrays[2] = {0};
    int i = 0, index = 0, value = 5, out[2] = {0};
    TEST_ASSERT(arr_push(arrays[i++], value++));
    TEST_EXPECT(i == 1 && value == 6);
    TEST_EXPECT(!arr_push(arrays[0], value++));
    TEST_EXPECT_INT(value, 6);
    i = 0;
    TEST_EXPECT_INT(arr_get(arrays[i++], index++), 5);
    TEST_EXPECT(i == 1 && index == 1);
    i = index = 0;
    TEST_ASSERT(arr_pop(arrays[i++], &out[index++]));
    TEST_EXPECT(i == 1 && index == 1 && out[0] == 5);
    TEST_PASS();
}

TEST_CASE(push_value_first)
{
    Arr(int, 4) a = {{10, 20}, 2};
    TEST_ASSERT(arr_push(a, arr_pop(a) + 1));
    TEST_EXPECT_UINT(a.length, 2);
    TEST_EXPECT_INT(arr_get(a, 0), 10);
    TEST_EXPECT_INT(arr_get(a, 1), 21);

    // A full array skips the value.
    Arr(int, 2) full = {{10, 20}, 2};
    TEST_EXPECT(!arr_push(full, arr_pop(full) + 1));
    TEST_EXPECT_UINT(full.length, 2);
    TEST_EXPECT_INT(arr_get(full, 1), 20);

    // A value that fills the array is evaluated but not stored.
    Arr(int, 1) b = {0};
    TEST_EXPECT(!arr_push(b, (arr_push(b, 1), 2)));
    TEST_EXPECT_UINT(b.length, 1);
    TEST_EXPECT_INT(arr_get(b, 0), 1);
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
    // Out-of-range access aborts in a child process.
    TEST_EXPECT_INT(run_child("arr_get_last"), 2);
    const char *aborts[] = {"arr_get_end", "arr_get_negative", "arr_get_cleared", "arr_pop_empty"};
    for (size_t i = 0; i < sizeof(aborts) / sizeof(*aborts); ++i)
        TEST_EXPECTF(run_child(aborts[i]) == 42, "%s should abort", aborts[i]);

    Arr(char, 1) one = {0};
    TEST_EXPECT(arr_capacity(one) == 1 && arr_empty(one) && !arr_full(one));
    TEST_EXPECT(arr_push(one, 'x') && arr_full(one) && !arr_empty(one));
    TEST_EXPECT(!arr_push(one, 'y'));
    TEST_EXPECT_INT(arr_get(one, 0), 'x');
    TEST_EXPECT_INT(arr_pop(one), 'x');
    TEST_EXPECT(arr_empty(one) && !arr_pop(one, NULL));
    TEST_PASS();
}

// Random operations checked against a plain array.
TEST_CASE(randomized)
{
    uint64_t seed = 0x5eed;
    Arr(int, 8) a = {0};
    int ref[8];
    size_t length = 0;
    for (int step = 0; step < 50000; ++step)
    {
        int value = (int)next_random(&seed);
        switch (next_random(&seed) % 5)
        {
        case 0:
        case 1:
        {
            bool ok = arr_push(a, value);
            TEST_ASSERTF(ok == (length < 8), "step %d: push", step);
            if (ok)
                ref[length++] = value;
            break;
        }
        case 2:
        {
            int out = 7;
            bool ok = arr_pop(a, &out);
            TEST_ASSERTF(ok == (length > 0), "step %d: pop", step);
            TEST_ASSERTF(out == (ok ? ref[--length] : 7), "step %d: popped value", step);
            break;
        }
        case 3:
            if (length)
            {
                size_t i = next_random(&seed) % length;
                arr_get(a, i) = value;
                ref[i] = value;
            }
            break;
        case 4:
            if (next_random(&seed) % 20 == 0)
            {
                arr_clear(a);
                length = 0;
            }
            else if (length)
                TEST_ASSERTF(arr_pop(a) == ref[--length], "step %d: pop value", step);
            break;
        }
        TEST_ASSERTF(a.length == length && arr_full(a) == (length == 8) && arr_empty(a) == (length == 0),
                     "step %d: length %zu, want %zu", step, a.length, length);
        for (size_t i = 0; i < length; ++i)
            TEST_ASSERTF(arr_get(a, i) == ref[i], "step %d: element %zu", step, i);
    }
    TEST_PASS();
}

TEST_CASE(first_last)
{
    Arr(int, 3) a = {{5, 6, 7}, 3};
    TEST_EXPECT_INT(arr_first(a), 5);
    TEST_EXPECT_INT(arr_last(a), 7);
    arr_first(a) = 1;
    arr_last(a) = 9;
    TEST_EXPECT(a.data[0] == 1 && a.data[2] == 9);
    a.length = 1;
    TEST_EXPECT(&arr_first(a) == &arr_last(a));
    TEST_EXPECT_INT(run_child("arr_first_empty"), 42);
    TEST_EXPECT_INT(run_child("arr_last_empty"), 42);
    TEST_PASS();
}

TEST_CASE(insert)
{
    Arr(int, 5) a = {{2, 4}, 2};
    TEST_ASSERT(arr_insert(a, 0, 1));
    TEST_ASSERT(arr_insert(a, 2, 3));
    TEST_ASSERT(arr_insert(a, a.length, 5));
    TEST_EXPECT(a.length == 5 && a.data[0] == 1 && a.data[1] == 2 && a.data[2] == 3 && a.data[3] == 4 && a.data[4] == 5);

    // A full array skips the value.
    int evaluated = 0;
    TEST_EXPECT(!arr_insert(a, 0, ++evaluated));
    TEST_EXPECT_INT(evaluated, 0);
    TEST_EXPECT_UINT(a.length, 5);

    // The value is read before elements move.
    Arr(int, 3) b = {{7, 8}, 2};
    TEST_ASSERT(arr_insert(b, 0, arr_last(b)));
    TEST_EXPECT(b.data[0] == 8 && b.data[1] == 7 && b.data[2] == 8);
    TEST_EXPECT_INT(run_child("arr_insert_past_end"), 42);
    TEST_PASS();
}

TEST_CASE(removal)
{
    Arr(int, 5) a = {{1, 2, 3, 4, 5}, 5};
    TEST_EXPECT_INT(arr_remove(a, 0), 1);
    TEST_EXPECT_INT(arr_remove(a, 1), 3);
    TEST_EXPECT_INT(arr_remove(a, a.length - 1), 5);
    TEST_EXPECT(a.length == 2 && a.data[0] == 2 && a.data[1] == 4);
    TEST_EXPECT_INT(run_child("arr_remove_end"), 42);

    // Swap removal moves the last element into the hole.
    Arr(int, 4) b = {{1, 2, 3, 4}, 4};
    TEST_EXPECT_INT(arr_swap_remove(b, 1), 2);
    TEST_EXPECT(b.length == 3 && b.data[0] == 1 && b.data[1] == 4 && b.data[2] == 3);
    TEST_EXPECT_INT(arr_swap_remove(b, 2), 3);
    TEST_EXPECT(b.length == 2 && b.data[1] == 4);
    TEST_EXPECT_INT(arr_swap_remove(b, 0), 1);
    TEST_EXPECT_INT(arr_swap_remove(b, 0), 4);
    TEST_EXPECT(arr_empty(b));
    TEST_EXPECT_INT(run_child("arr_swap_remove_end"), 42);
    TEST_PASS();
}

TEST_CASE(append)
{
    Arr(int, 6) a = {0};
    int more[] = {1, 2, 3};
    TEST_ASSERT(arr_append(a, more, 3));
    TEST_ASSERT(arr_append(a, NULL, 0));
    // From the array's own storage.
    TEST_ASSERT(arr_append(a, a.data + 1, 2));
    TEST_EXPECT(a.length == 5 && a.data[3] == 2 && a.data[4] == 3);

    // Too many appends nothing; an exact fit fills the array.
    TEST_EXPECT(!arr_append(a, more, 2));
    TEST_EXPECT_UINT(a.length, 5);
    TEST_ASSERT(arr_append(a, a.data, 1));
    TEST_EXPECT(arr_full(a) && a.data[5] == 1);
    TEST_EXPECT(!arr_append(a, more, 1));
    TEST_EXPECT(arr_append(a, more, 0));
    TEST_PASS();
}

static int compare_int(int a, int b)
{
    return (a > b) - (a < b);
}

static int same_parity(int a, int b)
{
    return (a & 1) == (b & 1);
}

TEST_CASE(reverse)
{
    Arr(int, 5) a = {0};
    arr_reverse(a);
    TEST_EXPECT(arr_empty(a));
    TEST_ASSERT(arr_push(a, 1));
    arr_reverse(a);
    TEST_EXPECT_INT(arr_get(a, 0), 1);
    TEST_ASSERT(arr_push(a, 2) && arr_push(a, 3) && arr_push(a, 4));
    arr_reverse(a);
    TEST_EXPECT(a.data[0] == 4 && a.data[1] == 3 && a.data[2] == 2 && a.data[3] == 1);
    TEST_ASSERT(arr_push(a, 0));
    arr_reverse(a);
    TEST_EXPECT(a.data[0] == 0 && a.data[2] == 2 && a.data[4] == 4);
    TEST_PASS();
}

TEST_CASE(sort)
{
    Arr(int, 64) a = {0};
    arr_sort(a, compare_int);
    TEST_ASSERT(arr_push(a, 5));
    arr_sort(a, compare_int);
    TEST_EXPECT_INT(arr_get(a, 0), 5);

    // Random values with duplicates come out ordered, with the same elements.
    uint64_t seed = 0x50f7;
    int counts[16] = {0};
    arr_clear(a);
    while (!arr_full(a))
    {
        int value = (int)(next_random(&seed) % 16) - 8;
        counts[value + 8]++;
        TEST_ASSERT(arr_push(a, value));
    }
    arr_sort(a, compare_int);
    for (size_t i = 0; i < a.length; ++i)
    {
        if (i)
            TEST_ASSERTF(a.data[i - 1] <= a.data[i], "unordered at %zu", i);
        counts[a.data[i] + 8]--;
    }
    for (int i = 0; i < 16; ++i)
        TEST_EXPECTF(counts[i] == 0, "count of %d changed", i - 8);

    // Views sort by content with sv_compare.
    Arr(String_View, 4) words = {{SV("pear"), SV("apple"), SV("fig"), SV("apple")}, 4};
    arr_sort(words, sv_compare);
    TEST_EXPECT_STR(words.data[0], "apple");
    TEST_EXPECT_STR(words.data[1], "apple");
    TEST_EXPECT_STR(words.data[2], "fig");
    TEST_EXPECT_STR(words.data[3], "pear");
    TEST_PASS();
}

TEST_CASE(membership)
{
    Arr(int, 4) a = {{3, 8, 5, 8}, 4};
    TEST_EXPECT_INT(arr_index_of(a, 8, NULL), 1); // the first match
    TEST_EXPECT_INT(arr_index_of(a, 7, NULL), -1);
    TEST_EXPECT(arr_contains(a, 5, NULL) && !arr_contains(a, 4, NULL));
    TEST_EXPECT_INT(arr_index_of(a, 10, same_parity), 1);
    a.length = 0;
    TEST_EXPECT(!arr_contains(a, 3, NULL));

    // Equal content in a different buffer needs sv_eq.
    char buffer[] = "fig";
    Arr(String_View, 2) words = {{SV("pear"), SV("fig")}, 2};
    TEST_EXPECT_INT(arr_index_of(words, string_view_s(buffer), sv_eq), 1);
    TEST_EXPECT(!arr_contains(words, SV("figs"), sv_eq));
    TEST_PASS();
}

#if TEST_STRUCTURAL_TYPING
// Spells out its own Arr(int, 4), which structural typing makes the caller's type.
static int push_squares(Arr(int, 4) *a, int count)
{
    int pushed = 0;
    for (int i = 1; i <= count; ++i)
        pushed += arr_push(*a, i * i);
    return pushed;
}

#endif

TEST_CASE(through_pointer)
{
#if !TEST_STRUCTURAL_TYPING
    TEST_SKIP("needs structural typing");
#else
    Arr(int, 4) a = {{7}, 1};
    TEST_EXPECT_INT(push_squares(&a, 5), 3);
    TEST_EXPECT_UINT(a.length, 4);
    TEST_EXPECT_INT(arr_get(a, 0), 7);
    TEST_EXPECT_INT(arr_get(a, 3), 9);
    TEST_PASS();
#endif
}

TEST_SUITE(push_pop, clear_and_reuse, struct_elements, evaluate_once, push_value_first, boundaries, randomized,
           first_last, insert, removal, append, reverse, sort, membership, through_pointer)
