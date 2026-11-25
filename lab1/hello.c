#define _POSIX_C_SOURCE 200809L
/*
 * hello.c - a second program inside the initramfs, started by init's "run".
 * Prints its PID, its parent's PID and every argument, then returns 7.
 */
#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    printf("hello: I am PID %d, my parent is PID %d\n", (int)getpid(), (int)getppid());
    for (int i = 1; i < argc; i++)
        printf("hello: argv[%d] = %s\n", i, argv[i]);
    return 7;
}
