#!/bin/bash
# Boot the finished distribution: release/bzImage with release/disk.img.
# Quit QEMU with Ctrl-A, then X. The clean way to stop is "poweroff".
HERE=$(cd "$(dirname "$0")" && pwd)
exec qemu-system-x86_64 -m 256M -kernel "$HERE/release/bzImage" \
    -drive file="$HERE/release/disk.img",format=raw,if=virtio -nographic -no-reboot \
    -append "console=ttyS0 root=/dev/vda rw panic=-1 quiet"
