# Lab 1 Makefile: builds init and hello, then packs initramfs.cpio.
#   make             build everything     make clean   delete the results
#   STATIC = -static: no shared libraries exist in the initramfs.
#     "make STATIC=" builds a DYNAMIC init -> boot fails with
#     "Failed to execute /init (error -2)": the loader ld-linux is missing.
#   gen_init_cpio (made by the kernel build) reads initramfs.list
#   (lines: dir, nod = device file, file) and writes the cpio archive.
#   .DELETE_ON_ERROR: if a rule fails, its half-written file is deleted.
# EVAL: a new program in the initramfs = 3 steps:
#   1. a rule like "hello" below      2. add it to initramfs.cpio's list of
#   inputs   3. a line in initramfs.list:  file /bin/NAME NAME 0755 0 0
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
