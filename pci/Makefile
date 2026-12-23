# SPDX-License-Identifier: GPL-2.0
modules_pci := nv_pci_core nv_pci_demo
apps_pci := nv_test_pci

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_pci))
nv_pci_core-y := nv_pci.o
else ifndef NV_TOP
include ../common/driver.mk
endif
