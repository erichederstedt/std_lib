CC := tcc
CPPFLAGS += -Iinclude -Iinclude/std_lib
CFLAGS ?= -Wall

LIB := build/libstd_lib.a
SOURCES := $(wildcard src/*.c)
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))

.PHONY: all test clean
all: $(LIB)

test: build/test_fs_linux
	./build/test_fs_linux

build/test_fs_linux: tests/test_fs_linux.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LIB) -o $@

$(LIB): $(OBJECTS) | build
	$(AR) rcs $@ $^

build/%.o: src/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build:
	mkdir -p $@

clean:
	$(RM) $(LIB) $(OBJECTS) build/test_fs_linux
