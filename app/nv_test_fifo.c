// SPDX-License-Identifier: GPL-2.0
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include "../char/nv_fifo_uapi.h"

#define CHECK(expr) do { if (!(expr)) { \
	fprintf(stderr, "line %d: %s (errno=%d)\n", __LINE__, #expr, errno); \
	return 1; } } while (0)

int main(void)
{
	struct nv_fifo_status info;
	const struct nv_fifo_status *view;
	struct epoll_event ev = { .events = EPOLLIN };
	struct timespec timeout = { .tv_sec = 2 };
	long page = sysconf(_SC_PAGESIZE);
	sigset_t mask;
	unsigned char *src, *dst;
	int fd, ep;
	size_t size;

	fd = open("/dev/nv_fifo", O_RDWR | O_NONBLOCK);
	CHECK(fd >= 0 && page > 0);
	CHECK(!ioctl(fd, NV_FIFO_STATUS, &info));
	CHECK(info.version == NV_FIFO_ABI && !info.used);
	size = info.capacity;
	CHECK(size >= 2 && size <= (1U << 20));
	src = malloc(size);
	dst = malloc(size);
	CHECK(src && dst);
	for (size_t i = 0; i < size; i++)
		src[i] = (unsigned char)(i ^ (i >> 8));
	CHECK(read(fd, dst, 1) < 0 && errno == EAGAIN);
	CHECK(mmap(NULL, page, PROT_WRITE, MAP_SHARED, fd, 0) == MAP_FAILED);
	view = mmap(NULL, page, PROT_READ, MAP_SHARED, fd, 0);
	CHECK(view != MAP_FAILED && view->capacity == size);
	CHECK(mprotect((void *)view, page, PROT_WRITE) < 0);
	ep = epoll_create1(EPOLL_CLOEXEC);
	CHECK(ep >= 0 && !epoll_ctl(ep, EPOLL_CTL_ADD, fd, &ev));
	CHECK(epoll_wait(ep, &ev, 1, 0) == 0);
	sigemptyset(&mask);
	sigaddset(&mask, SIGIO);
	CHECK(!sigprocmask(SIG_BLOCK, &mask, NULL));
	CHECK(!fcntl(fd, F_SETOWN, getpid()));
	CHECK(!fcntl(fd, F_SETFL, O_NONBLOCK | O_ASYNC));
	CHECK(write(fd, src, size) == (ssize_t)size);
	CHECK(sigtimedwait(&mask, NULL, &timeout) == SIGIO);
	CHECK(epoll_wait(ep, &ev, 1, 2000) == 1 && (ev.events & EPOLLIN));
	CHECK(write(fd, src, 1) < 0 && errno == EAGAIN);
	CHECK(read(fd, dst, 1) == 1);
	CHECK(write(fd, src, 1) == 1);
	CHECK(read(fd, dst + 1, size - 1) == (ssize_t)size - 1);
	CHECK(!memcmp(src, dst, size));
	CHECK(read(fd, dst, 1) == 1 && dst[0] == src[0]);
	CHECK(!ioctl(fd, NV_FIFO_STATUS, &info) && !info.used);
	CHECK(!(info.sequence & 1) && !memcmp(&info, view, sizeof(info)));
	CHECK(epoll_wait(ep, &ev, 1, 0) == 0);
	free(src);
	free(dst);
	munmap((void *)view, page);
	close(ep);
	close(fd);
	puts("PASS: FIFO wrap, EAGAIN, epoll, SIGIO, ioctl and mmap");
	return 0;
}
