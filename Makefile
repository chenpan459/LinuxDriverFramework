# SPDX-License-Identifier: GPL-2.0
<<<<<<< HEAD
#
#   make all      # 各子系统 driver + app
#   make driver   # 仅内核模块
#   make app      # 仅用户态应用
#   make clean

SUBDIRS := char block net bus/pci bus/usb bus/i2c bus/spi bus/uart bus/can bus/sdio pwm iio/adc

.PHONY: all driver app clean $(SUBDIRS)
=======
.DEFAULT_GOAL := all
SUBDIRS := char block net pci usb i2c spi uart can adc pwm platform dma rtc watchdog
NV_TOP := 1
include $(addsuffix /Makefile,$(SUBDIRS))
>>>>>>> 47104a9 (core)

KERNEL_SRC ?= /lib/modules/$(shell uname -r)/build
PYTHON ?= python3
OBJ := build/obj
driver_targets := $(addprefix driver-,$(SUBDIRS))
app_targets := $(addprefix app-,$(SUBDIRS))
clean_targets := $(addprefix clean-,$(SUBDIRS))
.PHONY: all driver app clean check test smoke package help overlays clean-dts
.PHONY: $(SUBDIRS) $(driver_targets) $(app_targets) $(clean_targets)
all: driver app

.PHONY: setup setup-preview setup-build
setup setup-preview:
	KERNEL_SRC="$(KERNEL_SRC)" sh scripts/setup.sh $(if $(filter setup-preview,$@),--dry-run)
setup-build: setup
	$(MAKE) all

# Combine concurrent selections into one kbuild/modpost invocation.
selected := $(filter $(SUBDIRS),$(MAKECMDGOALS)) $(patsubst driver-%,%,$(filter $(driver_targets),$(MAKECMDGOALS)))
ifneq ($(filter all driver test smoke package,$(MAKECMDGOALS)),)
selected := $(SUBDIRS)
endif
selected := $(if $(strip $(selected)),$(sort $(selected)),$(SUBDIRS))
sources := Kbuild $(foreach d,$(selected),$(d)/Makefile $(wildcard $(d)/*.c $(d)/*.h))
objects := $(foreach d,$(selected),$(addprefix $(OBJ)/$(d)/,$(addsuffix .ko,$(modules_$(d)))))

$(OBJ)/%: %
	mkdir -p $(@D)
	cp $< $@

# Pass CC on the recursive command line so distro Kbuild defaults cannot
# replace a detected compiler. Leave LLVM toolchain selection to Kbuild.
.PHONY: compiler
ifneq ($(filter default undefined,$(origin CC)),)
ifeq ($(LLVM),)
ifneq ($(filter all driver compiler test smoke package $(SUBDIRS) $(driver_targets),$(or $(MAKECMDGOALS),all)),)
detected_cc := $(shell $(PYTHON) scripts/select_cc.py "$(KERNEL_SRC)" "$(CROSS_COMPILE)")
ifneq ($(filter-out kbuild,$(detected_cc)),)
CC := $(detected_cc)
endif
endif
endif
else
detected_cc := explicit
endif

kernel_cc := $(if $(filter-out kbuild,$(detected_cc)),$(CC))
compiler:
	@test -d "$(KERNEL_SRC)" || { echo "Missing kernel build tree: $(KERNEL_SRC)" >&2; exit 1; }
	@test -n "$(LLVM)$(detected_cc)" || { echo "Ubuntu: run make setup-build" >&2; exit 1; }
	@echo "Kernel compiler: $(or $(kernel_cc),Kbuild default)"

driver: compiler $(addprefix $(OBJ)/,$(sources))
	$(MAKE) -C "$(KERNEL_SRC)" M="$(CURDIR)/$(OBJ)" NV_SUBDIRS="$(selected)" $(if $(kernel_cc),CC="$(kernel_cc)") modules
	mkdir -p build/ko
	cp $(objects) build/ko/

$(driver_targets): driver
$(SUBDIRS): %: driver app-%

include common/app.mk

$(clean_targets): clean-%:
	$(RM) -r $(OBJ)/$*
	$(RM) $(addprefix build/ko/,$(addsuffix .ko,$(modules_$*))) $(addprefix build/bin/,$(apps_$*))

clean:
	$(RM) -r build/obj build/ko build/bin build/dtbo build/LinuxDriverFramework.tar.gz

overlays:
	$(MAKE) -C dts
clean-dts:
	$(MAKE) -C dts clean
check:
	$(PYTHON) tests/check.py
	$(PYTHON) tests/compiler.py
.PHONY: test-sysfs
test-sysfs: app-adc app-pwm
	$(PYTHON) tests/sysfs.py
test: check test-sysfs smoke
smoke: all
	sh tests/smoke.sh
# Use the manifests so removed drivers and local files cannot enter a release.
package: all overlays
	tar -czf build/LinuxDriverFramework.tar.gz -C build \
		$(foreach d,$(SUBDIRS),$(addprefix ko/,$(addsuffix .ko,$(modules_$(d))))) \
		$(foreach d,$(SUBDIRS),$(addprefix bin/,$(apps_$(d)))) bin/nv_modules.sh \
		$(patsubst dts/%.dtso,dtbo/%.dtbo,$(wildcard dts/*.dtso))
help:
	@echo "Ubuntu: setup-preview setup setup-build"
	@echo "all driver compiler app overlays check test-sysfs test package clean"
	@echo "Subsystems: $(SUBDIRS)"
	@echo "Example: make i2c / driver-i2c / app-i2c / clean-i2c"
