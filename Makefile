CC := tcc
# Another directory keeps builds with other compilers or flags apart.
BUILD ?= build
CPPFLAGS += -Iinclude -Iinclude/std_lib
CFLAGS ?= -Wall
# Each target records the project headers it includes in a .d file next to it.
DEPFLAGS = -MMD -MP -MF $(basename $@).d
# Tests look for helper programs in the build directory.
TEST_FLAGS = -DTEST_BUILD_DIR=\"$(BUILD)\"

ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
PLATFORM := windows
EXE := .exe
else
PLATFORM := linux
endif

LIB := $(BUILD)/libstd_lib.a
SOURCES := $(filter-out src/fs_linux.c src/fs_windows.c,$(wildcard src/*.c)) src/fs_$(PLATFORM).c
OBJECTS := $(patsubst src/%.c,$(BUILD)/%.o,$(SOURCES))
TESTS := $(patsubst tests/%.c,$(BUILD)/%$(EXE),$(wildcard tests/test_*.c))
# Helper programs that tests run in a subprocess, for example to observe an abort.
CHILDREN := $(patsubst tests/%.c,$(BUILD)/%$(EXE),$(wildcard tests/*_child.c))
RUN_TESTS := $(addprefix run-,$(TESTS))

.PHONY: all test clean $(RUN_TESTS)
all: $(LIB)

ifeq ($(OS),Windows_NT)
$(BUILD)/test_fs.exe: $(BUILD)/fs_child.exe

$(BUILD)/fs_child.exe: tests/fs_child.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< -o $@
endif

test: $(RUN_TESTS)

$(RUN_TESTS): run-%: %
	$<

$(BUILD)/test_arena$(EXE): $(BUILD)/arena_child$(EXE)
$(BUILD)/test_arr$(EXE) $(BUILD)/test_darr$(EXE): $(BUILD)/container_child$(EXE)

$(BUILD)/%_child$(EXE): tests/%_child.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< $(LIB) -o $@

$(BUILD)/test_%$(EXE): tests/test_%.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< $(LIB) -o $@

$(LIB): $(OBJECTS) | $(BUILD)
	$(CC) -ar rcs $@ $^

$(BUILD)/%.o: src/%.c Makefile | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(BUILD):
ifeq ($(OS),Windows_NT)
	mkdir $(subst /,\,$@)
else
	mkdir -p $@
endif

clean:
ifeq ($(OS),Windows_NT)
	if exist $(subst /,\,$(BUILD)) del /q $(subst /,\,$(LIB) $(OBJECTS) $(TESTS) $(CHILDREN))
	if exist $(subst /,\,$(BUILD))\*.d del /q $(subst /,\,$(BUILD))\*.d
else
	$(RM) $(LIB) $(OBJECTS) $(TESTS) $(CHILDREN) $(BUILD)/*.d
endif

-include $(wildcard $(BUILD)/*.d)
