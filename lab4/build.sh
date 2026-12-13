#!/bin/bash
# Rebuild the whole distribution from the two source archives and my own files.
# Usage: bash build.sh DOWNLOADS_DIR
# The result goes into release/: bzImage, disk.img and the build logs.
set -euo pipefail

if [ $# -ne 1 ]; then
    echo "usage: bash build.sh DOWNLOADS_DIR"
    exit 1
fi
DL=$(cd "$1" && pwd)
HERE=$(cd "$(dirname "$0")" && pwd)
ROLL=bsai24077
trap 'echo "build failed: see the logs in $HERE/release/"' ERR

mkdir -p "$HERE/work" "$HERE/release"
cd "$HERE/work"

[ -d linux-6.18.62 ] || tar xf "$DL/linux-6.18.62.tar.xz"
[ -d busybox-1.38.0 ] || tar xf "$DL/busybox-1.38.0.tar.bz2"

echo "kernel: building (log in release/kernel_build.log)"
cp "$HERE/kernel.config" linux-6.18.62/.config
make -C linux-6.18.62 olddefconfig > /dev/null
KBUILD_BUILD_USER=$ROLL make -C linux-6.18.62 -j"$(nproc)" > "$HERE/release/kernel_build.log" 2>&1

echo "busybox: building (log in release/busybox_build.log)"
cp "$HERE/busybox.config" busybox-1.38.0/.config
make -C busybox-1.38.0 oldconfig < /dev/null > /dev/null
make -C busybox-1.38.0 -j"$(nproc)" > "$HERE/release/busybox_build.log" 2>&1

echo "my programs, module and disk image"
MINE="KDIR=$HERE/work/linux-6.18.62 BB=$HERE/work/busybox-1.38.0"
make -C "$HERE" $MINE clean > /dev/null
make -C "$HERE" $MINE disk.img > "$HERE/release/my_build.log" 2>&1

cp linux-6.18.62/arch/x86/boot/bzImage "$HERE/disk.img" "$HERE/release/"
echo "done: release/bzImage and release/disk.img (boot with: bash run.sh)"
