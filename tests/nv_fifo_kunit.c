// SPDX-License-Identifier: GPL-2.0
#include <kunit/test.h>
#include "nv_fifo_uapi.h"
#include "nv_fifo_ready.h"
#include "nv_ram_io.h"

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
static void ram_cross_page(struct kunit *test)
{
	struct nv_ram_locks *locks;
	struct bio_vec bv;
	struct page *page;
	u8 *ram, *data;
	size_t off = PAGE_SIZE - 512;

	locks = kunit_kzalloc(test, sizeof(*locks), GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, locks);
	ram = kunit_kzalloc(test, 2 * PAGE_SIZE, GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, ram);
	page = alloc_page(GFP_KERNEL);
	KUNIT_ASSERT_NOT_NULL(test, page);
	nv_ram_init(locks);
	bvec_set_page(&bv, page, 1024, 128);
	data = page_address(page);
	memset(data + 128, 0xa5, 1024);
	nv_ram_copy(locks, ram, off, &bv, true);
	KUNIT_EXPECT_EQ(test, ram[off - 1], 0);
	KUNIT_EXPECT_EQ(test, ram[off + 1024], 0);
	memset(data, 0, PAGE_SIZE);
	nv_ram_copy(locks, ram, off, &bv, false);
	KUNIT_EXPECT_PTR_EQ(test, memchr_inv(data + 128, 0xa5, 1024), NULL);
	__free_page(page);
}

static struct kunit_case ram_cases[] = {
	KUNIT_CASE(ram_cross_page),
	{}
};

static struct kunit_suite ram_suite = {
	.name = "nv_ram",
	.test_cases = ram_cases,
};
kunit_test_suites(&suite, &ram_suite);
MODULE_LICENSE("GPL");
