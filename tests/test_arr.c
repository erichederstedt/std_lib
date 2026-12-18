#include "std_lib/arr.h"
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

TEST_SUITE(push_pop, clear_and_reuse, struct_elements, evaluate_once, push_value_first)
