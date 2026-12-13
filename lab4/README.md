# BSAI24077 Linux 1.0

My own small Linux distribution for the Operating Systems course (Fall 2026), by
Umair Abbas (bsai24077). It is built from the official Linux kernel and BusyBox
source code, plus my own programs, and it boots in the QEMU emulator.

## What you need

- Linux with `gcc`, `make`, `flex`, `bison`, `bc`, `cpio`, `perl`, `libelf-dev`,
  `e2fsprogs` and `qemu-system-x86`.
- The two source archives in one folder: `linux-6.18.62.tar.xz` and
  `busybox-1.38.0.tar.bz2`.
- About 2 GB of free space. No root is needed.

## Build and run

```
bash build.sh ~/minilinux/downloads     # about 5 to 8 minutes
bash run.sh                             # boots it; type "poweroff" to stop
```

`build.sh` makes a folder `work/` with both sources, builds everything there and puts
the result in `release/`: `bzImage` (the kernel), `disk.img` (the disk) and the build
logs. If something fails, it stops at once and the logs say why. To quit QEMU without
`poweroff`, press Ctrl-A, then X.

## The files

| File | What it is |
|------|------------|
| `kernel.config` | the kernel options: tinyconfig plus console, initramfs, /proc, tmpfs, the virtio disk, ext4 and modules |
| `busybox.config` | BusyBox options: one static program with about 400 commands (`tc` switched off) |
| `init.c` | my first program (PID 1): mounts, host name, modules, services, shell, shutdown |
| `ticker.c` | a service that prints a tick every N seconds and stops cleanly on SIGTERM |
| `crasher.c` | a service that always fails, to test the give-up rule |
| `rollinfo.c`, `Kbuild` | my kernel module: the file `/proc/bsai24077` |
| `services.conf` | the services to start (`name:policy:command`) |
| `modules` | the modules to load at boot, with their parameters |
| `os-release` | the name and version of the distribution |
| `Makefile` | builds the programs, the module, the folder `rootfs/` and `disk.img` |
| `build.sh` | rebuilds everything from the two archives |
| `run.sh` | boots `release/bzImage` with `release/disk.img` |

## What happens at boot

1. QEMU starts a virtual PC and loads my kernel.
2. The kernel finds the virtio disk (`/dev/vda`), mounts it as `/` and runs
   `/sbin/init`, my program, as PID 1.
3. Init blocks the signals it will wait for, then mounts `/proc`, `/sys`, `/dev`,
   `/tmp` and `/run`, and names the machine `bsai24077`.
4. It prints the welcome line from `/etc/os-release` and counts the boot in
   `/var/lib/boot_count` (the disk keeps it between boots).
5. It loads my module `rollinfo.ko` with `finit_module()`. Now `cat /proc/bsai24077`
   shows the roll number, the greeting, how many times it was read and how long the
   module has been loaded. `echo reset > /proc/bsai24077` sets the counter back to 0.
6. It starts the services from `/etc/services.conf`. Each one writes to
   `/var/log/<name>.log`. A service with policy `always` is restarted 1 second after
   it ends, but after 5 restarts in 30 seconds init gives up and marks it failed.
   `/run/services` always shows the current state.
7. It starts a BusyBox shell on the serial port, with job control. If the shell
   exits, init starts a new one.
8. Init then only waits for signals: it collects every finished process (also
   orphans), restarts services when it is time, and on `poweroff`, `reboot` or
   `halt` it stops all processes, remounts the disk read-only so it stays clean, and
   switches the machine off.
