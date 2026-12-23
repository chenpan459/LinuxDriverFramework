# SPDX-License-Identifier: GPL-2.0
modules_net := nv_net_core nv_net_dummy nv_net_napi
apps_net := nv_test_net

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_net))
nv_net_core-y := nv_net.o
else ifndef NV_TOP
include ../common/driver.mk
endif
