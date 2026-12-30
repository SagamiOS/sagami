#!/bin/sh
# Boot smoke test: build the ISO, run it headless in QEMU (legacy
# BIOS, plus UEFI when an OVMF firmware image is available), and
# check the serial log for the terminal prompt without exceptions.
set -eu

cd "$(dirname "$0")/.."

make iso

run_smoke() {
    label="$1"
    shift
    log="$(mktemp)"
    timeout 25 qemu-system-x86_64 \
        "$@" \
        -cdrom build/sagami-os.iso \
        -m 1G \
        -netdev user,id=net0 \
        -device e1000,netdev=net0 \
        -serial "file:$log" \
        -display none \
        -monitor none || true

    cat "$log"

    if grep -q "EXCEPTION" "$log"; then
        echo "QEMU smoke ($label): FAILED (exception in serial log)"
        rm -f "$log"
        exit 1
    fi
    if ! grep -q "sagamios terminal" "$log"; then
        echo "QEMU smoke ($label): FAILED (terminal prompt not reached)"
        rm -f "$log"
        exit 1
    fi
    rm -f "$log"
    echo "QEMU smoke ($label): OK"
}

run_smoke "BIOS"

ovmf="${OVMF_CODE:-}"
if [ -z "$ovmf" ]; then
    for candidate in /usr/share/OVMF/OVMF_CODE.fd \
                     /usr/share/OVMF/OVMF_CODE_4M.fd \
                     /usr/share/edk2/x64/OVMF_CODE.fd; do
        if [ -f "$candidate" ]; then
            ovmf="$candidate"
            break
        fi
    done
fi
if [ -n "$ovmf" ] && [ -f "$ovmf" ]; then
    # Split CODE/VARS images (Ubuntu 24.04 OVMF_*_4M.fd) need
    # pflash, not -bios. Derive the VARS template name from CODE.
    ovmf_vars="$(echo "$ovmf" | sed 's/OVMF_CODE/OVMF_VARS/')"
    if [ -f "$ovmf_vars" ]; then
        vars_copy="$(mktemp)"
        cp "$ovmf_vars" "$vars_copy"
        run_smoke "UEFI" \
            -drive "if=pflash,format=raw,readonly=on,unit=0,file=$ovmf" \
            -drive "if=pflash,format=raw,unit=1,file=$vars_copy"
        rm -f "$vars_copy"
    else
        run_smoke "UEFI" -bios "$ovmf"
    fi
else
    echo "QEMU smoke (UEFI): skipped, no OVMF firmware found"
fi
