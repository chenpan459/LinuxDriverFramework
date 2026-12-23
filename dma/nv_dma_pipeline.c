// SPDX-License-Identifier: GPL-2.0
#include <linux/kthread.h>
#include <linux/workqueue.h>
#include "nv_copy.h"

static unsigned int rounds = 4;
module_param(rounds, uint, 0444);
static int result;
static DECLARE_COMPLETION(finished);

static void copy_work(struct work_struct *work)
{
	result = nv_copy_once();
}

static DECLARE_WORK(job, copy_work);

static int producer(void *unused)
{
	unsigned int i;

	for (i = 0; i < rounds && !kthread_should_stop(); i++) {
		schedule_work(&job);
		flush_work(&job);
		if (result)
			break;
	}
	complete(&finished);
	while (!kthread_should_stop())
		schedule_timeout_interruptible(HZ);
	return 0;
}

static int __init pipeline_init(void)
{
	struct task_struct *task;

	if (!rounds || rounds > 64)
		return -EINVAL;
	task = kthread_run(producer, NULL, "nv_dma_copy");
	if (IS_ERR(task))
		return PTR_ERR(task);
	wait_for_completion(&finished);
	kthread_stop(task);
	return result;
}

static void __exit pipeline_exit(void) {}
module_init(pipeline_init);
module_exit(pipeline_exit);
MODULE_LICENSE("GPL");
