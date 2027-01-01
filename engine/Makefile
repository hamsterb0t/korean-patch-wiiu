# kopatch engine — host build (gcc). The Wii U homebrew compiles src/*.c itself with devkitPPC.
ifeq ($(origin CC),default)
CC       = gcc
endif
CFLAGS  ?= -O2
WARN     = -std=c99 -Wall -Wextra -Werror
CPPFLAGS = -Iinclude
LDLIBS   = -lz
BUILD    = build

SRCS = $(wildcard src/*.c)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
HDRS = include/kopatch.h src/kp_internal.h

.PHONY: all test test-safety test-nested asan fuzz fuzz-libfuzzer clean

all: $(BUILD)/libkopatch.a $(BUILD)/kopatch

$(BUILD)/%.o: src/%.c $(HDRS) | $(BUILD)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) -c $< -o $@

$(BUILD)/libkopatch.a: $(OBJS)
	rm -f $@
	ar rcs $@ $^

ifeq ($(OS),Windows_NT)
NET =
else
NET = net/kp_http.c
endif
$(BUILD)/kopatch: cli/kopatch_cli.c $(NET) $(BUILD)/libkopatch.a $(HDRS) net/kp_http.h
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) cli/kopatch_cli.c $(NET) $(BUILD)/libkopatch.a $(LDLIBS) -o $@

# the test binary wraps the engine's stdio/mkdir calls for fault injection (GNU ld --wrap)
TEST_WRAP = -Wl,--wrap=fopen,--wrap=fwrite,--wrap=fflush,--wrap=fclose,--wrap=mkdir

$(BUILD)/test_engine: tests/test_engine.c $(BUILD)/libkopatch.a $(HDRS)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) tests/test_engine.c $(BUILD)/libkopatch.a $(TEST_WRAP) $(LDLIBS) -o $@

test: $(BUILD)/test_engine $(BUILD)/kopatch test-safety test-nested
	$(BUILD)/test_engine $(BUILD)/kopatch

# power cut damage, no memory, permissions, fsync errors; needs no fork, so it also runs on Windows (MinGW)
ifeq ($(OS),Windows_NT)
SAFETY_SYNC = __imp__commit
else
SAFETY_SYNC = fsync
endif
$(BUILD)/test_safety: tests/test_safety.c $(BUILD)/libkopatch.a $(HDRS)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) tests/test_safety.c $(BUILD)/libkopatch.a \
	    -Wl,--wrap=malloc,--wrap=realloc,--wrap=chmod,--wrap=$(SAFETY_SYNC) $(LDLIBS) -o $@

test-safety: $(BUILD)/test_safety
	$(BUILD)/test_safety

# KDF2 and the encoders the builder must match byte for byte (golden sha1); no fork, runs on Windows (MinGW) too
$(BUILD)/test_nested: tests/test_nested.c $(BUILD)/libkopatch.a $(HDRS)
	$(CC) $(WARN) $(CFLAGS) $(CPPFLAGS) tests/test_nested.c $(BUILD)/libkopatch.a $(LDLIBS) -o $@

test-nested: $(BUILD)/test_nested
	$(BUILD)/test_nested

# AddressSanitizer + UBSan build in its own folder
asan:
	$(MAKE) BUILD=build-asan CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all" \
	    LDLIBS="-lz -fsanitize=address,undefined" test

# mutation fuzzer under ASan+UBSan (tests/fuzz_engine.c), bounded: well under 2 minutes.
# Longer runs: build-fuzz/fuzz_engine <iterations-per-target> <seed> [target]
FUZZ_ITERS ?= 40000
FUZZ_SEED  ?= 1
FUZZ_SAN    = -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all

build-fuzz/fuzz_engine: tests/fuzz_engine.c $(SRCS) $(HDRS)
	mkdir -p build-fuzz
	$(CC) $(WARN) $(FUZZ_SAN) $(CPPFLAGS) tests/fuzz_engine.c $(SRCS) -lz -o $@

fuzz: build-fuzz/fuzz_engine
	build-fuzz/fuzz_engine $(FUZZ_ITERS) $(FUZZ_SEED)

# optional coverage-guided variant (clang with the libFuzzer runtime): make fuzz-libfuzzer FUZZ_TIME=60
FUZZ_TIME ?= 60
fuzz-libfuzzer: tests/fuzz_engine.c $(SRCS) $(HDRS)
	mkdir -p build-fuzz/corpus
	clang -std=c99 -DKP_LIBFUZZER $(FUZZ_SAN) -fsanitize=fuzzer $(CPPFLAGS) tests/fuzz_engine.c $(SRCS) -lz -o build-fuzz/libfuzzer
	build-fuzz/libfuzzer -max_total_time=$(FUZZ_TIME) -max_len=4096 build-fuzz/corpus

$(BUILD):
	mkdir -p $@

clean:
	rm -rf build build-asan build-fuzz
