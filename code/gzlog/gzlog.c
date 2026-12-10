// SPDX-License-Identifier: GPL-2.0
/* TB375FC: expose the GenieZone log buffer (reserved, not no-map) read-only via debugfs */
#include <linux/module.h>
#include <linux/io.h>
#include <linux/debugfs.h>

static unsigned long phys = 0x33d600000UL;
module_param(phys, ulong, 0444);
static unsigned long size = 0x41000UL;
module_param(size, ulong, 0444);

static void *base;
static struct debugfs_blob_wrapper blob;
static struct dentry *dent;

static int __init gzlog_init(void)
{
	base = memremap(phys, size, MEMREMAP_WB);
	if (!base)
		return -ENOMEM;
	blob.data = base;
	blob.size = size;
	dent = debugfs_create_blob("gzlog", 0400, NULL, &blob);
	pr_info("gzlog: 0x%lx + 0x%lx at /sys/kernel/debug/gzlog\n", phys, size);
	return 0;
}

static void __exit gzlog_exit(void)
{
	debugfs_remove(dent);
	memunmap(base);
}

module_init(gzlog_init);
module_exit(gzlog_exit);
MODULE_LICENSE("GPL");
