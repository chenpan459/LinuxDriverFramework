# SPDX-License-Identifier: GPL-2.0
modules_adc := nv_adc_core nv_adc_demo
apps_adc := nv_test_adc nv_test_adc_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_adc))
nv_adc_core-y := nv_adc.o
else ifndef NV_TOP
include ../common/driver.mk
endif
