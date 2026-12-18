#define _POSIX_C_SOURCE 200809L

#include "std_lib/fs.h"
#include "std_lib/test.h"

#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static char *temp_dir(void)
{
    static int id;
    char *dir = arena_printf(TEST_ARENA, TEST_BUILD_DIR "\\std_lib fs-%lu-%d", GetCurrentProcessId(), ++id);
    return CreateDirectoryA(dir, NULL) ? dir : NULL;
}

static int make_link(const char *root, const char *target, const char *link)
{
    // Junctions work without the privilege required to create symbolic links.
    const char *args[] = {"cmd.exe", "/d", "/c", "mklink", "/J", "dir\\link", "target"};
    int status;
    String_View output;
    return fs_run(TEST_ARENA, args, 7, root, &status, &output) == ERR_OK && status == 0;
}
#else
#include <signal.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

static char *temp_dir(void)
{
    return mkdtemp(arena_strdup(TEST_ARENA, "/tmp/std_lib-fs-XXXXXX"));
}

static int make_link(const char *root, const char *target, const char *link)
{
    return symlink(target, link) == 0;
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

TEST_CASE(paths)
{
#ifdef _WIN32
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "b")), "a\\b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a\\", "b")), "a\\b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "D:/b")), "D:/b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "\\\\host\\share")), "\\\\host\\share");
    TEST_EXPECT_STR(fs_dir(SV("C:\\file")), "C:\\");
    TEST_EXPECT_STR(fs_dir(SV("C:/")), "C:/");
    TEST_EXPECT_STR(fs_dir(SV("\\\\host\\share")), "\\\\host\\share");
    TEST_EXPECT_STR(fs_dir(SV("\\\\host\\share\\file")), "\\\\host\\share");
    TEST_EXPECT_STR(fs_base(SV("a/b\\c")), "c");
#else
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "b")), "a/b");
    TEST_EXPECT_STR(fs_base(SV("a/b\\c")), "b\\c");
#endif
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a/", "b")), "a/b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "/b")), "/b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "", "b")), "b");
    TEST_EXPECT_STR(string_view_s(fs_join(TEST_ARENA, "a", "")), "a");
    TEST_EXPECT_STR(fs_dir(SV("name")), "");
    TEST_EXPECT_STR(fs_dir(SV("/name")), "/");
    TEST_EXPECT_STR(fs_dir(SV("/a/b")), "/a");
    TEST_EXPECT_STR(fs_base(SV("a/")), "");
    TEST_EXPECT_STR(fs_ext(SV("a.b/.profile")), "");
    TEST_EXPECT_STR(fs_stem(SV("a.b/.profile")), ".profile");
    TEST_EXPECT_STR(fs_ext(SV("..")), "");
    String_View path = sv_slice(SV("a/b.tar.gz.extra"), 0, 10);
    TEST_EXPECT_STR(fs_stem(path), "b.tar");
    TEST_EXPECT_STR(fs_ext(path), ".gz");
    TEST_PASS();
}

TEST_CASE(file_io)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *file = fs_join(TEST_ARENA, dir, "å ☃.bin");
    uint8_t *data;
    const uint8_t *mapping;
    size_t size;
    TEST_EXPECT_INT(fs_read_file(TEST_ARENA, file, &data, &size), ERR_NOT_FOUND);
    TEST_EXPECT_INT(fs_map_file(file, &mapping, &size), ERR_NOT_FOUND);
    TEST_EXPECT_INT(fs_read_file(TEST_ARENA, dir, &data, &size), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_map_file(dir, &mapping, &size), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_write_file(dir, NULL, 0), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_write_file(file, NULL, 1), ERR_INVALID_ARGUMENT);

    const uint8_t bytes[] = {0, 42, 0xff, 0, 1};
    TEST_ASSERT(fs_write_file(file, bytes, sizeof(bytes)) == ERR_OK);
    TEST_ASSERT(fs_read_file(TEST_ARENA, file, &data, &size) == ERR_OK);
    TEST_ASSERT(size == sizeof(bytes));
    TEST_EXPECT(memcmp(data, bytes, size) == 0 && data[size] == 0);
    TEST_ASSERT(fs_map_file(file, &mapping, &size) == ERR_OK);
    TEST_ASSERT(size == sizeof(bytes));
    TEST_EXPECT(memcmp(mapping, bytes, size) == 0);
    fs_unmap_file(mapping, size);

    TEST_ASSERT(fs_write_file(file, NULL, 0) == ERR_OK);
    TEST_ASSERT(fs_read_file(TEST_ARENA, file, &data, &size) == ERR_OK);
    TEST_EXPECT(data && size == 0 && data[0] == 0);
    TEST_ASSERT(fs_map_file(file, &mapping, &size) == ERR_OK);
    TEST_EXPECT(mapping == NULL && size == 0);
    fs_unmap_file(mapping, size);
    TEST_EXPECT_INT(fs_remove_all(arena_printf(TEST_ARENA, "%s/", file)), ERR_NOT_DIR);
    TEST_EXPECT_INT(fs_remove_all(file), ERR_OK);
    TEST_EXPECT_INT(fs_remove_all(file), ERR_NOT_FOUND);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(many_children)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    for (int i = 0; i < 40; ++i)
        TEST_ASSERT(fs_write_file(arena_printf(TEST_ARENA, "%s/%d", dir, i), NULL, 0) == ERR_OK);
    Fs_Entry entry;
    TEST_ASSERT(fs_read_entry(TEST_ARENA, dir, &entry) == ERR_OK);
    TEST_ASSERT(entry.child_count == 40);
    for (size_t i = 0; i < entry.child_count; ++i)
        TEST_EXPECT(fs_is_file(entry.children[i].buffer));
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(entries)
{
    char *root = temp_dir();
    TEST_ASSERT(root);
    char *child = fs_join(TEST_ARENA, root, "sub");
    char *nested = fs_join(TEST_ARENA, child, "nested");
    char *file = fs_join(TEST_ARENA, root, "dåta");
    TEST_EXPECT_INT(fs_make_dir_all(arena_printf(TEST_ARENA, "%s//sub/nested/", root)), ERR_OK);
    TEST_EXPECT_INT(fs_make_dir_all(nested), ERR_OK);
    TEST_ASSERT(fs_write_file(file, "abc", 3) == ERR_OK);
    TEST_EXPECT_INT(fs_make_dir_all(fs_join(TEST_ARENA, file, "x")), ERR_NOT_DIR);
    TEST_EXPECT(fs_exists(file) && fs_is_file(file) && !fs_is_dir(file));
    TEST_EXPECT(fs_exists(nested) && fs_is_dir(nested) && !fs_is_file(nested));

    Fs_Entry dir, entry;
    TEST_ASSERT(fs_read_entry(TEST_ARENA, root, &dir) == ERR_OK);
    TEST_ASSERT(dir.is_dir && dir.child_count == 2);
    TEST_EXPECT(dir.path.buffer != root);
    TEST_EXPECT_STR(dir.path, root);
    TEST_EXPECT(dir.name.buffer == fs_base(dir.path).buffer);
    int seen_file = 0, seen_dir = 0;
    for (size_t i = 0; i < dir.child_count; ++i)
    {
        String_View path = dir.children[i];
        TEST_ASSERT(path.buffer[path.length] == 0);
        TEST_ASSERT(fs_read_entry(TEST_ARENA, path.buffer, &entry) == ERR_OK);
        if (entry.is_dir)
        {
            TEST_EXPECT_STR(path, child);
            TEST_ASSERT(entry.child_count == 1);
            TEST_EXPECT_STR(entry.children[0], nested);
            ++seen_dir;
        }
        else
        {
            TEST_EXPECT_STR(path, file);
            TEST_EXPECT_STR(entry.name, "dåta");
            TEST_EXPECT_UINT(entry.size, 3);
            TEST_EXPECT(!entry.children && entry.child_count == 0);
            ++seen_file;
        }
    }
    TEST_EXPECT(seen_file == 1 && seen_dir == 1);
    TEST_ASSERT(fs_read_entry(TEST_ARENA, nested, &entry) == ERR_OK);
    TEST_EXPECT(entry.is_dir && !entry.children && !entry.child_count);
    TEST_EXPECT_INT(fs_remove_all(fs_join(TEST_ARENA, child, ".")), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_INT(fs_remove_all(fs_join(TEST_ARENA, nested, "../")), ERR_INVALID_ARGUMENT);
    TEST_EXPECT(fs_is_dir(nested));
    TEST_EXPECT_INT(fs_remove_all(root), ERR_OK);
    TEST_EXPECT(!fs_exists(root));
    TEST_EXPECT_INT(fs_read_entry(TEST_ARENA, root, &entry), ERR_NOT_FOUND);
    TEST_PASS();
}

TEST_CASE(symlinks)
{
    char *root = temp_dir();
    TEST_ASSERT(root);
    char *target = fs_join(TEST_ARENA, root, "target");
    char *file = fs_join(TEST_ARENA, target, "keep");
    char *dir = fs_join(TEST_ARENA, root, "dir");
    char *link = fs_join(TEST_ARENA, dir, "link");
    TEST_ASSERT(fs_make_dir_all(target) == ERR_OK && fs_make_dir_all(dir) == ERR_OK);
    TEST_ASSERT(fs_write_file(file, NULL, 0) == ERR_OK);
    TEST_ASSERT(make_link(root, target, link));
    Fs_Entry entry;
    char *with_slash = arena_printf(TEST_ARENA, "%s/", link);
    TEST_ASSERT(fs_read_entry(TEST_ARENA, with_slash, &entry) == ERR_OK);
    TEST_EXPECT(!entry.children && entry.child_count == 0);
    TEST_EXPECT_INT(fs_remove_all(with_slash), ERR_OK);
    TEST_EXPECT(fs_is_file(file));
    TEST_ASSERT(make_link(root, target, link));
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_EXPECT(fs_is_file(file));
    TEST_EXPECT_INT(fs_remove_all(root), ERR_OK);
    TEST_PASS();
}

TEST_CASE(run)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    int status;
    String_View output;
#ifdef _WIN32
    TEST_ASSERT(fs_write_file(fs_join(TEST_ARENA, dir, "marker"), NULL, 0) == ERR_OK);
    const char *args[] = {"../fs_child.exe", "å☃", "a b $x", "", "a\"b", "c\\\"d", "end slash\\"};
    TEST_ASSERT(fs_run(TEST_ARENA, args, 7, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_INT(status, 127);
    TEST_EXPECT_STR(output, "a b $x||a\"b|c\\\"d|end slash\\|err");
    TEST_EXPECT(output.buffer[output.length] == 0);
    const char *large[] = {TEST_BUILD_DIR "/fs_child.exe", "large"};
    TEST_ASSERT(fs_run(TEST_ARENA, large, 2, NULL, &status, &output) == ERR_OK);
#else
    const char *args[] = {"sh", "-c", "printf '%s' \"$1\"; printf err >&2; exit 127", "sh", "a b $x"};
    TEST_ASSERT(fs_run(TEST_ARENA, args, 5, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_INT(status, 127);
    TEST_EXPECT_STR(output, "a b $xerr");
    TEST_EXPECT(output.buffer[output.length] == 0);

    const char *pwd[] = {"/bin/pwd"};
    TEST_ASSERT(fs_run(TEST_ARENA, pwd, 1, dir, &status, &output) == ERR_OK);
    TEST_EXPECT_STR(output, arena_printf(TEST_ARENA, "%s\n", dir));
    const char *large[] = {"head", "-c", "262144", "/dev/zero"};
    TEST_ASSERT(fs_run(TEST_ARENA, large, 4, NULL, &status, &output) == ERR_OK);
#endif
    TEST_EXPECT_INT(status, 0);
    TEST_EXPECT_UINT(output.length, 262144);
#ifdef _WIN32
    const char *no_capture[] = {TEST_BUILD_DIR "/fs_child.exe"};
#else
    const char *no_capture[] = {"false"};
#endif
    TEST_ASSERT(fs_run(NULL, no_capture, 1, NULL, &status, NULL) == ERR_OK);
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
    Error err = fs_run(TEST_ARENA, missing, 1, dir, &status, &output);
    EXPECT_NOT_STARTED(err, status);
    status = -1;
    err = fs_run(NULL, missing, 1, dir, &status, NULL);
    EXPECT_NOT_STARTED(err, status);
    TEST_EXPECT_INT(fs_run(NULL, pwd, 0, NULL, &status, NULL), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    status = -1;
    err = fs_run(NULL, pwd, 1, dir, &status, NULL);
    EXPECT_NOT_STARTED(err, status);
    TEST_PASS();
}

TEST_CASE(environment)
{
#ifdef _WIN32
    TEST_ASSERT(SetEnvironmentVariableW(L"STD_LIB_TEST", L"my \x00e5 dir"));
    char *value = fs_getenv(TEST_ARENA, "STD_LIB_TEST");
    TEST_ASSERT(value);
    TEST_ASSERT(SetEnvironmentVariableW(L"STD_LIB_TEST", L""));
    TEST_EXPECT_STR(string_view_s(value), "my å dir");
    TEST_EXPECT(fs_getenv(TEST_ARENA, "STD_LIB_TEST") == NULL);
    TEST_ASSERT(SetEnvironmentVariableW(L"STD_LIB_TEST", NULL));
    TEST_EXPECT(fs_getenv(TEST_ARENA, "STD_LIB_TEST") == NULL);
    TEST_EXPECT(fs_is_dir(fs_temp_dir(TEST_ARENA)));
#else
    TEST_ASSERT(setenv("TMPDIR", "/tmp/my dir", 1) == 0);
    char *value = fs_temp_dir(TEST_ARENA);
    TEST_ASSERT(setenv("TMPDIR", "", 1) == 0);
    TEST_EXPECT_STR(string_view_s(value), "/tmp/my dir");
    TEST_EXPECT(fs_getenv(TEST_ARENA, "TMPDIR") == NULL);
    TEST_EXPECT_STR(string_view_s(fs_temp_dir(TEST_ARENA)), "/tmp");
    TEST_ASSERT(unsetenv("TMPDIR") == 0);
    TEST_EXPECT(fs_getenv(TEST_ARENA, "TMPDIR") == NULL);
    TEST_EXPECT_STR(string_view_s(fs_temp_dir(TEST_ARENA)), "/tmp");
#endif
    TEST_PASS();
}

// The file's contents, or "<missing>" when it cannot be read.
static String_View contents(const char *path)
{
    uint8_t *data;
    size_t size;
    if (fs_read_file(TEST_ARENA, path, &data, &size) != ERR_OK)
        return SV("<missing>");
    return string_view((const char *)data, size);
}

static size_t child_count(const char *dir)
{
    Fs_Entry entry;
    return fs_read_entry(TEST_ARENA, dir, &entry) == ERR_OK ? entry.child_count : (size_t)-1;
}

TEST_CASE(append)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *file = fs_join(TEST_ARENA, dir, "log.txt");
    TEST_EXPECT_INT(fs_append_file(file, NULL, 0), ERR_OK);
    TEST_EXPECT(fs_is_file(file));
    TEST_EXPECT_STR(contents(file), "");
    TEST_EXPECT_INT(fs_append_file(file, "ab", 2), ERR_OK);
    TEST_EXPECT_INT(fs_append_file(file, "c\0d", 3), ERR_OK);
    TEST_EXPECT_SV(contents(file), SV("abc\0d"));
    TEST_EXPECT_INT(fs_append_file(file, NULL, 1), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_INT(fs_append_file(dir, "x", 1), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_append_file(fs_join(TEST_ARENA, dir, "missing/log.txt"), "x", 1), ERR_NOT_FOUND);
    TEST_EXPECT_SV(contents(file), SV("abc\0d"));

    // Appending after an overwrite starts from the new contents.
    TEST_ASSERT(fs_write_file(file, "new", 3) == ERR_OK);
    TEST_EXPECT_INT(fs_append_file(file, "er", 2), ERR_OK);
    TEST_EXPECT_STR(contents(file), "newer");
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(copy)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *source = fs_join(TEST_ARENA, dir, "source");
    char *target = fs_join(TEST_ARENA, dir, "tärget");
    char *sub = fs_join(TEST_ARENA, dir, "sub");
    TEST_ASSERT(fs_make_dir_all(sub) == ERR_OK);
    TEST_EXPECT_INT(fs_copy_file(source, target), ERR_NOT_FOUND);
    TEST_EXPECT(!fs_exists(target));

    TEST_ASSERT(fs_write_file(source, "hello", 5) == ERR_OK);
    TEST_EXPECT_INT(fs_copy_file(source, target), ERR_OK);
    TEST_EXPECT_STR(contents(target), "hello");

    // Overwriting truncates a longer file, and the source is untouched.
    TEST_ASSERT(fs_write_file(source, "bye", 3) == ERR_OK);
    TEST_EXPECT_INT(fs_copy_file(source, target), ERR_OK);
    TEST_EXPECT_STR(contents(target), "bye");
    TEST_EXPECT_STR(contents(source), "bye");

    // A file is never copied onto itself, which would empty it.
    TEST_EXPECT_INT(fs_copy_file(source, source), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_STR(contents(source), "bye");
    TEST_EXPECT_INT(fs_copy_file(source, arena_printf(TEST_ARENA, "%s/../source", sub)), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_STR(contents(source), "bye");

    TEST_EXPECT_INT(fs_copy_file(sub, target), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_copy_file(source, sub), ERR_IS_DIR);
    TEST_EXPECT_INT(fs_copy_file(source, fs_join(TEST_ARENA, dir, "missing/file")), ERR_NOT_FOUND);
    TEST_EXPECT_STR(contents(target), "bye");

    // Empty and multi-chunk files.
    TEST_ASSERT(fs_write_file(source, NULL, 0) == ERR_OK);
    TEST_EXPECT_INT(fs_copy_file(source, target), ERR_OK);
    TEST_EXPECT_STR(contents(target), "");
    size_t size = 300000;
    uint8_t *big = arena_alloc_raw(TEST_ARENA, size);
    for (size_t i = 0; i < size; ++i)
        big[i] = (uint8_t)(i * 7 + i / 251);
    TEST_ASSERT(fs_write_file(source, big, size) == ERR_OK);
    TEST_EXPECT_INT(fs_copy_file(source, target), ERR_OK);
    String_View copied = contents(target);
    TEST_EXPECT(copied.length == size && memcmp(copied.buffer, big, size) == 0);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(move)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *a = fs_join(TEST_ARENA, dir, "a");
    char *b = fs_join(TEST_ARENA, dir, "b");
    char *c = fs_join(TEST_ARENA, dir, "c");
    TEST_EXPECT_INT(fs_move(a, b), ERR_NOT_FOUND);
    TEST_ASSERT(fs_write_file(a, "first", 5) == ERR_OK);
    TEST_EXPECT_INT(fs_move(a, b), ERR_OK);
    TEST_EXPECT(!fs_exists(a));
    TEST_EXPECT_STR(contents(b), "first");

    // An existing file is replaced.
    TEST_ASSERT(fs_write_file(c, "second", 6) == ERR_OK);
    TEST_EXPECT_INT(fs_move(c, b), ERR_OK);
    TEST_EXPECT(!fs_exists(c));
    TEST_EXPECT_STR(contents(b), "second");
    TEST_EXPECT_INT(fs_move(b, b), ERR_OK);
    TEST_EXPECT_STR(contents(b), "second");

    // Directories move with their contents, but never replace or enter another directory.
    char *tree = fs_join(TEST_ARENA, dir, "tree");
    char *moved = fs_join(TEST_ARENA, dir, "moved");
    TEST_ASSERT(fs_make_dir_all(fs_join(TEST_ARENA, tree, "inner")) == ERR_OK);
    TEST_ASSERT(fs_write_file(fs_join(TEST_ARENA, tree, "inner/leaf"), "leaf", 4) == ERR_OK);
    TEST_EXPECT_INT(fs_move(tree, moved), ERR_OK);
    TEST_EXPECT(!fs_exists(tree));
    TEST_EXPECT_STR(contents(fs_join(TEST_ARENA, moved, "inner/leaf")), "leaf");
    char *other = fs_join(TEST_ARENA, dir, "other");
    TEST_ASSERT(fs_make_dir_all(other) == ERR_OK);
    TEST_EXPECT_INT(fs_move(moved, other), ERR_ALREADY_EXISTS);
    TEST_EXPECT_INT(fs_move(b, other), ERR_ALREADY_EXISTS);
    TEST_EXPECT(fs_is_dir(moved) && fs_is_dir(other) && child_count(other) == 0);
    TEST_EXPECT_STR(contents(b), "second");
    TEST_EXPECT_INT(fs_move(b, fs_join(TEST_ARENA, dir, "missing/b")), ERR_NOT_FOUND);
    TEST_EXPECT_STR(contents(b), "second");
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_CASE(atomic_write)
{
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *file = fs_join(TEST_ARENA, dir, "settings.ini");
    TEST_EXPECT_INT(fs_write_file_atomic(file, "first", 5), ERR_OK);
    TEST_EXPECT_STR(contents(file), "first");
    TEST_EXPECT_INT(fs_write_file_atomic(file, "a much longer second", 20), ERR_OK);
    TEST_EXPECT_STR(contents(file), "a much longer second");
    TEST_EXPECT_INT(fs_write_file_atomic(file, "3rd", 3), ERR_OK);
    TEST_EXPECT_STR(contents(file), "3rd");
    TEST_EXPECT_INT(fs_write_file_atomic(file, NULL, 0), ERR_OK);
    TEST_EXPECT_STR(contents(file), "");
    TEST_ASSERT(fs_write_file_atomic(file, "kept", 4) == ERR_OK);
    TEST_EXPECT_UINT(child_count(dir), 1); // no temporary files left behind

    // Failures leave the original alone and remove the temporary file.
    TEST_EXPECT_INT(fs_write_file_atomic(file, NULL, 1), ERR_INVALID_ARGUMENT);
    TEST_EXPECT_INT(fs_write_file_atomic(fs_join(TEST_ARENA, dir, "missing/file"), "x", 1), ERR_NOT_FOUND);
    char *sub = fs_join(TEST_ARENA, dir, "sub");
    TEST_ASSERT(fs_make_dir_all(sub) == ERR_OK);
    TEST_EXPECT_INT(fs_write_file_atomic(sub, "x", 1), ERR_IS_DIR);
    TEST_EXPECT(fs_is_dir(sub) && child_count(sub) == 0);
    TEST_EXPECT_STR(contents(file), "kept");
    TEST_EXPECT_UINT(child_count(dir), 2);

#ifdef _WIN32
    // The rename fails while another handle forbids deleting the file.
    HANDLE open_file = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL, NULL);
    TEST_ASSERT(open_file != INVALID_HANDLE_VALUE);
    Error result = fs_write_file_atomic(file, "replacement", 11);
    CloseHandle(open_file);
    TEST_EXPECTF(result != ERR_OK, "replaced a file open without delete sharing");
#else
    // Writing fails partway once the file size limit is reached.
    struct rlimit old_limit, limit;
    TEST_ASSERT(getrlimit(RLIMIT_FSIZE, &old_limit) == 0);
    limit = old_limit;
    limit.rlim_cur = 4096;
    void (*old_handler)(int) = signal(SIGXFSZ, SIG_IGN);
    TEST_ASSERT(setrlimit(RLIMIT_FSIZE, &limit) == 0);
    size_t size = 100000;
    Error result = fs_write_file_atomic(file, arena_alloc(TEST_ARENA, size), size);
    setrlimit(RLIMIT_FSIZE, &old_limit);
    signal(SIGXFSZ, old_handler);
    TEST_EXPECT_INT(result, ERR_FILE_TOO_LARGE);

    // The file keeps its permission bits.
    TEST_ASSERT(chmod(file, 0640) == 0);
    TEST_ASSERT(fs_write_file_atomic(file, "kept", 4) == ERR_OK);
    struct stat st;
    TEST_EXPECT(stat(file, &st) == 0 && (st.st_mode & 0777) == 0640);
#endif
    TEST_EXPECT_STR(contents(file), "kept");
    TEST_EXPECT_UINT(child_count(dir), 2);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

// Normalizes PATH and compares with WANT, written with '/' for the native separator.
static int expect_normal(const char *path, const char *want, const char *file, unsigned line)
{
    char *native = arena_strdup(TEST_ARENA, want);
#ifdef _WIN32
    for (char *c = native; *c; ++c)
        if (*c == '/')
            *c = '\\';
#endif
    char *got = fs_normalize(TEST_ARENA, path);
    if (got && strcmp(got, native) == 0)
        return 1;
    test__report(file, line, "fs_normalize(\"%s\"): got \"%s\", want \"%s\"", path, got ? got : "(null)", native);
    return 0;
}
#define EXPECT_NORMAL(_PATH_, _WANT_) expect_normal((_PATH_), (_WANT_), __FILE__, __LINE__)

TEST_CASE(normalize)
{
    EXPECT_NORMAL("", ".");
    EXPECT_NORMAL(".", ".");
    EXPECT_NORMAL("./", ".");
    EXPECT_NORMAL("a", "a");
    EXPECT_NORMAL("a/./b", "a/b");
    EXPECT_NORMAL("a//b///", "a/b");
    EXPECT_NORMAL("a/b/..", "a");
    EXPECT_NORMAL("a/..", ".");
    EXPECT_NORMAL("a/../..", "..");
    EXPECT_NORMAL("../a", "../a");
    EXPECT_NORMAL("../../a/../b", "../../b");
    EXPECT_NORMAL("a/../../b/./", "../b");
    EXPECT_NORMAL("..a/b..", "..a/b..");
    EXPECT_NORMAL("å/☃/../ö", "å/ö");

    // ".." stops at a root.
    EXPECT_NORMAL("/", "/");
    EXPECT_NORMAL("/..", "/");
    EXPECT_NORMAL("/a/../..", "/");
    EXPECT_NORMAL("/a/b/../c/.", "/a/c");
#ifdef _WIN32
    EXPECT_NORMAL("a\\b/c", "a/b/c");
    EXPECT_NORMAL("C:/a/../b", "C:/b");
    EXPECT_NORMAL("c:\\..\\..", "c:/");
    EXPECT_NORMAL("C:/", "C:/");
    EXPECT_NORMAL("C:\\a\\", "C:/a");
    // Drive-relative paths keep their drive and may still climb.
    EXPECT_NORMAL("C:", "C:");
    EXPECT_NORMAL("C:a\\..\\..\\b", "C:../b");
    EXPECT_NORMAL("C:a\\..", "C:");
    EXPECT_NORMAL("\\a\\..\\..\\b", "/b");
    // A UNC path cannot climb above its share.
    EXPECT_NORMAL("\\\\server\\share", "//server/share");
    EXPECT_NORMAL("//server/share/", "//server/share");
    EXPECT_NORMAL("\\\\server\\share\\a\\..\\..", "//server/share");
    EXPECT_NORMAL("//server/share/x/./y", "//server/share/x/y");
#else
    // Backslashes are ordinary characters, and a double slash is a single root.
    EXPECT_NORMAL("a\\b/../c", "c");
    EXPECT_NORMAL("a\\..\\b", "a\\..\\b");
    EXPECT_NORMAL("\\\\server\\share", "\\\\server\\share");
    EXPECT_NORMAL("//a//b", "/a/b");
    EXPECT_NORMAL("C:/a/../b", "C:/b");
#endif
    TEST_PASS();
}

TEST_CASE(absolute)
{
    char *cwd = fs_cwd(TEST_ARENA);
    TEST_ASSERT(cwd && *cwd);
#ifdef _WIN32
    TEST_EXPECT((cwd[1] == ':' && cwd[2] == '\\') || (cwd[0] == '\\' && cwd[1] == '\\'));
#else
    TEST_EXPECT(cwd[0] == '/');
#endif
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "")), cwd);
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, ".")), cwd);
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "a/../b/")),
                    fs_normalize(TEST_ARENA, fs_join(TEST_ARENA, cwd, "b")));
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "..")), fs_normalize(TEST_ARENA, fs_join(TEST_ARENA, cwd, "..")));

    // Absolute paths are only normalized.
#ifdef _WIN32
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "C:/x/../y/")), "C:\\y");
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "\\\\server\\share\\a\\..\\..")), "\\\\server\\share");
    // A rooted path without a drive uses the current one.
    char *rooted = fs_absolute(TEST_ARENA, "\\x\\..\\y");
    TEST_EXPECT(rooted && rooted[0] == cwd[0] && strcmp(rooted + 1, ":\\y") == 0);
#else
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "/x/../y//")), "/y");
    TEST_EXPECT_STR(string_view_s(fs_absolute(TEST_ARENA, "/a\\b/..")), "/");
#endif

    // The current directory follows a change of directory.
    char *dir = temp_dir();
    TEST_ASSERT(dir);
    char *absolute = fs_absolute(TEST_ARENA, dir);
    TEST_ASSERT(absolute);
#ifdef _WIN32
    TEST_ASSERT(SetCurrentDirectoryA(dir));
#else
    TEST_ASSERT(chdir(dir) == 0);
#endif
    char *inside = fs_cwd(TEST_ARENA);
    char *here = fs_absolute(TEST_ARENA, "sub/..");
#ifdef _WIN32
    int restored = SetCurrentDirectoryA(cwd);
#else
    int restored = chdir(cwd) == 0;
#endif
    TEST_ASSERT(restored);
    TEST_EXPECT(inside && sv_eq(fs_base(string_view_s(inside)), fs_base(string_view_s(absolute))));
    TEST_EXPECT(here && inside && strcmp(here, inside) == 0);
    TEST_EXPECT_STR(string_view_s(fs_cwd(TEST_ARENA)), cwd);
    TEST_EXPECT_INT(fs_remove_all(dir), ERR_OK);
    TEST_PASS();
}

TEST_SUITE(paths, file_io, entries, many_children, symlinks, run, run_errors, environment, append, copy, move,
           atomic_write, normalize, absolute)
