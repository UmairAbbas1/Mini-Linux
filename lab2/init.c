#define _POSIX_C_SOURCE 200809L
/*
 * =========================================================================
 *  init.c - my PID 1 for BSAI24077 Linux 0.2 (Lab 2)          bsai24077
 * =========================================================================
 *
 *  WHAT THIS PROGRAM IS
 *    The kernel unpacks initramfs.cpio (my rootfs/ folder: BusyBox + this
 *    init) into RAM and runs /init = this program, as PID 1. If PID 1 ever
 *    ends, the kernel panics ("Attempted to kill init!"): main() never
 *    returns. BusyBox gives the ~400 commands (ls, ps, mount, sh, ...).
 *
 *  WHAT IT DOES, IN ORDER (main() at the bottom)
 *    1. block the signals it will wait for           sigprocmask
 *    2. print who it is and the kernel version
 *    3. mount /proc, /sys, /dev, /tmp, /run           mount_fs()
 *    4. host name bsai24077, welcome line             sethostname, welcome()
 *    5. start the shell on /dev/ttyS0                 start_shell()
 *    6. loop for ever, waiting for one signal at a time:
 *         SIGCHLD -> reap()        SIGUSR2 (poweroff) -> power off
 *         SIGUSR1 (halt) -> halt   SIGTERM (reboot), SIGINT (Ctrl-Alt-Del) -> reboot
 *
 *  THE ONE BIG RULE: no signal handlers, no sleeping in PID 1. Signals are
 *  BLOCKED (they wait as "pending") and taken one by one by sigwaitinfo().
 *  The checker rejects sleep, signal or sigaction followed by an opening
 *  bracket in this file, even inside a comment.
 *
 *  HOW TO CHANGE IT IN THE EVAL: Ctrl+F "EVAL" (E1, E8 ... E12, all tested)
 *    1. edit     2. make     3. boot (quit QEMU: Ctrl-A then X):
 *       qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage
 *         -initrd initramfs.cpio -nographic -no-reboot
 *         -append "console=ttyS0 panic=-1 quiet"
 *    4. type the "Test:" command     5. undo: cd ~/minilinux && git checkout lab2/
 * =========================================================================
 */
#define _DEFAULT_SOURCE        /* Linux extras: sethostname, RB_* constants */
#include <errno.h>             /* errno, EEXIST, EINTR, ESRCH */
#include <fcntl.h>             /* open, O_RDWR */
#include <signal.h>            /* sigset_t, sigprocmask, sigwaitinfo, kill */
#include <stdio.h>             /* printf, fopen, fgets */
#include <string.h>            /* strncmp, strcspn, strerror */
#include <time.h>              /* clock_gettime, struct timespec */
#include <unistd.h>            /* fork, execve, setsid, dup2, sync */
#include <sys/ioctl.h>         /* ioctl, TIOCSCTTY */
#include <sys/mount.h>         /* mount, umount, MS_* flags */
#include <sys/reboot.h>        /* reboot, RB_* */
#include <sys/stat.h>          /* mkdir */
#include <sys/utsname.h>       /* uname */
#include <sys/wait.h>          /* waitpid, WNOHANG */

#define ROLL "bsai24077"

sigset_t sigs;                 /* the signals PID 1 blocks and waits for */
pid_t shell_pid = -1;          /* the current shell, so we can restart it */

/*
 * mount_fs: make the folder if needed, then mount the file system there.
 *   MS_NOSUID: ignore set-user-ID programs   MS_NODEV: no device files
 *   MS_NOEXEC: no programs can run from there. (Safer.)
 *   EEXIST from mkdir ("already there") is fine.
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
 * welcome: print PRETTY_NAME from /etc/os-release without the quotes.
 *   line + 12 skips "PRETTY_NAME=". To change the name: edit the file
 *   os-release in this folder and make. No code change.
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
 * start_shell: fork a child that becomes BusyBox's shell on ttyS0.
 *   sigprocmask(SIG_UNBLOCK): the child inherited init's blocked signals;
 *       the shell needs normal signals (Ctrl-C must work).
 *   JOB CONTROL needs a CONTROLLING TERMINAL:
 *       setsid()                 new session, no terminal yet
 *       open("/dev/ttyS0")       the serial port (QEMU shows it to us)
 *       ioctl(fd, TIOCSCTTY, 1)  it becomes the controlling terminal
 *       dup2 to 0, 1, 2          stdin, stdout, stderr
 *   /dev/console can NOT be a controlling terminal: the shell would say
 *   "can't access tty; job control turned off".
 *   "-sh": the leading "-" = login shell. PS1 "\h:\w# " -> "bsai24077:/# "
 *   (\h host name, \w folder; in C a backslash is written twice).
 *   execve only returns on an error -> _exit(127) "not found".
 *
 * ---- EVAL CHANGE E9: one more environment variable ------------------------
 *  In envp[] before NULL add:   "USER=root",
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
 * reap: collect EVERY ended child (called on SIGCHLD).
 *   waitpid(-1, NULL, WNOHANG): -1 = any child, WNOHANG = don't wait.
 *   Returns a PID (one ended), 0 (none ended yet) or -1 (no children).
 *   The LOOP matters: if 3 children end together, maybe only ONE SIGCHLD
 *   arrives (signals are not counted).
 *   An ended child is a ZOMBIE (Z in ps) until its parent waits for it.
 *   ORPHANS (parent died first) are given to PID 1, so PID 1 must reap
 *   them. Test: sh -c 'sleep 1 & echo orphan is $!; exit'
 *               -> a second later "[init] reaped PID 24" (the same PID)
 *
 * ---- EVAL CHANGE E10: print how the process ended -------------------------
 *  1. add under  pid_t pid;  :          int status;
 *  2. change NULL to &status:           waitpid(-1, &status, WNOHANG)
 *  3. replace the "reaped PID" printf with:
 *      if (WIFSIGNALED(status))
 *          printf("[init] reaped PID %d (killed by signal %d)\n", pid, WTERMSIG(status));
 *      else
 *          printf("[init] reaped PID %d (status %d)\n", pid, WEXITSTATUS(status));
 *  Test: sh -c 'sh -c "exit 5" & exit'   ->  [init] reaped PID 23 (status 5)
 *
 * ---- EVAL CHANGE E12 (part 1): count the orphans --------------------------
 *  Add a global under shell_pid:    int orphans = 0;
 *  In the else below add:           orphans++;
 *  (part 2 is in shut_down)
 * ---------------------------------------------------------------------------
 */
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

/*
 * shut_down: stop everything cleanly, then power off / halt / reboot.
 *   1. kill(-1, SIGTERM): -1 = every process except PID 1. Polite: they
 *      may finish. (ESRCH = nothing left, not an error.)
 *   2. reap for up to 2 seconds. sigtimedwait() sleeps until SIGCHLD or the
 *      time left ends. CLOCK_MONOTONIC never jumps. left = end - now
 *      (borrow 1 s when nanoseconds go below 0). waitpid -1 = no children
 *      left -> stop waiting early.
 *   3. kill(-1, SIGKILL): force the rest (cannot be caught; the shell
 *      ignores SIGTERM, so it ends here). Its "Terminated" line is the
 *      poweroff program itself being killed by step 1.
 *   4. sync() writes cached data; unmount /tmp and /run; reboot(how).
 *   If reboot() fails, we are still alive: start a shell again.
 *
 * ---- EVAL CHANGE E11: wait 5 seconds instead of 2 -------------------------
 *  end.tv_sec += 2;   ->   end.tv_sec += 5;
 *
 * ---- EVAL CHANGE E12 (part 2): uptime and orphans at shutdown -------------
 *  Add at the top:   #include <sys/sysinfo.h>
 *  First lines of this function:
 *      struct sysinfo si;
 *      if (sysinfo(&si) == 0)
 *          printf("[init] up for %ld s, reaped %d orphans\n", si.uptime, orphans);
 *  Test: poweroff  ->  [init] up for 11 s, reaped 2 orphans
 * ---------------------------------------------------------------------------
 */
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

/*
 * main
 *   setvbuf(_IONBF): no output buffering, every line appears at once.
 *   WHY BLOCK BEFORE THE FIRST FORK? The shell could exit, or poweroff
 *   could be typed, right after fork(). The kernel IGNORES any signal that
 *   PID 1 does not handle, so it would be lost (a zombie stays, poweroff
 *   does nothing). Blocked, it waits as pending until sigwaitinfo().
 *   BusyBox: poweroff -> SIGUSR2, halt -> SIGUSR1, reboot -> SIGTERM.
 *   reboot(RB_DISABLE_CAD): Ctrl-Alt-Del now sends SIGINT to PID 1 instead
 *   of rebooting at once.
 *
 * ---- EVAL CHANGE E1: mount one more file system ---------------------------
 *  After the /run line:
 *      mount_fs("devpts", "/dev/pts", MS_NOSUID | MS_NOEXEC);
 *  (after /dev, because /dev/pts is inside it)
 *  Test: mount | grep pts
 *
 * ---- EVAL CHANGE E8: handle a new signal, SIGHUP --------------------------
 *  1. after the SIGINT line:    sigaddset(&sigs, SIGHUP);
 *     (without it, PID 1 never sees SIGHUP: the kernel drops it)
 *  2. in the loop, before  } else if (sig == SIGUSR2) {  add:
 *        } else if (sig == SIGHUP) {
 *            printf("[init] got SIGHUP, shell is PID %d\n", shell_pid);
 *  Test: kill -HUP 1   ->  [init] got SIGHUP, shell is PID 19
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

    /* proc = processes (ps reads it), sysfs = devices, devtmpfs = the
       kernel makes the device files (/dev/ttyS0 must exist before the
       shell starts!), tmpfs = a file system in RAM */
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

    /*
     * Wait for ever. sigwaitinfo() sleeps in the kernel (0% CPU) until one
     * of the blocked signals arrives, and returns its number. All the work
     * then happens here, in normal code, never inside a handler.
     */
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
