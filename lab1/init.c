#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/reboot.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>
#include <sys/wait.h>

#define ROLL "bsai24077"

void info(void)
{
    struct utsname u;
    struct sysinfo s;

    if (uname(&u) < 0 || sysinfo(&s) < 0) {
        perror("info");
        return;
    }
    printf("%s %s %s %s\n", u.sysname, u.nodename, u.release, u.version);
    printf("uptime %ld s, RAM %lu MB total, %lu MB free, %d processes\n", s.uptime,
           s.totalram * s.mem_unit / (1024 * 1024),
           s.freeram * s.mem_unit / (1024 * 1024), s.procs);
}

void run(char **args)
{
    int status;
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return;
    }
    if (pid == 0) {
        execv(args[0], args);
        printf("minish: cannot run %s: %s\n", args[0], strerror(errno));
        _exit(127);
    }
    if (waitpid(pid, &status, 0) < 0) {
        perror("waitpid");
        return;
    }
    if (WIFEXITED(status))
        printf("[init] child %d exited with status %d\n", pid, WEXITSTATUS(status));
    else if (WIFSIGNALED(status))
        printf("[init] child %d killed by signal %d\n", pid, WTERMSIG(status));
}

int main(void)
{
    char line[256];
    char *w[32];
    struct utsname u;

    if (setvbuf(stdout, NULL, _IONBF, 0) != 0)
        perror("setvbuf");

    printf("[init] mini-Linux by %s\n", ROLL);
    printf("[init] I am PID %d, my parent is PID %d\n", getpid(), getppid());
    if (uname(&u) == 0)
        printf("[init] kernel %s (%s)\n", u.release, u.machine);

    while (1) {
        /* PID 1 adopts orphans: collect the ones that finished */
        while (waitpid(-1, NULL, WNOHANG) > 0)
            ;

        printf("minish> ");
        if (fgets(line, sizeof(line), stdin) == NULL) {
            printf("[init] console closed, sleeping\n");
            while (1)
                pause();
        }

        int n = 0;
        for (char *t = strtok(line, " \t\n"); t != NULL && n < 31; t = strtok(NULL, " \t\n"))
            w[n++] = t;
        w[n] = NULL;
        if (n == 0)
            continue;

        if (strcmp(w[0], "help") == 0) {
            printf("commands: help info echo run poweroff reboot die\n");
        } else if (strcmp(w[0], "info") == 0) {
            info();
        } else if (strcmp(w[0], "echo") == 0) {
            for (int i = 1; i < n; i++)
                printf(i < n - 1 ? "%s " : "%s", w[i]);
            printf("\n");
        } else if (strcmp(w[0], "run") == 0) {
            if (n < 2)
                printf("minish: usage: run PATH [ARGS]\n");
            else
                run(w + 1);
        } else if (strcmp(w[0], "poweroff") == 0) {
            printf("[init] powering off\n");
            sync();
            if (reboot(RB_POWER_OFF) < 0)
                perror("reboot");
        } else if (strcmp(w[0], "reboot") == 0) {
            printf("[init] rebooting\n");
            sync();
            if (reboot(RB_AUTOBOOT) < 0)
                perror("reboot");
        } else if (strcmp(w[0], "die") == 0) {
            printf("[init] exiting with status 3\n");
            exit(3);
        } else {
            printf("minish: unknown command: %s\n", w[0]);
        }
    }
}
