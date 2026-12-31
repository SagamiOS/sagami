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
#include "win32_symbols.h"
#include "win32_pe.h"
#include "win32_sample.h"

#define W32_FILE_MAX (8 * 1024 * 1024)
static unsigned char w32_file_buffer[W32_FILE_MAX];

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
        print("win32: file is larger than the 8 MiB load limit\n");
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
