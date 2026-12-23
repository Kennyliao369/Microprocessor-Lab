obj-m := hellod.o demo.o
KDIR ?= /lib/modules/$(shell uname -r)/build

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules
	$(CC) -o test test.c

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -f test
