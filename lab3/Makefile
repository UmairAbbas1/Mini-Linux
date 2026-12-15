# Lab 3 Makefile: init + ticker + crasher + BusyBox -> rootfs/ -> disk.img
#   rm -f rootfs/sbin/init rootfs/linuxrc: BusyBox installs its OWN init
#     there; it must be removed BEFORE copying mine, or it would replace mine.
#   The kernel runs /sbin/init from the disk (not /init: no initramfs now).
#   truncate -s 64M: an empty 64 MB file. mkfs.ext4 -d rootfs: makes the
#     ext4 file system in it AND copies rootfs/ into it, without root.
#     -q quiet, -F no questions (it is a file, not a device), -L a label.
#   Every "make" makes a NEW disk: the boot number starts at 1 again.
# EVAL (tested in Lab 4, the same here):
#   bigger disk:   truncate -s 128M disk.img     (df -h / shows ~104M)
#   new program:   a rule like "ticker", add it to "rootfs:", to
#                  "cp ticker crasher ..." and to "clean"
#   new /etc file: add it to "rootfs:" and to "cp os-release services.conf ..."
CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -O0 -static
BUSYBOX = ../busybox-1.38.0

all: disk.img

init: init.c
	$(CC) $(CFLAGS) -o init init.c

ticker: ticker.c
	$(CC) $(CFLAGS) -o ticker ticker.c

crasher: crasher.c
	$(CC) $(CFLAGS) -o crasher crasher.c

rootfs: init ticker crasher os-release services.conf
	rm -rf rootfs
	mkdir -p rootfs/dev rootfs/proc rootfs/sys rootfs/tmp rootfs/run rootfs/root rootfs/etc \
		rootfs/var/log rootfs/var/lib rootfs/usr/bin
	$(MAKE) -C $(BUSYBOX) CONFIG_PREFIX=$(CURDIR)/rootfs install > /dev/null
	rm -f rootfs/sbin/init rootfs/linuxrc
	cp init rootfs/sbin/init
	cp ticker crasher rootfs/usr/bin/
	cp os-release services.conf rootfs/etc/

disk.img: rootfs
	rm -f disk.img
	truncate -s 64M disk.img
	mkfs.ext4 -q -F -L rootfs -d rootfs disk.img

clean:
	rm -rf rootfs init ticker crasher disk.img

.PHONY: all clean rootfs
