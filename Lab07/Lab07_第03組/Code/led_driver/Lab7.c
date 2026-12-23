/*
 * Lab7.c - LED 控制程式
 *   ./Lab7 LED1 on    點亮 LED1
 *   ./Lab7 LED1 off   熄滅 LED1
 *   ./Lab7 LED1       查詢 LED1，顯示 "LED1 Status: 0"
 */
#include <stdio.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>

int main(int argc, char *argv[])
{
	char command[32], reply[64];
	int fd, n;
	ssize_t ret;

	if (argc < 2 || argc > 3 ||
	    (argc == 3 && strcmp(argv[2], "on") && strcmp(argv[2], "off"))) {
		fprintf(stderr, "Usage: %s LED1..LED4 [on|off]\n", argv[0]);
		return 1;
	}

	if (argc == 3)
		n = snprintf(command, sizeof(command), "%s %s", argv[1], argv[2]);
	else
		n = snprintf(command, sizeof(command), "%s", argv[1]);

	fd = open("/dev/demo", O_RDWR);          /* -> drv_open */
	if (fd < 0) {
		perror("open /dev/demo");
		return 1;
	}

	if (ioctl(fd, 0, 0) < 0)                 /* -> drv_ioctl */
		perror("ioctl");

	if (write(fd, command, n) != n) {        /* -> drv_write */
		perror("write");
		close(fd);
		return 1;
	}

	ret = read(fd, reply, sizeof(reply) - 1); /* -> drv_read */
	if (ret <= 0) {
		perror("read");
		close(fd);
		return 1;
	}
	reply[ret] = '\0';
	printf("%s", reply);

	close(fd);                               /* -> drv_release */
	return 0;
}
