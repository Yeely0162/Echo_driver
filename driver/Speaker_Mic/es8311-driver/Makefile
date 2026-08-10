# SPDX-License-Identifier: GPL-2.0-only
#
# ES8311 codec 驱动独立模块 Makefile
#
# 用法（在板子或 Linux 环境执行）：
#   make KERNELDIR=/lib/modules/$(uname -r)/build
#   或指定内核源码树：make KERNELDIR=/path/to/linux-orangepi
#
# 注意：单文件模块只需 obj-m，不要写 es8311-objs（会造成循环依赖）。

obj-m += es8311.o

KERNELDIR ?= /lib/modules/$(shell uname -r)/build
PWD := $(shell pwd)

ccflags-y += -I$(src)

all:
	$(MAKE) -C "$(KERNELDIR)" M="$(PWD)" modules

# 兼容 `make modules` 的调用方式
modules: all

modules_install:
	$(MAKE) -C "$(KERNELDIR)" M="$(PWD)" modules_install

clean:
	$(MAKE) -C "$(KERNELDIR)" M="$(PWD)" clean

.PHONY: all modules modules_install clean
