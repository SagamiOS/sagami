#!/bin/sh
# Boot smoke test: build the ISO, run it headless in QEMU, and check
# the serial log for the terminal prompt without CPU exceptions.
set -eu

cd "$(dirname "$0")/.."

make iso

log="$(mktemp)"
trap 'rm -f "$log"' EXIT

timeout 15 qemu-system-x86_64 \
    -cdrom build/sagami-os.iso \
    -m 1G \
    -netdev user,id=net0 \
    -device e1000,netdev=net0 \
    -serial "file:$log" \
    -display none \
    -monitor none || true

cat "$log"

if grep -q "EXCEPTION" "$log"; then
    echo "QEMU smoke: FAILED (exception in serial log)"
    exit 1
fi
if ! grep -q "sagamios terminal" "$log"; then
    echo "QEMU smoke: FAILED (terminal prompt not reached)"
    exit 1
fi
echo "QEMU smoke: OK"
