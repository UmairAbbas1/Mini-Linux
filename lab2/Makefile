CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -O0 -static
BUSYBOX = ../busybox-1.38.0

all: initramfs.cpio

init: init.c
	$(CC) $(CFLAGS) -o init init.c

rootfs: init os-release
	mkdir -p rootfs/etc rootfs/dev rootfs/proc rootfs/sys rootfs/tmp rootfs/run rootfs/root
	$(MAKE) -C $(BUSYBOX) CONFIG_PREFIX=$(CURDIR)/rootfs install > /dev/null
	cp os-release rootfs/etc/os-release
	cp init rootfs/init
	touch rootfs

initramfs.cpio: rootfs
	cd rootfs && find . -print0 | cpio --null -o -H newc --owner=0:0 --quiet > ../initramfs.cpio

clean:
	rm -rf rootfs init initramfs.cpio

.PHONY: all clean
