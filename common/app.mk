# SPDX-License-Identifier: GPL-2.0
ifeq ($(origin CC),default)
CC := $(CROSS_COMPILE)gcc
endif
CFLAGS ?= -Wall -Wextra -O2
app: $(app_targets)
$(foreach d,$(SUBDIRS),$(eval app-$(d): $(addprefix build/bin/,$(apps_$(d)))))
build/bin:
	mkdir -p $@
# Invalidate only C executables when the selected compiler or flags change.
.PHONY: nv-app-config-force
build/bin/.compiler: nv-app-config-force | build/bin
	@printf '%s\n' "$(ARCH)" "$(CC)" "$(CPPFLAGS)" "$(CFLAGS)" "$(LDFLAGS)" "$(LDLIBS)" > $@.tmp
	@if cmp -s $@.tmp $@; then $(RM) $@.tmp; else mv $@.tmp $@; fi
build/bin/%: app/%.c build/bin/.compiler | build/bin
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(LDFLAGS) $(LDLIBS) -o $@
build/bin/%: app/%.sh | build/bin
	install -m 755 $< $@

build/bin/nv_modules.sh: scripts/nv_modules.sh | build/bin
	install -m 644 $< $@
$(app_targets): build/bin/nv_modules.sh
