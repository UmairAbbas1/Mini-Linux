#define _POSIX_C_SOURCE 200809L
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

volatile sig_atomic_t stop = 0;

void on_term(int sig)
{
    (void)sig;
    stop = 1;
}

int main(int argc, char *argv[])
{
    long n = 2;
    int count = 0;
    struct sigaction sa;

    if (argc > 1)
        n = strtol(argv[1], NULL, 10);
    if (n < 1)
        n = 1;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term;
    if (sigaction(SIGTERM, &sa, NULL) < 0) {
        perror("sigaction");
        return 1;
    }

    while (!stop) {
        char buf[16];
        time_t now = time(NULL);

        strftime(buf, sizeof(buf), "%H:%M:%S", localtime(&now));
        printf("ticker: tick %d at %s (PID %d)\n", ++count, buf, getpid());
        fflush(stdout);
        sleep(n);
    }
    printf("ticker: stopping\n");
    return 0;
}
