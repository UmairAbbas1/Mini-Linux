# Mini-Linux

My own small Linux distribution, built from the official kernel source and booted in QEMU.

**Operating Systems, Fall 2026** · Umair Abbas (bsai24077)

```
QEMU (the computer)  ->  my kernel  ->  my /init (PID 1)  ->  the programs /init starts
```

Every distribution (Ubuntu, Fedora, Arch) is this same chain on a bigger scale. This project
builds the smallest version of it, one layer per lab.

## Labs

| Lab | What it adds | Status |
|-----|--------------|--------|
| 1 | Kernel from `tinyconfig`, my first program `/init` (PID 1) in C, initramfs | Done |
| 2 | BusyBox | |
| 3 | Services started and watched by PID 1 | |
| 4 | My own kernel module | |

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
  build.log         kernel build output
  build_time.txt    real / user / sys time of the build
  boot_noinit.log   Task 2: no first program -> "No working init found" panic
  boot_init.log     Task 3: a full session with my init
  boot_die.log      Task 4: init exits -> "Attempted to kill init! exitcode=0x00000300"
  boot_dynamic.log  Task 4: init not static -> "Failed to execute /init (error -2)"
  answers.txt       Q1 to Q5
```

Not in git: the kernel and BusyBox sources, the downloads, built programs, boot images,
the submission zip and the course's own handout and resources.

## Common problems

| What you see | Fix |
|--------------|-----|
| Nothing after `Booting from ROM...` | `console=ttyS0` is missing from `-append` |
| `Failed to execute /init (error -2)` | `init` is not static: build with `-static` |
| `Kernel panic ... Attempted to kill init!` | PID 1 exited; it must never return |
| `implicit declaration of function 'sync'` | `#define _DEFAULT_SOURCE` must be the second line of `init.c` |
| No roll number in `uname -r` | set `LOCALVERSION`, run `make olddefconfig`, rebuild |
