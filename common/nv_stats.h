/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NV_STATS_H
#define NV_STATS_H
#include <linux/atomic.h>
#include <linux/debugfs.h>
#include <linux/seq_file.h>

/* Embed in a zeroed device context. Remove debugfs before freeing it. */
struct nv_stats {
	atomic64_t rx_bytes, tx_bytes, errors, drops, interrupts, recoveries;
};

static int nv_stats_show(struct seq_file *s, void *unused)
{
	struct nv_stats *st = s->private;

#define NV_COUNTER(field) seq_printf(s, #field " %lld\n", atomic64_read(&st->field))
	NV_COUNTER(rx_bytes);
	NV_COUNTER(tx_bytes);
	NV_COUNTER(errors);
	NV_COUNTER(drops);
	NV_COUNTER(interrupts);
	NV_COUNTER(recoveries);
#undef NV_COUNTER
	return 0;
}
DEFINE_SHOW_ATTRIBUTE(nv_stats);

static inline void nv_stats_add(struct dentry *dir, struct nv_stats *stats)
{
	if (!IS_ERR_OR_NULL(dir))
		debugfs_create_file("stats", 0444, dir, stats, &nv_stats_fops);
}
#endif
