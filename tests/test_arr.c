#include "std_lib/arr.h"
#include "std_lib/fs.h"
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
    if (fs_run(TEST_ARENA, args, 2, NULL, &status, &output) != ERR_OK)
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

TEST_SUITE(push_pop, clear_and_reuse, struct_elements, evaluate_once, push_value_first, boundaries, randomized)
