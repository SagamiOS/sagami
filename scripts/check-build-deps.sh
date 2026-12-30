#!/bin/sh
# Check the tools needed to build SagamiOS (used by build.bat via WSL,
# and usable directly on Linux). Exits non-zero and prints the apt
# command when something is missing. It never installs anything itself.
set -u

missing=""

for tool in gcc g++ make ld objcopy grub-mkrescue xorriso pkg-config base64; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        missing="$missing $tool"
    fi
done

if command -v pkg-config >/dev/null 2>&1; then
    if ! pkg-config --exists freetype2 2>/dev/null; then
        missing="$missing freetype2(libfreetype-dev)"
    fi
fi

if [ -n "$missing" ]; then
    echo "Missing build tools:$missing"
    echo "Install them with:"
    echo "  sudo apt update"
    echo "  sudo apt install -y build-essential grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86 libfreetype-dev pkg-config"
    exit 1
fi

# The ISO only gets a UEFI boot entry when the EFI GRUB modules exist.
# Warn (do not fail) so BIOS-only builds still work.
if [ ! -d /usr/lib/grub/x86_64-efi ]; then
    echo "Warning: /usr/lib/grub/x86_64-efi not found."
    echo "The ISO will boot with legacy BIOS only. For UEFI support:"
    echo "  sudo apt install -y grub-efi-amd64-bin"
fi

echo "Build tools OK: gcc, g++, make, grub-mkrescue, xorriso, freetype2"
exit 0
