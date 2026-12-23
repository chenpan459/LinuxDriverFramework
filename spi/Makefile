# SPDX-License-Identifier: GPL-2.0
modules_spi := nv_spi_core nv_spi_demo nv_spi_adxl
apps_spi := nv_test_spi nv_test_spi_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_spi))
nv_spi_core-y := nv_spi.o
else ifndef NV_TOP
include ../common/driver.mk
endif
