#!/bin/sh
# Build a Linux-ABI test program with the host compiler, embed it as
# the init program, boot the ISO in QEMU and check the serial log.
#
#   ./userland/apps/linux-compat/run-qemu.sh [pie|exec|hello]
#
# pie   raw-syscall test as ET_DYN PIE (gcc -static-pie -nostdlib)
# exec  raw-syscall test as ET_EXEC linked into the user window
#       (gcc -static -nostdlib -Wl,-Ttext-segment=0x40000000)
# hello static-PIE libc program (gcc -static-pie)
#
# The test ELF is swapped in for the terminal ELF the Makefile embeds,
# because USER_PROGRAM only builds native userland sources. The
# original terminal ELF is restored on exit; the next `make iso`
# re-embeds it.
set -eu

variant="${1:-pie}"
cd "$(dirname "$0")/../../.."

work="build/linux-compat"
mkdir -p "$work"
test_elf="$work/test-$variant.elf"

case "$variant" in
pie)
    gcc -O2 -fno-builtin -fPIE -nostdlib -static-pie -fno-stack-protector \
        -Wall -Wextra -Werror \
        userland/apps/linux-compat/main.c -o "$test_elf"
    expect="linux-compat: ALL PASS"
    ;;
exec)
    # --build-id gives the image a PT_NOTE header, which is how the
    # loader recognises an ET_EXEC Linux program (native programs
    # have none). See docs/linux-compatibility.md.
    gcc -O2 -fno-builtin -fno-pie -nostdlib -static -fno-stack-protector \
        -Wl,-Ttext-segment=0x40000000 -Wl,--build-id=sha1 \
        -Wall -Wextra -Werror \
        userland/apps/linux-compat/main.c -o "$test_elf"
    expect="linux-compat: ALL PASS"
    ;;
hello)
    gcc -O2 -static-pie -Wall -Wextra -Werror \
        userland/apps/linux-compat/hello.c -o "$test_elf"
    expect="hello: ALL PASS"
    ;;
*)
    echo "usage: $0 [pie|exec|hello]" >&2
    exit 2
    ;;
esac

echo "test ELF:"
file "$test_elf" || true

# Build the normal ISO first so the terminal ELF exists to restore.
make iso >/dev/null
terminal_elf="build/userland/terminal/terminal.elf"
cp "$terminal_elf" "$work/terminal.elf.bak"
restore() {
    cp "$work/terminal.elf.bak" "$terminal_elf"
}
trap restore EXIT

cp "$test_elf" "$terminal_elf"
touch "$terminal_elf"
make iso >/dev/null

log="$work/serial-$variant.log"
timeout "${TIMEOUT:-15}" qemu-system-x86_64 \
    -cdrom build/sagami-os.iso \
    -m 1G \
    -netdev user,id=net0 \
    -device e1000,netdev=net0 \
    -serial "file:$log" \
    -display none \
    -monitor none || true

echo "--- serial log (linux lines) ---"
grep -E "init:|linux:|linux-compat:|hello" "$log" || true
echo "--------------------------------"

if grep -q "EXCEPTION" "$log"; then
    echo "linux-compat QEMU ($variant): FAILED (exception in serial log)"
    exit 1
fi
if grep -q "linux-compat: FAIL" "$log"; then
    echo "linux-compat QEMU ($variant): FAILED (check failures above)"
    exit 1
fi
if ! grep -q "$expect" "$log"; then
    echo "linux-compat QEMU ($variant): FAILED (expected '$expect')"
    exit 1
fi
echo "linux-compat QEMU ($variant): OK"
