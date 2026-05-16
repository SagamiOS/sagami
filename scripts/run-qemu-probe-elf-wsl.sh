#!/usr/bin/env sh
set -eu

cd "$(dirname "$0")/.."

make clean
make iso SAGAMI_RUN_INIT_ELF=1 USER_PROGRAM=probe

qemu-system-x86_64 \
    -cdrom build/sagami-os.iso \
    -m 256M \
    -rtc base=localtime \
    -serial stdio \
    -no-shutdown \
    -d int,cpu_reset \
    -D build/qemu-probe-elf.log
