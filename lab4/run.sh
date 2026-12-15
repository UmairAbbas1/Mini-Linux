#!/bin/bash
# Boot the finished distribution: release/bzImage with release/disk.img.
# Quit QEMU with Ctrl-A, then X. The clean way to stop is "poweroff".
# -m 256M: RAM.  -kernel: my kernel.  -drive ... if=virtio: disk.img is
# the virtio disk /dev/vda.  -nographic: the serial port ttyS0 is this
# terminal.  -no-reboot: a reboot ends QEMU.  -append: the kernel command
# line: console on ttyS0, root=/dev/vda rw (mount the disk read-write as /),
# panic=-1 (on a panic reboot at once = QEMU ends), quiet (fewer messages).
# exec: QEMU replaces this script (no extra shell left waiting).
# EVAL (tested):
#   more RAM: -m 512M  (free -m shows 495)
#   extra options from the command line: add "$@" at the very end of the
#     -append line, then e.g.  bash run.sh -snapshot   (-snapshot: changes
#     to the disk are thrown away when QEMU ends: boot number stays 1)
#   -smp 2 gives NO second CPU here: the tinyconfig kernel has no SMP
#     support, so nproc still says 1.
HERE=$(cd "$(dirname "$0")" && pwd)
exec qemu-system-x86_64 -m 256M -kernel "$HERE/release/bzImage" \
    -drive file="$HERE/release/disk.img",format=raw,if=virtio -nographic -no-reboot \
    -append "console=ttyS0 root=/dev/vda rw panic=-1 quiet"
