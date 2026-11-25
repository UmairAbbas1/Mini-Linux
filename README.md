# Mini-Linux

Operating Systems, Fall 2026. Umair Abbas (bsai24077).

My own small Linux system, built over four labs from the official kernel source:

    QEMU (the computer) -> my kernel -> my /init (PID 1) -> the programs /init starts

## Layout

The project lives in `~/Umair/OS_project/Project2`; `~/minilinux` is a shortcut (symlink)
to it, so the commands in the handout work unchanged.

    downloads/        linux-6.18.62.tar.xz, busybox-1.38.0.tar.bz2, SHA256SUMS (not in git)
    linux-6.18.62/    kernel source and build (not in git)
    lab1/             Lab 1: kernel, first program (PID 1), initramfs

## Lab 1

    cd lab1
    make                      # static init + hello, then initramfs.cpio
    qemu-system-x86_64 -m 256M -kernel ../linux-6.18.62/arch/x86/boot/bzImage \
        -initrd initramfs.cpio -nographic -no-reboot -append "console=ttyS0 panic=-1"

Commands at the `minish>` prompt: `help info echo run poweroff reboot die`.
Quit QEMU with Ctrl-A, then X.
