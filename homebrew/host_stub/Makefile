# Host build of the installer UI (ui.c, text.c) against a fake platform and a fake engine.
#   make -C homebrew/host_stub test        build + run with gcc -Wall -Wextra -Werror
#   make -C homebrew/host_stub test-asan   same with AddressSanitizer/UBSan
CC ?= gcc
SRC_DIR := ../src
ENGINE_INC := ../../engine/include
BUILD := build

CFLAGS_COMMON := -std=c99 -Wall -Wextra -Werror -Wshadow -Wformat=2 -I$(SRC_DIR) -I$(ENGINE_INC) -I.
CFLAGS ?= -O2 -g
SRCS := $(SRC_DIR)/ui.c $(SRC_DIR)/text.c fake_engine.c test_ui.c
HDRS := $(SRC_DIR)/ui.h $(SRC_DIR)/text.h $(ENGINE_INC)/kopatch.h fake_engine.h

.PHONY: all test test-asan clean

all: $(BUILD)/test_ui

$(BUILD)/test_ui: $(SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) $(CFLAGS) -o $@ $(SRCS)

$(BUILD)/test_ui_asan: $(SRCS) $(HDRS)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS_COMMON) -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -o $@ $(SRCS)

test: $(BUILD)/test_ui
	./$(BUILD)/test_ui

test-asan: $(BUILD)/test_ui_asan
	./$(BUILD)/test_ui_asan

clean:
	rm -rf $(BUILD)
