#!/usr/bin/env sh
set -eu

cd "$(dirname "$0")/.."

if ! command -v grub-mkrescue >/dev/null 2>&1; then
    echo "grub-mkrescue is missing."
    echo "Install packages: sudo apt update && sudo apt install -y build-essential grub-pc-bin xorriso mtools"
    exit 1
fi

make iso
