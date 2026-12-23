/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NV_COMPAT_H
#define NV_COMPAT_H
#include <linux/version.h>

/* The BIO and blk-mq allocators gained a limits argument during the block layer transition. */
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
#define NV_BIO_LIMITS 1
#else
#define NV_BIO_LIMITS 0
#endif
#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 9, 0)
#define NV_MQ_LIMITS 1
#else
#define NV_MQ_LIMITS 0
#endif
#endif
