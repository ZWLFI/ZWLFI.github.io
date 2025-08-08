// SPDX-License-Identifier: GPL-2.0
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/netdevice.h>
#include <linux/pci.h>
#include <linux/debugfs.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/mm.h>
#include <linux/rtnetlink.h>

#include "platos_igb_uapi.h"

#define DRV_NAME "igb_platos"
#define ROOT_DIR "platos_nb"

static char *ifname;
module_param(ifname, charp, 0444);
MODULE_PARM_DESC(ifname, "Target igb interface name (e.g., enp3s0f0)");

struct platos_ctx {
	struct net_device *netdev;
	struct pci_dev *pdev;
	resource_size_t bar0_start;
	resource_size_t bar0_len;
	struct dentry *root;
	struct dentry *file;
	int mode_user; /* 0=kernel,1=user */
	struct platos_ioc_st last_comm;
};

static struct dentry *platos_root_dir;
static struct platos_ctx gctx;

static int platos_open(struct inode *inode, struct file *file)
{
	file->private_data = inode->i_private;
	return 0;
}

static ssize_t platos_read(struct file *filp, char __user *buffer,
                          size_t count, loff_t *ppos)
{
	struct platos_ctx *ctx = filp->private_data;
	char buf[256];
	int len;
	if (*ppos)
		return 0;
	len = scnprintf(buf, sizeof(buf),
			"%s\nmode:%s\nbar0:%pa len:%pa\n",
			ctx->netdev->name,
			ctx->mode_user ? "user" : "kernel",
			&ctx->bar0_start, &ctx->bar0_len);
	if (len > count)
		return -ENOSPC;
	if (copy_to_user(buffer, buf, len))
		return -EFAULT;
	*ppos = len;
	return len;
}

static int platos_mmap(struct file *filp, struct vm_area_struct *vma)
{
	struct platos_ctx *ctx = filp->private_data;
	unsigned long size = vma->vm_end - vma->vm_start;
	phys_addr_t phys = ctx->bar0_start + ((phys_addr_t)vma->vm_pgoff << PAGE_SHIFT);
	if ((phys + size) > (ctx->bar0_start + ctx->bar0_len))
		return -EINVAL;
	vma->vm_page_prot = pgprot_noncached(vma->vm_page_prot);
	if (remap_pfn_range(vma, vma->vm_start, (phys >> PAGE_SHIFT), size, vma->vm_page_prot))
		return -EAGAIN;
	return 0;
}

static void switch_mode(struct platos_ctx *ctx, int user)
{
	if (ctx->mode_user == user)
		return;
	rtnl_lock();
	if (user)
		dev_close(ctx->netdev);
	else
		dev_open(ctx->netdev, NULL);
	rtnl_unlock();
	ctx->mode_user = user;
}

static long platos_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct platos_ctx *ctx = file->private_data;
	switch (cmd) {
	case PLATOS_NIC_IOC_SET_MODE: {
		int mode;
		if (copy_from_user(&mode, (void __user *)arg, sizeof(mode)))
			return -EFAULT;
		switch_mode(ctx, !!mode);
		return 0;
	}
	case PLATOS_NIC_IOC_GET_MODE: {
		int mode = ctx->mode_user;
		if (copy_to_user((void __user *)arg, &mode, sizeof(mode)))
			return -EFAULT;
		return 0;
	}
	case PLATOS_NIC_IOC_COMM: {
		struct platos_ioc_st comm;
		if (copy_from_user(&comm, (void __user *)arg, sizeof(comm)))
			return -EFAULT;
		ctx->last_comm = comm;
		return 0;
	}
	case PLATOS_NIC_IOC_GET_INFO: {
		struct platos_nic_info_st info = {0};
		/* Minimal info; extend as needed */
		info.caps = 0;
		info.hw_dma_cap = 1; /* placeholder */
		info.dev_type = 0; /* i350 */
		if (copy_to_user((void __user *)arg, &info, sizeof(info)))
			return -EFAULT;
		return 0;
	}
	default:
		return -ENOTTY;
	}
}

static int platos_release(struct inode *inode, struct file *file)
{
	struct platos_ctx *ctx = file->private_data;
	if (ctx->last_comm.disable_on_close) {
		rtnl_lock();
		dev_close(ctx->netdev);
		rtnl_unlock();
	}
	return 0;
}

static const struct file_operations platos_fops = {
	.owner = THIS_MODULE,
	.open = platos_open,
	.read = platos_read,
	.mmap = platos_mmap,
	.unlocked_ioctl = platos_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl = platos_ioctl,
#endif
	.release = platos_release,
	.llseek = no_llseek,
};

static int platos_init_debugfs(struct platos_ctx *ctx)
{
	if (!platos_root_dir) {
		platos_root_dir = debugfs_create_dir(ROOT_DIR, NULL);
		if (IS_ERR_OR_NULL(platos_root_dir))
			return -ENOMEM;
	}
	ctx->root = debugfs_create_dir(ctx->netdev->name, platos_root_dir);
	if (IS_ERR_OR_NULL(ctx->root))
		return -ENOMEM;
	ctx->file = debugfs_create_file("platos", 0600, ctx->root, ctx, &platos_fops);
	if (IS_ERR_OR_NULL(ctx->file))
		return -ENOMEM;
	return 0;
}

static void platos_exit_debugfs(struct platos_ctx *ctx)
{
	if (ctx->root)
		debugfs_remove_recursive(ctx->root);
	ctx->root = NULL;
	ctx->file = NULL;
}

static int __init igb_platos_init(void)
{
	struct net_device *ndev;
	struct pci_dev *pdev;
	int ret;
	if (!ifname) {
		pr_err(DRV_NAME ": ifname parameter is required\n");
		return -EINVAL;
	}
	rtnl_lock();
	ndev = dev_get_by_name(&init_net, ifname);
	rtnl_unlock();
	if (!ndev) {
		pr_err(DRV_NAME ": netdev %s not found\n", ifname);
		return -ENODEV;
	}
	if (!ndev->dev.parent) {
		dev_put(ndev);
		return -ENODEV;
	}
	pdev = to_pci_dev(ndev->dev.parent);
	gctx.netdev = ndev;
	gctx.pdev = pdev;
	gctx.mode_user = 0;
	gctx.bar0_start = pci_resource_start(pdev, 0);
	gctx.bar0_len = pci_resource_len(pdev, 0);
	ret = platos_init_debugfs(&gctx);
	if (ret) {
		dev_put(ndev);
		return ret;
	}
	pr_info(DRV_NAME ": attached to %s bar0=%pa len=%pa\n", ifname, &gctx.bar0_start, &gctx.bar0_len);
	return 0;
}

static void __exit igb_platos_exit(void)
{
	platos_exit_debugfs(&gctx);
	if (gctx.netdev)
		dev_put(gctx.netdev);
}

module_init(igb_platos_init);
module_exit(igb_platos_exit);

MODULE_AUTHOR("platos");
MODULE_DESCRIPTION("DebugFS control for Intel igb/i350 (platos)");
MODULE_LICENSE("GPL");