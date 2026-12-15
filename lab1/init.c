#define _POSIX_C_SOURCE 200809L
/*
 * =========================================================================
 *  init.c - my first PID 1 with a tiny shell "minish" (Lab 1)  bsai24077
 * =========================================================================
 *
 *  WHAT THIS PROGRAM IS
 *    The kernel unpacks initramfs.cpio (made from initramfs.list: /init,
 *    /bin/hello and /dev/console) and runs /init = this program, as PID 1.
 *    There is NOTHING else: no shell, no ls, no /proc. So this program has
 *    its own tiny shell (minish) with built-in commands:
 *        help   info   echo   run PATH [ARGS]   poweroff   reboot   die
 *    If PID 1 ever ends ("die"), the kernel panics:
 *        Kernel panic - not syncing: Attempted to kill init! exitcode=0x00000300
 *    0x300 = 3 << 8: the raw wait status; the exit code 3 sits in byte 2.
 *
 *  -static (in the Makefile): the initramfs has no shared libraries, so the
 *  program must carry the C library inside. A dynamic init fails with
 *  "No working init found" / error -2 (the loader ld-linux is missing).
 *
 *  HOW TO CHANGE IT IN THE EVAL: Ctrl+F "EVAL" (L1 ... L9, all tested)
 *    1. edit     2. make     3. boot (quit QEMU: Ctrl-A then X):
 *       qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage
 *         -initrd initramfs.cpio -nographic -no-reboot
 *         -append "console=ttyS0 panic=-1 quiet"
 *    4. type the "Test:" command at minish>   5. undo: unzip again (or git checkout lab1/)
 *    A NEW COMMAND is always the same pattern: one more
 *        } else if (strcmp(w[0], "NAME") == 0) {  ...  }
 *    in main(), before the final else. w[0] = the command, w[1] = first
 *    argument, n = number of words.
 * =========================================================================
 */
#define _DEFAULT_SOURCE        /* Linux extras: RB_* constants, sysinfo */
#include <errno.h>             /* errno */
#include <stdio.h>             /* printf, fgets */
#include <stdlib.h>            /* exit */
#include <string.h>            /* strcmp, strtok, strerror */
#include <unistd.h>            /* fork, execv, getpid, getppid, sync, pause */
#include <sys/reboot.h>        /* reboot, RB_POWER_OFF, RB_AUTOBOOT */
#include <sys/sysinfo.h>       /* sysinfo: uptime, RAM, number of processes */
#include <sys/utsname.h>       /* uname: kernel name, version */
#include <sys/wait.h>          /* waitpid, WIFEXITED, WEXITSTATUS, ... */

#define ROLL "bsai24077"

/*
 * info: print the kernel and the system, like "uname -a" and "free".
 *   uname -> sysname (Linux), nodename (host name), release (version),
 *            version (build number and date)
 *   sysinfo -> uptime in seconds, RAM (in units of mem_unit bytes, so
 *            multiply, then / (1024 * 1024) for MB), number of processes.
 */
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

/*
 * run: start a program and WAIT for it (fork + exec + wait).
 *   fork()  makes a copy of this process. Returns 0 in the CHILD, the
 *           child's PID in the PARENT, -1 on error.
 *   execv() replaces the child by the program (args[0] = its full path,
 *           there is no PATH search). It only returns on an error, then
 *           the child prints why and ends with 127 ("not found").
 *   waitpid(pid, &status, 0): the parent sleeps until THIS child ends.
 *           WIFEXITED -> ended normally, WEXITSTATUS = its exit code
 *           WIFSIGNALED -> killed, WTERMSIG = the signal
 *   Test: run /bin/hello a b  ->  hello prints PID 19, parent PID 1, then
 *         "[init] child 19 exited with status 7" (hello returns 7).
 *
 * ---- EVAL CHANGE L7: run in the BACKGROUND with & -------------------------
 *  1. change the first line to:   void run(char **args, int background)
 *  2. after the child's block (after  _exit(127); }  ) add:
 *         if (background) {
 *             printf("[init] started %d in the background\n", pid);
 *             return;
 *         }
 *  3. in main(), replace   run(w + 1);   (the else after "usage") with:
 *         else if (strcmp(w[n - 1], "&") == 0) {
 *             w[n - 1] = NULL;
 *             run(w + 1, 1);
 *         } else {
 *             run(w + 1, 0);
 *         }
 *  The background child is reaped later by the waitpid(-1, ..., WNOHANG)
 *  loop at the top of main's while loop (no zombie stays).
 *  Test: run /bin/hello a &  ->  [init] started 19 in the background
 * ---------------------------------------------------------------------------
 */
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

/*
 * main: the minish loop: print the prompt, read a line, cut it into words,
 * run the matching command. For ever (PID 1 must never return).
 *   setvbuf(_IONBF): no buffering, so the prompt appears before we read.
 *   fgets returns NULL when the console is closed: then just wait for
 *   ever with pause (PID 1 must not end).
 *   strtok cuts the line on spaces, tabs and the newline into w[0..n-1];
 *   w[n] = NULL, because execv wants a list that ends with NULL.
 *   poweroff / reboot: sync() first = write cached data, then reboot().
 *
 * ---- EVAL CHANGE L1: a new simple command (pid, uptime) -------------------
 *  Before   } else if (strcmp(w[0], "info") == 0) {   add:
 *      } else if (strcmp(w[0], "pid") == 0) {
 *          printf("PID %d, parent %d\n", getpid(), getppid());
 *      } else if (strcmp(w[0], "uptime") == 0) {
 *          struct sysinfo s;
 *          if (sysinfo(&s) == 0)
 *              printf("up %ld s\n", s.uptime);
 *  Test: pid -> "PID 1, parent 0" (PID 1 has no parent: 0)
 *  Also add the new names to the "help" text.
 *
 * ---- EVAL CHANGE L2: the prompt shows my roll number ----------------------
 *      printf("%s> ", ROLL);          instead of   printf("minish> ");
 *  Test: the prompt is  bsai24077>
 *
 * ---- EVAL CHANGE L3: count the commands -----------------------------------
 *  under  struct utsname u;  add:      int count = 0;
 *  after  if (n == 0) continue;  add:  count++;
 *  new command:
 *      } else if (strcmp(w[0], "count") == 0) {
 *          printf("%d commands so far\n", count);
 *
 * ---- EVAL CHANGE L4: cat FILE ----------------------------------------------
 *  Add at the top:   #include <fcntl.h>
 *      } else if (strcmp(w[0], "cat") == 0 && n == 2) {
 *          char buf[512];
 *          ssize_t r;
 *          int fd = open(w[1], O_RDONLY);
 *          if (fd < 0) {
 *              printf("cat: %s: %s\n", w[1], strerror(errno));
 *          } else {
 *              while ((r = read(fd, buf, sizeof(buf))) > 0)
 *                  fwrite(buf, 1, r, stdout);
 *              close(fd);
 *          }
 *  Test: mountproc (L9) then   cat /proc/version
 *        (without L9: "No such file or directory", nothing is mounted)
 *
 * ---- EVAL CHANGE L5: ls [DIR] ----------------------------------------------
 *  Add at the top:   #include <dirent.h>
 *      } else if (strcmp(w[0], "ls") == 0) {
 *          DIR *d = opendir(n > 1 ? w[1] : "/");
 *          struct dirent *e;
 *          if (d == NULL) {
 *              printf("ls: %s\n", strerror(errno));
 *          } else {
 *              while ((e = readdir(d)) != NULL)
 *                  printf("%s  ", e->d_name);
 *              printf("\n");
 *              closedir(d);
 *          }
 *  Test: ls /   ->  .  ..  init  bin  root  dev
 *
 * ---- EVAL CHANGE L6: mkdir DIR and kill PID --------------------------------
 *  Add at the top:   #include <sys/stat.h>   and   #include <signal.h>
 *      } else if (strcmp(w[0], "mkdir") == 0 && n == 2) {
 *          if (mkdir(w[1], 0755) < 0)
 *              printf("mkdir: %s: %s\n", w[1], strerror(errno));
 *      } else if (strcmp(w[0], "kill") == 0 && n == 2) {
 *          if (kill(atoi(w[1]), SIGKILL) < 0)
 *              printf("kill: %s\n", strerror(errno));
 *  Test: mkdir /tmp, then ls /   |   kill 1234  ->  kill: No such process
 *
 * ---- EVAL CHANGE L8: die N (exit with any code) ----------------------------
 *  Replace the two lines of "die" with:
 *      int code = n > 1 ? atoi(w[1]) : 3;
 *      printf("[init] exiting with status %d\n", code);
 *      exit(code);
 *  Test: die 5  ->  Attempted to kill init! exitcode=0x00000500
 *
 * ---- EVAL CHANGE L9: mountproc (mount /proc, then cat works) --------------
 *  Add at the top:   #include <sys/mount.h>   and   #include <sys/stat.h>
 *      } else if (strcmp(w[0], "mountproc") == 0) {
 *          mkdir("/proc", 0555);
 *          if (mount("proc", "/proc", "proc", 0, NULL) < 0)
 *              printf("mount: %s\n", strerror(errno));
 *  Test: mountproc, then cat /proc/version (needs L4)
 * ---------------------------------------------------------------------------
 */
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
            /* a space between the words, none after the last one */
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
