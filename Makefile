CC := tcc
CPPFLAGS += -Iinclude -Iinclude/std_lib
CFLAGS ?= -Wall
# Each target records the project headers it includes in a .d file next to it.
DEPFLAGS = -MMD -MP -MF $(basename $@).d

ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
PLATFORM := windows
EXE := .exe
else
PLATFORM := linux
endif

LIB := build/libstd_lib.a
SOURCES := $(filter-out src/fs_linux.c src/fs_windows.c,$(wildcard src/*.c)) src/fs_$(PLATFORM).c
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))
TESTS := $(patsubst tests/%.c,build/%$(EXE),$(wildcard tests/test_*.c))
# Helper programs that tests run in a subprocess, for example to observe an abort.
CHILDREN := $(patsubst tests/%.c,build/%$(EXE),$(wildcard tests/*_child.c))
RUN_TESTS := $(addprefix run-,$(TESTS))

.PHONY: all test clean $(RUN_TESTS)
all: $(LIB)

ifeq ($(OS),Windows_NT)
build/test_fs.exe: build/fs_child.exe

build/fs_child.exe: tests/fs_child.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $< -o $@
endif

test: $(RUN_TESTS)

$(RUN_TESTS): run-%: %
	$<

build/test_arena$(EXE): build/arena_child$(EXE)
build/test_arr$(EXE) build/test_darr$(EXE): build/container_child$(EXE)

build/%_child$(EXE): tests/%_child.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $< $(LIB) -o $@

build/test_%$(EXE): tests/test_%.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $< $(LIB) -o $@

$(LIB): $(OBJECTS) | build
	$(CC) -ar rcs $@ $^

build/%.o: src/%.c Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

build:
	mkdir $@

clean:
ifeq ($(OS),Windows_NT)
	if exist build del /q $(subst /,\,$(LIB) $(OBJECTS) $(TESTS) $(CHILDREN))
	if exist build\*.d del /q build\*.d
else
	$(RM) $(LIB) $(OBJECTS) $(TESTS) $(CHILDREN) build/*.d
endif

-include $(wildcard build/*.d)
