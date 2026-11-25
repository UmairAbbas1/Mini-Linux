#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
/*
 * init.c - the first program of my mini-Linux (PID 1).
 * The kernel starts it from the initramfs. It prints who it is, then runs a
 * tiny shell (minish) on the console. PID 1 must never exit, so the loop
 * never ends by itself.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/utsname.h>
#include <sys/sysinfo.h>
#include <sys/reboot.h>

#define ROLL "bsai24077"
#define LINE_SIZE 1024
#define MAX_WORDS 64

/* split line into words on spaces and tabs; words[n] = NULL; returns n */
static int split(char *line, char **words)
{
    int n = 0;
    char *w = strtok(line, " \t\r\n");

    while (w != NULL && n < MAX_WORDS - 1) {
        words[n++] = w;
        w = strtok(NULL, " \t\r\n");
    }
    words[n] = NULL;
    return n;
}

/*
 * PID 1 also becomes the parent of orphans (processes whose parent died).
 * When they exit they stay zombies until PID 1 waits for them, so collect
 * any that have finished. WNOHANG: never block here.
 */
static void reap_orphans(void)
{
    while (waitpid(-1, NULL, WNOHANG) > 0)
        ;
}

static void cmd_help(void)
{
    printf("commands: help info echo run poweroff reboot die\n");
}

static void cmd_info(void)
{
    struct utsname u;
    struct sysinfo si;
    unsigned long mb;

    if (uname(&u) < 0) {
        printf("minish: uname failed: %s\n", strerror(errno));
        return;
    }
    printf("%s %s %s %s\n", u.sysname, u.nodename, u.release, u.version);

    if (sysinfo(&si) < 0) {
        printf("minish: sysinfo failed: %s\n", strerror(errno));
        return;
    }
    mb = 1024UL * 1024UL;
    printf("uptime %ld s, RAM %lu MB total, %lu MB free, %u processes\n",
           si.uptime,
           (unsigned long)si.totalram * si.mem_unit / mb,
           (unsigned long)si.freeram * si.mem_unit / mb,
           (unsigned int)si.procs);
}

static void cmd_echo(int n, char **words)
{
    for (int i = 1; i < n; i++)
        printf(i == 1 ? "%s" : " %s", words[i]);
    printf("\n");
}

static void cmd_run(int n, char **words)
{
    pid_t pid;
    int status;

    if (n < 2) {
        printf("minish: usage: run PATH [ARGS]\n");
        return;
    }

    pid = fork();
    if (pid < 0) {
        printf("minish: fork failed: %s\n", strerror(errno));
        return;
    }
    if (pid == 0) {
        /* child: argv for the new program starts at the path itself */
        execv(words[1], &words[1]);
        printf("minish: cannot run %s: %s\n", words[1], strerror(errno));
        _exit(127);
    }

    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            printf("minish: waitpid failed: %s\n", strerror(errno));
            return;
        }
    }
    if (WIFEXITED(status))
        printf("[init] child %d exited with status %d\n", (int)pid, WEXITSTATUS(status));
    else if (WIFSIGNALED(status))
        printf("[init] child %d killed by signal %d\n", (int)pid, WTERMSIG(status));
}

static void cmd_poweroff(void)
{
    printf("[init] powering off\n");
    sync();
    if (reboot(RB_POWER_OFF) < 0)
        printf("minish: poweroff failed: %s\n", strerror(errno));
}

static void cmd_reboot(void)
{
    printf("[init] rebooting\n");
    sync();
    if (reboot(RB_AUTOBOOT) < 0)
        printf("minish: reboot failed: %s\n", strerror(errno));
}

static void cmd_die(void)
{
    printf("[init] exiting with status 3\n");
    exit(3);
}

int main(void)
{
    char line[LINE_SIZE];
    char *words[MAX_WORDS];
    struct utsname u;

    /* the console is not a normal terminal: print every byte at once */
    if (setvbuf(stdout, NULL, _IONBF, 0) != 0)
        return 1;

    printf("[init] mini-Linux by %s\n", ROLL);
    printf("[init] I am PID %d, my parent is PID %d\n", (int)getpid(), (int)getppid());
    if (uname(&u) == 0)
        printf("[init] kernel %s (%s)\n", u.release, u.machine);
    else
        printf("[init] uname failed: %s\n", strerror(errno));

    while (1) {
        reap_orphans();
        printf("minish> ");

        if (fgets(line, sizeof(line), stdin) == NULL) {
            printf("[init] console closed, sleeping\n");
            while (1)
                pause();
        }
        /* a line longer than the buffer: throw away the rest of it */
        if (strchr(line, '\n') == NULL) {
            int c;
            while ((c = getchar()) != '\n' && c != EOF)
                ;
        }

        int n = split(line, words);
        if (n == 0)
            continue;

        if (strcmp(words[0], "help") == 0)
            cmd_help();
        else if (strcmp(words[0], "info") == 0)
            cmd_info();
        else if (strcmp(words[0], "echo") == 0)
            cmd_echo(n, words);
        else if (strcmp(words[0], "run") == 0)
            cmd_run(n, words);
        else if (strcmp(words[0], "poweroff") == 0)
            cmd_poweroff();
        else if (strcmp(words[0], "reboot") == 0)
            cmd_reboot();
        else if (strcmp(words[0], "die") == 0)
            cmd_die();
        else
            printf("minish: unknown command: %s\n", words[0]);
    }
}
