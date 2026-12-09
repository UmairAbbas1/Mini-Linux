#define _POSIX_C_SOURCE 200809L
/* crasher.c - Lab 3 resource: a broken service that dies after 1 s (tests give-up) */
#include <stdio.h>
#include <unistd.h>
int main(void) { printf("crasher: starting, will fail\n"); fflush(stdout); sleep(1); return 2; }
