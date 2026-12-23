// SPDX-License-Identifier: GPL-2.0
#include "nv_copy.h"

static int __init nv_copy_once(void)
{
	struct dma_chan *chan = nv_copy_channel();
	int ret;

	if (!chan)
		return -ENODEV;
	ret = nv_copy_run(chan, NULL);
	dma_release_channel(chan);
	return ret;
}

static void __exit copy_exit(void) {}
module_init(nv_copy_once);
module_exit(copy_exit);
MODULE_LICENSE("GPL");
