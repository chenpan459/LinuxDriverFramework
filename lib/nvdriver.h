/* SPDX-License-Identifier: GPL-2.0 */
#ifndef NVDRIVER_H
#define NVDRIVER_H
#include "nv_fifo_uapi.h"
int nv_fifo_open(int nonblock);
int nv_fifo_wait(int fd, int timeout_ms);
int nv_fifo_status_get(int fd, struct nv_fifo_status *out);
const struct nv_fifo_status *nv_fifo_map(int fd);
int nv_fifo_snapshot(const struct nv_fifo_status *page, struct nv_fifo_status *out);
int nv_fifo_unmap(const struct nv_fifo_status *page);
#endif
