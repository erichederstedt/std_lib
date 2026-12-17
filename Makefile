CC := tcc
CPPFLAGS += -Iinclude -Iinclude/std_lib
CFLAGS ?= -Wall

LIB := build/libstd_lib.a
SOURCES := $(wildcard src/*.c)
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))

.PHONY: all test clean
all: $(LIB)

test: build/test_arr build/test_darr build/test_fs_linux build/test_map
	./build/test_arr
	./build/test_darr
	./build/test_fs_linux
	./build/test_map

build/test_%: tests/test_%.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LIB) -o $@

build/test_arr build/test_darr: include/std_lib/arr.h
build/test_darr: include/std_lib/darr.h include/std_lib/arena.h
build/map.o build/test_map: include/std_lib/map.h

$(LIB): $(OBJECTS) | build
	$(AR) rcs $@ $^

build/%.o: src/%.c | build
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

build:
	mkdir -p $@

clean:
	$(RM) $(LIB) $(OBJECTS) build/test_arr build/test_darr build/test_fs_linux build/test_map
