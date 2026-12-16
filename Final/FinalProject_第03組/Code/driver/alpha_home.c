/*
 * alpha_home.c - 阿爾法智慧宅 Kernel Driver (Jetson TX2, Linux 4.9 L4T)
 *
 * 建立兩個裝置節點：
 *   /dev/vault  保險室：ioctl 解鎖/開鎖/上鎖/改密碼，read() 讀黑盒子
 *   /dev/alpha  感測器與輸出：read() 讀超音波距離、DHT11 溫濕度、門鎖狀態
 *                             write() 控制 LED、蜂鳴器
 *
 * 伺服馬達（門鎖）只能經由 /dev/vault 控制，避免繞過授權。
 * TX2 的 40-pin 沒有硬體 PWM，伺服馬達用 hrtimer 產生 50Hz 脈衝。
 * 超音波 Echo 用 GPIO 雙緣中斷加 ktime 量測脈衝寬度。
 * DHT11 單線協定用關中斷輪詢量測每個位元的 high 寬度。
 */
#define pr_fmt(fmt) "alpha_home: " fmt

#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/miscdevice.h>
#include <linux/uaccess.h>
#include <linux/slab.h>
#include <linux/string.h>
#include <linux/mutex.h>
#include <linux/spinlock.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/hrtimer.h>
#include <linux/ktime.h>
#include <linux/timekeeping.h>
#include <linux/completion.h>
#include <linux/delay.h>
#include <linux/jiffies.h>

#include "alpha_home_ioctl.h"

/* ================================================================
 * 模組參數：腳位（sysfs GPIO 編號）與行為設定
 * 預設值對應 README 的接線表，可在 insmod 時覆寫
 * ================================================================ */
#define NUM_LEDS 6

static int led_gpios[NUM_LEDS] = { 396, 255, 296, 398, 254, 297 };
static int led_count = NUM_LEDS;
module_param_array(led_gpios, int, &led_count, 0444);
MODULE_PARM_DESC(led_gpios, "LED0..5: 綠 黃 藍 紅 情境1 情境2");

static int buzzer_gpio = 389;
module_param(buzzer_gpio, int, 0444);

static int servo_gpio = 388;
module_param(servo_gpio, int, 0444);

static int trig_gpio = 397;
module_param(trig_gpio, int, 0444);

static int echo_gpio = 481;
module_param(echo_gpio, int, 0444);

static int dht_gpio = 298;
module_param(dht_gpio, int, 0444);
MODULE_PARM_DESC(dht_gpio, "DHT11 資料腳（必須是不經過電位轉換器的 SoC GPIO）");

static char *password = "1234";
module_param(password, charp, 0);   /* 權限 0：不出現在 /sys，避免外洩 */
MODULE_PARM_DESC(password, "初始保險室密碼");

static int lock_angle = 0;
module_param(lock_angle, int, 0444);
static int open_angle = 90;
module_param(open_angle, int, 0444);

static int servo_min_us = 500;
module_param(servo_min_us, int, 0444);
static int servo_max_us = 2400;
module_param(servo_max_us, int, 0444);
MODULE_PARM_DESC(servo_max_us, "0~180 度對應的脈衝寬度範圍");

static int servo_hold_ms = 800;
module_param(servo_hold_ms, int, 0444);
MODULE_PARM_DESC(servo_hold_ms, "轉到定位後持續送脈衝的時間，0 = 一直送");

static int fail_limit = 3;
module_param(fail_limit, int, 0444);
static int lockout_sec = 60;
module_param(lockout_sec, int, 0444);
static int arm_window_sec = 60;
module_param(arm_window_sec, int, 0444);
MODULE_PARM_DESC(arm_window_sec, "UNLOCK 成功後，多久內可以 OPEN");

/* ================================================================
 * 伺服馬達：hrtimer 軟體 PWM
 * high 階段持續 pulse_ns，low 階段補足 20ms 週期
 * 只在 hold 時間內送脈衝，之後停止以減少抖動
 * ================================================================ */
#define SERVO_PERIOD_NS (20 * NSEC_PER_MSEC)

struct servo_state {
	struct hrtimer timer;
	spinlock_t lock;         /* 保護下列欄位，hrtimer callback 會讀 */
	u64 pulse_ns;
	bool high;               /* 目前輸出是否為 high */
	bool running;
	ktime_t stop_at;         /* 超過這個時間就停止送脈衝 */
	bool forever;
};

static struct servo_state servo;

static enum hrtimer_restart servo_tick(struct hrtimer *t)
{
	unsigned long flags;
	enum hrtimer_restart ret = HRTIMER_RESTART;

	spin_lock_irqsave(&servo.lock, flags);
	if (servo.high) {
		/* high 結束：拉低，等到下一個週期 */
		gpio_set_value(servo_gpio, 0);
		servo.high = false;
		hrtimer_forward_now(t, ns_to_ktime(SERVO_PERIOD_NS - servo.pulse_ns));
	} else if (servo.forever || ktime_before(ktime_get(), servo.stop_at)) {
		/* 新週期開始：拉高 pulse_ns */
		gpio_set_value(servo_gpio, 1);
		servo.high = true;
		hrtimer_forward_now(t, ns_to_ktime(servo.pulse_ns));
	} else {
		servo.running = false;
		ret = HRTIMER_NORESTART;
	}
	spin_unlock_irqrestore(&servo.lock, flags);
	return ret;
}

static void servo_set_angle(int deg)
{
	unsigned long flags;
	bool start;

	deg = clamp(deg, 0, 180);

	spin_lock_irqsave(&servo.lock, flags);
	servo.pulse_ns = (u64)(servo_min_us +
		(servo_max_us - servo_min_us) * deg / 180) * NSEC_PER_USEC;
	servo.forever = (servo_hold_ms == 0);
	servo.stop_at = ktime_add_ms(ktime_get(), servo_hold_ms);
	start = !servo.running;
	servo.running = true;
	spin_unlock_irqrestore(&servo.lock, flags);

	if (start) {
		servo.high = false;
		hrtimer_start(&servo.timer, ns_to_ktime(NSEC_PER_USEC),
			      HRTIMER_MODE_REL);
	}
}

/* ================================================================
 * 超音波 HC-SR04P：Trig 送 10us 脈衝，Echo 雙緣中斷量寬度
 * 距離(mm) = 寬度(ns) × 343(m/s) / 2 / 10^6
 * 兩次量測至少間隔 60ms，太快就回傳上一次的結果
 * ================================================================ */
#define US_MIN_INTERVAL_MS 60
#define US_TIMEOUT_MS      40

struct ultrasonic_state {
	int irq;
	struct mutex lock;        /* 一次只做一筆量測 */
	struct completion done;
	ktime_t rise;             /* ISR 寫入 */
	ktime_t fall;
	bool waiting;
	unsigned long last_jiffies;
	int last_mm;
};

static struct ultrasonic_state us;

static irqreturn_t echo_isr(int irq, void *dev_id)
{
	ktime_t now = ktime_get();

	if (!us.waiting)
		return IRQ_HANDLED;

	if (gpio_get_value(echo_gpio)) {
		us.rise = now;
	} else if (ktime_to_ns(us.rise)) {
		us.fall = now;
		us.waiting = false;
		complete(&us.done);
	}
	return IRQ_HANDLED;
}

static int ultrasonic_measure_mm(void)
{
	unsigned long left;
	s64 width_ns;
	int mm;

	mutex_lock(&us.lock);
	if (us.last_jiffies &&
	    time_before(jiffies, us.last_jiffies + msecs_to_jiffies(US_MIN_INTERVAL_MS))) {
		mm = us.last_mm;
		goto out;
	}

	reinit_completion(&us.done);
	us.rise = ktime_set(0, 0);
	us.waiting = true;

	gpio_set_value_cansleep(trig_gpio, 1);
	udelay(10);
	gpio_set_value_cansleep(trig_gpio, 0);

	left = wait_for_completion_timeout(&us.done, msecs_to_jiffies(US_TIMEOUT_MS));
	us.waiting = false;

	if (!left) {
		mm = -1;   /* 沒有回波（超出範圍或沒接） */
	} else {
		width_ns = ktime_to_ns(ktime_sub(us.fall, us.rise));
		mm = (int)div_s64(width_ns * 343, 2000000);
	}
	us.last_mm = mm;
	us.last_jiffies = jiffies;
out:
	mutex_unlock(&us.lock);
	return mm;
}

/* ================================================================
 * 溫濕度 DHT11：單線協定
 *   1. 主機拉低 >= 18ms 後放開（模組上的電阻上拉）
 *   2. 感測器回應 80us low + 80us high
 *   3. 40 個位元：每個位元 50us low，接著 high 26~28us = 0、70us = 1
 * 關中斷後量每段 high 的寬度，取最後 40 段解碼，
 * 這樣即使漏掉開頭的回應訊號也不會錯位。
 * 感測器 1 秒最多量一次，2 秒內重複讀取直接回傳快取。
 * ================================================================ */
#define DHT_MIN_INTERVAL_MS 2000
#define DHT_START_MS        20
#define DHT_BIT_THRESHOLD   49000     /* ns：high 超過這個寬度 = 1 */
#define DHT_MAX_PULSES      48
#define DHT_STALE_MS        10000     /* 超過 10 秒沒有成功讀取就視為失效 */

struct dht_state {
	struct mutex lock;
	unsigned long last_try;         /* jiffies */
	unsigned long last_ok;          /* jiffies，0 = 從未成功 */
	int temp_x10;                   /* 溫度 ×10（℃） */
	int hum_x10;                    /* 濕度 ×10（%RH） */
	unsigned int errors;
};

static struct dht_state dht;

/* 等待資料腳變成 level，回傳等待的 ns；逾時回傳 -1 */
static s64 dht_wait_level(int level, s64 timeout_ns)
{
	u64 start = ktime_get_ns();
	s64 elapsed;

	do {
		elapsed = ktime_get_ns() - start;
		if (gpio_get_value(dht_gpio) == level)
			return elapsed;
	} while (elapsed < timeout_ns);
	return -1;
}

/* 讀一次原始 5 bytes；成功回傳 0 */
static int dht_read_raw(u8 data[5])
{
	s64 widths[DHT_MAX_PULSES];
	unsigned long flags;
	int n = 0, i, first;
	s64 w;

	/* 起始訊號（可以 sleep，所以在關中斷之前做） */
	gpio_direction_output(dht_gpio, 0);
	msleep(DHT_START_MS);
	gpio_direction_input(dht_gpio);

	local_irq_save(flags);
	while (n < DHT_MAX_PULSES) {
		if (dht_wait_level(1, 200000) < 0)
			break;
		w = dht_wait_level(0, 200000);
		if (w < 0)
			break;              /* 一直是 high：傳輸結束 */
		widths[n++] = w;
	}
	local_irq_restore(flags);

	if (n < 40)
		return -EIO;

	memset(data, 0, 5);
	first = n - 40;
	for (i = 0; i < 40; i++) {
		data[i / 8] <<= 1;
		if (widths[first + i] > DHT_BIT_THRESHOLD)
			data[i / 8] |= 1;
	}

	if (((data[0] + data[1] + data[2] + data[3]) & 0xff) != data[4])
		return -EIO;            /* checksum 錯誤 */
	return 0;
}

/* 更新快取（2 秒最多量一次），回傳快取是否有效 */
static bool dht_update(int *temp_x10, int *hum_x10)
{
	u8 d[5];
	bool valid;

	mutex_lock(&dht.lock);
	if (!dht.last_try ||
	    time_after(jiffies, dht.last_try + msecs_to_jiffies(DHT_MIN_INTERVAL_MS))) {
		dht.last_try = jiffies;
		if (dht_read_raw(d) == 0) {
			dht.hum_x10 = d[0] * 10 + (d[1] % 10);
			dht.temp_x10 = (d[2] & 0x7f) * 10 + (d[3] & 0x0f);
			if (d[3] & 0x80)
				dht.temp_x10 = -dht.temp_x10;
			dht.last_ok = jiffies;
		} else {
			dht.errors++;
		}
	}
	valid = dht.last_ok &&
		time_before(jiffies, dht.last_ok + msecs_to_jiffies(DHT_STALE_MS));
	*temp_x10 = dht.temp_x10;
	*hum_x10 = dht.hum_x10;
	mutex_unlock(&dht.lock);
	return valid;
}

/* ================================================================
 * 保險室狀態與黑盒子
 * vault_lock 保護：密碼、失敗次數、開鎖資格、門鎖狀態、黑盒子
 * ================================================================ */
#define BB_SIZE     128
#define BB_LINE_MAX 96

enum bb_cmd { BB_UNLOCK, BB_OPEN, BB_CLOSE, BB_SET_PW };
enum bb_result { BB_OK, BB_FAIL, BB_LOCKED, BB_DENIED, BB_INVALID };

static const char *const bb_cmd_name[] = { "UNLOCK", "OPEN", "CLOSE", "SET_PW" };
static const char *const bb_result_name[] = { "OK", "FAIL", "LOCKED", "DENIED", "INVALID" };

struct bb_entry {
	s64 sec;
	long nsec;
	enum bb_cmd cmd;
	enum bb_result result;
	char password[VAULT_PW_MAX];   /* 這次輸入的密碼，空字串表示不適用 */
};

struct vault_state {
	struct mutex lock;
	char password[VAULT_PW_MAX];
	int fail_count;
	unsigned long lockout_until;   /* jiffies，0 = 沒有鎖定 */
	bool armed;                    /* UNLOCK 成功後才能 OPEN */
	unsigned long armed_until;
	bool locked;                   /* 門鎖目前是否上鎖 */
	struct bb_entry bb[BB_SIZE];
	unsigned int bb_head;          /* 下一筆寫入位置 */
	unsigned int bb_count;
};

static struct vault_state vault;

/* 寫一筆黑盒子；呼叫者必須持有 vault.lock */
static void bb_log(enum bb_cmd cmd, enum bb_result result, const char *pw)
{
	struct bb_entry *e = &vault.bb[vault.bb_head];
	struct timespec64 ts;

	ktime_get_real_ts64(&ts);
	e->sec = ts.tv_sec;
	e->nsec = ts.tv_nsec;
	e->cmd = cmd;
	e->result = result;
	strlcpy(e->password, pw ? pw : "-", sizeof(e->password));

	vault.bb_head = (vault.bb_head + 1) % BB_SIZE;
	if (vault.bb_count < BB_SIZE)
		vault.bb_count++;
}

/* 密碼必須是 1~31 個可見 ASCII 字元（不含空白），黑盒子才好解析 */
static bool password_valid(const char *pw)
{
	size_t i, n = strnlen(pw, VAULT_PW_MAX);

	if (n == 0 || n >= VAULT_PW_MAX)
		return false;
	for (i = 0; i < n; i++)
		if (pw[i] < 0x21 || pw[i] > 0x7e)
			return false;
	return true;
}

/* ================================================================
 * /dev/vault ioctl 處理
 * ================================================================ */
static long vault_do_unlock(struct vault_pw_req *req)
{
	long ret;

	req->password[VAULT_PW_MAX - 1] = '\0';
	mutex_lock(&vault.lock);

	if (vault.lockout_until && time_before(jiffies, vault.lockout_until)) {
		bb_log(BB_UNLOCK, BB_LOCKED, req->password);
		ret = -EAGAIN;
	} else if (!password_valid(req->password)) {
		bb_log(BB_UNLOCK, BB_INVALID, req->password);
		ret = -EINVAL;
	} else if (strcmp(req->password, vault.password)) {
		vault.fail_count++;
		if (vault.fail_count >= fail_limit) {
			vault.lockout_until = jiffies + lockout_sec * HZ;
			vault.fail_count = 0;
		}
		vault.armed = false;
		bb_log(BB_UNLOCK, BB_FAIL, req->password);
		ret = -EACCES;
	} else {
		vault.fail_count = 0;
		vault.lockout_until = 0;
		vault.armed = true;
		vault.armed_until = jiffies + arm_window_sec * HZ;
		bb_log(BB_UNLOCK, BB_OK, req->password);
		ret = 0;
	}

	mutex_unlock(&vault.lock);
	return ret;
}

static long vault_do_open(void)
{
	long ret;

	mutex_lock(&vault.lock);
	if (!vault.armed || time_after(jiffies, vault.armed_until)) {
		vault.armed = false;
		bb_log(BB_OPEN, BB_DENIED, NULL);
		ret = -EPERM;
	} else {
		vault.armed = false;   /* 資格只能用一次 */
		vault.locked = false;
		servo_set_angle(open_angle);
		bb_log(BB_OPEN, BB_OK, NULL);
		ret = 0;
	}
	mutex_unlock(&vault.lock);
	return ret;
}

static long vault_do_close(void)
{
	mutex_lock(&vault.lock);
	vault.armed = false;
	vault.locked = true;
	servo_set_angle(lock_angle);
	bb_log(BB_CLOSE, BB_OK, NULL);
	mutex_unlock(&vault.lock);
	return 0;
}

static long vault_do_set_pw(struct vault_pw_change *req)
{
	long ret;

	req->old_password[VAULT_PW_MAX - 1] = '\0';
	req->new_password[VAULT_PW_MAX - 1] = '\0';
	mutex_lock(&vault.lock);

	if (strcmp(req->old_password, vault.password)) {
		bb_log(BB_SET_PW, BB_FAIL, req->old_password);
		ret = -EACCES;
	} else if (!password_valid(req->new_password)) {
		bb_log(BB_SET_PW, BB_INVALID, req->old_password);
		ret = -EINVAL;
	} else {
		strlcpy(vault.password, req->new_password, sizeof(vault.password));
		bb_log(BB_SET_PW, BB_OK, req->old_password);
		ret = 0;
	}

	mutex_unlock(&vault.lock);
	return ret;
}

static long vault_ioctl(struct file *filp, unsigned int cmd, unsigned long arg)
{
	void __user *uarg = (void __user *)arg;

	switch (cmd) {
	case VAULT_IOC_UNLOCK: {
		struct vault_pw_req req;

		if (copy_from_user(&req, uarg, sizeof(req)))
			return -EFAULT;
		return vault_do_unlock(&req);
	}
	case VAULT_IOC_OPEN:
		return vault_do_open();
	case VAULT_IOC_CLOSE:
		return vault_do_close();
	case VAULT_IOC_SET_PW: {
		struct vault_pw_change req;

		if (copy_from_user(&req, uarg, sizeof(req)))
			return -EFAULT;
		return vault_do_set_pw(&req);
	}
	default:
		return -ENOTTY;
	}
}

/* ================================================================
 * /dev/vault read：open 後第一次 read 產生黑盒子快照
 * 每行格式："<秒>.<微秒> <指令> <密碼> <結果>\n"，由舊到新
 * ================================================================ */
struct bb_snapshot {
	char *text;
	size_t len;
};

static int vault_open(struct inode *inode, struct file *filp)
{
	filp->private_data = NULL;
	return 0;
}

static struct bb_snapshot *bb_make_snapshot(void)
{
	struct bb_snapshot *snap;
	unsigned int i, idx;
	size_t cap = BB_SIZE * BB_LINE_MAX;

	snap = kzalloc(sizeof(*snap), GFP_KERNEL);
	if (!snap)
		return NULL;
	snap->text = kmalloc(cap, GFP_KERNEL);
	if (!snap->text) {
		kfree(snap);
		return NULL;
	}

	mutex_lock(&vault.lock);
	for (i = 0; i < vault.bb_count; i++) {
		struct bb_entry *e;

		idx = (vault.bb_head + BB_SIZE - vault.bb_count + i) % BB_SIZE;
		e = &vault.bb[idx];
		snap->len += scnprintf(snap->text + snap->len, cap - snap->len,
				       "%lld.%06ld %s %s %s\n",
				       (long long)e->sec, e->nsec / 1000,
				       bb_cmd_name[e->cmd], e->password,
				       bb_result_name[e->result]);
	}
	mutex_unlock(&vault.lock);
	return snap;
}

static ssize_t vault_read(struct file *filp, char __user *buf,
			  size_t count, loff_t *ppos)
{
	struct bb_snapshot *snap = filp->private_data;

	if (!snap) {
		snap = bb_make_snapshot();
		if (!snap)
			return -ENOMEM;
		filp->private_data = snap;
	}
	return simple_read_from_buffer(buf, count, ppos, snap->text, snap->len);
}

static int vault_release(struct inode *inode, struct file *filp)
{
	struct bb_snapshot *snap = filp->private_data;

	if (snap) {
		kfree(snap->text);
		kfree(snap);
	}
	return 0;
}

static const struct file_operations vault_fops = {
	.owner          = THIS_MODULE,
	.open           = vault_open,
	.read           = vault_read,
	.release        = vault_release,
	.unlocked_ioctl = vault_ioctl,
	.llseek         = no_llseek,
};

static struct miscdevice vault_dev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name  = "vault",
	.fops  = &vault_fops,
	.mode  = 0666,
};

/* ================================================================
 * /dev/alpha：感測器讀取與 LED/蜂鳴器輸出
 * read：一行 "dist_mm=532 temp=25.3 hum=61.0 dht=1 lock=1 armed=0 leds=0x01 buzzer=0\n"
 *       dht=0 表示溫濕度讀取失效（尚未成功或超過 10 秒沒有更新）
 *       每次從 offset 0 讀（Qt 用 pread），讀到結尾回 0
 * write："led <0-5> <0|1>"、"leds <mask>"、"buzzer <0|1>"
 * ================================================================ */
static DEFINE_MUTEX(out_lock);    /* 保護 LED/蜂鳴器輸出狀態 */
static unsigned int led_mask;
static int buzzer_on;

static void leds_apply(unsigned int mask)
{
	int i;

	for (i = 0; i < NUM_LEDS; i++)
		gpio_set_value_cansleep(led_gpios[i], (mask >> i) & 1);
	led_mask = mask;
}

static ssize_t alpha_read(struct file *filp, char __user *buf,
			  size_t count, loff_t *ppos)
{
	char line[128];
	int len, mm, temp, hum;
	bool locked, armed, dht_ok;
	unsigned int leds;
	int buzzer;

	if (*ppos > 0)
		return 0;

	mm = ultrasonic_measure_mm();
	dht_ok = dht_update(&temp, &hum);

	mutex_lock(&vault.lock);
	locked = vault.locked;
	armed = vault.armed && time_before(jiffies, vault.armed_until);
	mutex_unlock(&vault.lock);

	mutex_lock(&out_lock);
	leds = led_mask;
	buzzer = buzzer_on;
	mutex_unlock(&out_lock);

	len = scnprintf(line, sizeof(line),
			"dist_mm=%d temp=%s%d.%d hum=%d.%d dht=%d lock=%d armed=%d leds=0x%02x buzzer=%d\n",
			mm, temp < 0 ? "-" : "", abs(temp) / 10, abs(temp) % 10,
			hum / 10, hum % 10, dht_ok, locked, armed, leds, buzzer);
	return simple_read_from_buffer(buf, count, ppos, line, len);
}

static ssize_t alpha_write(struct file *filp, const char __user *buf,
			   size_t count, loff_t *ppos)
{
	char cmd[48];
	unsigned int a, b;

	if (count == 0)
		return 0;
	if (count >= sizeof(cmd))
		return -EINVAL;
	if (copy_from_user(cmd, buf, count))
		return -EFAULT;
	cmd[count] = '\0';

	mutex_lock(&out_lock);
	if (sscanf(cmd, "led %u %u", &a, &b) == 2 && a < NUM_LEDS) {
		leds_apply(b ? (led_mask | BIT(a)) : (led_mask & ~BIT(a)));
	} else if (sscanf(cmd, "leds %i", &a) == 1) {
		leds_apply(a & (BIT(NUM_LEDS) - 1));
	} else if (sscanf(cmd, "buzzer %u", &a) == 1) {
		buzzer_on = !!a;
		gpio_set_value_cansleep(buzzer_gpio, buzzer_on);
	} else {
		mutex_unlock(&out_lock);
		return -EINVAL;
	}
	mutex_unlock(&out_lock);
	return count;
}

static const struct file_operations alpha_fops = {
	.owner  = THIS_MODULE,
	.read   = alpha_read,
	.write  = alpha_write,
	.llseek = default_llseek,
};

static struct miscdevice alpha_dev = {
	.minor = MISC_DYNAMIC_MINOR,
	.name  = "alpha",
	.fops  = &alpha_fops,
	.mode  = 0666,
};

/* ================================================================
 * GPIO 申請與釋放
 * 伺服馬達、Echo、DHT11 在原子情境（hrtimer、ISR、關中斷）存取，
 * 不能接在會 sleep 的 GPIO 擴充晶片上（例如 254、255）
 * ================================================================ */
struct gpio_req {
	int *gpio;
	unsigned long flags;
	const char *label;
	bool atomic;      /* 需要在原子情境存取 */
	bool requested;
};

static struct gpio_req gpio_table[] = {
	{ &led_gpios[0], GPIOF_OUT_INIT_LOW, "alpha_led0" },
	{ &led_gpios[1], GPIOF_OUT_INIT_LOW, "alpha_led1" },
	{ &led_gpios[2], GPIOF_OUT_INIT_LOW, "alpha_led2" },
	{ &led_gpios[3], GPIOF_OUT_INIT_LOW, "alpha_led3" },
	{ &led_gpios[4], GPIOF_OUT_INIT_LOW, "alpha_led4" },
	{ &led_gpios[5], GPIOF_OUT_INIT_LOW, "alpha_led5" },
	{ &buzzer_gpio,  GPIOF_OUT_INIT_LOW, "alpha_buzzer" },
	{ &servo_gpio,   GPIOF_OUT_INIT_LOW, "alpha_servo", true },
	{ &trig_gpio,    GPIOF_OUT_INIT_LOW, "alpha_trig" },
	{ &echo_gpio,    GPIOF_IN,           "alpha_echo", true },
	{ &dht_gpio,     GPIOF_IN,           "alpha_dht11", true },
};

static void gpios_free(void)
{
	int i;

	for (i = ARRAY_SIZE(gpio_table) - 1; i >= 0; i--) {
		if (!gpio_table[i].requested)
			continue;
		if (gpio_table[i].flags != GPIOF_IN)
			gpio_set_value_cansleep(*gpio_table[i].gpio, 0);
		gpio_free(*gpio_table[i].gpio);
		gpio_table[i].requested = false;
	}
}

static int gpios_request(void)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(gpio_table); i++) {
		struct gpio_req *g = &gpio_table[i];

		ret = gpio_request_one(*g->gpio, g->flags, g->label);
		if (ret) {
			pr_err("gpio_request(%d %s) failed: %d\n", *g->gpio, g->label, ret);
			goto fail;
		}
		g->requested = true;

		if (g->atomic && gpio_cansleep(*g->gpio)) {
			pr_err("gpio %d (%s) can sleep, choose a SoC GPIO\n", *g->gpio, g->label);
			ret = -EINVAL;
			goto fail;
		}
	}
	return 0;

fail:
	gpios_free();
	return ret;
}

/* ================================================================
 * 模組載入與卸載
 * ================================================================ */
static int __init alpha_home_init(void)
{
	int ret;

	if (led_count != NUM_LEDS) {
		pr_err("led_gpios needs exactly %d values\n", NUM_LEDS);
		return -EINVAL;
	}
	if (!password_valid(password)) {
		pr_err("invalid initial password\n");
		return -EINVAL;
	}

	/* 狀態初始化（ISR 與 hrtimer 用到的必須先準備好） */
	mutex_init(&vault.lock);
	strlcpy(vault.password, password, sizeof(vault.password));
	vault.locked = true;

	mutex_init(&us.lock);
	init_completion(&us.done);

	mutex_init(&dht.lock);

	spin_lock_init(&servo.lock);
	hrtimer_init(&servo.timer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	servo.timer.function = servo_tick;

	ret = gpios_request();
	if (ret)
		return ret;

	ret = gpio_to_irq(echo_gpio);
	if (ret < 0)
		goto free_gpio;
	us.irq = ret;
	ret = request_irq(us.irq, echo_isr,
			  IRQF_TRIGGER_RISING | IRQF_TRIGGER_FALLING,
			  "alpha_echo", NULL);
	if (ret)
		goto free_gpio;

	ret = misc_register(&vault_dev);
	if (ret)
		goto free_irq;
	ret = misc_register(&alpha_dev);
	if (ret)
		goto dereg_vault;

	servo_set_angle(lock_angle);   /* 開機先上鎖 */
	pr_info("loaded: /dev/vault /dev/alpha ready (servo=%d echo=%d irq=%d dht=%d)\n",
		servo_gpio, echo_gpio, us.irq, dht_gpio);
	return 0;

dereg_vault:
	misc_deregister(&vault_dev);
free_irq:
	free_irq(us.irq, NULL);
free_gpio:
	gpios_free();
	return ret;
}

static void __exit alpha_home_exit(void)
{
	misc_deregister(&alpha_dev);
	misc_deregister(&vault_dev);
	hrtimer_cancel(&servo.timer);   /* 先停 PWM 再放 GPIO */
	free_irq(us.irq, NULL);
	gpios_free();
	pr_info("unloaded (dht11 read errors: %u)\n", dht.errors);
}

module_init(alpha_home_init);
module_exit(alpha_home_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Lab10 Group 03");
MODULE_DESCRIPTION("Alpha smart home: vault black box, servo lock, ultrasonic, DHT11");
