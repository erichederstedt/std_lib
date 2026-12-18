#include "std_lib/darr.h"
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

TEST_SUITE(growth, reserve_and_reuse, push_from_self, reserve_failure, evaluate_once)
