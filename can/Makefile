# SPDX-License-Identifier: GPL-2.0
modules_can := nv_can_core nv_can_demo
apps_can := nv_test_can nv_test_can_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_can))
nv_can_core-y := nv_can.o
else ifndef NV_TOP
include ../common/driver.mk
endif
