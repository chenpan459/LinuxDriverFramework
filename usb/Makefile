# SPDX-License-Identifier: GPL-2.0
modules_usb := nv_usb_core nv_usb_demo
apps_usb := nv_test_usb

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_usb))
nv_usb_core-y := nv_usb.o
else ifndef NV_TOP
include ../common/driver.mk
endif
