# SPDX-License-Identifier: GPL-2.0
.PHONY: sdk test-sdk coverage sparse checkpatch stress matrix
sdk_files := lib/libnvdriver.so lib/libnvdriver.a include/nvdriver.h include/nv_fifo_uapi.h
sdk: $(addprefix build/,$(sdk_files))
build/include/%.h: lib/%.h
	mkdir -p $(@D)
	cp $< $@
build/include/nv_fifo_uapi.h: char/nv_fifo_uapi.h
	mkdir -p $(@D)
	cp $< $@
build/lib/nvdriver.o: lib/nvdriver.c build/include/nvdriver.h build/include/nv_fifo_uapi.h build/bin/.compiler
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) -Ibuild/include -fPIC -c $< -o $@
build/lib/libnvdriver.so: build/lib/nvdriver.o
	$(CC) -shared $(LDFLAGS) $< $(LDLIBS) -o $@
build/lib/libnvdriver.a: build/lib/nvdriver.o
	$(CROSS_COMPILE)ar rcs $@ $<
build/bin/nv_test_fifo: char/nv_fifo_uapi.h
test-sdk: sdk
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -Ibuild/include tests/sdk.c build/lib/libnvdriver.a $(LDFLAGS) $(LDLIBS) -o build/bin/test-sdk
	build/bin/test-sdk
coverage:
	mkdir -p build/coverage
	cd build/coverage && $(CC) --coverage -I../../lib -I../../char -c ../../lib/nvdriver.c
	cd build/coverage && $(CC) --coverage -I../../lib -I../../char ../../tests/sdk.c nvdriver.o -o sdk && ./sdk && gcov nvdriver.c
stress:
	$(PYTHON) tests/fifo.py
sparse:
	$(MAKE) driver C=2 CHECK=sparse
checkpatch:
	perl "$(KERNEL_SRC)/scripts/checkpatch.pl" --no-tree -f $(filter %.c %.h,$(sources))
matrix:
	@test -n "$(KERNEL_TREES)" || { echo 'Set KERNEL_TREES to kernel build directories'; exit 1; }
	@set -e; for tree in $(KERNEL_TREES); do \
		dest="build/matrix/$$(realpath "$$tree" | tr / _)"; \
		$(MAKE) driver KERNEL_SRC="$$tree" OBJ="$$dest/obj" KO_DIR="$$dest/ko"; \
	done

.PHONY: kunit
kunit: compiler
	@grep -Eq '^CONFIG_KUNIT=[ym]' "$(KERNEL_SRC)/.config" || { echo "CONFIG_KUNIT required"; exit 1; }
	mkdir -p build/kunit
	cp tests/Kbuild tests/nv_fifo_kunit.c char/nv_fifo_*.h block/nv_ram_io.h build/kunit/
	$(MAKE) -C "$(KERNEL_SRC)" M="$(CURDIR)/build/kunit" $(if $(kernel_cc),CC="$(kernel_cc)") modules
