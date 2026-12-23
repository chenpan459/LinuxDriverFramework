# SPDX-License-Identifier: GPL-2.0
modules_uart := nv_uart_core nv_uart_demo
apps_uart := nv_test_uart nv_test_uart_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_uart))
nv_uart_core-y := nv_uart.o
else ifndef NV_TOP
include ../common/driver.mk
endif
