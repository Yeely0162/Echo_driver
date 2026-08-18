# SPDX-License-Identifier: GPL-2.0
#
# Makefile for LG RM692C9 Screen driver
#

# Driver name
MODULE_DRIVER_NAME := sun60i-a733-lg-wing

# Kernel version and build directory
KERNEL_VERSION ?= $(shell uname -r)
KERNEL_DIR ?= /lib/modules/$(KERNEL_VERSION)/build
PWD := $(shell pwd)

# Kernel module
obj-m := panel-visionox-rm692c9.o

# Compilation flags
ccflags-y += -DDEBUG
ccflags-y += -Wno-unused-function
ccflags-y += -Wno-unused-variable

# Default target
all:
	@echo "Building LG RM692C9 panel driver for kernel $(KERNEL_VERSION)"
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) modules
	dtc -@ -I dts -O dtb -o $(MODULE_DRIVER_NAME).dtbo $(MODULE_DRIVER_NAME).dts

# Clean target
clean:
	@echo "Cleaning LG RM692C9 panel driver"
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) clean
	rm -f $(MODULE_DRIVER_NAME).dtbo
	rm -f *.ko *.o *.mod.c *.mod.o *.symvers *.order
	rm -rf .tmp_versions

# Install target
install: all
	@echo "Installing LG RM692C9 panel driver"

	# Install kernel module
	sudo $(MAKE) -C $(KERNEL_DIR) M=$(PWD) modules_install

	# Update module dependency database
	sudo depmod -a

	@echo "Installation completed"
	@echo "Kernel module: /lib/modules/$(KERNEL_VERSION)/extra/panel-visionox-rm692c9.ko"
	@echo "Device tree overlay: /boot/dtb/allwinner/overlay/$(MODULE_DRIVER_NAME).dtbo"

# Uninstall target
uninstall:
	@echo "Uninstalling LG RM692C9 panel driver"

	# Unload kernel module if it is currently loaded
	-sudo modprobe -r panel-visionox-rm692c9

	# Remove kernel module
	sudo rm -f /lib/modules/$(KERNEL_VERSION)/extra/panel-visionox-rm692c9.ko

	# Update module dependency database
	sudo depmod -a

	@echo "Uninstallation completed"

# Load module
load:
	@echo "Loading LG RM692C9 panel driver"
	sudo modprobe panel-visionox-rm692c9

# Unload module
unload:
	@echo "Unloading LG RM692C9 panel driver"
	sudo modprobe -r panel-visionox-rm692c9

# Show module information
info:
	@echo "LG RM692C9 panel driver information:"
	modinfo panel-visionox-rm692c9.ko 2>/dev/null || echo "Module not built yet"

# Help
help:
	@echo "Available targets:"
	@echo "  all       - Build the panel driver module and DTBO"
	@echo "  clean     - Clean build files"
	@echo "  install   - Install the driver module and DTBO"
	@echo "  uninstall - Remove the driver module and DTBO"
	@echo "  load      - Load the driver module"
	@echo "  unload    - Unload the driver module"
	@echo "  info      - Show module information"
	@echo "  help      - Show this help message"

.PHONY: all clean install uninstall load unload info help