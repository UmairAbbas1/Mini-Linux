#define _POSIX_C_SOURCE 200809L
/*
 * hello.c - a test program for Lab 1, started from minish with:
 *     run /bin/hello a b
 * It prints its PID and its parent's PID (1 = my init, because init forked
 * it), then every argument, and exits with 7 so init can show
 * "[init] child 19 exited with status 7" (the exit code really arrives).
 */
#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    printf("hello: I am PID %d, my parent is PID %d\n", getpid(), getppid());
    for (int i = 1; i < argc; i++)
        printf("hello: argv[%d] = %s\n", i, argv[i]);
    return 7;
}
