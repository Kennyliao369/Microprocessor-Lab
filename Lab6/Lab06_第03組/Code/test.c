#include <stdio.h>

/* 對 /dev/demo 依序 open → write → read → close */
int main(void)
{
	char buf[1024] = "Data Input 123456 hello world";
	FILE *fp = fopen("/dev/demo", "w+");

	if (fp == NULL) {
		printf("can't open device!\n");
		return 1;
	}
	fwrite(buf, sizeof(buf), 1, fp);
	fread(buf, sizeof(buf), 1, fp);
	fclose(fp);
	return 0;
}
