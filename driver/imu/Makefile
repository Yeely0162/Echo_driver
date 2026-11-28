# SPDX-License-Identifier: GPL-2.0
#
# Standalone Echo Nano MPU6500 userspace driver package.
#
# This folder is self-contained (flat layout, no include/src subdirectories)
# so it can be copied to a fresh board and installed with install.sh.
#
# Native build on the board:
#   make
#   make test
#
# Cross build from the project host:
#   make CC=aarch64-linux-gnu-gcc AR=aarch64-linux-gnu-ar
#
# Install / uninstall (these call install.sh / uninstall.sh):
#   make install
#   make uninstall

CC ?= gcc
AR ?= ar
PREFIX ?= /usr/local
BUILD ?= build

CFLAGS ?= -O2 -g -Wall -Wextra -Wformat=2 -std=gnu11 \
          -fstack-protector-strong
CPPFLAGS ?= -I.
LDFLAGS ?= -Wl,-z,relro,-z,now
LDLIBS ?= -lm

LIB_SRCS := echo_imu.c echo_imu_cal.c echo_imu_math.c
LIB_OBJS := $(patsubst %.c,$(BUILD)/%.o,$(LIB_SRCS))
LIB := $(BUILD)/libechoimu.a

OVERLAY_NAME := echo-nano-mpu6500

.PHONY: all clean test install uninstall check help

all: $(LIB) $(BUILD)/imu_test $(OVERLAY_NAME).dtbo

$(BUILD)/%.o: %.c echo_imu.h echo_imu_internal.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(LIB): $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(AR) rcs $@ $^

$(BUILD)/imu_test: imu_test.c $(LIB) echo_imu.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< -o $@ $(LIB) $(LDFLAGS) $(LDLIBS)

# Device-tree overlay: enables TWI0 and declares the MPU6500 at 0x68.
$(OVERLAY_NAME).dtbo: $(OVERLAY_NAME).dts
	dtc -@ -I dts -O dtb -o $@ $<

test: $(BUILD)/imu_test
	@echo "imu_test builds cleanly; run 'sudo ./$(BUILD)/imu_test -n 5' on the board"

# Quick architecture check of the checked-in prebuilt binary.
check:
	@if [ -x ./imu_test ]; then file ./imu_test; else \
	  echo "no prebuilt ./imu_test; run 'make' to build one"; fi

install: all
	@echo "Installing with install.sh (uses sudo when needed)"
	@./install.sh

uninstall:
	@echo "Uninstalling with uninstall.sh (uses sudo when needed)"
	@./uninstall.sh

clean:
	rm -rf $(BUILD) *.o *.d
	rm -f $(OVERLAY_NAME).dtbo

help:
	@echo "Available targets:"
	@echo "  all       - Build libechoimu.a, imu_test and the DT overlay"
	@echo "  test      - Build and check the tool"
	@echo "  check     - Show the prebuilt binary architecture"
	@echo "  install   - Install driver, header, CLI, udev rule and overlay"
	@echo "  uninstall - Remove installed files (keeps calibration)"
	@echo "  clean     - Remove build output and the generated dtbo"

-include $(LIB_OBJS:.o=.d)
