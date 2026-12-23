# SPDX-License-Identifier: GPL-2.0
modules_rtc := nv_ds1307
apps_rtc := nv_test_rtc

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_rtc))
else ifndef NV_TOP
include ../common/driver.mk
endif
