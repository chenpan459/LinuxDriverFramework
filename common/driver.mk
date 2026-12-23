# SPDX-License-Identifier: GPL-2.0
subsystem := $(notdir $(CURDIR))
.PHONY: all driver app clean
all:
	$(MAKE) -C .. $(subsystem)
driver app clean:
	$(MAKE) -C .. $@-$(subsystem)
