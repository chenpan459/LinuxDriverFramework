# SPDX-License-Identifier: GPL-2.0
modules_platform := nv_panel
apps_platform := nv_test_platform

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_platform))
else ifndef NV_TOP
include ../common/driver.mk
endif
