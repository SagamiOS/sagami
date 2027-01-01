#!/bin/sh
# Build the Win32 test programs in this directory as real
# PE32+ .exe files, the same way ../build-sample.sh builds the
# sample: clang + lld-link, no Windows SDK, import libraries
# generated from the .def files one directory up.
#
# Usage: ./build-tests.sh [output-dir]
# The default output directory is under ${TMPDIR:-/tmp} so build
# products never land in the repository. Each .exe is verified to
# be a PE32+ (x86-64) image after linking; the script fails if any
# test does not build or does not verify.
set -eu
cd "$(dirname "$0")"
out="${1:-${TMPDIR:-/tmp}/sagami-win32-tests}"
mkdir -p "$out"
work="$out/.obj"
mkdir -p "$work"
dlltool="${LLVM_DLLTOOL:-$(command -v llvm-dlltool || command -v llvm-dlltool-23)}"
lld="${LLD_LINK:-$(command -v lld-link || command -v lld-link-23)}"
for dll in user32 gdi32 kernel32 ole32 shell32 advapi32 shlwapi comctl32 comdlg32 dxgi d3d11 dcomp dwrite d2d1 d3dcompiler_47 dwmapi uxtheme; do
    "$dlltool" -m i386:x86-64 -d "../$dll.def" -l "$work/$dll.lib"
done
tests="hello gdi_drawing button messagebox menu timer child_window keyboard
menu_basic menu_nested menu_checked menu_disabled menu_keyboard
menu_context menu_dynamic menu_icon menu_radio menu_unicode
menu2_message menu2_trackpopup menu2_focus menu2_ownerdraw
menu2_dynamic menu2_unicode menu2_radio menu2_bitmap
menu2_accelerator menu2_resource shell_test explorer_api_test gui_gdi_com_test notepad_api_test explorer_cc_test winui_activation_test shell_view_test explorer_stop_test coop_thread_test seh_test dxgi_d3d11_test tray_window_test band_site_test text_measure_test shell_hook_test layered_glass_test composition_test shell_identity_test msstyles_theme_test"
for name in $tests; do
    # -fno-builtin: no CRT is linked, so clang must not turn the
    # hand-written copy loops into memcpy/memset calls.
    src="$name.c"
    extra=""
    if [ -f "$name.cpp" ]; then
        # C++ tests need real exception tables (.pdata / FuncInfo).
        src="$name.cpp"
        extra="-fexceptions -fcxx-exceptions -Wno-missing-field-initializers"
    fi
    clang --target=x86_64-windows-msvc -O2 -fno-stack-protector -fno-builtin \
        -Wall -Wextra -Werror $extra -c "$src" -o "$work/$name.obj"
    "$lld" /subsystem:windows /entry:WinMain /nodefaultlib \
        /dynamicbase /nxcompat \
        "$work/$name.obj" "$work/user32.lib" "$work/gdi32.lib" \
        "$work/kernel32.lib" "$work/ole32.lib" "$work/shell32.lib" \
        "$work/advapi32.lib" "$work/shlwapi.lib" "$work/comctl32.lib" "$work/comdlg32.lib" "$work/dxgi.lib" \
        "$work/d3d11.lib" "$work/dcomp.lib" "$work/dwrite.lib" \
        "$work/d2d1.lib" "$work/d3dcompiler_47.lib" "$work/dwmapi.lib" "$work/uxtheme.lib" /out:"$out/$name.exe"
done
python3 - "$out" $tests <<'PY'
import os, struct, sys
out, names = sys.argv[1], sys.argv[2:]
for name in names:
    path = os.path.join(out, name + '.exe')
    data = open(path, 'rb').read()
    assert data[:2] == b'MZ', name + ': no MZ signature'
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    assert data[pe:pe + 4] == b'PE\0\0', name + ': no PE signature'
    machine = struct.unpack_from('<H', data, pe + 4)[0]
    magic = struct.unpack_from('<H', data, pe + 24)[0]
    assert machine == 0x8664, '%s: machine %#x, not x86-64' % (name, machine)
    assert magic == 0x20B, '%s: optional magic %#x, not PE32+' % (name, magic)
    print('%s.exe: %d bytes, PE32+ x86-64 OK' % (name, len(data)))
print('all %d tests built in %s' % (len(names), out))
PY
