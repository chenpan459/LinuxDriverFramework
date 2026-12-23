// SPDX-License-Identifier: GPL-2.0
#include <assert.h>
#include <errno.h>
#include <unistd.h>
#include "nvdriver.h"

int main(void)
{
	struct nv_fifo_status page = { .version = NV_FIFO_ABI, .capacity = 8 };
	struct nv_fifo_status out;
	int fd[2];

	assert(!nv_fifo_snapshot(&page, &out) && out.capacity == 8);
	page.sequence++;
	assert(nv_fifo_snapshot(&page, &out) < 0 && errno == EAGAIN);
	page.sequence++;
	page.used = 9;
	assert(nv_fifo_snapshot(&page, &out) < 0 && errno == EPROTO);
	assert(nv_fifo_snapshot(NULL, &out) < 0 && errno == EINVAL);
	assert(nv_fifo_wait(-1, 0) < 0 && errno == EBADF);
	assert(!pipe(fd));
	assert(!nv_fifo_wait(fd[0], 0));
	assert(write(fd[1], "X", 1) == 1);
	assert(nv_fifo_wait(fd[0], 100) == 1);
	assert(nv_fifo_status_get(fd[0], &out) < 0);
	assert(!nv_fifo_map(fd[0]));
	close(fd[0]);
	close(fd[1]);
	return 0;
}
