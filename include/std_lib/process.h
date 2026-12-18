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

Capture reads until the output pipe closes: when the program and every process that inherited its stdout
or stderr have exited or closed them. A background process started by the program that still holds the
output therefore delays the return until it finishes, and what it writes is included. Redirect such a
process's output to avoid waiting for it. `exit_code` is always the program's own. Without `output`, only
the program itself is waited for.

Under Valgrind on Linux, a program that cannot be started (missing, or a missing `cwd`) gives ERR_OK and
exit code 127 instead of an error: Valgrind runs the child of posix_spawnp as a full fork, which cannot
report the failure back.
*/
Error process_run(Arena *arena, const char *const *argv, int argc, const char *cwd, int *exit_code, String_View *output);

#endif // STD_LIB_PROCESS_H
