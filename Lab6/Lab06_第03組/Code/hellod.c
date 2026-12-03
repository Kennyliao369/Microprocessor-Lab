#include <linux/kernel.h>
#include <linux/module.h>

/* 依平台決定訊息：TX2 為 arm64，VM 為 x86_64 */
#ifdef CONFIG_ARM64
#define BOARD "TX2"
#else
#define BOARD "Virtual Machine"
#endif

/* 掛載 / 卸載時寫入 kernel log */
static int __init hello_init(void)
{
	printk(KERN_INFO "Hello, " BOARD " module is installed !\n");
	return 0;
}

static void __exit hello_exit(void)
{
	printk(KERN_INFO "Good-bye, " BOARD " module was removed!\n");
}

module_init(hello_init);
module_exit(hello_exit);
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Lab6 hello module");
