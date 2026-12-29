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
TESTS := $(patsubst tests/%.c,build/%,$(wildcard tests/test_*.c))
# everything that needs neither raylib nor the system's file window
CORE := $(filter-out src/main.c src/render.c src/ui.c src/panel.c src/report.c src/match.c src/menu.c src/art.c src/font.c src/sound.c src/shelf.c src/dialog_linux.c,$(wildcard src/*.c))
CORE_OBJS := $(patsubst src/%.c,build/test/%.o,$(CORE)) build/test/cJSON.o
TEST_OBJS := $(patsubst build/%,build/test/%.o,$(TESTS)) $(CORE_OBJS)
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

# each test program is its test file and whatever it uses from the core
$(TESTS): build/%: build/test/%.o build/test/core.a
	$(CC) $(TEST_LDFLAGS) $^ $(TEST_LDLIBS) -o $@

build/test/core.a: $(CORE_OBJS)
	rm -f $@
	ar rcs $@ $^

# sanitized copies, kept apart from the program's objects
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
