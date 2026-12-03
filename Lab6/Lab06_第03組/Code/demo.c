#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/fs.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#define MAJOR_NUM   60
#define MODULE_NAME "demo"

static int iCount = 0;
static char userChar[100];

/* open / release：記錄事件 */
static int drv_open(struct inode *inode, struct file *filp)
{
	pr_info("device open\n");
	return 0;
}

static int drv_release(struct inode *inode, struct file *filp)
{
	pr_info("device close\n");
	return 0;
}

/* read：記錄事件，回傳 0 代表 EOF */
static ssize_t drv_read(struct file *filp, char __user *buf, size_t count, loff_t *ppos)
{
	pr_info("device read\n");
	return 0;
}

/* write：印出呼叫次數與大小，將 user space 資料複製到 kernel 後印出 */
static ssize_t drv_write(struct file *filp, const char __user *buf, size_t count, loff_t *ppos)
{
	size_t len = min(count, sizeof(userChar) - 1);

	pr_info("device write\n");
	pr_info("%d\n", iCount);
	pr_info("W_buf_size: %d\n", (int)count);
	if (copy_from_user(userChar, buf, len))
		return -EFAULT;
	userChar[len] = '\0';
	userChar[strcspn(userChar, "\n")] = '\0';
	pr_info("buf: %s\n", userChar);
	iCount++;
	return count;
}

/* ioctl：stdio 開檔後會以 ioctl 檢查是否為終端機，回傳 -ENOTTY */
static long drv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	pr_info("device ioctl\n");
	return -ENOTTY;
}

static const struct file_operations drv_fops = {
	.owner          = THIS_MODULE,
	.read           = drv_read,
	.write          = drv_write,
	.unlocked_ioctl = drv_ioctl,
	.open           = drv_open,
	.release        = drv_release,
};

/* 掛載時註冊 major 60，卸載時取消註冊 */
static int __init demo_init(void)
{
	if (register_chrdev(MAJOR_NUM, MODULE_NAME, &drv_fops) < 0) {
		pr_err("%s: can't get major %d\n", MODULE_NAME, MAJOR_NUM);
		return -EBUSY;
	}
	pr_info("%s: started\n", MODULE_NAME);
	return 0;
}

static void __exit demo_exit(void)
{
	unregister_chrdev(MAJOR_NUM, MODULE_NAME);
	pr_info("%s: removed\n", MODULE_NAME);
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Lab6 char device driver");
