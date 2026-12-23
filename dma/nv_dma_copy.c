// SPDX-License-Identifier: GPL-2.0
#include "nv_copy.h"

static void __exit copy_exit(void) {}
module_init(nv_copy_once);
module_exit(copy_exit);
MODULE_LICENSE("GPL");
