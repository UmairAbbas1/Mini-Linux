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

## Eval: changes and answers

Every likely change is written inside the code, next to the line it touches, in a box
that starts with `EVAL CHANGE` (search `EVAL`). All of them were tested in QEMU.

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

Files: `rollinfo.c`, `init.c`, `Makefile`, `build.sh`, `run.sh`, `modules`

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
| everything from Lab 3 | E1 to E12 (`init.c`), T1, T2 (`ticker.c`) | in each box |

Useful commands inside QEMU: `rmmod rollinfo`, `insmod /lib/modules/rollinfo.ko greeting=hi`,
`lsmod`, `dmesg | grep rollinfo`, `cat /run/services`, `tail /var/log/ticker.log`,
`ps -o pid,ppid,stat,comm`, `kill -9 $(pidof ticker)`.
On the laptop: `modinfo rollinfo.ko`, `e2fsck -fn disk.img` (after a poweroff).

The Lab 3 changes (E1 to E12 in `init.c`, T1 and T2 in `ticker.c`) work here too.
Their boxes are in the code.

### The concept questions, short answers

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
