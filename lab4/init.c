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
#include <sys/syscall.h>
#include <sys/utsname.h>
#include <sys/wait.h>

#define ROLL "bsai24077"
#define MAX_SERVICES 16
#define MAX_ARGS 16

struct service {
    char name[32];
    int always;
    char cmd[256];
    char *argv[MAX_ARGS];
    pid_t pid;
    const char *state;
    int restarts;
    time_t window;
    time_t restart_at;
};

struct service svc[MAX_SERVICES];
int nsvc = 0;
sigset_t sigs;
pid_t shell_pid = -1;
int stopping = 0;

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

void boot_count(void)
{
    int n = 0;
    FILE *f = fopen("/var/lib/boot_count", "r");

    if (f != NULL) {
        if (fscanf(f, "%d", &n) != 1)
            n = 0;
        fclose(f);
    }
    n++;
    f = fopen("/var/lib/boot_count", "w");
    if (f == NULL) {
        printf("[init] cannot write /var/lib/boot_count: %s\n", strerror(errno));
    } else {
        fprintf(f, "%d\n", n);
        fclose(f);
    }
    printf("[init] boot number %d\n", n);
}

void load_modules(void)
{
    char line[256];
    FILE *f = fopen("/etc/modules", "r");

    if (f == NULL)
        return;
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\n")] = '\0';
        if (line[0] == '#' || line[0] == '\0')
            continue;

        char *path = strtok(line, " \t");
        char *params = strtok(NULL, "");
        if (path == NULL)
            continue;
        if (params == NULL)
            params = "";
        int fd = open(path, O_RDONLY | O_CLOEXEC);
        if (fd < 0 || syscall(SYS_finit_module, fd, params, 0) < 0)
            printf("[init] loading %s failed: %s\n", path, strerror(errno));
        else
            printf("[init] loaded module %s %s\n", path, params);
        if (fd >= 0)
            close(fd);
    }
    fclose(f);
}

void read_services(void)
{
    char line[256];
    FILE *f = fopen("/etc/services.conf", "r");

    if (f == NULL) {
        printf("[init] cannot open /etc/services.conf: %s\n", strerror(errno));
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\n")] = '\0';
        if (line[0] == '#' || line[0] == '\0')
            continue;

        char *name = strtok(line, ":");
        char *policy = strtok(NULL, ":");
        char *cmd = strtok(NULL, "");
        if (name == NULL || policy == NULL || cmd == NULL || nsvc == MAX_SERVICES ||
            (strcmp(policy, "always") != 0 && strcmp(policy, "never") != 0)) {
            printf("[init] bad line in services.conf, skipped\n");
            continue;
        }

        struct service *s = &svc[nsvc];
        snprintf(s->name, sizeof(s->name), "%s", name);
        s->always = strcmp(policy, "always") == 0;
        snprintf(s->cmd, sizeof(s->cmd), "%s", cmd);
        int n = 0;
        for (char *t = strtok(s->cmd, " "); t != NULL && n < MAX_ARGS - 1; t = strtok(NULL, " "))
            s->argv[n++] = t;
        s->argv[n] = NULL;
        if (n == 0) {
            printf("[init] bad line in services.conf, skipped\n");
            continue;
        }
        s->state = "stopped";
        nsvc++;
    }
    fclose(f);
    printf("[init] %d services in /etc/services.conf\n", nsvc);
}

void write_status(void)
{
    FILE *f = fopen("/run/services", "w");

    if (f == NULL) {
        printf("[init] cannot write /run/services: %s\n", strerror(errno));
        return;
    }
    fprintf(f, "%-12s %-6s %-8s %s\n", "NAME", "PID", "STATE", "RESTARTS");
    for (int i = 0; i < nsvc; i++)
        fprintf(f, "%-12s %-6d %-8s %d\n", svc[i].name, svc[i].pid, svc[i].state, svc[i].restarts);
    fclose(f);
}

void start_service(struct service *s)
{
    pid_t pid = fork();

    if (pid < 0) {
        printf("[init] fork failed: %s\n", strerror(errno));
        return;
    }
    if (pid == 0) {
        char log[64];
        char *envp[] = {"PATH=/bin:/sbin:/usr/bin:/usr/sbin", NULL};

        sigprocmask(SIG_UNBLOCK, &sigs, NULL);
        setsid();
        snprintf(log, sizeof(log), "/var/log/%s.log", s->name);
        int in = open("/dev/null", O_RDONLY);
        int out = open(log, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (in < 0 || out < 0)
            _exit(126);
        dup2(in, 0);
        dup2(out, 1);
        dup2(out, 2);
        close(in);
        close(out);
        execve(s->argv[0], s->argv, envp);
        perror("exec");
        _exit(127);
    }
    s->pid = pid;
    s->state = "running";
    printf("[init] started service %s, PID %d\n", s->name, pid);
}

void service_ended(struct service *s, int status)
{
    time_t now = time(NULL);

    if (WIFSIGNALED(status))
        printf("[init] service %s (PID %d) killed by signal %d\n", s->name, s->pid, WTERMSIG(status));
    else
        printf("[init] service %s (PID %d) exited with status %d\n", s->name, s->pid, WEXITSTATUS(status));
    s->pid = 0;

    if (!s->always || stopping) {
        s->state = "stopped";
        return;
    }
    /* at most 5 restarts in a 30 second window */
    if (now - s->window > 30) {
        s->window = now;
        s->restarts = 0;
    }
    if (s->restarts == 5) {
        printf("[init] service %s failed 5 times in 30 s, giving up\n", s->name);
        s->state = "failed";
        return;
    }
    s->restarts++;
    s->state = "waiting";
    s->restart_at = now + 1;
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
    int status;

    while ((pid = waitpid(-1, &status, WNOHANG)) > 0) {
        struct service *s = NULL;
        for (int i = 0; i < nsvc; i++)
            if (svc[i].pid == pid)
                s = &svc[i];

        if (pid == shell_pid) {
            printf("[init] shell (PID %d) exited, starting a new one\n", pid);
            start_shell();
        } else if (s != NULL) {
            service_ended(s, status);
        } else {
            printf("[init] reaped PID %d\n", pid);
        }
    }
    write_status();
}

void shut_down(const char *what, int how)
{
    sigset_t chld;
    struct timespec now, end, left;

    stopping = 1;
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
    /* read-only, so the disk is clean for the next boot */
    if (mount(NULL, "/", NULL, MS_REMOUNT | MS_RDONLY, NULL) < 0)
        printf("[init] remount / read-only failed: %s\n", strerror(errno));
    printf("[init] %s now\n", what);
    if (reboot(how) < 0) {
        printf("[init] reboot failed: %s\n", strerror(errno));
        stopping = 0;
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
    boot_count();
    load_modules();
    read_services();
    for (int i = 0; i < nsvc; i++)
        start_service(&svc[i]);
    write_status();
    start_shell();

    for (;;) {
        time_t now = time(NULL);
        time_t next = 0;
        int changed = 0;

        /* start the services whose restart time has come */
        for (int i = 0; i < nsvc; i++) {
            if (stopping || strcmp(svc[i].state, "waiting") != 0)
                continue;
            if (svc[i].restart_at <= now) {
                start_service(&svc[i]);
                changed = 1;
            } else if (next == 0 || svc[i].restart_at < next) {
                next = svc[i].restart_at;
            }
        }
        if (changed)
            write_status();

        int sig;
        if (next != 0) {
            struct timespec ts = {next - now, 0};
            sig = sigtimedwait(&sigs, NULL, &ts);
        } else {
            sig = sigwaitinfo(&sigs, NULL);
        }

        if (sig < 0) {
            if (errno != EAGAIN && errno != EINTR)
                printf("[init] waiting for signals failed: %s\n", strerror(errno));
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
