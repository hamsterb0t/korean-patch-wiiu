# PC tests for the GamePad language-data write core (core/langcore.c) and its patch format (core/kodiff.c).
#   make -C homebrew/gamepad-write/tests test        build + run, gcc -std=c11 -Wall -Wextra -Werror
#   make -C homebrew/gamepad-write/tests test-asan   same with AddressSanitizer + UBSan
#   make -C homebrew/gamepad-write/tests check       both, plus a short smoke run of the fuzzers (all with -Werror)
#   make -C homebrew/gamepad-write/tests fuzz        fuzzers, default run (under a minute), ASan + UBSan, gcc or clang
#                                                    FUZZ_ARGS="-t 600" for ten minutes each, "-s 7" for another seed
#   make -C homebrew/gamepad-write/tests fuzz-libfuzzer   the same fuzzers under libFuzzer (needs clang with libFuzzer)
#   make -C homebrew/gamepad-write/tests mutants     break key checks one at a time; every mutant must be caught
CC ?= gcc
CORE := ../core
BUILD := build

CFLAGS_COMMON := -std=c11 -Wall -Wextra -Werror -Wpedantic -Wshadow -Wformat=2 -I$(CORE)
CFLAGS ?= -O2 -g
SAN := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
SRCS := $(CORE)/langcore.c test_langcore.c
HDRS := $(CORE)/langcore.h
KD_SRCS := $(CORE)/kodiff.c $(CORE)/langcore.c test_kodiff.c
KD_HDRS := $(CORE)/kodiff.h
FUZZ_KD_SRCS := fuzz_kodiff.c $(CORE)/kodiff.c $(CORE)/langcore.c
FUZZ_LC_SRCS := fuzz_langcore.c $(CORE)/langcore.c
FUZZ_HDRS := fuzz_common.h $(HDRS) $(KD_HDRS)
FUZZ_ARGS ?=
SAN_ENV := ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1
CLANG ?= clang
PYTHON ?= python3

.PHONY: all test test-asan check fuzz fuzz-smoke fuzz-libfuzzer mutants clean

all: $(BUILD)/test_langcore $(BUILD)/test_kodiff

$(BUILD)/test_kodiff: $(KD_SRCS) $(KD_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) $(CFLAGS) -o $@ $(KD_SRCS)

$(BUILD)/test_kodiff_asan: $(KD_SRCS) $(KD_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) -O1 -g $(SAN) -o $@ $(KD_SRCS)

$(BUILD)/test_langcore: $(SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) $(CFLAGS) -o $@ $(SRCS)

$(BUILD)/test_langcore_asan: $(SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) -O1 -g $(SAN) -o $@ $(SRCS)

test: $(BUILD)/test_langcore $(BUILD)/test_kodiff
	./$(BUILD)/test_langcore
	./$(BUILD)/test_kodiff

test-asan: $(BUILD)/test_langcore_asan $(BUILD)/test_kodiff_asan
	ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
		./$(BUILD)/test_langcore_asan
	ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
		./$(BUILD)/test_kodiff_asan

$(BUILD)/fuzz_kodiff_asan: $(FUZZ_KD_SRCS) $(FUZZ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) -O1 -g $(SAN) -o $@ $(FUZZ_KD_SRCS)

$(BUILD)/fuzz_langcore_asan: $(FUZZ_LC_SRCS) $(FUZZ_HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) -O1 -g $(SAN) -o $@ $(FUZZ_LC_SRCS)

fuzz: $(BUILD)/fuzz_kodiff_asan $(BUILD)/fuzz_langcore_asan
	$(SAN_ENV) ./$(BUILD)/fuzz_kodiff_asan $(FUZZ_ARGS)
	$(SAN_ENV) ./$(BUILD)/fuzz_langcore_asan $(FUZZ_ARGS)

fuzz-smoke: $(BUILD)/fuzz_kodiff_asan $(BUILD)/fuzz_langcore_asan
	$(SAN_ENV) ./$(BUILD)/fuzz_kodiff_asan -n 3000
	$(SAN_ENV) ./$(BUILD)/fuzz_langcore_asan -n 400

# libFuzzer builds; run e.g. ./build/lf_kodiff -max_total_time=600 corpus_dir
fuzz-libfuzzer:
	@mkdir -p $(BUILD)
	$(CLANG) $(CFLAGS_COMMON) -O1 -g -DFUZZ_LIBFUZZER -fsanitize=fuzzer,address,undefined -o $(BUILD)/lf_kodiff $(FUZZ_KD_SRCS)
	$(CLANG) $(CFLAGS_COMMON) -O1 -g -DFUZZ_LIBFUZZER -fsanitize=fuzzer,address,undefined -o $(BUILD)/lf_langcore $(FUZZ_LC_SRCS)

mutants:
	$(PYTHON) mutants.py

check: test test-asan fuzz-smoke

clean:
	rm -rf $(BUILD)
