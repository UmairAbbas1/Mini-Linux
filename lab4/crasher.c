#define _POSIX_C_SOURCE 200809L
/* crasher.c - Lab 3 resource: a broken service that dies after 1 s (tests give-up) */
/*
 * Given by the course, not written by me. It prints one line, waits 1 s and
 * exits with status 2 (a "failure"). Policy "always" restarts it 1 s later.
 * After 5 restarts in 30 s init gives up:
 *     [init] service crasher failed 5 times in 30 s, giving up
 * and /run/services shows   crasher  0  failed  5
 * Exit code 2 can be seen with E4 (the LAST column) in init.c.
 */
#include <stdio.h>
#include <unistd.h>
int main(void) { printf("crasher: starting, will fail\n"); fflush(stdout); sleep(1); return 2; }
