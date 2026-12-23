/*
 * button_irq.c - Lab7 項目二：按鍵 GPIO 中斷 (Jetson TX2, Linux 4.9 L4T)
 * 按鍵：J21 pin 18 (GPIO481)，10k 上拉到 3.3V，按下接 GND -> 下降緣觸發
 */
#define pr_fmt(fmt) "button_irq: " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/jiffies.h>

static int gpio = 481;
module_param(gpio, int, 0444);
MODULE_PARM_DESC(gpio, "Linux GPIO number of the button");

static bool active_low = true;
module_param(active_low, bool, 0444);
MODULE_PARM_DESC(active_low, "1: pressed = low, trigger on falling edge");

static unsigned int debounce_ms = 30;
module_param(debounce_ms, uint, 0444);
MODULE_PARM_DESC(debounce_ms, "ignore edges within this window (ms)");

struct button_device {
	int gpio;
	int irq;
	bool have_last_press;
	unsigned long last_press;      /* jiffies */
	unsigned long debounce_ticks;
	unsigned long press_count;
};

static struct button_device button;

/* ISR：硬中斷情境，不可 sleep、不做檔案 I/O */
static irqreturn_t button_isr(int irq, void *dev_id)
{
	struct button_device *b = dev_id;
	unsigned long now = jiffies;

	/* 去彈跳：距上次接受的事件不到 debounce 時間就忽略 */
	if (b->debounce_ticks && b->have_last_press &&
	    time_before(now, b->last_press + b->debounce_ticks))
		return IRQ_HANDLED;

	b->last_press = now;
	b->have_last_press = true;
	b->press_count++;
	pr_info("Button Pressed! Interrupt Triggered. count=%lu\n", b->press_count);
	return IRQ_HANDLED;
}

static int __init button_init(void)
{
	unsigned long flags;
	int ret;

	button.gpio = gpio;
	ret = gpio_request(button.gpio, "lab_button_irq");
	if (ret) {
		pr_err("gpio_request(%d) failed: %d\n", button.gpio, ret);
		return ret;
	}

	ret = gpio_direction_input(button.gpio);
	if (ret)
		goto free_gpio;

	ret = gpio_to_irq(button.gpio);          /* GPIO 編號 -> Linux IRQ 編號 */
	if (ret < 0)
		goto free_gpio;
	button.irq = ret;

	/* ISR 用到的共享狀態，必須在 request_irq 之前初始化 */
	button.have_last_press = false;
	button.press_count = 0;
	button.debounce_ticks = msecs_to_jiffies(debounce_ms);

	flags = active_low ? IRQF_TRIGGER_FALLING : IRQF_TRIGGER_RISING;
	ret = request_irq(button.irq, button_isr, flags,
			  "lab_button_irq", &button);
	if (ret)
		goto free_gpio;

	pr_info("loaded: gpio=%d irq=%d edge=%s debounce_ms=%u\n",
		button.gpio, button.irq,
		active_low ? "falling" : "rising", debounce_ms);
	return 0;

free_gpio:
	gpio_free(button.gpio);
	return ret;
}

static void __exit button_exit(void)
{
	free_irq(button.irq, &button);   /* 先 IRQ，等 handler 結束 */
	gpio_free(button.gpio);          /* 再 GPIO */
	pr_info("unloaded: accepted_presses=%lu\n", button.press_count);
}

module_init(button_init);
module_exit(button_exit);
MODULE_LICENSE("GPL");
