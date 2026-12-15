CC ?= gcc
CFLAGS ?= -Wall -Wextra

SRC_DIR := src
BUILD_DIR := build

SRCS := $(wildcard $(SRC_DIR)/*.c)

TARGET := $(BUILD_DIR)/grepsh

.PHONY: all clean

all: $(TARGET)

$(TARGET): 
	mkdir $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SRCS) -o $@

clean: 
	rm -rf $(BUILD_DIR)
