# SPDX-License-Identifier: GPL-2.0
modules_pwm := nv_pwm_core nv_pwm_demo
apps_pwm := nv_test_pwm nv_test_pwm_sysfs

ifneq ($(KERNELRELEASE),)
obj-m += $(addsuffix .o,$(modules_pwm))
nv_pwm_core-y := nv_pwm.o
# Probe the target header so distribution backports use the correct API.
ifeq ($(shell grep -qw pwmchip_alloc "$(srctree)/include/linux/pwm.h" && echo yes),)
CFLAGS_nv_pwm.o += -DNV_PWM_LEGACY_CHIP
endif
else ifndef NV_TOP
include ../common/driver.mk
endif
