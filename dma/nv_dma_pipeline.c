// SPDX-License-Identifier: GPL-2.0
#include <linux/kthread.h>
#include <linux/workqueue.h>
#include "nv_copy.h"

static unsigned int rounds = 4, channels = 1;
static bool background;
module_param(rounds, uint, 0444);
module_param(channels, uint, 0444);
module_param(background, bool, 0444);

struct copy_lane {
	struct dma_chan *chan;
	struct work_struct work;
	int result;
};

static struct copy_lane lanes[8];
static atomic_t stopping = ATOMIC_INIT(0);
static DECLARE_COMPLETION(finished);
static int result;

static void copy_work(struct work_struct *work)
{
	struct copy_lane *lane = container_of(work, struct copy_lane, work);
	unsigned int i;

	for (i = 0; i < rounds && !atomic_read(&stopping); i++) {
		lane->result = nv_copy_run(lane->chan, &stopping);
		if (lane->result) {
			atomic_set(&stopping, 1);
			break;
		}
	}
}

static int producer(void *unused)
{
	unsigned int i;

	for (i = 0; i < channels; i++)
		queue_work(system_unbound_wq, &lanes[i].work);
	for (i = 0; i < channels; i++) {
		flush_work(&lanes[i].work);
		if (lanes[i].result && (!result || result == -ECANCELED))
			result = lanes[i].result;
		dma_release_channel(lanes[i].chan);
	}
	if (!result && atomic_read(&stopping))
		result = -ECANCELED;
	pr_info("nv_dma_pipeline: channels=%u result=%d\n", channels, result);
	kthread_complete_and_exit(&finished, result);
}

static int __init pipeline_init(void)
{
	struct task_struct *task;
	unsigned int i;
	int ret = -ENODEV;

	if (!rounds || rounds > 64 || !channels || channels > ARRAY_SIZE(lanes))
		return -EINVAL;
	for (i = 0; i < channels; i++) {
		lanes[i].chan = nv_copy_channel();
		if (!lanes[i].chan)
			goto release;
		INIT_WORK(&lanes[i].work, copy_work);
	}
	task = kthread_run(producer, NULL, "nv_dma_copy");
	if (IS_ERR(task)) {
		ret = PTR_ERR(task);
		goto release;
	}
	if (background)
		return 0;
	if (wait_for_completion_interruptible(&finished)) {
		atomic_set(&stopping, 1);
		wait_for_completion(&finished);
		return -EINTR;
	}
	/* Keep the completion signalled for the module exit path. */
	complete(&finished);
	return result;
release:
	while (i)
		dma_release_channel(lanes[--i].chan);
	return ret;
}

static void __exit pipeline_exit(void)
{
	atomic_set(&stopping, 1);
	wait_for_completion(&finished);
}
module_init(pipeline_init);
module_exit(pipeline_exit);
MODULE_LICENSE("GPL");
