#!/bin/sh
# Build the sample Win32 program (sample.c) as a real PE32+ .exe and
# regenerate the embedded copy the shell runs for a bare `win32`.
#
# Needs clang + lld-link + llvm-dlltool (LLVM). No Windows SDK: the
# declarations are in win32.h and the import libraries are generated
# from the .def files next to this script, which list exactly the
# exports the SagamiOS Win32 runtime implements.
set -eu
cd "$(dirname "$0")"
work="${TMPDIR:-/tmp}/sagami-win32-sample"
mkdir -p "$work"
dlltool="${LLVM_DLLTOOL:-$(command -v llvm-dlltool || command -v llvm-dlltool-23)}"
lld="${LLD_LINK:-$(command -v lld-link || command -v lld-link-23)}"
for dll in user32 gdi32 kernel32; do
    "$dlltool" -m i386:x86-64 -d "$dll.def" -l "$work/$dll.lib"
done
clang --target=x86_64-windows-msvc -O2 -fno-stack-protector \
    -Wall -Wextra -Werror -c sample.c -o "$work/sample.obj"
"$lld" /subsystem:windows /entry:WinMain /nodefaultlib \
    /dynamicbase /nxcompat \
    "$work/sample.obj" "$work/user32.lib" "$work/gdi32.lib" \
    "$work/kernel32.lib" /out:"$work/win32-sample.exe"
python3 - "$work/win32-sample.exe" ../apps/terminal/win32_sample.h <<'PY'
import base64, sys
data = open(sys.argv[1], 'rb').read()
b64 = base64.b64encode(data).decode()
lines = [b64[i:i+76] for i in range(0, len(b64), 76)]
with open(sys.argv[2], 'w') as f:
    f.write('#pragma once\n')
    f.write('// Embedded sample Win32 program (userland/win32/sample.c,\n')
    f.write('// built by userland/win32/build-sample.sh). Base64 so the\n')
    f.write('// repository stays text-only, like the bundled fonts.\n')
    f.write('static const char win32_sample_b64[] =\n')
    for line in lines:
        f.write('    "%s"\n' % line)
    f.write('    ;\n')
    f.write('static const int win32_sample_size = %d;\n' % len(data))
print('sample exe: %d bytes' % len(data))
PY
