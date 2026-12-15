# Lab 4 Makefile: programs + my kernel module + BusyBox -> rootfs/ -> disk.img
#   KDIR / BB: where the kernel and BusyBox sources are. "?=" = only if not
#     given on the command line: build.sh gives its own work/ folders.
#   rollinfo.ko: make -C $(KDIR) M=$(CURDIR) modules
#     -C: run the KERNEL's build system (it knows the right flags),
#     M=: my folder; it reads Kbuild (obj-m := rollinfo.o) and builds the .ko.
#     Needs Module.symvers in KDIR: only the FULL kernel "make" writes it.
#   rm -f rootfs/sbin/init rootfs/linuxrc: remove BusyBox's init BEFORE
#     copying mine.   .PHONY rootfs: always rebuild it (it is a folder).
#
# ---- EVAL CHANGE: add a new program to the distribution (tested) ----------
#  e.g. hello.c from lab1:   cp ../lab1/hello.c .
#  1. a new rule (lines 2 start with a TAB):
#         hello: hello.c
#         	$(CC) $(CFLAGS) -o hello hello.c
#  2. "rootfs: init ticker crasher hello rollinfo.ko ..."
#  3. "cp ticker crasher hello rootfs/usr/bin/"
#  4. clean: "rm -rf rootfs init ticker crasher hello disk.img"
#  Test inside QEMU:  hello x; echo $?   ->  hello: argv[1] = x, then 7
# ---- EVAL CHANGE: a new file in /etc, e.g. /etc/motd (tested) -------------
#  echo "Welcome to BSAI24077 Linux" > motd, add motd to "rootfs:" and to
#  "cp os-release services.conf modules motd rootfs/etc/".  Test: cat /etc/motd
# ---- EVAL CHANGE: a bigger disk (tested) ----------------------------------
#  truncate -s 128M disk.img     Test: df -h /  ->  about 104M
# ---------------------------------------------------------------------------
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
