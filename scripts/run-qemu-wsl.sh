#!/usr/bin/env sh
set -eu

cd "$(dirname "$0")/.."

if ! command -v qemu-system-x86_64 >/dev/null 2>&1; then
    echo "qemu-system-x86_64 is missing."
    echo "Install package: sudo apt install -y qemu-system-x86"
    exit 1
fi

SAGAMI_RUN_INIT_ELF=1 USER_PROGRAM="${USER_PROGRAM:-terminal}" make iso
qemu-system-x86_64 \
    -cdrom build/sagami-os.iso \
    -m 1G \
    -machine pc \
    -rtc base=localtime \
    -device VGA \
    -netdev user,id=net0 \
    -device e1000,netdev=net0 \
    -serial stdio
