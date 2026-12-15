# Lab 2 Makefile: init + BusyBox -> rootfs/ -> initramfs.cpio
#   rootfs/: empty folders for the mount points (dev proc sys tmp run),
#     "make install" of BusyBox (bin/ sbin/ usr/ full of links to busybox),
#     os-release -> etc/, and MY init -> rootfs/init (the kernel runs /init
#     from an initramfs; BusyBox's own init is in sbin/init, not used).
#   touch rootfs: the folder's time changes, so make knows the cpio must
#     be rebuilt (make compares times).
#   cpio -o -H newc: the format the kernel expects; --owner=0:0 makes every
#     file root's without needing root; -print0 / --null: safe file names.
# EVAL: put one more file into the system, e.g. /etc/motd:
#   create the file "motd" here, add it after "rootfs: init os-release",
#   and add the line:   cp motd rootfs/etc/motd   (with a TAB in front)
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
