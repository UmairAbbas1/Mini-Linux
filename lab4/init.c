#define _POSIX_C_SOURCE 200809L
/*
 * =========================================================================
 *  init.c - my PID 1 for BSAI24077 Linux                     bsai24077
 *  Lab 4 version (1.0): everything from Lab 3, plus loading kernel modules
 * =========================================================================
 *
 *  WHAT THIS PROGRAM IS
 *    The kernel mounts the disk /dev/vda as "/" (because of root=/dev/vda rw
 *    on the kernel command line) and then runs /sbin/init, which is this
 *    program. It is PID 1, the first process. Every other process is its
 *    child or grandchild. If PID 1 ever ends, the kernel panics with
 *    "Attempted to kill init!", so main() never returns.
 *
 *  WHAT IT DOES, IN ORDER (main() at the bottom follows this list)
 *     1. block the signals it will wait for           sigprocmask
 *     2. print who it is and the kernel version       getpid, uname
 *     3. mount /proc, /sys, /dev, /tmp, /run           mount_fs()
 *     4. set the host name to bsai24077               sethostname
 *     5. print the welcome line from /etc/os-release   welcome()
 *     6. count the boot in /var/lib/boot_count         boot_count()
 *     7. load the modules listed in /etc/modules       load_modules()
 *     8. read /etc/services.conf and start them        read_services(), start_service()
 *     9. start the shell on /dev/ttyS0                 start_shell()
 *    10. loop for ever: wait for one signal, then
 *          SIGCHLD                 -> reap(): collect dead children, plan restarts
 *          SIGUSR2 (poweroff)      -> shut_down("power off")
 *          SIGUSR1 (halt)          -> shut_down("halt")
 *          SIGTERM (reboot), SIGINT (Ctrl-Alt-Del) -> shut_down("reboot")
 *
 *  THE ONE BIG RULE OF THIS FILE
 *    PID 1 never uses signal handlers and never sleeps. It BLOCKS the
 *    signals, so they wait in a queue as "pending", and takes them one by
 *    one with sigwaitinfo() or sigtimedwait(). The checker rejects the words
 *    sleep, signal or sigaction followed by an opening bracket anywhere in
 *    this file, so never add those calls, not even inside a comment.
 *
 *  HOW TO CHANGE IT IN THE EVAL
 *    Every likely change is written right next to the code it touches, in
 *    a box that starts with "EVAL CHANGE". Press Ctrl+F and search: EVAL
 *    Every box was tested in QEMU. The steps are always the same:
 *      1. edit the file          2. make
 *      3. boot (quit QEMU: Ctrl-A then X; stop cleanly: poweroff):
 *         qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage
 *           -drive file=disk.img,format=raw,if=virtio -nographic -no-reboot
 *           -append "console=ttyS0 root=/dev/vda rw panic=-1 quiet"
 *      4. type the "Test:" command from the box
 *      5. undo afterwards: unzip the zip again (or: git checkout lab4/)
 *    New struct fields need no init: svc[] is a global, so it starts all 0.
 *
 *  BUILD FLAGS: gcc -std=c11 -Wall -Wextra -Werror -g -O0 -static
 *    -Werror: any warning stops the build (so an unused variable is an error)
 *    -static: the disk has no shared libraries, so init carries libc inside
 * =========================================================================
 */
#define _DEFAULT_SOURCE        /* turns on Linux extras: sethostname, RB_* constants, ... */
#include <errno.h>             /* errno, EEXIST, EAGAIN, EINTR, ESRCH */
#include <fcntl.h>             /* open, O_RDONLY, O_CREAT, O_APPEND, O_CLOEXEC */
#include <signal.h>            /* sigset_t, sigprocmask, sigwaitinfo, kill */
#include <stdio.h>             /* printf, fopen, fgets, fscanf */
#include <string.h>            /* strcmp, strtok, strerror, strcspn */
#include <time.h>              /* time, clock_gettime, struct timespec */
#include <unistd.h>            /* fork, execve, setsid, dup2, sync, sethostname */
#include <sys/ioctl.h>         /* ioctl, TIOCSCTTY (controlling terminal) */
#include <sys/mount.h>         /* mount, umount, MS_NOSUID, MS_RDONLY, ... */
#include <sys/reboot.h>        /* reboot, RB_POWER_OFF, RB_AUTOBOOT, ... */
#include <sys/stat.h>          /* mkdir */
#include <sys/syscall.h>       /* SYS_finit_module: number of the "load a module" system call */
#include <sys/utsname.h>       /* uname: kernel version */
#include <sys/wait.h>          /* waitpid, WNOHANG, WIFSIGNALED, WEXITSTATUS */

#define ROLL "bsai24077"       /* host name; also in the welcome lines */
#define MAX_SERVICES 16        /* at most 16 lines in services.conf */
#define MAX_ARGS 16            /* at most 15 words per command (+ NULL at the end) */

/*
 * One entry per line of /etc/services.conf, for example
 *     ticker:always:/usr/bin/ticker 2
 *     name  :policy:command
 */
struct service {
    char name[32];             /* "ticker"; also the log name /var/log/ticker.log */
    int always;                /* 1 = policy "always" (restart), 0 = "never" (run once) */
    char cmd[256];             /* the command line; strtok cuts it into words in place */
    char *argv[MAX_ARGS];      /* pointers into cmd: {"/usr/bin/ticker", "2", NULL} */
    pid_t pid;                 /* its PID while running, 0 when it is not running */
    const char *state;         /* "running", "stopped", "waiting" (restart due) or "failed" */
    int restarts;              /* restarts in the current 30 s window */
    time_t window;             /* when the current 30 s window began */
    time_t restart_at;         /* when the next restart is due (state "waiting") */
};
/*
 * ---- EVAL CHANGE E3: a new policy "on-failure" ---------------------------
 *  Meaning: restart only if it FAILED (exit status not 0, or killed).
 *  1. add a field here:            int on_failure;
 *  2. in read_services(): accept it and set it (see E3 there)
 *  3. in service_ended(): use it (see E3 there)
 *  Test: add to services.conf   bad:on-failure:/bin/false
 *                               ok:on-failure:/bin/echo hi
 *        -> "bad" is restarted until "giving up", "ok" just stops.
 * ---- EVAL CHANGE E4: a LAST column (last exit status) in /run/services ----
 *  1. add a field here:            int last;
 *  2. set it in service_ended(), print it in write_status() (see E4 there)
 * ---------------------------------------------------------------------------
 */

struct service svc[MAX_SERVICES];   /* the table of services */
int nsvc = 0;                        /* how many entries of svc[] are used */
sigset_t sigs;                       /* the signals PID 1 blocks and waits for */
pid_t shell_pid = -1;                /* PID of the current shell, to restart it */
int stopping = 0;                    /* 1 while shutting down: no more restarts */

/*
 * mount_fs: make the folder if it is missing, then mount a file system there.
 *   type  = the kernel's file system name ("proc", "sysfs", "tmpfs", ...)
 *   flags = MS_NOSUID: ignore set-user-ID programs there
 *           MS_NODEV:  device files there do not work
 *           MS_NOEXEC: programs there cannot be run
 *   mount(source, target, type, flags, data): for these virtual file
 *   systems there is no real source device, so the type is used as name.
 *   EEXIST ("already exists") from mkdir is fine, so it is not reported.
 */
void mount_fs(const char *type, const char *dir, unsigned long flags)
{
    if (mkdir(dir, 0755) < 0 && errno != EEXIST)
        printf("[init] mkdir %s failed: %s\n", dir, strerror(errno));
    if (mount(type, dir, type, flags, NULL) < 0)
        printf("[init] mount %s on %s failed: %s\n", type, dir, strerror(errno));
    else
        printf("[init] mounted %s on %s\n", type, dir);
}

/*
 * welcome: print PRETTY_NAME from /etc/os-release, without its quotes.
 *   line:  PRETTY_NAME="BSAI24077 Linux 1.0 (Lab 4)"
 *   name = line + 12   skips the 12 letters of PRETTY_NAME=
 *   strcspn(name, "\n") = position of the newline; '\0' there cuts it off.
 *   To change the name or version you only edit the file os-release
 *   (in this folder) and run make. No code change.
 */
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

/*
 * boot_count: read the number in /var/lib/boot_count (0 if the file is
 * missing), add 1, write it back and print it.
 *   It survives a reboot because "/" is the ext4 disk, not RAM.
 *   It starts at 1 again after "make", because make builds a NEW disk.img.
 *   Boot 2 without make in between -> "[init] boot number 2".
 */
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

/*
 * load_modules (Lab 4): load every module listed in /etc/modules.
 *   line format:   /lib/modules/rollinfo.ko greeting=salaam
 *                  path                     parameters (optional)
 *   strtok(line, " \t") = the path, strtok(NULL, "") = the rest (params).
 *
 *   finit_module(fd, params, flags) is the system call that loads a module
 *   from an OPEN FILE. glibc has no function for it, so we call it by its
 *   number: syscall(SYS_finit_module, ...). insmod does exactly the same.
 *   O_CLOEXEC: the fd is closed automatically if this process ever execs.
 *   No /etc/modules at all is fine: then there is nothing to load.
 *   Errors you may see:
 *     "No such file or directory" - wrong path in /etc/modules
 *     "File exists"               - the module is already loaded
 *     "Exec format error"         - built for another kernel (vermagic)
 *
 * ---- EVAL CHANGE E13: change what is loaded at boot (no code change) -----
 *  Edit the file "modules" in lab4/, then make and boot:
 *    other greeting:  /lib/modules/rollinfo.ko greeting=hi
 *    two parameters:  /lib/modules/rollinfo.ko greeting=hi start=100   (needs M8)
 *    same line twice: "[init] loading /lib/modules/rollinfo.ko failed: File exists"
 *                     (a module can be loaded only once)
 * ---------------------------------------------------------------------------
 */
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

/*
 * read_services: fill svc[] from /etc/services.conf.
 *   line:   ticker:always:/usr/bin/ticker 2
 *   strtok(line, ":")  -> "ticker"     (name)
 *   strtok(NULL, ":")  -> "always"     (policy)
 *   strtok(NULL, "")   -> "/usr/bin/ticker 2"   ("" = take all the rest)
 *   Then the command is cut on spaces into argv[], ending with NULL,
 *   because execve() wants exactly that.
 *   Lines starting with # and empty lines are skipped. A wrong line prints
 *   "[init] bad line in services.conf, skipped" and the rest still works.
 *   snprintf copies safely: it never writes past the end of the array.
 *
 * ---- EVAL CHANGE E2: add a new service (NO code change) -------------------
 *  Add one line to the file services.conf in this folder, make, boot:
 *      tick5:always:/usr/bin/ticker 5
 *  Test: "[init] 4 services in /etc/services.conf", and cat /run/services
 *  shows tick5 running. The command needs a FULL path (no PATH search):
 *  a wrong path gives "exited with status 127".
 *
 * ---- EVAL CHANGE E3 (part 2): accept the policy "on-failure" --------------
 *  Change the policy test in the if below to:
 *      (strcmp(policy, "always") != 0 && strcmp(policy, "never") != 0 &&
 *       strcmp(policy, "on-failure") != 0)) {
 *  and after the line  s->always = strcmp(policy, "always") == 0;  add:
 *      s->on_failure = strcmp(policy, "on-failure") == 0;
 * ---------------------------------------------------------------------------
 */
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

/*
 * write_status: write the table /run/services again (called after every
 * change). /run is tmpfs (RAM), so it is fresh at every boot.
 *   %-12s = text, left aligned, 12 wide;  %-6d = number, 6 wide.
 *   NAME         PID    STATE    RESTARTS
 *   ticker       23     running  0
 *
 * ---- EVAL CHANGE E4 (part 2): show the LAST exit status -------------------
 *  Replace the two fprintf lines with:
 *      fprintf(f, "%-12s %-6s %-8s %-8s %s\n", "NAME", "PID", "STATE", "RESTARTS", "LAST");
 *      for (int i = 0; i < nsvc; i++)
 *          fprintf(f, "%-12s %-6d %-8s %-8d %d\n", svc[i].name, svc[i].pid,
 *                  svc[i].state, svc[i].restarts, svc[i].last);
 *  Test: cat /run/services   ->  crasher ... failed 5 2   (2 = crasher's status)
 * ---------------------------------------------------------------------------
 */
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

/*
 * start_service: fork a child that becomes the service.
 *   In the CHILD (pid == 0):
 *     sigprocmask(SIG_UNBLOCK): the child got init's blocked mask through
 *         fork; a normal program needs normal signals (or SIGTERM would
 *         never stop it).
 *     setsid(): its own session, with NO terminal. So Ctrl-C in the shell,
 *         a hang-up or the shell's job control can never reach it.
 *     stdin  = /dev/null           (it reads nothing)
 *     stdout = stderr = /var/log/NAME.log, O_APPEND: add to the end, so
 *         the log keeps the output of every run, also after a reboot.
 *     dup2(a, 1) makes fd 1 (stdout) point to the same file as a.
 *     execve(): replace this child by the service program. It only
 *         returns on an error.
 *     Exit codes like a shell: 126 = cannot set it up (log not writable),
 *         127 = program not found. They appear as "exited with status 12x".
 *     _exit (not exit): leave at once, without running parent's cleanups.
 *   In the PARENT (init): remember the PID, state = running.
 */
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

/*
 * service_ended: called by reap() when a service's process has ended.
 *   status comes from waitpid():
 *     WIFSIGNALED(status) true -> it was killed; WTERMSIG = which signal
 *     otherwise it exited normally;  WEXITSTATUS = its exit code
 *   THE RESTART RULE (policy "always"):
 *     - restart it 1 second later: state "waiting", restart_at = now + 1.
 *       main() starts it when that time comes (no sleeping here!)
 *     - count restarts in a 30 second window. More than 30 s since the
 *       window began -> a new window, count from 0 again.
 *     - when it ends with 5 restarts already in this window: give up,
 *       state "failed". So 5 restarts = 6 runs in total.
 *   Policy "never", or we are shutting down: state "stopped", no restart.
 *   Why wait 1 s and give up at all? Restarting at once would loop very
 *   fast on a broken program (100% CPU, a full log). After 5 quick crashes
 *   it is clearly broken, so stop trying and show "failed".
 *
 * ---- EVAL CHANGE E3 (part 3): use the "on-failure" policy -----------------
 *  Replace   if (!s->always || stopping) {   with:
 *      int failed = WIFSIGNALED(status) || WEXITSTATUS(status) != 0;
 *      if ((!s->always && !(s->on_failure && failed)) || stopping) {
 *
 * ---- EVAL CHANGE E4 (part 3): remember the LAST exit status ---------------
 *  After  s->pid = 0;  add  (128 + signal number, like a shell does):
 *      s->last = WIFSIGNALED(status) ? 128 + WTERMSIG(status) : WEXITSTATUS(status);
 *
 * ---- EVAL CHANGE E5: give up after 3 restarts instead of 5 ----------------
 *  Change   s->restarts == 5   to   s->restarts == 3
 *  and the message text "failed 5 times" to "failed 3 times".
 *  Test: wait ~10 s, cat /run/services  ->  crasher  0  failed  3
 *
 * ---- EVAL CHANGE E6: restart after 2 seconds instead of 1 -----------------
 *  Change   now + 1   to   now + 2
 *  BACK-OFF (wait 1, 2, 4, 8, 16 s: twice as long every time) instead:
 *  replace the last 3 lines of this function with:
 *      s->state = "waiting";
 *      s->restart_at = now + (1 << s->restarts);
 *      s->restarts++;
 *      printf("[init] %s restarts in %ld s\n", s->name, (long)(s->restart_at - now));
 *  (1 << k is 2 to the power k.) Test: the boot shows
 *  "crasher restarts in 1 s", "... 2 s", "... 4 s", "... 8 s", "... 16 s".
 *
 * ---- EVAL CHANGE E7: a 60 second window instead of 30 ---------------------
 *  Change   now - s->window > 30   to   > 60, and "in 30 s" in the message.
 * ---------------------------------------------------------------------------
 */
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

/*
 * start_shell: fork a child that becomes the BusyBox shell on the serial
 * port ttyS0 (QEMU's -nographic connects ttyS0 to your terminal).
 *   argv[0] = "-sh": the "-" means "login shell" (it reads its profile).
 *   envp: the shell's environment. PS1 is the prompt: \h = host name,
 *         \w = current folder -> "bsai24077:/# ". In a C string a single
 *         backslash must be written as two.
 *   JOB CONTROL (Ctrl-C, &, jobs, kill %1) needs a CONTROLLING TERMINAL:
 *     setsid()                 a new session without a terminal
 *     open("/dev/ttyS0")       the real serial port
 *     ioctl(fd, TIOCSCTTY, 1)  make it this session's controlling terminal
 *     dup2(fd, 0, 1, 2)        stdin, stdout, stderr = the terminal
 *   Why not /dev/console? It can never be a controlling terminal, and the
 *   shell would say "can't access tty; job control turned off".
 *   When the shell exits, reap() sees shell_pid and starts a new one.
 *
 * ---- EVAL CHANGE E9: give the shell one more environment variable --------
 *  In envp[] below, before NULL, add:   "USER=root",
 *  Test: echo $USER   ->  root
 * ---------------------------------------------------------------------------
 */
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

/*
 * reap: collect EVERY child that has ended (called on SIGCHLD).
 *   waitpid(-1, &status, WNOHANG):
 *     -1      = any child
 *     WNOHANG = do not wait: return 0 at once if no child has ended yet
 *     returns the PID of an ended child, 0 (none ended yet) or -1 (no
 *     children at all). So the while loop collects all of them.
 *   Why a loop? Signals are not counted: if 3 children end together, only
 *   ONE SIGCHLD may arrive. Each call must collect all of them.
 *   Why reap at all? An ended child stays a ZOMBIE (state Z in ps) until
 *   its parent calls wait. ORPHANS (children whose parent died first) are
 *   given to PID 1, so PID 1 must reap them, or zombies pile up for ever.
 *   Then: the shell -> start a new shell; a service -> service_ended();
 *   anything else (an orphan) -> "[init] reaped PID n".
 *
 * ---- EVAL CHANGE E10: print how the orphan ended --------------------------
 *  Replace   printf("[init] reaped PID %d\n", pid);   with:
 *      if (WIFSIGNALED(status))
 *          printf("[init] reaped PID %d (killed by signal %d)\n", pid, WTERMSIG(status));
 *      else
 *          printf("[init] reaped PID %d (status %d)\n", pid, WEXITSTATUS(status));
 *  Test: sh -c 'sh -c "exit 5" & exit'   ->  [init] reaped PID 23 (status 5)
 *
 * ---- EVAL CHANGE E12 (part 1): count the orphans --------------------------
 *  Add a global next to shell_pid:      int orphans = 0;
 *  and in the last else below, add:     orphans++;
 *  (part 2 is in shut_down)
 * ---------------------------------------------------------------------------
 */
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

/*
 * shut_down: stop everything cleanly, then power off / halt / reboot.
 *   1. stopping = 1, so ended services are NOT restarted any more.
 *   2. kill(-1, SIGTERM): -1 = every process except PID 1 itself. SIGTERM
 *      asks politely, so programs can finish (ticker prints "stopping").
 *      ESRCH = "no such process" = nothing left: not an error.
 *   3. reap for up to 2 seconds. sigtimedwait() sleeps until a SIGCHLD
 *      arrives or the time left runs out (no busy waiting).
 *      CLOCK_MONOTONIC: a clock that never jumps (date changes don't
 *      matter). left = end - now, borrowing 1 s when nanoseconds go below 0.
 *      waitpid returns -1 when no child is left: stop waiting early.
 *   4. kill(-1, SIGKILL): force what is left. SIGKILL cannot be caught or
 *      ignored (the interactive shell ignores SIGTERM, so it dies here).
 *   5. sync(): write all cached data to the disk.
 *   6. unmount /tmp and /run (RAM, nothing to keep).
 *   7. remount "/" READ-ONLY: everything is written and the ext4 disk is
 *      marked clean. Without it the next boot must repair the disk and the
 *      last changes (boot_count, logs) may be lost; e2fsck reports errors.
 *   8. reboot(how): RB_POWER_OFF / RB_HALT_SYSTEM / RB_AUTOBOOT. In QEMU with
 *      -no-reboot even a reboot ends QEMU.
 *   If reboot() fails we are still alive: start a shell again.
 *
 * ---- EVAL CHANGE E11: wait 5 seconds instead of 2 -------------------------
 *  Change   end.tv_sec += 2;   to   end.tv_sec += 5;
 *
 * ---- EVAL CHANGE E12 (part 2): print uptime and orphans at shutdown -------
 *  Add at the top of the file:   #include <sys/sysinfo.h>
 *  Add as the FIRST lines of this function:
 *      struct sysinfo si;
 *      if (sysinfo(&si) == 0)
 *          printf("[init] up for %ld s, reaped %d orphans\n", si.uptime, orphans);
 *  Test: poweroff  ->  [init] up for 11 s, reaped 2 orphans
 *
 * ---- EVAL CHANGE E14: unload my module at power off -----------------------
 *  Before   sync();   add  (SYS_delete_module = what rmmod uses):
 *      if (syscall(SYS_delete_module, "rollinfo", O_NONBLOCK) < 0)
 *          printf("[init] unloading rollinfo failed: %s\n", strerror(errno));
 *      else
 *          printf("[init] unloaded module rollinfo\n");
 *  Test: poweroff  ->  [init] unloaded module rollinfo
 * ---------------------------------------------------------------------------
 */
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

/*
 * main: the boot steps from the top of the file, then the endless loop.
 *   setvbuf(stdout, NULL, _IONBF, 0): no buffering, every printf appears
 *   at once (important for a log and if we crash).
 *
 *   Why block the signals BEFORE the first fork? A child could end, or
 *   someone could type poweroff, right after fork(). The kernel ignores
 *   every signal PID 1 does not handle, so it would be LOST (a zombie
 *   stays, or poweroff does nothing). Blocked signals instead wait as
 *   "pending" until sigwaitinfo() takes them.
 *   BusyBox sends: poweroff -> SIGUSR2, halt -> SIGUSR1, reboot -> SIGTERM.
 *   reboot(RB_DISABLE_CAD): Ctrl-Alt-Del does not reboot at once; the
 *   kernel sends SIGINT to PID 1 instead, and we reboot cleanly.
 *
 * ---- EVAL CHANGE E1: mount one more file system ---------------------------
 *  After the /run line, add:
 *      mount_fs("devpts", "/dev/pts", MS_NOSUID | MS_NOEXEC);
 *  It must come AFTER /dev is mounted (the folder is inside /dev).
 *  Test: mount | grep pts   ->  devpts on /dev/pts type devpts (...)
 *
 * ---- EVAL CHANGE E8: handle a new signal, SIGHUP --------------------------
 *  1. block it too, after the SIGINT line:     sigaddset(&sigs, SIGHUP);
 *     (forget this and PID 1 simply never sees SIGHUP)
 *  2. in the loop below, before   } else if (sig == SIGUSR2) {   add:
 *        } else if (sig == SIGHUP) {
 *            for (int i = 0; i < nsvc; i++) {
 *                printf("[init] %s is %s\n", svc[i].name, svc[i].state);
 *                if (strcmp(svc[i].state, "failed") == 0) {
 *                    svc[i].restarts = 0;
 *                    svc[i].window = time(NULL);
 *                    start_service(&svc[i]);
 *                }
 *            }
 *            write_status();
 *     (only printing? keep just the printf line in the loop)
 *  Test: wait until crasher is failed, then  kill -HUP 1  ->
 *        "[init] crasher is failed", and crasher is started again.
 * ---------------------------------------------------------------------------
 */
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

    /* proc = process info (ps), sysfs = devices, devtmpfs = /dev/ttyS0 etc.
       made by the kernel, tmpfs = file systems in RAM */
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

    /*
     * The main loop. NO busy waiting: each turn
     *   1. starts the "waiting" services whose restart time has come, and
     *      finds "next" = the earliest restart still in the future;
     *   2. sleeps in the kernel until a signal arrives:
     *        a restart is pending -> sigtimedwait() with timeout next - now
     *        nothing pending      -> sigwaitinfo(), no timeout at all
     *      A timeout returns -1 with errno EAGAIN: not an error, just loop
     *      again so step 1 starts the service. EINTR is harmless too.
     */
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
