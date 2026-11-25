#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    printf("hello: I am PID %d, my parent is PID %d\n", getpid(), getppid());
    for (int i = 1; i < argc; i++)
        printf("hello: argv[%d] = %s\n", i, argv[i]);
    return 7;
}
