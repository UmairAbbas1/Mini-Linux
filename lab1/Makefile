CC = gcc
STATIC = -static
CFLAGS = -std=c11 -Wall -Wextra -Werror -g -O0 $(STATIC)
GEN = ../linux-6.18.62/usr/gen_init_cpio

all: initramfs.cpio

init: init.c
	$(CC) $(CFLAGS) -o init init.c

hello: hello.c
	$(CC) $(CFLAGS) -o hello hello.c

initramfs.cpio: initramfs.list init hello
	$(GEN) initramfs.list > initramfs.cpio

clean:
	rm -f init hello initramfs.cpio

.PHONY: all clean
.DELETE_ON_ERROR:
