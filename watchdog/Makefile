# SPDX-License-Identifier: GPL-2.0
modules_watchdog := nv_gpio_wdt
apps_watchdog := nv_test_watchdog

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_watchdog))
else ifndef NV_TOP
include ../common/driver.mk
endif
