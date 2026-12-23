/*
 * alpha_home_ioctl.h - alpha_home 驅動與 User Space 共用的 ioctl 定義
 *
 * /dev/vault 只放「保險室」相關的 ioctl，且 Qt 只在手機端授權後才會呼叫：
 *   VAULT_IOC_UNLOCK  驗證密碼；成功後取得一次「開鎖資格」（arm）
 *   VAULT_IOC_OPEN    使用開鎖資格轉動伺服馬達開鎖
 *   VAULT_IOC_CLOSE   伺服馬達回到上鎖角度
 *   VAULT_IOC_SET_PW  修改密碼（需提供舊密碼）
 * 每一次 ioctl 都會寫進黑盒子；read(/dev/vault) 取得全部紀錄。
 */
#ifndef ALPHA_HOME_IOCTL_H
#define ALPHA_HOME_IOCTL_H

#ifdef __KERNEL__
#include <linux/ioctl.h>
#else
#include <sys/ioctl.h>
#endif

#define VAULT_PW_MAX 32   /* 含結尾 '\0'，密碼最長 31 字元 */

struct vault_pw_req {
	char password[VAULT_PW_MAX];
};

struct vault_pw_change {
	char old_password[VAULT_PW_MAX];
	char new_password[VAULT_PW_MAX];
};

#define VAULT_IOC_MAGIC  'V'
#define VAULT_IOC_UNLOCK _IOW(VAULT_IOC_MAGIC, 1, struct vault_pw_req)
#define VAULT_IOC_OPEN   _IO(VAULT_IOC_MAGIC, 2)
#define VAULT_IOC_CLOSE  _IO(VAULT_IOC_MAGIC, 3)
#define VAULT_IOC_SET_PW _IOW(VAULT_IOC_MAGIC, 4, struct vault_pw_change)

/*
 * ioctl 回傳值（失敗時 errno）：
 *   EACCES 密碼錯誤        EAGAIN 連錯太多次，鎖定中
 *   EPERM  沒有開鎖資格    EINVAL 密碼格式不合法
 */

#endif /* ALPHA_HOME_IOCTL_H */
