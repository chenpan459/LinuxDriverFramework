// SPDX-License-Identifier: GPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "nvdriver.h"

int nv_fifo_open(int nonblock)
{
	return open("/dev/nv_fifo", O_RDWR | O_CLOEXEC | (nonblock ? O_NONBLOCK : 0));
}

int nv_fifo_wait(int fd, int timeout_ms)
{
	struct pollfd p = { .fd = fd, .events = POLLIN };
	int ret;

	if (fd < 0) {
		errno = EBADF;
		return -1;
	}
	ret = poll(&p, 1, timeout_ms);
	if (ret > 0 && !(p.revents & POLLIN)) {
		errno = p.revents & POLLNVAL ? EBADF : EIO;
		return -1;
	}
	return ret;
}

static int validate(const struct nv_fifo_status *s)
{
	if (s->version == NV_FIFO_ABI && s->capacity && s->used <= s->capacity)
		return 0;
	errno = EPROTO;
	return -1;
}

int nv_fifo_status_get(int fd, struct nv_fifo_status *out)
{
	if (ioctl(fd, NV_FIFO_STATUS, out) < 0)
		return -1;
	return validate(out);
}

const struct nv_fifo_status *nv_fifo_map(int fd)
{
	void *p = mmap(NULL, sysconf(_SC_PAGESIZE), PROT_READ, MAP_SHARED, fd, 0);

	return p == MAP_FAILED ? NULL : p;
}

int nv_fifo_unmap(const struct nv_fifo_status *page)
{
	return munmap((void *)page, sysconf(_SC_PAGESIZE));
}

int nv_fifo_snapshot(const struct nv_fifo_status *page, struct nv_fifo_status *out)
{
	const volatile struct nv_fifo_status *p = page;

	if (!p || !out) {
		errno = EINVAL;
		return -1;
	}
	for (int i = 0; i < 1024; i++) {
		unsigned int seq = __atomic_load_n(&p->sequence, __ATOMIC_ACQUIRE);

		if (seq & 1)
			continue;
		*out = *p;
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&p->sequence, __ATOMIC_RELAXED) == seq)
			return validate(out);
	}
	errno = EAGAIN;
	return -1;
}
