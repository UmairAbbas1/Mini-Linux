# Mini-Linux

My own small Linux distribution, built from the official kernel source and booted in QEMU.

**Operating Systems, Fall 2026** · Umair Abbas (bsai24077)

```
QEMU (the computer)  ->  my kernel  ->  my /init (PID 1)  ->  the programs /init starts
```

Every distribution (Ubuntu, Fedora, Arch) is this same chain on a bigger scale. This project
builds the smallest version of it, one layer per lab.

## Eval preparation

**[EVAL.md](EVAL.md)**: what to do in the eval, where every likely change is, and short
answers to the concept questions. All the code is commented in detail, and each likely
change is written next to the line it touches (search `EVAL` in any file).
Every change was tested in QEMU.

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
