/* SPDX-License-Identifier: GPL-2.0 WITH Linux-syscall-note */
#ifndef NV_FIFO_UAPI_H
#define NV_FIFO_UAPI_H
#include <linux/ioctl.h>
#include <linux/types.h>
#define NV_FIFO_ABI 1
struct nv_fifo_status {
	__u32 sequence;
	__u32 version;
	__u32 capacity;
	__u32 used;
	__aligned_u64 written;
	__aligned_u64 read;
};
#define NV_FIFO_STATUS _IOR('N', 0x20, struct nv_fifo_status)
#endif
