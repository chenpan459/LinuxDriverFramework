// SPDX-License-Identifier: GPL-2.0
/*
 * User-space test for nv_char_echo.ko (/dev/nv_echo)
 *
 *   sudo insmod build/ko/nv_char_core.ko && sudo insmod build/ko/nv_char_echo.ko
 *   build/bin/nv_test_echo "hello"
 *   sudo rmmod nv_char_echo
 */

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/uio.h>

#define DEV_PATH	"/dev/nv_echo"

static int test_vectors(int fd, const char *msg)
{
	char buf[4096];
	size_t len = strlen(msg);
	size_t split = len / 2;
	struct iovec src[] = {
		{ (void *)msg, split }, { (void *)(msg + split), len - split }
	};
	struct iovec dst[] = {
		{ buf, len - split }, { buf + len - split, split }
	};

	if (lseek(fd, 0, SEEK_SET) < 0 || writev(fd, src, 2) != (ssize_t)len ||
	    lseek(fd, 0, SEEK_SET) < 0 || readv(fd, dst, 2) != (ssize_t)len)
		return -1;
	return memcmp(buf, msg, len);
}

int main(int argc, char **argv)
{
	const char *msg = (argc > 1) ? argv[1] : "hello nv_echo";
	char buf[4096];
	ssize_t wn, rn;
	int fd;

	if (!*msg || strlen(msg) >= sizeof(buf)) {
		fprintf(stderr, "Expected 1 to 4095 bytes\n");
		return 1;
	}
	fd = open(DEV_PATH, O_RDWR);
	if (fd < 0) {
		fprintf(stderr, "open %s: %s (load nv_char_echo.ko first)\n",
			DEV_PATH, strerror(errno));
		return 1;
	}

	wn = write(fd, msg, strlen(msg));
	if (wn < 0) {
		perror("write");
		close(fd);
		return 1;
	}

	if (lseek(fd, 0, SEEK_SET) < 0) {
		perror("lseek");
		close(fd);
		return 1;
	}

	memset(buf, 0, sizeof(buf));
	rn = read(fd, buf, sizeof(buf) - 1);

	if (rn < 0) {
		perror("read");
		close(fd);
		return 1;
	}

	if ((size_t)rn != strlen(msg) || memcmp(buf, msg, rn) != 0) {
		close(fd);
		fprintf(stderr, "FAIL: expected \"%s\", got \"%.*s\"\n",
			msg, (int)rn, buf);
		return 1;
	}

	if (test_vectors(fd, msg)) {
		fprintf(stderr, "FAIL: writev/readv mismatch\n");
		close(fd);
		return 1;
	}
	close(fd);
	printf("PASS: scalar and vector I/O, wrote %zd bytes, read back \"%s\"\n", wn, buf);
	return 0;
}
