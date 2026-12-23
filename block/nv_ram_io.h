/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NV_RAM_IO_H
#define NV_RAM_IO_H
#include <linux/highmem.h>
#include <linux/spinlock.h>
#include <linux/bvec.h>

struct nv_ram_locks {
	spinlock_t stripe[64];
};

static inline void nv_ram_init(struct nv_ram_locks *locks)
{
	unsigned int i;

	for (i = 0; i < ARRAY_SIZE(locks->stripe); i++)
		spin_lock_init(&locks->stripe[i]);
}

/* Both segment iterators supply a single mapped page. The disk offset may
 * cross a different page boundary, so split at each backing page.
 */
static inline void nv_ram_copy(struct nv_ram_locks *locks, void *ram, size_t off,
			       const struct bio_vec *bv, bool write)
{
	void *base = kmap_local_page(bv->bv_page);
	void *buf = base + bv->bv_offset;
	size_t left = bv->bv_len;

	while (left) {
		unsigned int idx = (off >> PAGE_SHIFT) % ARRAY_SIZE(locks->stripe);
		size_t n = min_t(size_t, left, PAGE_SIZE - offset_in_page(off));
		unsigned long flags;

		spin_lock_irqsave(&locks->stripe[idx], flags);
		if (write)
			memcpy(ram + off, buf, n);
		else
			memcpy(buf, ram + off, n);
		spin_unlock_irqrestore(&locks->stripe[idx], flags);
		off += n;
		buf += n;
		left -= n;
	}
	kunmap_local(base);
}
#endif
