# SPDX-License-Identifier: GPL-2.0
.DEFAULT_GOAL := all
SUBDIRS := char block net pci usb i2c spi uart can adc pwm platform dma rtc watchdog
NV_TOP := 1
include $(addsuffix /Makefile,$(SUBDIRS))

KERNEL_SRC ?= /lib/modules/$(shell uname -r)/build
PYTHON ?= python3
OBJ := build/obj
KO_DIR := build/ko
driver_targets := $(addprefix driver-,$(SUBDIRS))
app_targets := $(addprefix app-,$(SUBDIRS))
clean_targets := $(addprefix clean-,$(SUBDIRS))
SDIO_DIR := bus/sdio
SDIO_KO := build/ko/nv_sdio_demo.ko
SDIO_APPS := build/bin/nv_test_sdio build/bin/nv_test_sdio_sysfs
.PHONY: all driver app clean check test smoke package help overlays clean-dts sdio
.PHONY: driver-sdio app-sdio clean-sdio test-sdio
.PHONY: $(SUBDIRS) $(driver_targets) $(app_targets) $(clean_targets)
all: driver app sdk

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
sources := Kbuild $(wildcard common/*.h) $(foreach d,$(selected),$(d)/Makefile $(wildcard $(d)/*.c $(d)/*.h))
objects := $(foreach d,$(selected),$(addprefix $(OBJ)/$(d)/,$(addsuffix .ko,$(modules_$(d)))))

$(OBJ)/%: %
	mkdir -p $(@D)
	cp $< $@

# Pass CC on the recursive command line so distro Kbuild defaults cannot
# replace a detected compiler. Leave LLVM toolchain selection to Kbuild.
.PHONY: compiler
ifneq ($(filter default undefined,$(origin CC)),)
ifeq ($(LLVM),)
ifneq ($(filter all driver compiler kunit test smoke package driver-sdio sdio $(SUBDIRS) $(driver_targets),$(or $(MAKECMDGOALS),all)),)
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
	mkdir -p $(KO_DIR)
	cp $(objects) $(KO_DIR)/

$(driver_targets): driver
$(SUBDIRS): %: driver app-%

# SDIO is an optional nested bus extension. Keep it out of the default
# 15-subsystem build because some target kernels do not enable MMC/SDIO.
sdio: driver-sdio app-sdio

driver-sdio: compiler
	$(MAKE) -C $(SDIO_DIR)/driver KERNEL_SRC="$(KERNEL_SRC)" $(if $(kernel_cc),CC="$(kernel_cc)")
	mkdir -p build/ko
	cp $(SDIO_DIR)/driver/nv_sdio_demo.ko $(SDIO_KO)

app-sdio:
	$(MAKE) -C $(SDIO_DIR)/app CC="$(CC)" CFLAGS="$(CFLAGS)"
	mkdir -p build/bin
	cp $(SDIO_DIR)/app/bin/nv_test_sdio $(SDIO_DIR)/app/bin/nv_test_sdio_sysfs build/bin/

clean-sdio:
	if test -d "$(KERNEL_SRC)"; then $(MAKE) -C $(SDIO_DIR)/driver KERNEL_SRC="$(KERNEL_SRC)" clean; fi
	$(MAKE) -C $(SDIO_DIR)/app clean
	$(RM) $(SDIO_KO) $(SDIO_APPS)

test-sdio: sdio
	$(SDIO_DIR)/app/bin/nv_test_sdio_sysfs

include common/app.mk
include common/sdk.mk

$(clean_targets): clean-%:
	$(RM) -r $(OBJ)/$*
	$(RM) $(addprefix build/ko/,$(addsuffix .ko,$(modules_$*))) $(addprefix build/bin/,$(apps_$*))

clean:
	$(RM) -r build/kunit build/lib build/include build/matrix build/coverage build/obj build/ko build/bin build/dtbo build/LinuxDriverFramework.tar.gz
	$(MAKE) clean-sdio

overlays:
	$(MAKE) -C dts
clean-dts:
	$(MAKE) -C dts clean
check:
	$(PYTHON) tests/check.py
	$(PYTHON) tests/compiler.py
	$(PYTHON) tests/test_diagnostics.py
ROUNDS ?= 10
.PHONY: fault stress-all lockdep kasan kcsan
fault:
	timeout -k 30 180 $(PYTHON) tests/fault.py
stress-all lockdep kasan kcsan:
	$(PYTHON) tests/diagnostics.py $(if $(filter stress-all,$@),stress,$@) "$(ROUNDS)"

.PHONY: test-sysfs
test-sysfs: app-adc app-pwm
	$(PYTHON) tests/sysfs.py
test: check test-sdk test-sysfs smoke
smoke: all
	sh tests/smoke.sh
# Use the manifests so removed drivers and local files cannot enter a release.
package: all overlays
	tar -czf build/LinuxDriverFramework.tar.gz -C build \
		$(foreach d,$(SUBDIRS),$(addprefix ko/,$(addsuffix .ko,$(modules_$(d))))) \
		$(foreach d,$(SUBDIRS),$(addprefix bin/,$(apps_$(d)))) bin/nv_modules.sh $(sdk_files) \
		$(patsubst dts/%.dtso,dtbo/%.dtbo,$(wildcard dts/*.dtso))
help:
	@echo "Ubuntu: setup-preview setup setup-build"
	@echo "all driver compiler app overlays check test-sysfs test package clean"
	@echo "sdk test-sdk stress coverage kunit sparse checkpatch matrix"
	@echo "After build (root): fault stress-all lockdep kasan kcsan ROUNDS=10"
	@echo "Subsystems: $(SUBDIRS)"
	@echo "Optional bus: sdio / driver-sdio / app-sdio / test-sdio"
	@echo "Example: make i2c / driver-i2c / app-i2c / clean-i2c"
