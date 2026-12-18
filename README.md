# Std Lib

A C99 standard library for [this TinyCC fork](https://github.com/erichederstedt/tinycc),
which supports structural typing for anonymous structs.

## Building on Windows and Linux

Put the modified `tcc` and GNU Make on your `PATH`. On Windows, use the native
Windows builds of both tools. Run these commands from the project root in
PowerShell, Command Prompt or a Linux shell.

```sh
tcc -v
make
make test
```

`make` selects the Windows or Linux filesystem backend, compiles the library
and creates `build/libstd_lib.a` with `tcc -ar`. Run `make clean` before
switching platforms in the same checkout.

On Windows, `Get-Command tcc` in PowerShell shows which compiler will run.
To use a particular build for one invocation, run
`make test CC=D:/Projects/tinycc/win32/tcc.exe`.

The Windows filesystem tests create a temporary directory junction under
`build`. Use a filesystem that supports junctions, such as NTFS.

## Linking a program

Include headers as `#include "std_lib/arr.h"` or `#include "std_lib/fs.h"`.
For example, save this as `main.c` in the project root.

```c
#include "std_lib/arr.h"
#include "std_lib/fs.h"

static int first(Arr(int, 2) a)
{
    return arr_get(a, 0);
}

int main(void)
{
    Arr(int, 2) a = {0};
    arr_push(a, 42);
    return first(a) == 42 && fs_is_file("build/libstd_lib.a") ? 0 : 1;
}
```

The parameter and local variable use separate anonymous structs with the same
fields. Compile and run the example on Windows with PowerShell.

```powershell
tcc -Iinclude main.c build/libstd_lib.a -o build/example.exe
.\build\example.exe
```
