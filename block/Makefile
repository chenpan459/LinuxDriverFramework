# SPDX-License-Identifier: GPL-2.0
modules_block := nv_block_core nv_block_ram nv_block_mq
apps_block := nv_test_ram

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_block))
nv_block_core-y := nv_block.o
else ifndef NV_TOP
include ../common/driver.mk
endif
