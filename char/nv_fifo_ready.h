/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NV_FIFO_READY_H
#define NV_FIFO_READY_H
#include <linux/types.h>

static inline bool nv_fifo_ready(unsigned int used, unsigned int capacity, bool write)
{
	return write ? used < capacity : used > 0;
}
#endif
