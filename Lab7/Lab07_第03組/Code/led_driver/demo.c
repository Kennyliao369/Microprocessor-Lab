/*
 * demo.c - Lab7 項目一 / 項目四：4 顆 LED 字元裝置驅動 (Jetson TX2, Linux 4.9 L4T)
 *
 * User space 寫入命令到 /dev/demo：
 *   "LED1 on" / "LED1 off"  -> 改變 LED1 狀態
 *   "LED1"                  -> 只選定 LED1（查詢）
 * 之後 read() 回傳 "LED1 Status: 0\n" 或 "LED1 Status: 1\n"
 *
 * GPIO 透過「核心檔案 I/O」寫 /sys/class/gpio 下的 sysfs 屬性控制。
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/mutex.h>

#define DEV_NAME "demo"
#define NUM_LEDS 4

/* LED1..LED4 -> J21 pin 7, 15, 16, 31 */
static const unsigned int led_gpio[NUM_LEDS] = { 396, 255, 296, 298 };
static struct file *led_value[NUM_LEDS];   /* 保持開啟的 gpioN/value */
static bool led_owned[NUM_LEDS];           /* 由本模組 export 的才 unexport */
static int major;
static DEFINE_MUTEX(led_lock);

/* 每次 open 的狀態：選到哪顆 LED 與回覆字串 */
struct led_ctx {
	int led;          /* 0..3，-1 表示尚未選擇 */
	char reply[32];
	size_t len;
};

/* 核心檔案 I/O：每次都從 offset 0 讀寫 */
static ssize_t file_rw(struct file *fp, void *buf, size_t len, bool write)
{
	mm_segment_t old_fs = get_fs();
	loff_t pos = 0;
	ssize_t ret;

	set_fs(KERNEL_DS);
	if (write)
		ret = vfs_write(fp, (const char __user *)buf, len, &pos);
	else
		ret = vfs_read(fp, (char __user *)buf, len, &pos);
	set_fs(old_fs);
	return ret;
}

/* 開啟 sysfs 屬性寫入一段字串，例如 export 寫 "396" */
static int sysfs_write(const char *path, const char *s)
{
	struct file *fp = filp_open(path, O_WRONLY, 0);
	ssize_t ret;

	if (IS_ERR(fp))
		return PTR_ERR(fp);
	ret = file_rw(fp, (void *)s, strlen(s), true);
	filp_close(fp, NULL);
	return ret < 0 ? ret : 0;
}

static int led_setup(int i)
{
	char path[64], num[8];
	int ret;

	snprintf(num, sizeof(num), "%u", led_gpio[i]);
	ret = sysfs_write("/sys/class/gpio/export", num);
	if (ret && ret != -EBUSY)          /* -EBUSY：已被 export，沿用 */
		return ret;
	led_owned[i] = (ret == 0);

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/direction", led_gpio[i]);
	ret = sysfs_write(path, "low");    /* 設為輸出且初值 0（熄滅） */
	if (ret)
		goto unexport;

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/value", led_gpio[i]);
	led_value[i] = filp_open(path, O_RDWR, 0);
	if (IS_ERR(led_value[i])) {
		ret = PTR_ERR(led_value[i]);
		led_value[i] = NULL;
		goto unexport;
	}
	return 0;

unexport:
	if (led_owned[i])
		sysfs_write("/sys/class/gpio/unexport", num);
	led_owned[i] = false;
	return ret;
}

static void led_cleanup(int i)
{
	char num[8];

	if (led_value[i]) {
		file_rw(led_value[i], "0", 1, true);   /* 卸載前關燈 */
		filp_close(led_value[i], NULL);
		led_value[i] = NULL;
	}
	if (led_owned[i]) {
		snprintf(num, sizeof(num), "%u", led_gpio[i]);
		sysfs_write("/sys/class/gpio/unexport", num);
		led_owned[i] = false;
	}
}

static int drv_open(struct inode *inode, struct file *filp)
{
	struct led_ctx *ctx;

	pr_info("Enter Open function\n");
	ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);
	if (!ctx)
		return -ENOMEM;
	ctx->led = -1;
	filp->private_data = ctx;
	return 0;
}

static int drv_release(struct inode *inode, struct file *filp)
{
	pr_info("Enter Release function\n");
	kfree(filp->private_data);
	return 0;
}

static ssize_t drv_write(struct file *filp, const char __user *buf,
			 size_t count, loff_t *ppos)
{
	struct led_ctx *ctx = filp->private_data;
	char command[32], *p, *name, *act;
	ssize_t ret;
	int led;

	pr_info("Enter Write function\n");
	if (!count)
		return 0;
	if (count >= sizeof(command))
		return -EINVAL;
	if (copy_from_user(command, buf, count))   /* user -> kernel */
		return -EFAULT;
	command[count] = '\0';

	/* 拆成 "LEDn" 與可選的 "on"/"off" */
	p = strim(command);
	name = strsep(&p, " ");
	act = p ? strim(p) : NULL;

	if (strlen(name) != 4 || strncmp(name, "LED", 3) ||
	    name[3] < '1' || name[3] > '0' + NUM_LEDS)
		return -EINVAL;
	led = name[3] - '1';

	if (act && *act) {
		char v;

		if (!strcmp(act, "on"))
			v = '1';
		else if (!strcmp(act, "off"))
			v = '0';
		else
			return -EINVAL;

		mutex_lock(&led_lock);
		ret = file_rw(led_value[led], &v, 1, true);   /* 寫 gpioN/value */
		mutex_unlock(&led_lock);
		if (ret != 1)
			return ret < 0 ? ret : -EIO;
	}

	ctx->led = led;
	*ppos = 0;        /* 下一次 read 產生新的狀態回覆 */
	return count;
}

static ssize_t drv_read(struct file *filp, char __user *buf,
			size_t count, loff_t *ppos)
{
	struct led_ctx *ctx = filp->private_data;
	char v;
	ssize_t ret;

	pr_info("Enter Read function\n");
	if (ctx->led < 0)
		return -EINVAL;

	if (*ppos == 0) {
		mutex_lock(&led_lock);
		ret = file_rw(led_value[ctx->led], &v, 1, false);   /* 讀 gpioN/value */
		mutex_unlock(&led_lock);
		if (ret != 1)
			return ret < 0 ? ret : -EIO;
		ctx->len = scnprintf(ctx->reply, sizeof(ctx->reply),
				     "LED%d Status: %c\n", ctx->led + 1, v);
	}
	/* 處理 count 與讀取位置，內部用 copy_to_user */
	return simple_read_from_buffer(buf, count, ppos, ctx->reply, ctx->len);
}

static long drv_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	pr_info("Enter I/O Control function\n");
	return cmd == 0 ? 0 : -ENOTTY;   /* cmd 0：無副作用的測試命令 */
}

static const struct file_operations drv_fops = {
	.owner          = THIS_MODULE,
	.open           = drv_open,
	.read           = drv_read,
	.write          = drv_write,
	.unlocked_ioctl = drv_ioctl,
	.release        = drv_release,
};

static int __init demo_init(void)
{
	int i, ret;

	for (i = 0; i < NUM_LEDS; i++) {
		ret = led_setup(i);
		if (ret) {
			pr_err("demo: setup gpio%u failed: %d\n", led_gpio[i], ret);
			goto release_owned_gpio;
		}
	}

	major = register_chrdev(0, DEV_NAME, &drv_fops);   /* 0 = 動態配置 major */
	if (major < 0) {
		ret = major;
		goto release_owned_gpio;
	}
	pr_info("demo: started, major=%d\n", major);
	return 0;

release_owned_gpio:
	while (--i >= 0)
		led_cleanup(i);
	return ret;
}

static void __exit demo_exit(void)
{
	int i;

	unregister_chrdev(major, DEV_NAME);
	for (i = 0; i < NUM_LEDS; i++)
		led_cleanup(i);
	pr_info("demo: removed\n");
}

module_init(demo_init);
module_exit(demo_exit);
MODULE_LICENSE("GPL");
