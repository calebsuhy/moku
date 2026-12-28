# compiler and flags
CC := gcc
WARN := -std=c11 -Wall -Wextra -Wpedantic -g
# write a .d file of header dependencies next to each .o
DEPFLAGS := -MMD -MP
SANITIZE := -fsanitize=address -fsanitize=undefined -fno-sanitize-recover=all

# run pkg-config once when make reads this file, not once per compile
RAYLIB_CFLAGS := $(shell pkg-config --cflags raylib)
RAYLIB_LIBS := $(shell pkg-config --libs raylib)

CFLAGS := $(WARN) $(DEPFLAGS) $(RAYLIB_CFLAGS)
LDFLAGS :=
LDLIBS := $(RAYLIB_LIBS) -lm

# the tests get the sanitizers and skip raylib
TEST_CFLAGS := $(WARN) $(DEPFLAGS) $(SANITIZE)
TEST_LDFLAGS := $(SANITIZE)
TEST_LDLIBS := -lm

# files; choosing a file is the one thing that is written per system
SRCS := $(filter-out src/dialog_linux.c,$(wildcard src/*.c))
OBJS := $(patsubst src/%.c,build/%.o,$(SRCS)) build/cJSON.o build/raygui.o
ifeq ($(shell uname),Darwin)
OBJS += build/dialog_mac.o
LDLIBS += -framework Cocoa -framework UniformTypeIdentifiers
else
OBJS += build/dialog_linux.o
endif
TESTS := build/test_grid build/test_board build/test_arena build/test_tree build/test_sgf build/test_engine build/test_analysis build/test_layout build/test_edit build/test_settings build/test_files build/test_setup
TEST_OBJS := $(patsubst build/test_%,build/test/test_%.o,$(TESTS)) $(patsubst build/test_%,build/test/%.o,$(TESTS))
DEPS := $(OBJS:.o=.d) $(TEST_OBJS:.o=.d)

# targets
.PHONY: all test clean

# first target, so plain make builds the program
all: moku

moku: $(OBJS)
	$(CC) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@

build/%.o: src/%.m
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fobjc-arc -c $< -o $@

# -w because warnings in someone else's code are not ours to fix
build/%.o: third_party/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -w -c $< -o $@

# runs every test program; stops at the first one that fails
test: $(TESTS)
	for t in $(TESTS); do ./$$t || exit 1; done

# each test program is its test file plus the module it tests
$(TESTS): build/test_%: build/test/test_%.o build/test/%.o
	@mkdir -p $(@D)
	$(CC) $(TEST_LDFLAGS) $^ $(TEST_LDLIBS) -o $@

# the tree is built on the board and the arena, so its test links them too
build/test_tree: build/test/board.o build/test/arena.o

# reading and writing files needs the whole tree
build/test_sgf: build/test/tree.o build/test/board.o build/test/arena.o

# the engine is a process
build/test_engine: build/test/process.o

# analysis talks to the engine about a tree
build/test_analysis: build/test/sgf.o build/test/engine.o build/test/process.o build/test/tree.o build/test/board.o build/test/arena.o build/test/grid.o build/test/cJSON.o

# the layout tests read their trees from sgf text
build/test_layout: build/test/sgf.o build/test/tree.o build/test/board.o build/test/arena.o

# new games are trees, and files are games
build/test_settings: build/test/sgf.o build/test/tree.o build/test/board.o build/test/arena.o build/test/cJSON.o
build/test_files: build/test/settings.o build/test/sgf.o build/test/tree.o build/test/board.o build/test/arena.o build/test/cJSON.o

# edited positions have to survive being saved
build/test_setup: build/test/sgf.o build/test/tree.o build/test/board.o build/test/arena.o

# sanitized copies of the sources the tests need, kept apart from the program's objects
build/test/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -c $< -o $@

build/test/%.o: third_party/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -w -c $< -o $@

build/test/%.o: tests/%.c
	@mkdir -p $(@D)
	$(CC) $(TEST_CFLAGS) -c $< -o $@

clean:
	rm -rf build moku

# missing on the first build, so the - keeps make from failing
-include $(DEPS)
