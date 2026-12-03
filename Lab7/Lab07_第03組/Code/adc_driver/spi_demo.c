/*
 * spi_demo.c - Lab7 項目三：GPIO 軟體 SPI 讀取 MCP3008 (Jetson TX2, Linux 4.9 L4T)
 *
 * 接線 (J21 pin -> Linux GPIO -> MCP3008 pin)
 *   CLK  23 -> 427 -> 13 CLK
 *   MISO 21 -> 428 -> 12 DOUT
 *   MOSI 19 -> 429 -> 11 DIN
 *   CS   24 -> 430 -> 10 CS/SHDN
 *
 * read(/dev/spi_demo) 回傳一行 ADC 值，例如 "512\n"
 */
#define pr_fmt(fmt) "spi_demo: " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/delay.h>

#define DEV_NAME "spi_demo"
#define HALF_US  2

static int channel;
module_param(channel, int, 0444);
MODULE_PARM_DESC(channel, "MCP3008 channel 0..7");

enum { CLK, MISO, MOSI, CS, NPINS };

struct pin {
	unsigned int gpio;
	const char *dir;      /* 寫入 direction 的字串 */
	struct file *value;   /* 保持開啟的 gpioN/value */
	bool owned;
};

static struct pin pins[NPINS] = {
	[CLK]  = { 427, "low"  },   /* 輸出，閒置 low */
	[MISO] = { 428, "in"   },   /* 輸入 */
	[MOSI] = { 429, "low"  },   /* 輸出 */
	[CS]   = { 430, "high" },   /* 輸出，閒置 high（未選取） */
};

static int major;
static DEFINE_MUTEX(adc_lock);   /* 一次只允許一筆 SPI 交易 */

struct adc_ctx {
	char reply[8];
	size_t length;
	size_t offset;
};

/* 核心檔案 I/O：每次從 offset 0 讀寫 */
static ssize_t file_transfer(struct file *fp, void *buf, size_t len, bool write)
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

static int sysfs_write(const char *path, const char *s)
{
	struct file *fp = filp_open(path, O_WRONLY, 0);
	ssize_t ret;

	if (IS_ERR(fp))
		return PTR_ERR(fp);
	ret = file_transfer(fp, (void *)s, strlen(s), true);
	filp_close(fp, NULL);
	return ret < 0 ? ret : 0;
}

static int pin_write(int index, int value)
{
	char ch = value ? '1' : '0';
	ssize_t ret = file_transfer(pins[index].value, &ch, 1, true);

	return ret < 0 ? ret : (ret == 1 ? 0 : -EIO);
}

static int pin_read(int index)
{
	char ch;
	ssize_t ret = file_transfer(pins[index].value, &ch, 1, false);

	if (ret < 0)
		return ret;
	if (ret != 1 || (ch != '0' && ch != '1'))
		return -EIO;
	return ch - '0';
}

static int pin_setup(int i)
{
	char path[64], num[8];
	int ret;

	snprintf(num, sizeof(num), "%u", pins[i].gpio);
	ret = sysfs_write("/sys/class/gpio/export", num);
	if (ret && ret != -EBUSY)
		return ret;
	pins[i].owned = (ret == 0);

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/active_low", pins[i].gpio);
	ret = sysfs_write(path, "0");
	if (ret)
		goto unexport;

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/direction", pins[i].gpio);
	ret = sysfs_write(path, pins[i].dir);
	if (ret)
		goto unexport;

	snprintf(path, sizeof(path), "/sys/class/gpio/gpio%u/value", pins[i].gpio);
	pins[i].value = filp_open(path, O_RDWR, 0);
	if (IS_ERR(pins[i].value)) {
		ret = PTR_ERR(pins[i].value);
		pins[i].value = NULL;
		goto unexport;
	}
	return 0;

unexport:
	if (pins[i].owned)
		sysfs_write("/sys/class/gpio/unexport", num);
	pins[i].owned = false;
	return ret;
}

static void pin_release(int i)
{
	char num[8];

	if (pins[i].value) {
		filp_close(pins[i].value, NULL);
		pins[i].value = NULL;
	}
	if (pins[i].owned) {
		snprintf(num, sizeof(num), "%u", pins[i].gpio);
		sysfs_write("/sys/class/gpio/unexport", num);
		pins[i].owned = false;
	}
}

#define TRY(x) do { ret = (x); if (ret) goto out; } while (0)

/* 對應 Lab5 Python 的 readadc()：一筆 MCP3008 單端轉換 */
static int readadc(int adcnum, unsigned int *value)
{
	unsigned int commandout, adcout = 0;
	int i, bit, ret;

	TRY(pin_write(CS, 1));
	TRY(pin_write(CLK, 0));
	TRY(pin_write(CS, 0));               /* 拉低 CS 開始交易 */

	/* 送 5 個位元：Start=1, SGL=1, D2, D1, D0 */
	commandout = (adcnum | 0x18) << 3;
	for (i = 0; i < 5; i++) {
		TRY(pin_write(MOSI, !!(commandout & 0x80)));
		commandout <<= 1;
		udelay(HALF_US);
		TRY(pin_write(CLK, 1));
		udelay(HALF_US);
		TRY(pin_write(CLK, 0));
	}

	/* 收 12 個時脈：空白位 + null bit + B9..B0，於 CLK 高相位取樣 */
	for (i = 0; i < 12; i++) {
		udelay(HALF_US);
		TRY(pin_write(CLK, 1));
		udelay(HALF_US);
		bit = pin_read(MISO);
		if (bit < 0) {
			ret = bit;
			goto out;
		}
		TRY(pin_write(CLK, 0));
		adcout = (adcout << 1) | bit;
	}
	*value = adcout & 0x3ff;             /* 取低 10 位 */

out:
	pin_write(CS, 1);                    /* 結束交易 */
	return ret;
}

static int demo_open(struct inode *inode, struct file *filp)
{
	struct adc_ctx *ctx = kzalloc(sizeof(*ctx), GFP_KERNEL);

	if (!ctx)
		return -ENOMEM;
	filp->private_data = ctx;
	return 0;
}

static int demo_release(struct inode *inode, struct file *filp)
{
	kfree(filp->private_data);
	return 0;
}

static ssize_t demo_read(struct file *filp, char __user *buf,
			 size_t count, loff_t *ppos)
{
	struct adc_ctx *ctx = filp->private_data;
	unsigned int value;
	size_t bytes;
	int ret;

	if (!count)
		return 0;

	/* 上一行已讀完才做新的轉換 */
	if (ctx->offset >= ctx->length) {
		mutex_lock(&adc_lock);
		ret = readadc(channel, &value);
		mutex_unlock(&adc_lock);
		if (ret)
			return ret;
		ctx->length = scnprintf(ctx->reply, sizeof(ctx->reply), "%u\n", value);
		ctx->offset = 0;
	}

	bytes = min(count, ctx->length - ctx->offset);
	if (copy_to_user(buf, ctx->reply + ctx->offset, bytes))
		return -EFAULT;
	ctx->offset += bytes;
	return bytes;
}

static const struct file_operations spi_fops = {
	.owner   = THIS_MODULE,
	.open    = demo_open,
	.read    = demo_read,
	.release = demo_release,
};

static int __init spi_demo_init(void)
{
	int i, ret;

	if (channel < 0 || channel > 7)
		return -EINVAL;

	for (i = 0; i < NPINS; i++) {
		ret = pin_setup(i);
		if (ret) {
			pr_err("setup gpio%u failed: %d\n", pins[i].gpio, ret);
			goto release_pins;
		}
	}

	major = register_chrdev(0, DEV_NAME, &spi_fops);
	if (major < 0) {
		ret = major;
		goto release_pins;
	}
	pr_info("loaded: major=%d channel=%d\n", major, channel);
	return 0;

release_pins:
	while (--i >= 0)
		pin_release(i);
	return ret;
}

static void __exit spi_demo_exit(void)
{
	int i;

	unregister_chrdev(major, DEV_NAME);
	for (i = 0; i < NPINS; i++)
		pin_release(i);
	pr_info("unloaded\n");
}

module_init(spi_demo_init);
module_exit(spi_demo_exit);
MODULE_LICENSE("GPL");
