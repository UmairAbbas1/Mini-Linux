# Mini-Linux

My own small Linux distribution, built from the official kernel source and booted in QEMU.

**Operating Systems, Fall 2026** · Umair Abbas (bsai24077)

```
QEMU (the computer)  ->  my kernel  ->  my /init (PID 1)  ->  the programs /init starts
```

Every distribution (Ubuntu, Fedora, Arch) is this same chain on a bigger scale. This project
builds the smallest version of it, one layer per lab.

## Eval preparation

In the eval the TA asks for a change to one of the labs. **Every likely change is
already written inside the code, next to the line it touches, in a box that starts
with `EVAL CHANGE`** (search `EVAL` in any file). All of them were tested in QEMU.

### In the eval room: always the same 5 steps

1. Open the file and press **Ctrl+F**, then search `EVAL` (or the tag, e.g. `E5`).
2. Make the change the box shows. Copy the code exactly.
3. `make` in that lab's folder. If you get an error, see [When something breaks](#when-something-breaks).
4. Boot. The QEMU command is in the header comment of every `init.c`.
   (Lab 4 can also boot with `bash build.sh ~/minilinux/downloads` then `bash run.sh`.)
5. Type the `Test:` command from the box and show the TA the output.

Undo afterwards: unzip the lab's zip again (keep the zip!), or, inside the git repo,
`cd ~/minilinux && git checkout lab4/` (or `lab1/`, `lab2/`, `lab3/`).
Quit QEMU: **Ctrl-A, then X**. To stop cleanly, type `poweroff`, which keeps the disk clean.

### Where each change is

#### Lab 1: `lab1/init.c` (my minish shell)
| The TA asks for... | Tag | Test |
|---|---|---|
| a new command (pid, uptime) | L1 | `pid` → `PID 1, parent 0` |
| a prompt with my roll number | L2 | the prompt shows `bsai24077>` |
| a command counter | L3 | `count` |
| `cat FILE` | L4 | `mountproc`, then `cat /proc/version` |
| `ls DIR` | L5 | `ls /` |
| `mkdir DIR`, `kill PID` | L6 | `kill 1234` → `No such process` |
| run in the background with `&` | L7 | `run /bin/hello a &` |
| `die N` with any exit code | L8 | `die 5` → `exitcode=0x00000500` |
| mount /proc | L9 | `mountproc` |
| a new program in the initramfs | `lab1/Makefile` | `run /bin/NAME` |

#### Lab 2: `lab2/init.c` (BusyBox, PID 1 waiting for signals)
| The TA asks for... | Tag | Test |
|---|---|---|
| one more mount (devpts) | E1 | `mount \| grep pts` |
| handle a new signal (SIGHUP) | E8 | `kill -HUP 1` |
| a new environment variable for the shell | E9 | `echo $USER` |
| print how an orphan ended | E10 | `sh -c 'sh -c "exit 5" & exit'` → `(status 5)` |
| wait 5 s instead of 2 at shutdown | E11 | `poweroff` |
| print uptime and orphan count at shutdown | E12 | `poweroff` → `up for 11 s, reaped 2 orphans` |
| put a new file in the system (/etc/motd) | `lab2/Makefile` | `cat /etc/motd` |

#### Lab 3: `lab3/init.c`, `ticker.c`, `services.conf` (disk and services)
| The TA asks for... | Tag | Test |
|---|---|---|
| a new service (**no code**) | E2 | `cat /run/services` |
| a new policy `on-failure` | E3 (3 parts) | `bad:on-failure:/bin/false` is restarted, `/bin/echo` is not |
| a LAST exit-status column | E4 (3 parts) | `cat /run/services` |
| give up after 3 instead of 5 | E5 | `crasher 0 failed 3` |
| restart after 2 s, or back-off 1, 2, 4, 8, 16 s | E6 | `crasher restarts in 4 s` |
| a 60 s window | E7 | change the message text too |
| SIGHUP prints the states and restarts failed services | E8 | `kill -HUP 1` |
| E1, E9 to E12 from Lab 2 | same tags | same tests |
| ticker stops on Ctrl-C (SIGINT) too | T1 (`ticker.c`) | `./ticker 1` on the laptop, then Ctrl-C |
| ticker stops by itself after N ticks | T2 (`ticker.c`) | `./ticker 1 2` |
| a bigger disk, a new program, a new /etc file | `lab3/Makefile` | `df -h /` |

#### Lab 4: `lab4/rollinfo.c`, `init.c`, `Makefile`, `build.sh`, `run.sh`
| The TA asks for... | Tag | Test (inside QEMU) |
|---|---|---|
| one more line in /proc (HZ) | M1 | `cat /proc/bsai24077` → `HZ: 250` |
| the time in milliseconds | M2 | `loaded for: 1228 ms` |
| show WHO reads the file | M3 | `reader: cat (PID 27)` |
| a kernel log line on every read | M4 | `dmesg \| grep 'read by'` |
| writing a number sets the counter | M5 | `echo 7 > /proc/bsai24077` → `reads: 8` |
| count the writes | M6 | `writes: 1` |
| remember a message | M7 | `echo 'msg salam' > /proc/bsai24077` |
| a second module parameter | M8 | `insmod ... start=100` → `reads: 101` |
| change the greeting while loaded | M9 | `echo hi > /sys/module/rollinfo/parameters/greeting` |
| a read-only /proc file | M10 | `echo reset > ...` → `Input/output error` |
| use kmalloc / kfree | M11 | `note: bsai24077 says salaam` |
| another greeting at boot / load twice | E13 (`init.c`, file `modules`) | `File exists` |
| unload the module at power off | E14 (`init.c`) | `[init] unloaded module rollinfo` |
| a new program / /etc file / bigger disk | `lab4/Makefile` | `hello x; echo $?` → 7 |
| build.sh checks the archives | B1 (`build.sh`) | `bash build.sh /tmp` → `missing ...` |
| build.sh shows the time per step | B2 (`build.sh`) | `kernel took 106 s` |
| more RAM / extra QEMU options | `run.sh` | `bash run.sh -snapshot` |
| everything from Lab 3 | E1 to E12, T1, T2 | as above |

Useful commands inside QEMU: `rmmod rollinfo`, `insmod /lib/modules/rollinfo.ko greeting=hi`,
`lsmod`, `dmesg | grep rollinfo`, `cat /run/services`, `tail /var/log/ticker.log`,
`ps -o pid,ppid,stat,comm`, `kill -9 $(pidof ticker)`.
On the laptop: `modinfo lab4/rollinfo.ko`, `e2fsck -fn lab3/disk.img`.

### The concept questions, short answers

**Lab 1**
- *What is PID 1?* The first process. The kernel starts it, and every other process comes from it.
  If it ends, the kernel panics: "Attempted to kill init!".
- *Why `-static`?* The initramfs has no shared libraries. A dynamic init fails with error -2 because the loader is missing.
- *What does fork / exec / wait do?* fork copies the process (it returns 0 in the child). exec replaces
  the child with a program. wait lets the parent sleep until the child ends and get its exit code.
- *Why `exitcode=0x00000300` for `die`?* It is the raw wait status: the exit code is stored in the
  second byte (3 << 8).
- *Search order with no init?* /sbin/init, /etc/init, /bin/init, /bin/sh. Then "No working init found".

**Lab 2**
- *Why block signals before the first fork?* The kernel ignores signals that PID 1 doesn't handle.
  A SIGCHLD or SIGUSR2 arriving right after fork would be lost. Blocked signals wait as pending.
- *Why `sigwaitinfo` and not a handler?* A handler can interrupt anywhere and may only do tiny things.
  With sigwaitinfo, the signal is just a return value, handled in normal code, and none are lost.
- *What are zombies and orphans?* A zombie is an ended child that nobody has waited for (Z in ps).
  An orphan is a process whose parent died first; it is given to PID 1, which must reap it.
- *Why loop `waitpid(-1, .., WNOHANG)`?* Signals are not counted: 3 children may end and only 1 SIGCHLD arrives.
- *Why `/dev/ttyS0` and not `/dev/console`?* Job control needs a controlling terminal
  (setsid + TIOCSCTTY), and /dev/console can't be one.
- *Why SIGTERM, then SIGKILL?* SIGTERM asks politely, so programs can clean up. SIGKILL can't be
  ignored, so it ends the rest (including the shell).
- *Which signals does BusyBox send?* poweroff sends SIGUSR2, halt sends SIGUSR1, reboot sends SIGTERM,
  and Ctrl-Alt-Del sends SIGINT (because of RB_DISABLE_CAD).

**Lab 3**
- *Why `setsid()` for a service?* Its own session with no terminal, so Ctrl-C and the shell can't touch it.
- *Why restart after 1 s and give up after 5?* No fast crash loop (CPU, full logs). After 5 quick
  crashes it is clearly broken, so it is marked failed.
- *No busy waiting: how?* `sigtimedwait()` sleeps until a signal or the next restart time.
  The EAGAIN it returns on timeout is not an error.
- *Why remount / read-only before power off?* So everything is written and the disk is marked clean.
  Otherwise the next boot must repair it and changes may be lost.
- *Why 126 / 127?* Shell conventions: 126 = can't run (log not writable), 127 = not found.
- *Why `fflush` in ticker?* Output to a file is fully buffered; without fflush the log stays empty.
- *Why `volatile sig_atomic_t`?* It is written in one step, and volatile makes the loop re-read it.

**Lab 4**
- *Why no printf or malloc in a module?* They are the C library (user space). The kernel has
  pr_info and kmalloc / kfree.
- *Why `atomic_t`?* count++ is load, add, store. Two CPUs at once can lose an increase;
  atomic_inc_return is one unbreakable step.
- *Why is another kernel's .ko refused?* Its vermagic (6.18.62-bsai24077 mod_unload) must match
  exactly, or loading it could crash the kernel: "invalid module format".
- *Why `copy_from_user`?* The pointer comes from a user program. It could be wrong, or point into
  the kernel. copy_from_user checks it (-EFAULT if bad).
- *What if `proc_remove` were missing?* The file would stay after the code is gone. The next read
  would jump into freed memory and crash the kernel.
- *What are jiffies and HZ?* jiffies is timer ticks since boot; HZ is ticks per second (250).
- *Why the full `make` for the kernel?* Only the full build writes Module.symvers, which modules need.
- *Why `set -euo pipefail` in build.sh?* Stop at the first error, treat unset variables as errors,
  and make a pipe fail if any part fails.
- *What happens from QEMU start to the prompt?* See Q4 in `lab4/answers.txt` (13 steps).

### When something breaks

| You see | Fix |
|---|---|
| `error: unused variable` or `defined but not used` | `-Werror`: delete it or use it (M10: delete the write function too) |
| `implicit declaration of function` | a missing `#include` (each box says which one) |
| `'xyz' undeclared` | the new global or field wasn't added (E3, E4, E12 have several parts) |
| the change does nothing | forgot `make`, or booted the old disk/initramfs |
| `kill -HUP 1` does nothing | forgot `sigaddset(&sigs, SIGHUP)` (E8, step 1) |
| `invalid module format` | the module was built for another kernel: `make` again, boot `../linux-6.18.62` |
| `exited with status 127` | wrong path in services.conf (full path needed) |
| a panic, or QEMU hangs | Ctrl-A X, undo the change (unzip again or `git checkout labN/`), `make`, boot again |
| a lab checker fails after your change | never add `sleep(`, `signal(`, `sigaction(` to init.c or `printf(` to rollinfo.c |

## Labs

| Lab | What it adds | Status |
|-----|--------------|--------|
| 1 | Kernel from `tinyconfig`, my first program `/init` (PID 1) in C, initramfs | Done |
| 2 | BusyBox userland, a real PID 1: mounts, host name, shell with job control, reaping, clean shutdown | Done |
| 3 | Boot from an ext4 disk, init as a service manager (start, log, restart, give up) | Done |
| 4 | My own kernel module (`/proc/bsai24077`), and one script that rebuilds everything | Done |

## Lab 1 at a glance

- **Kernel**: Linux 6.18.62, `make tinyconfig` plus 16 options, version `6.18.62-bsai24077`.
  Builds in about 1 minute on 12 cores; `bzImage` is 1.37 MB.
- **`/init`** (`lab1/init.c`): runs as PID 1, prints who it is, then a small shell `minish>`
  with `help`, `info`, `echo`, `run`, `poweroff`, `reboot` and `die`.
  `run` uses `fork()` + `execv()` + `waitpid()`. PID 1 never exits, and it also collects
  orphaned children so they don't stay zombies.
- **`/bin/hello`** (`lab1/hello.c`): prints its PID, parent and arguments, returns 7.
- **initramfs**: `lab1/initramfs.list` is packed by the kernel's `gen_init_cpio`
  (no root needed, even for the `/dev/console` device file).

## Lab 2 at a glance

- **Kernel**: Lab 1 + `SHMEM TMPFS MULTIUSER EPOLL SIGNALFD TIMERFD EVENTFD POSIX_TIMERS FILE_LOCKING UNIX98_PTYS`.
- **BusyBox 1.38.0**: one static program with 407 commands (`tc` switched off).
- **Root file system** (`lab2/Makefile`): BusyBox installed into `rootfs/`, my `init`,
  `etc/os-release` (`BSAI24077 Linux 0.2 (Lab 2)`), packed with `cpio`.
- **`/init`** (`lab2/init.c`), a real PID 1:
  - mounts `/proc`, `/sys`, `/dev`, `/tmp`, `/run` and sets the host name;
  - blocks `SIGCHLD SIGTERM SIGUSR1 SIGUSR2 SIGINT` before the first `fork()` and waits
    for them with `sigwaitinfo()` (no signal handlers, no busy waiting);
  - keeps a shell on `/dev/ttyS0` with job control, and starts a new one when it exits;
  - reaps every child, including orphans;
  - shuts down cleanly on BusyBox's `poweroff` (SIGUSR2), `reboot` (SIGTERM),
    `halt` (SIGUSR1) and Ctrl-Alt-Del (SIGINT).

```
cd ~/minilinux/lab2
make
qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage \
    -initrd initramfs.cpio -nographic -no-reboot -append "console=ttyS0 panic=-1 quiet"
```

```
[init] hostname is bsai24077
[init] welcome to BSAI24077 Linux 0.2 (Lab 2)
[init] started shell, PID 18
bsai24077:/# sh -c 'sleep 1 & echo orphan is $!; exit'
orphan is 24
bsai24077:/# [init] reaped PID 24
bsai24077:/# poweroff
[init] power off: stopping all processes
[init] power off now
reboot: Power down
```

## Lab 3 at a glance

- **Kernel**: Lab 2 + `BLOCK VIRTIO_MENU VIRTIO VIRTIO_PCI VIRTIO_BLK EXT4_FS` (the disk is `/dev/vda`).
- **Disk**: `make` builds `rootfs/` and packs it into a 64 MB ext4 image with
  `mkfs.ext4 -d rootfs disk.img` (no root needed). Files now survive a reboot.
- **`/sbin/init`** (`lab3/init.c`), everything from Lab 2 plus:
  - a boot counter in `/var/lib/boot_count`;
  - reads `/etc/services.conf` (`name:policy:command`) and starts each service in its
    own session, with output in `/var/log/<name>.log`;
  - restarts `always` services 1 s after they end, and gives up after 5 restarts in 30 s;
  - waits with `sigtimedwait()` until the next restart (no busy waiting);
  - keeps `/run/services` up to date (NAME, PID, STATE, RESTARTS);
  - remounts `/` read-only before `reboot()`, so `e2fsck` finds the disk clean.
- **Services**: `ticker` (prints a tick every N seconds, stops cleanly on SIGTERM),
  `crasher` (always fails), and a one-shot `echo`.

```
cd ~/minilinux/lab3
make
qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage \
    -drive file=disk.img,format=raw,if=virtio -nographic -no-reboot \
    -append "console=ttyS0 root=/dev/vda rw panic=-1 quiet"
```

```
[init] boot number 1
[init] 3 services in /etc/services.conf
[init] started service ticker, PID 23
bsai24077:/# kill -9 $(pidof ticker)
[init] service ticker (PID 23) killed by signal 9
[init] started service ticker, PID 35
[init] service crasher failed 5 times in 30 s, giving up
bsai24077:/# cat /run/services
NAME         PID    STATE    RESTARTS
ticker       35     running  1
hello        0      stopped  0
crasher      0      failed   5
```

## Lab 4 at a glance

- **Kernel**: Lab 3 + `MODULES MODULE_UNLOAD`, built with the full `make` (which also
  writes `Module.symvers`).
- **`rollinfo.ko`** (`lab4/rollinfo.c`), my kernel module: it adds `/proc/bsai24077`.
  Reading it shows the roll number, the `greeting` parameter, a read counter (an
  `atomic_t`) and how long it has been loaded; writing `reset` sets the counter to 0.
- **`/sbin/init`** loads the modules listed in `/etc/modules` with `finit_module()`.
- **`build.sh`** rebuilds the whole distribution from the two archives into
  `release/` (about 7.5 minutes), and **`run.sh`** boots it.
  See [lab4/README.md](lab4/README.md) for every file and the boot step by step.

```
cd ~/minilinux/lab4
bash build.sh ~/minilinux/downloads
bash run.sh
```

```
[init] loaded module /lib/modules/rollinfo.ko greeting=salaam
bsai24077:/# cat /proc/bsai24077
roll: bsai24077
greeting: salaam
reads: 1
loaded for: 1 s
```

## Requirements

Linux with:

```
sudo apt install build-essential flex bison bc cpio xz-utils perl libelf-dev qemu-system-x86 e2fsprogs
```

and about 5 GB of free space. No `sudo` is needed after that, and nothing writes to a real disk.

## Build and run

The handout's commands use `~/minilinux`. Here that is a shortcut (symlink) to this folder.

**1. Get the sources** (put the two archives and `SHA256SUMS` in `downloads/`):

```
cd ~/minilinux/downloads && sha256sum -c SHA256SUMS
cd ~/minilinux && tar xf downloads/linux-6.18.62.tar.xz
```

**2. Configure and build the kernel:**

```
cd ~/minilinux/linux-6.18.62
make tinyconfig
for o in 64BIT PRINTK EARLY_PRINTK TTY SERIAL_8250 SERIAL_8250_CONSOLE \
         BLK_DEV_INITRD RD_GZIP BINFMT_ELF BINFMT_SCRIPT PROC_FS SYSFS \
         DEVTMPFS FUTEX PCI ACPI; do
    scripts/config --enable $o
done
scripts/config --set-str LOCALVERSION "-bsai24077"
scripts/config --disable LOCALVERSION_AUTO
make olddefconfig
KBUILD_BUILD_USER=bsai24077 make -j$(nproc) bzImage
```

The exact configuration I used is saved in `lab1/kernel.config`.

**3. Build `/init`, `hello` and the initramfs, then boot:**

```
cd ~/minilinux/lab1
make
qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage \
    -initrd initramfs.cpio -nographic -no-reboot -append "console=ttyS0 panic=-1"
```

```
Run /init as init process
[init] mini-Linux by bsai24077
[init] I am PID 1, my parent is PID 0
[init] kernel 6.18.62-bsai24077 (x86_64)
minish> run /bin/hello one two
hello: I am PID 19, my parent is PID 1
hello: argv[1] = one
hello: argv[2] = two
[init] child 19 exited with status 7
minish> poweroff
[init] powering off
reboot: Power down
```

Quit QEMU at any time with **Ctrl-A**, then **X**.

## Files

```
lab1/
  init.c            PID 1 and the minish shell
  hello.c           test program started by "run"
  initramfs.list    files in the initramfs
  Makefile          make: static programs + initramfs.cpio; make STATIC= for the dynamic test
  kernel.config     the kernel configuration I built
  answers.txt       Q1 to Q5
lab2/
  init.c            PID 1: mounts, host name, shell supervisor, reaper, shutdown
  os-release        my distribution's name
  Makefile          init, rootfs/ (BusyBox + init + os-release) and initramfs.cpio
  kernel.config     the kernel configuration for Lab 2
  busybox.config    BusyBox's configuration (static, no tc)
  answers.txt       Q1 to Q4
lab3/
  init.c            PID 1 + service manager
  ticker.c          a service that ticks and stops cleanly on SIGTERM
  crasher.c         a service that always fails (from the course resources)
  services.conf     the services to run
  os-release        version 0.3
  Makefile          the programs, rootfs/ and disk.img
  kernel.config     the kernel configuration for Lab 3
  answers.txt       Q1 to Q4
lab4/
  rollinfo.c, Kbuild   my kernel module
  init.c            Lab 3 init + loading modules
  ticker.c, crasher.c, services.conf, modules, os-release (1.0)
  kernel.config, busybox.config   the two configurations build.sh uses
  Makefile          programs, module, rootfs/ and disk.img
  build.sh, run.sh  rebuild everything / boot it
  README.md         the distribution explained
  answers.txt       Q1 to Q4
```

The build and boot logs and fsck.txt are in the submission zips only. Not in git: the kernel and
BusyBox sources, downloads, built programs, boot images and the course's own files.

## Common problems

| What you see | Fix |
|--------------|-----|
| Nothing after `Booting from ROM...` | `console=ttyS0` is missing from `-append` |
| `Failed to execute /init (error -2)` | `init` is not static: build with `-static` |
| `Kernel panic ... Attempted to kill init!` | PID 1 exited; it must never return |
| `implicit declaration of function 'sync'` | `#define _DEFAULT_SOURCE` must be the second line of `init.c` |
| No roll number in `uname -r` | set `LOCALVERSION`, run `make olddefconfig`, rebuild |
