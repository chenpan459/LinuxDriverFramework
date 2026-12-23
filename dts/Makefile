# SPDX-License-Identifier: GPL-2.0
DTC ?= dtc
OUT := ../build/dtbo
OUTPUT := $(patsubst %.dtso,$(OUT)/%.dtbo,$(wildcard *.dtso))
.PHONY: all clean
all: $(OUTPUT)
$(OUT)/%.dtbo: %.dtso
	mkdir -p $(@D)
	$(DTC) -@ -I dts -O dtb -o $@ $<
clean:
	$(RM) $(OUTPUT)
