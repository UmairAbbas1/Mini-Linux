#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>

#define ROLL "bsai24077"

sigset_t sigs;
pid_t shell_pid = -1;

void mount_fs(const char *type, const char *dir, unsigned long flags)
{
    if (mkdir(dir, 0755) < 0 && errno != EEXIST)
        printf("[init] mkdir %s failed: %s\n", dir, strerror(errno));
    if (mount(type, dir, type, flags, NULL) < 0)
        printf("[init] mount %s on %s failed: %s\n", type, dir, strerror(errno));
    else
        printf("[init] mounted %s on %s\n", type, dir);
}

void welcome(void)
{
    char line[256];
    FILE *f = fopen("/etc/os-release", "r");

    if (f == NULL) {
        printf("[init] cannot open /etc/os-release: %s\n", strerror(errno));
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        if (strncmp(line, "PRETTY_NAME=", 12) != 0)
            continue;
        char *name = line + 12;
        name[strcspn(name, "\n")] = '\0';
        if (name[0] == '"') {
            name++;
            name[strcspn(name, "\"")] = '\0';
        }
        printf("[init] welcome to %s\n", name);
    }
    fclose(f);
}

void start_shell(void)
{
    pid_t pid = fork();

    if (pid < 0) {
        printf("[init] fork failed: %s\n", strerror(errno));
        return;
    }
    if (pid == 0) {
        char *argv[] = {"-sh", NULL};
        char *envp[] = {"HOME=/root", "PATH=/bin:/sbin:/usr/bin:/usr/sbin",
                        "TERM=vt100", "PS1=\\h:\\w# ", NULL};

        sigprocmask(SIG_UNBLOCK, &sigs, NULL);
        setsid();
        int fd = open("/dev/ttyS0", O_RDWR);
        if (fd < 0 || ioctl(fd, TIOCSCTTY, 1) < 0) {
            printf("[init] cannot use /dev/ttyS0: %s\n", strerror(errno));
            _exit(1);
        }
        dup2(fd, 0);
        dup2(fd, 1);
        dup2(fd, 2);
        if (fd > 2)
            close(fd);
        execve("/bin/sh", argv, envp);
        printf("[init] cannot run /bin/sh: %s\n", strerror(errno));
        _exit(127);
    }
    shell_pid = pid;
    printf("[init] started shell, PID %d\n", pid);
}

void reap(void)
{
    pid_t pid;

    while ((pid = waitpid(-1, NULL, WNOHANG)) > 0) {
        if (pid == shell_pid) {
            printf("[init] shell (PID %d) exited, starting a new one\n", pid);
            start_shell();
        } else {
            printf("[init] reaped PID %d\n", pid);
        }
    }
}

void shut_down(const char *what, int how)
{
    sigset_t chld;
    struct timespec now, end, left;

    printf("[init] %s: stopping all processes\n", what);
    if (kill(-1, SIGTERM) < 0 && errno != ESRCH)
        printf("[init] kill failed: %s\n", strerror(errno));

    /* give them up to 2 seconds to exit */
    sigemptyset(&chld);
    sigaddset(&chld, SIGCHLD);
    clock_gettime(CLOCK_MONOTONIC, &end);
    end.tv_sec += 2;
    for (;;) {
        pid_t pid;
        while ((pid = waitpid(-1, NULL, WNOHANG)) > 0)
            ;
        if (pid < 0)
            break;
        clock_gettime(CLOCK_MONOTONIC, &now);
        left.tv_sec = end.tv_sec - now.tv_sec;
        left.tv_nsec = end.tv_nsec - now.tv_nsec;
        if (left.tv_nsec < 0) {
            left.tv_sec--;
            left.tv_nsec += 1000000000;
        }
        if (left.tv_sec < 0 || sigtimedwait(&chld, NULL, &left) < 0)
            break;
    }

    kill(-1, SIGKILL);
    while (waitpid(-1, NULL, 0) > 0)
        ;
    sync();
    if (umount("/tmp") < 0)
        printf("[init] umount /tmp failed: %s\n", strerror(errno));
    if (umount("/run") < 0)
        printf("[init] umount /run failed: %s\n", strerror(errno));
    printf("[init] %s now\n", what);
    if (reboot(how) < 0) {
        printf("[init] reboot failed: %s\n", strerror(errno));
        start_shell();
    }
}

int main(void)
{
    struct utsname u;

    if (setvbuf(stdout, NULL, _IONBF, 0) != 0)
        perror("setvbuf");

    /* block the signals before the first fork; they wait for sigwaitinfo */
    sigemptyset(&sigs);
    sigaddset(&sigs, SIGCHLD);
    sigaddset(&sigs, SIGTERM);
    sigaddset(&sigs, SIGUSR1);
    sigaddset(&sigs, SIGUSR2);
    sigaddset(&sigs, SIGINT);
    if (sigprocmask(SIG_BLOCK, &sigs, NULL) < 0)
        perror("sigprocmask");
    if (reboot(RB_DISABLE_CAD) < 0)
        perror("reboot");

    printf("[init] mini-Linux by %s\n", ROLL);
    printf("[init] I am PID %d\n", getpid());
    if (uname(&u) == 0)
        printf("[init] kernel %s (%s)\n", u.release, u.machine);

    mount_fs("proc", "/proc", MS_NOSUID | MS_NODEV | MS_NOEXEC);
    mount_fs("sysfs", "/sys", MS_NOSUID | MS_NODEV | MS_NOEXEC);
    mount_fs("devtmpfs", "/dev", MS_NOSUID);
    mount_fs("tmpfs", "/tmp", MS_NOSUID | MS_NODEV);
    mount_fs("tmpfs", "/run", MS_NOSUID | MS_NODEV);

    if (sethostname(ROLL, strlen(ROLL)) < 0)
        printf("[init] sethostname failed: %s\n", strerror(errno));
    else
        printf("[init] hostname is %s\n", ROLL);

    welcome();
    start_shell();

    for (;;) {
        int sig = sigwaitinfo(&sigs, NULL);

        if (sig < 0) {
            if (errno != EINTR)
                printf("[init] sigwaitinfo failed: %s\n", strerror(errno));
        } else if (sig == SIGCHLD) {
            reap();
        } else if (sig == SIGUSR2) {
            shut_down("power off", RB_POWER_OFF);
        } else if (sig == SIGUSR1) {
            shut_down("halt", RB_HALT_SYSTEM);
        } else {
            shut_down("reboot", RB_AUTOBOOT);
        }
    }
}
