CC := tcc
AR = $(CC) -ar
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
EXE :=
# Windows has no standard prefix, so `make install` needs PREFIX there.
PREFIX ?= /usr/local
endif
INSTALL_DIR = $(DESTDIR)$(PREFIX)

LIB := $(BUILD)/libstd_lib.a
# Each platform-specific source is named *_linux.c or *_windows.c.
SOURCES := $(filter-out $(wildcard src/*_linux.c src/*_windows.c),$(wildcard src/*.c)) $(wildcard src/*_$(PLATFORM).c)
OBJECTS := $(patsubst src/%.c,$(BUILD)/%.o,$(SOURCES))
TESTS := $(patsubst tests/%.c,$(BUILD)/%$(EXE),$(wildcard tests/test_*.c))
# Helper programs that tests run in a subprocess, for example to observe an abort.
CHILDREN := $(patsubst tests/%.c,$(BUILD)/%$(EXE),$(wildcard tests/*_child.c))
RUN_TESTS := $(addprefix run-,$(TESTS))

# Sanitizers need GCC or Clang, and their own build directory.
ifeq ($(OS),Windows_NT)
SAN_CC ?= clang
SAN_AR ?= llvm-ar
SAN_DEFINES := -D_CRT_SECURE_NO_WARNINGS
else
SAN_CC ?= gcc
SAN_AR ?= ar
endif
SAN_FLAGS ?= -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all $(SAN_DEFINES)

# Leaks and descriptors left open fail the run. Valgrind runs the child of posix_spawnp as a full fork,
# which stays silent so that only the test reports. See process_run for how failed starts differ.
VALGRIND ?= valgrind
VALGRIND_FLAGS ?= --quiet --error-exitcode=99 --leak-check=full --show-leak-kinds=definite,indirect \
	--errors-for-leak-kinds=definite,indirect --track-fds=yes --child-silent-after-fork=yes
VALGRIND_TESTS := $(addprefix valgrind-,$(TESTS))

# Where test-install puts its copy.
INSTALL_TEST := $(BUILD)/install-test

.PHONY: all test test-sanitize test-valgrind install test-install clean $(RUN_TESTS) $(VALGRIND_TESTS)
all: $(LIB)

ifeq ($(OS),Windows_NT)
$(BUILD)/test_process.exe: $(BUILD)/process_child.exe

$(BUILD)/process_child.exe: tests/process_child.c | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< -o $@
endif

test: $(RUN_TESTS)

# AddressSanitizer and UndefinedBehaviorSanitizer. Any report fails the run.
test-sanitize:
ifeq ($(OS),Windows_NT)
	@rem Windows finds Clang's AddressSanitizer runtime next to the executables.
	if not exist $(subst /,\,$(BUILD)/sanitize) mkdir $(subst /,\,$(BUILD)/sanitize)
	copy /y "$(shell $(SAN_CC) -print-file-name=clang_rt.asan_dynamic-x86_64.dll)" $(subst /,\,$(BUILD)/sanitize) >nul
endif
	"$(MAKE)" BUILD=$(BUILD)/sanitize CC=$(SAN_CC) AR=$(SAN_AR) "CFLAGS=$(SAN_FLAGS)" test

# Memcheck and descriptor checks on Linux.
test-valgrind: $(VALGRIND_TESTS)

# Valgrind also counts descriptors inherited from the caller (a terminal, make's jobserver), so close them.
$(VALGRIND_TESTS): valgrind-%: %
	$(VALGRIND) $(VALGRIND_FLAGS) $< 3<&- 4<&- 5<&- 6<&- 7<&- 8<&- 9<&-

$(RUN_TESTS): run-%: %
	$<

$(BUILD)/test_arena$(EXE): $(BUILD)/arena_child$(EXE)
$(BUILD)/test_arr$(EXE) $(BUILD)/test_darr$(EXE) $(BUILD)/test_map$(EXE) $(BUILD)/test_slice$(EXE): \
	$(BUILD)/container_child$(EXE)

$(BUILD)/%_child$(EXE): tests/%_child.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< $(LIB) -o $@

$(BUILD)/test_%$(EXE): tests/test_%.c $(LIB)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) $(TEST_FLAGS) $< $(LIB) -o $@

# The public headers and the static library. Consumers include <std_lib/arena.h> and link libstd_lib.a.
install: $(LIB)
ifeq ($(PREFIX),)
	$(error Set PREFIX, for example make install PREFIX=C:/std_lib)
endif
ifeq ($(OS),Windows_NT)
	if not exist "$(subst /,\,$(INSTALL_DIR)/include/std_lib)" mkdir "$(subst /,\,$(INSTALL_DIR)/include/std_lib)"
	if not exist "$(subst /,\,$(INSTALL_DIR)/lib)" mkdir "$(subst /,\,$(INSTALL_DIR)/lib)"
	copy /y include\std_lib\*.h "$(subst /,\,$(INSTALL_DIR)/include/std_lib)" >nul
	copy /y $(subst /,\,$(LIB)) "$(subst /,\,$(INSTALL_DIR)/lib)" >nul
else
	install -d $(INSTALL_DIR)/include/std_lib $(INSTALL_DIR)/lib
	install -m 644 include/std_lib/*.h $(INSTALL_DIR)/include/std_lib
	install -m 644 $(LIB) $(INSTALL_DIR)/lib
endif

# Installs into the build directory and builds a program that sees only the installed copy.
test-install:
	"$(MAKE)" PREFIX=$(INSTALL_TEST) DESTDIR= install
	$(CC) $(CFLAGS) -I$(INSTALL_TEST)/include tests/install_consumer.c $(INSTALL_TEST)/lib/libstd_lib.a \
		-o $(BUILD)/install_consumer$(EXE)
	$(BUILD)/install_consumer$(EXE)

$(LIB): $(OBJECTS) | $(BUILD)
	$(AR) rcs $@ $^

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
	if exist $(subst /,\,$(BUILD)/install_consumer.exe) del /q $(subst /,\,$(BUILD)/install_consumer.exe)
	if exist $(subst /,\,$(INSTALL_TEST)) rmdir /s /q $(subst /,\,$(INSTALL_TEST))
else
	$(RM) $(LIB) $(OBJECTS) $(TESTS) $(CHILDREN) $(BUILD)/*.d $(BUILD)/install_consumer
	$(RM) -r $(INSTALL_TEST)
endif

-include $(wildcard $(BUILD)/*.d)
