# SPDX-License-Identifier: GPL-2.0
modules_dma := nv_dma_copy nv_dma_pipeline
apps_dma := nv_test_dma

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_dma))
else ifndef NV_TOP
include ../common/driver.mk
endif
