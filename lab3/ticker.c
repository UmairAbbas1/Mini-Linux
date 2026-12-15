#define _POSIX_C_SOURCE 200809L
/*
 * =========================================================================
 *  ticker.c - my service: prints a tick every N seconds       bsai24077
 * =========================================================================
 *  services.conf starts it as   ticker:always:/usr/bin/ticker 2
 *  init sends its output to /var/log/ticker.log:
 *      ticker: tick 3 at 11:46:44 (PID 23)
 *  On SIGTERM (kill, or poweroff) it stops CLEANLY: it prints
 *  "ticker: stopping" and exits with 0.
 *
 *  Unlike init, a normal program MAY use a signal handler and sleep.
 *  Test it on the laptop without QEMU:
 *      make ticker && ./ticker 1        (Ctrl-C, or kill PID from another terminal)
 *  Ctrl+F "EVAL" for the tested changes (T1, T2).
 * =========================================================================
 */
#include <signal.h>     /* sigaction, SIGTERM, sig_atomic_t */
#include <stdio.h>      /* printf, fflush */
#include <stdlib.h>     /* strtol */
#include <string.h>     /* memset */
#include <time.h>       /* time, localtime, strftime */
#include <unistd.h>     /* sleep, getpid */

/*
 * stop: set to 1 by the handler, read by the loop.
 *   volatile:     the compiler must read it from memory every time (it
 *                 can change "behind its back", inside the handler).
 *   sig_atomic_t: a type that is written in one single step, so the loop
 *                 never sees a half-written value.
 */
volatile sig_atomic_t stop = 0;

/*
 * The SIGTERM handler. A handler can interrupt the program at ANY line,
 * so it should only do something tiny and safe: set the flag. The real
 * work (printing "stopping", exiting) happens in the normal loop.
 * (void)sig: we don't use the parameter; this avoids an unused warning.
 */
void on_term(int sig)
{
    (void)sig;
    stop = 1;
}

/*
 * ---- EVAL CHANGE T1: also stop cleanly on SIGINT (Ctrl-C) -----------------
 *  Change the sigaction line in main to:
 *      if (sigaction(SIGTERM, &sa, NULL) < 0 || sigaction(SIGINT, &sa, NULL) < 0) {
 *  Test on the laptop: ./ticker 1, then Ctrl-C  ->  ticker: stopping
 *
 * ---- EVAL CHANGE T2: stop by itself after MAX ticks (2nd argument) --------
 *  1. under  long n = 2;          add:   long max = 0;
 *  2. after the  if (n < 1)  lines add:
 *         if (argc > 2)
 *             max = strtol(argv[2], NULL, 10);
 *  3. in the loop, before the sleep line, add:
 *         if (max > 0 && count >= max)
 *             break;
 *  Test: ./ticker 1 2  ->  tick 1, tick 2, ticker: stopping
 *  As a service:  five:always:/usr/bin/ticker 1 3  (restarted after 3 ticks)
 * ---------------------------------------------------------------------------
 */
int main(int argc, char *argv[])
{
    long n = 2;                 /* seconds between ticks; 2 if no argument */
    int count = 0;
    struct sigaction sa;

    if (argc > 1)
        n = strtol(argv[1], NULL, 10);   /* text "5" -> number 5 */
    if (n < 1)
        n = 1;                           /* "0" or junk -> 1 second */

    /* install the handler for SIGTERM (memset: all other fields = 0) */
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = on_term;
    if (sigaction(SIGTERM, &sa, NULL) < 0) {
        perror("sigaction");
        return 1;
    }

    while (!stop) {
        char buf[16];
        time_t now = time(NULL);

        /* the time as HH:MM:SS */
        strftime(buf, sizeof(buf), "%H:%M:%S", localtime(&now));
        printf("ticker: tick %d at %s (PID %d)\n", ++count, buf, getpid());
        /*
         * fflush: stdout is a FILE here (the log), and files are fully
         * buffered: without fflush the lines would wait in memory and the
         * log would stay empty for a long time.
         */
        fflush(stdout);
        /*
         * A signal interrupts sleep early, so after SIGTERM the loop checks
         * "stop" at once and ends: ticker stops quickly, not after N s.
         */
        sleep(n);
    }
    printf("ticker: stopping\n");
    return 0;
}
