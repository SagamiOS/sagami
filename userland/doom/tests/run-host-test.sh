#!/bin/sh
# Host-side smoke test for the libc shim (printf/scanf/malloc/FILE).
# Compiles shim/libc.c + shim/stdio.c against a stub sagami_syscalls.h
# so no SagamiOS syscall is ever executed on the host.
set -eu
cd "$(dirname "$0")/.."
OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT
for src in shim/libc.c shim/stdio.c tests/shim_host_test.c; do
    obj="$OUT/$(basename "$src" .c).o"
    gcc -O1 -fno-builtin -Wall -Wextra \
        -Itests -Ishim/include -Ishim -c "$src" -o "$obj"
done
gcc "$OUT/shim_host_test.o" "$OUT/libc.o" "$OUT/stdio.o" -o "$OUT/test"
"$OUT/test"

# Pure platform logic (input/mixer/MUS) against the host libc.
gcc -O1 -Wall -Wextra -DSAGAMI_INPUT_HOST_TEST -Iplatform \
    tests/platform_host_test.c platform/input_sagami.c \
    platform/mixer_sagami.c platform/mus_sagami.c \
    -o "$OUT/platform-test"
"$OUT/platform-test"
