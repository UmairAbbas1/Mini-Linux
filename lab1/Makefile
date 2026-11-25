# Lab 1: build init and hello as static programs, then pack the initramfs.
#   make          init, hello and initramfs.cpio
#   make clean    remove them
# Task 4 only (dynamic init, to see it fail):  make clean && make STATIC=

CC = gcc
STATIC = -static
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -O0 $(STATIC)
GEN_INIT_CPIO = ../linux-6.18.62/usr/gen_init_cpio

all: initramfs.cpio

init: init.c
	$(CC) $(CFLAGS) -o init init.c

hello: hello.c
	$(CC) $(CFLAGS) -o hello hello.c

# gen_init_cpio is built together with the kernel (it needs no root:
# it can write the /dev/console device node into the archive)
initramfs.cpio: initramfs.list init hello
	$(GEN_INIT_CPIO) initramfs.list > initramfs.cpio || { rm -f initramfs.cpio; exit 1; }

clean:
	rm -f init hello initramfs.cpio

.PHONY: all clean
