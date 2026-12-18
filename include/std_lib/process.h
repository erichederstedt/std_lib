// Running other programs.

#ifndef STD_LIB_PROCESS_H
#define STD_LIB_PROCESS_H

#include "arena.h"
#include "error.h"
#include "string_view.h"

/*
Runs a program directly and waits for it. Pass `argc` UTF-8 arguments without shell quoting, including
the program as `argv[0]`. A NULL `cwd` inherits the current directory. If `output` is supplied, captures
stdout and stderr together in the arena. A nonzero program exit code still gives ERR_OK. Check `exit_code`
for the program's result.

Under Valgrind on Linux, a program that cannot be started (missing, or a missing `cwd`) gives ERR_OK and
exit code 127 instead of an error: Valgrind runs the child of posix_spawnp as a full fork, which cannot
report the failure back.
*/
Error process_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output);

#endif // STD_LIB_PROCESS_H
