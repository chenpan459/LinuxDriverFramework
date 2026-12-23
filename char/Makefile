# SPDX-License-Identifier: GPL-2.0
modules_char := nv_char_core nv_char_demo nv_char_echo nv_char_misc_echo nv_char_plat nv_char_selftest nv_char_fifo
apps_char := nv_test_demo nv_test_echo nv_test_misc nv_test_plat nv_test_fifo

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_char))
nv_char_core-y := nv_char.o
ccflags-y += -I$(src)
else ifndef NV_TOP
include ../common/driver.mk
endif
