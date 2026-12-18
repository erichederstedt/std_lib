#ifdef __linux__

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include "fs_internal.h"
#include "process.h"

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

static int spawn_program(const char *const *argv, int argc, const char *cwd, int capture_fd, int read_fd, pid_t *pid)
{
    char **args = calloc((size_t)argc + 1, sizeof(*args));
    if (!args)
        return ENOMEM;
    for (int i = 0; i < argc; ++i)
        args[i] = (char *)argv[i];

    posix_spawn_file_actions_t actions;
    int code = posix_spawn_file_actions_init(&actions);
    if (code == 0)
    {
        if (capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDOUT_FILENO);
        if (code == 0 && capture_fd >= 0)
            code = posix_spawn_file_actions_adddup2(&actions, capture_fd, STDERR_FILENO);
        if (code == 0 && capture_fd > STDERR_FILENO)
            code = posix_spawn_file_actions_addclose(&actions, capture_fd);
        if (code == 0 && read_fd > STDERR_FILENO)
            code = posix_spawn_file_actions_addclose(&actions, read_fd);
        if (code == 0 && cwd)
            code = posix_spawn_file_actions_addchdir_np(&actions, cwd);
        if (code == 0)
            code = posix_spawnp(pid, args[0], &actions, NULL, args, environ);
        posix_spawn_file_actions_destroy(&actions);
    }
    free(args);
    return code;
}

Error process_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output)
{
    if (!argv || argc <= 0 || (output && !arena))
        return ERR_INVALID_ARGUMENT;
    for (int i = 0; i < argc; ++i)
        if (!argv[i])
            return ERR_INVALID_ARGUMENT;

    int pipe_fd[2] = {-1, -1};
    if (output)
    {
        *output = SV_NULL;
        if (pipe2(pipe_fd, O_CLOEXEC) < 0)
            return fs__error(errno);
    }

    pid_t pid;
    int code = spawn_program(argv, argc, cwd, pipe_fd[1], pipe_fd[0], &pid);
    if (output)
        close(pipe_fd[1]);
    if (code != 0)
    {
        if (output)
            close(pipe_fd[0]);
        return fs__error(code);
    }
    Error err = ERR_OK;
    if (output)
    {
        // Drain before waiting so a child writing more than a pipeful can finish.
        char *bytes;
        size_t count;
        err = fs__read_all(arena, pipe_fd[0], 4095, &bytes, &count);
        if (err == ERR_OK)
            *output = string_view(bytes, count);
        close(pipe_fd[0]);
    }

    int status;
    while (waitpid(pid, &status, 0) < 0)
    {
        if (errno != EINTR)
            return fs__error(errno);
    }
    if (exit_code)
        *exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return err;
}

#endif // __linux__
