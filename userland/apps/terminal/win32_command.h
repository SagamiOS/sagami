#pragma once
// `win32` shell command: runs a real 64-bit PE program through the
// Win32 compatibility runtime (PE loader + user32/gdi32/kernel32
// layer). With no argument it runs the bundled sample program
// (userland/win32/sample.c, embedded as Base64); with a path it
// loads that .exe from the VFS. Included after commands.h so
// print/resolve_path are available.

#include "win32_render.h"
#include "win32_gdi.h"
#include "win32_api.h"
#include "win32_kernel.h"
#include "win32_seh.h"
#include "win32_shell.h"
#include "win32_explorer_kernel.h"
#include "win32_explorer_user.h"
#include "win32_misc.h"
#include "win32_crt.h"
#include "win32_notepad.h"
#include "win32_explorer_kernel2.h"
#include "win32_explorer_ui.h"
#include "win32_explorer_crt.h"
#include "win32_explorer_shell.h"
#include "win32_explorer_misc2.h"
#include "win32_explorer_dyn.h"
#include "win32_sddl.h"
#include "win32_winui.h"
#include "win32_dx.h"
#include "win32_symbols.h"
#include "win32_pe.h"
#include "win32_sample.h"

// Program-file buffer: 48 MiB at the end of the 256 MiB user
// window, mapped lazily from a memory object. Keeping it out of
// BSS means the terminal image does not carry a 48 MiB static
// array, and a GPUI-class executable (well over the old 8 MiB
// cap) can be loaded whole. See the layout comment in
// win32_gdi.h.
#define W32_FILE_MAX (48 * 1024 * 1024)
#define W32_FILE_ADDRESS ((void*)0x4D000000u)
static unsigned char* w32_file_buffer;
static int w32_file_buffer_fd = -1;
static int w32_ensure_file_buffer(void) {
    if (w32_file_buffer) return 1;
    w32_file_buffer_fd = sagami_memfd_create(W32_FILE_MAX);
    if (w32_file_buffer_fd < 0) return 0;
    if (sagami_ftruncate(w32_file_buffer_fd, W32_FILE_MAX) < 0)
        return 0;
    long mapped = sagami_mmap(W32_FILE_ADDRESS, W32_FILE_MAX,
                              w32_file_buffer_fd);
    if (mapped < 0) return 0;
    w32_file_buffer = (unsigned char*)W32_FILE_ADDRESS;
    return 1;
}

static int w32_base64_value(char ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A';
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 26;
    if (ch >= '0' && ch <= '9') return ch - '0' + 52;
    if (ch == '+') return 62;
    if (ch == '/') return 63;
    return -1;
}
static int w32_decode_sample(unsigned char* out, int capacity) {
    int written = 0;
    int accumulator = 0;
    int bits = 0;
    for (int i = 0; win32_sample_b64[i]; ++i) {
        if (win32_sample_b64[i] == '=') break;
        int value = w32_base64_value(win32_sample_b64[i]);
        if (value < 0) continue;
        accumulator = (accumulator << 6) | value;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (written < capacity)
                out[written] = (unsigned char)(accumulator >> bits);
            ++written;
        }
    }
    return written;
}

static void command_win32(const char* args) {
    args = skip_spaces(args);
    if (streq(args, "--help") || streq(args, "-h")) {
        print("usage: win32 [path.exe] [arguments]\n");
        print("  no path   run the bundled sample Win32 program\n");
        print("  path.exe  run a 64-bit PE program from the filesystem\n");
        print("The window is the program's own window, drawn with a\n");
        print("Windows 7 Aero frame. Escape or the close button quits.\n");
        return;
    }
    if (*args == '\0') {
        if (!w32_ensure_file_buffer()) {
            print("win32: could not allocate the program buffer\n");
            return;
        }
        int size = w32_decode_sample(w32_file_buffer, W32_FILE_MAX);
        print("win32: running bundled sample (sample.exe, ");
        print_uint((unsigned int)size);
        print(" bytes)\n");
        int code = w32_run_pe(w32_file_buffer, size,
                              "C:\\sample.exe", "");
        if (code >= 0) {
            print("win32: sample.exe exited with code ");
            print_uint((unsigned int)code);
            print("\n");
        }
        return;
    }
    // Split path and arguments at the first space.
    char path_text[96];
    int i = 0;
    while (args[i] && args[i] != ' ' && i + 1 < (int)sizeof(path_text)) {
        path_text[i] = args[i];
        ++i;
    }
    path_text[i] = '\0';
    const char* arguments = skip_spaces(args + i);
    char path[128];
    resolve_path(path_text, path, sizeof(path));
    if (!w32_ensure_file_buffer()) {
        print("win32: could not allocate the program buffer\n");
        return;
    }
    int fd = sagami_open(path, 0);
    if (fd < 0) {
        print("win32: cannot open ");
        print(path);
        print("\n");
        return;
    }
    int total = 0;
    while (total < W32_FILE_MAX) {
        int chunk = W32_FILE_MAX - total;
        if (chunk > 4096) chunk = 4096;
        int count = sagami_read(fd, (char*)w32_file_buffer + total, chunk);
        if (count <= 0) break;
        total += count;
    }
    sagami_close(fd);
    if (total == W32_FILE_MAX) {
        print("win32: file is larger than the 48 MiB load limit\n");
        return;
    }
    print("win32: running ");
    print(path);
    print(" (");
    print_uint((unsigned int)total);
    print(" bytes)\n");
    int code = w32_run_pe(w32_file_buffer, total, path, arguments);
    if (code >= 0) {
        print("win32: exited with code ");
        print_uint((unsigned int)code);
        print("\n");
    }
}

// `theme` shell command: select a real Windows visual style
// for Win32 programs. The selection is parsed and applied at
// the start of the next Win32 run (the runtime heap resets
// per run) and stays selected for later runs in this session.
//   theme                          show the current selection
//   theme /disk/themes/aero.theme  select a .theme file
//   theme /disk/themes/aero/aero.msstyles
//   theme none                     back to standard drawing
static void command_theme(const char* args) {
    args = skip_spaces(args);
    if (*args == '\0') {
        if (!w32_ms_pending_theme[0] &&
            !w32_ms_pending_msstyles[0]) {
            print("theme: none selected (standard Aero drawing)\n");
            print("usage: theme <path.theme|path.msstyles>|none\n");
            return;
        }
        print("theme: ");
        print(w32_ms_pending_theme[0] ? w32_ms_pending_theme
                                      : w32_ms_pending_msstyles);
        print("\n");
        if (w32_ms_pending_msstyles[0]) {
            print("  msstyles: ");
            print(w32_ms_pending_msstyles);
            print("\n");
        }
        if (w32_ms_color_style[0]) {
            print("  color style: ");
            print(w32_ms_color_style);
            print("  size: ");
            print(w32_ms_size_name[0] ? w32_ms_size_name
                                      : "NormalSize");
            print("\n");
        }
        if (w32_ms_wallpaper[0]) {
            print("  wallpaper: ");
            print(w32_ms_wallpaper);
            print("\n");
        }
        print("  applies to the next win32 run\n");
        return;
    }
    if (streq(args, "none") || streq(args, "off")) {
        w32_ms_pending_theme[0] = '\0';
        w32_ms_pending_msstyles[0] = '\0';
        w32_ms_reset_settings();
        print("theme: cleared (standard Aero drawing)\n");
        return;
    }
    char path[160];
    resolve_path(args, path, sizeof(path));
    struct sagami_stat st;
    if (sagami_stat(path, &st) < 0 || st.size == 0) {
        print("theme: cannot open ");
        print(path);
        print("\n");
        return;
    }
    if (w32_ms_ends_with_ci(path, ".msstyles")) {
        w32_ms_reset_settings();
        w32_ms_pending_theme[0] = '\0';
        w32_copy_str(w32_ms_pending_msstyles,
                     sizeof(w32_ms_pending_msstyles), path);
        print("theme: selected ");
        print(path);
        print(" (");
        print_uint(st.size);
        print(" bytes); applies to the next win32 run\n");
        return;
    }
    if (!w32_ms_ends_with_ci(path, ".theme")) {
        print("theme: expected a .theme or .msstyles file\n");
        return;
    }
    // Parse now so a bad selection fails here, not inside the
    // next program. The heap is scratch space until that run.
    w32_heap_reset();
    unsigned char* text = (unsigned char*)0;
    int size = w32_ms_read_file(path, &text);
    if (size <= 0) {
        print("theme: cannot read ");
        print(path);
        print("\n");
        return;
    }
    w32_ms_reset_settings();
    char msstyles_value[192];
    w32_ms_parse_theme_text((char*)text, size, msstyles_value,
                            sizeof(msstyles_value));
    char resolved[160];
    resolved[0] = '\0';
    if (msstyles_value[0])
        w32_ms_resolve_sibling(path, msstyles_value, resolved,
                               sizeof(resolved));
    if (!resolved[0]) {
        print("theme: could not resolve the .msstyles named by ");
        print(path);
        print(" (");
        print(msstyles_value[0] ? msstyles_value : "no Path");
        print(")\n");
        return;
    }
    w32_copy_str(w32_ms_pending_theme,
                 sizeof(w32_ms_pending_theme), path);
    w32_copy_str(w32_ms_pending_msstyles,
                 sizeof(w32_ms_pending_msstyles), resolved);
    print("theme: selected ");
    print(path);
    print("\n  msstyles: ");
    print(resolved);
    print("\n");
    if (w32_ms_wallpaper[0]) {
        print("  wallpaper: ");
        print(w32_ms_wallpaper);
        print("\n");
    }
    print("  applies to the next win32 run\n");
}
