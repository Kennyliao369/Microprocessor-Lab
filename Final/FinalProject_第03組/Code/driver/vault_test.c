/*
 * vault_test.c - 不透過 Qt，直接測試 /dev/vault 的 ioctl 與黑盒子
 *
 *   ./vault_test unlock <密碼>        驗證密碼
 *   ./vault_test open                 開鎖（需先 unlock 成功）
 *   ./vault_test close                上鎖
 *   ./vault_test setpw <舊> <新>      修改密碼
 *   ./vault_test log                  讀黑盒子（等同 cat /dev/vault）
 *
 * 注意：這支程式跳過手機授權，只用來測試 driver 本身。
 */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "alpha_home_ioctl.h"

static int report(const char *what, int ret)
{
	if (ret == 0)
		printf("%s: OK\n", what);
	else
		printf("%s: failed (%s)\n", what, strerror(errno));
	return ret == 0 ? 0 : 1;
}

int main(int argc, char *argv[])
{
	int fd, ret = 1;

	if (argc < 2) {
		fprintf(stderr, "Usage: %s unlock <pw> | open | close | setpw <old> <new> | log\n", argv[0]);
		return 1;
	}

	fd = open("/dev/vault", O_RDWR);
	if (fd < 0) {
		perror("open /dev/vault");
		return 1;
	}

	if (!strcmp(argv[1], "unlock") && argc == 3) {
		struct vault_pw_req req = {0};

		strncpy(req.password, argv[2], VAULT_PW_MAX - 1);
		ret = report("UNLOCK", ioctl(fd, VAULT_IOC_UNLOCK, &req));
	} else if (!strcmp(argv[1], "open")) {
		ret = report("OPEN", ioctl(fd, VAULT_IOC_OPEN));
	} else if (!strcmp(argv[1], "close")) {
		ret = report("CLOSE", ioctl(fd, VAULT_IOC_CLOSE));
	} else if (!strcmp(argv[1], "setpw") && argc == 4) {
		struct vault_pw_change req = {0};

		strncpy(req.old_password, argv[2], VAULT_PW_MAX - 1);
		strncpy(req.new_password, argv[3], VAULT_PW_MAX - 1);
		ret = report("SET_PW", ioctl(fd, VAULT_IOC_SET_PW, &req));
	} else if (!strcmp(argv[1], "log")) {
		char buf[4096];
		ssize_t n;

		while ((n = read(fd, buf, sizeof(buf))) > 0)
			fwrite(buf, 1, (size_t)n, stdout);
		ret = 0;
	} else {
		fprintf(stderr, "unknown command\n");
	}

	close(fd);
	return ret;
}
