# SPDX-License-Identifier: GPL-2.0
modules_i2c := nv_i2c_core nv_i2c_demo nv_i2c_adxl
apps_i2c := nv_test_i2c nv_test_i2c_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_i2c))
nv_i2c_core-y := nv_i2c.o
else ifndef NV_TOP
include ../common/driver.mk
endif
