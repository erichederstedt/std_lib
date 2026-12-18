#define _POSIX_C_SOURCE 200809L

#include "std_lib/fs.h"
#include "std_lib/process.h"
#include "std_lib/test.h"

#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static char *temp_dir(void)
{
    static int id;
    char *dir = arena_printf(TEST_ARENA, TEST_BUILD_DIR "\\std_lib process-%lu-%d", GetCurrentProcessId(), ++id);
    return CreateDirectoryA(dir, NULL) ? dir : NULL;
}
#else
static char *temp_dir(void)
{
    return mkdtemp(arena_strdup(TEST_ARENA, "/tmp/std_lib-process-XXXXXX"));
}
#endif

// Valgrind runs the child of posix_spawnp as a full fork, which cannot report a failed exec or chdir.
// The run then succeeds with exit code 127 instead of returning an error.
static int under_valgrind(void)
{
    const char *preload = getenv("LD_PRELOAD");
    return preload && strstr(preload, "vgpreload");
}

static int expect_not_started(Error err, int status, const char *file, unsigned line)
{
    if (err == ERR_NOT_FOUND || (under_valgrind() && err == ERR_OK && status == 127))
        return 1;
    test__report(file, line, "got error %d and status %d, want ERR_NOT_FOUND", err, status);
    return 0;
}
#define EXPECT_NOT_STARTED(_ERR_, _STATUS_) expect_not_started((_ERR_), (_STATUS_), __FILE__, __LINE__)

TEST_CASE(run)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    int status;
    String_View output;
#ifdef _WIN32
    TEST_ASSERT(fs_write_file(fs_join(TEST_ARENA, dir, "marker"), NULL, 0) == ERR_OK);
    const char *args[] = {"../process_child.exe", "å☃", "a b $x", "", "a\"b", "c\\\"d", "end slash\\"};
    TEST_ASSERT(process_run(TEST_ARENA, args, 7, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_INT(status, 127);
    TEST_EXPECT_STR(output, "a b $x||a\"b|c\\\"d|end slash\\|err");
    TEST_EXPECT(output.buffer[output.length] == 0);
    const char *large[] = {TEST_BUILD_DIR "/process_child.exe", "large"};
    TEST_ASSERT(process_run(TEST_ARENA, large, 2, NULL, &status, &output) == ERR_OK);
#else
    const char *args[] = {"sh", "-c", "printf '%s' \"$1\"; printf err >&2; exit 127", "sh", "a b $x"};
    TEST_ASSERT(process_run(TEST_ARENA, args, 5, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_INT(status, 127);
    TEST_EXPECT_STR(output, "a b $xerr");
    TEST_EXPECT(output.buffer[output.length] == 0);

    const char *pwd[] = {"/bin/pwd"};
    TEST_ASSERT(process_run(TEST_ARENA, pwd, 1, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_STR(output, arena_printf(TEST_ARENA, "%s\n", dir));
    const char *large[] = {"head", "-c", "262144", "/dev/zero"};
    TEST_ASSERT(process_run(TEST_ARENA, large, 4, NULL, &status, &output) == ERR_OK);
#endif
    TEST_EXPECT_INT(status, 0);
    TEST_EXPECT_UINT(output.length, 262144);
#ifdef _WIN32
    const char *no_capture[] = {TEST_BUILD_DIR "/process_child.exe"};
#else
    const char *no_capture[] = {"false"};
#endif
    TEST_ASSERT(process_run(NULL, no_capture, 1, NULL, &status, NULL) == ERR_OK);
    TEST_EXPECT_INT(status, 1);
    status = -1;
    TEST_ASSERT(fs_run(NULL, no_capture, 1, NULL, &status, NULL) == ERR_OK); // the old name
    TEST_EXPECT_INT(status, 1);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(run_errors)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    int status;
    String_View output;
#ifdef _WIN32
    const char *pwd[] = {"cmd.exe"};
#else
    const char *pwd[] = {"/bin/pwd"};
#endif
    const char *missing[] = {"./missing"};
    status = -1;
    Error err = process_run(TEST_ARENA, missing, 1, dir, &status, &output);
    EXPECT_NOT_STARTED(err, status);
    status = -1;
    err = process_run(NULL, missing, 1, dir, &status, NULL);
    EXPECT_NOT_STARTED(err, status);
    TEST_EXPECT_INT(process_run(NULL, pwd, 0, NULL, &status, NULL), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    status = -1;
    err = process_run(NULL, pwd, 1, dir, &status, NULL);
    EXPECT_NOT_STARTED(err, status);
    TEST_PASS();
}

// Capture ends when every process holding the output has closed it, not when the program exits.
TEST_CASE(descendants)
{
    int status = -1;
    String_View output;
#ifdef _WIN32
    const char *inherit[] = {TEST_BUILD_DIR "/process_child.exe", "spawn"};
    const char *detach[] = {TEST_BUILD_DIR "/process_child.exe", "detach"};
#else
    const char *inherit[] = {"sh", "-c", "(sleep 1; printf late) & printf early; exit 5"};
    const char *detach[] = {"sh", "-c", "sleep 5 >/dev/null 2>&1 & printf done"};
#endif
    int count = (int)(sizeof(inherit) / sizeof(*inherit));

    // A descendant that inherited the output is waited for, and its output is kept. The exit code
    // is still the program's own.
    TEST_ASSERT(process_run(TEST_ARENA, inherit, count, NULL, &status, &output) == ERR_OK);
    TEST_EXPECT_INT(status, 5);
    TEST_EXPECT_STR(output, "earlylate");

    // One that does not hold the output is not waited for, with or without capture.
    time_t start = time(NULL);
    status = -1;
    TEST_ASSERT(process_run(TEST_ARENA, detach, count, NULL, &status, &output) == ERR_OK);
    TEST_EXPECT(status == 0 && sv_eq_c(output, "done"));
    status = -1;
    TEST_ASSERT(process_run(NULL, detach, count, NULL, &status, NULL) == ERR_OK);
    TEST_EXPECT_INT(status, 0);
    TEST_EXPECTF(time(NULL) - start < 4, "waited %lld seconds for detached processes", (long long)(time(NULL) - start));
    TEST_PASS();
}

TEST_SUITE(run, run_errors, descendants)
