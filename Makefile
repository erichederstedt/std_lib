CC := tcc
CPPFLAGS += -Iinclude -Iinclude/std_lib
CFLAGS ?= -Wall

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
RUN_TESTS := $(addprefix run-,$(TESTS))
HEADERS := $(wildcard include/std_lib/*.h)

.PHONY: all test clean $(RUN_TESTS)
all: $(LIB)

ifeq ($(OS),Windows_NT)
build/test_fs.exe: build/fs_child.exe

build/fs_child.exe: tests/fs_child.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@
endif

test: $(RUN_TESTS)

$(RUN_TESTS): run-%: %
	$<

build/test_arena$(EXE): build/arena_child$(EXE)

build/arena_child$(EXE): tests/arena_child.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LIB) -o $@

build/test_%$(EXE): tests/test_%.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LIB) -o $@

$(LIB): $(OBJECTS) | build
	$(CC) -ar rcs $@ $^

build/fs.o build/fs_$(PLATFORM).o: src/fs_internal.h

build/%.o: src/%.c $(HEADERS) Makefile | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build:
	mkdir $@

clean:
ifeq ($(OS),Windows_NT)
	if exist build del /q $(subst /,\,$(LIB) $(OBJECTS) $(TESTS) build/fs_child.exe build/arena_child.exe)
else
	$(RM) $(LIB) $(OBJECTS) $(TESTS) build/arena_child
endif
