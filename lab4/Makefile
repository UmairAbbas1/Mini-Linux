KDIR ?= $(HOME)/minilinux/linux-6.18.62
BB   ?= $(HOME)/minilinux/busybox-1.38.0

CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -O0 -static

all: disk.img

rollinfo.ko: rollinfo.c Kbuild
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

init: init.c
	$(CC) $(CFLAGS) -o init init.c

ticker: ticker.c
	$(CC) $(CFLAGS) -o ticker ticker.c

crasher: crasher.c
	$(CC) $(CFLAGS) -o crasher crasher.c

rootfs: init ticker crasher rollinfo.ko os-release services.conf modules
	rm -rf rootfs
	mkdir -p rootfs/dev rootfs/proc rootfs/sys rootfs/tmp rootfs/run rootfs/root rootfs/etc \
		rootfs/var/log rootfs/var/lib rootfs/usr/bin rootfs/lib/modules
	$(MAKE) -C $(BB) CONFIG_PREFIX=$(CURDIR)/rootfs install > /dev/null
	rm -f rootfs/sbin/init rootfs/linuxrc
	cp init rootfs/sbin/init
	cp ticker crasher rootfs/usr/bin/
	cp rollinfo.ko rootfs/lib/modules/
	cp os-release services.conf modules rootfs/etc/

disk.img: rootfs
	rm -f disk.img
	truncate -s 64M disk.img
	mkfs.ext4 -q -F -L rootfs -d rootfs disk.img

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
	rm -rf rootfs init ticker crasher disk.img

.PHONY: all clean rootfs
