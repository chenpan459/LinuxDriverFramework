// SPDX-License-Identifier: GPL-2.0
#include <kunit/test.h>
#include "nv_fifo_uapi.h"
#include "nv_fifo_ready.h"

static void fifo_edges(struct kunit *test)
{
	KUNIT_EXPECT_FALSE(test, nv_fifo_ready(0, 8, false));
	KUNIT_EXPECT_TRUE(test, nv_fifo_ready(0, 8, true));
	KUNIT_EXPECT_TRUE(test, nv_fifo_ready(4, 8, false));
	KUNIT_EXPECT_TRUE(test, nv_fifo_ready(4, 8, true));
	KUNIT_EXPECT_TRUE(test, nv_fifo_ready(8, 8, false));
	KUNIT_EXPECT_FALSE(test, nv_fifo_ready(8, 8, true));
}

static void fifo_abi(struct kunit *test)
{
	KUNIT_EXPECT_EQ(test, sizeof(struct nv_fifo_status), (size_t)32);
	KUNIT_EXPECT_EQ(test, offsetof(struct nv_fifo_status, written), (size_t)16);
	KUNIT_EXPECT_EQ(test, _IOC_SIZE(NV_FIFO_STATUS), sizeof(struct nv_fifo_status));
}

static struct kunit_case fifo_cases[] = {
	KUNIT_CASE(fifo_edges),
	KUNIT_CASE(fifo_abi),
	{}
};

static struct kunit_suite suite = {
	.name = "nv_fifo",
	.test_cases = fifo_cases,
};
kunit_test_suite(suite);
MODULE_LICENSE("GPL");
