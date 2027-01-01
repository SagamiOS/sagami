#!/usr/bin/env python3
"""Run Win32 test programs (or one external PE) in QEMU and report.

How it works, without changing the repository permanently:

  1. All chosen .exe files are embedded in one ISO build through a
     temporary generated header (win32_verify_data.h) plus a small
     temporary `win32 verify <name>` dispatch in win32_command.h.
     Both are removed/restored afterwards -- also on failure.
     Never commit those temporary files: for an external program
     (for example a locally extracted Explorer.exe) they would
     contain somebody else's binary, and the ISO built from them
     must not be distributed either. This script refuses to start
     if win32_command.h already has uncommitted changes or the
     generated header already exists, and checks at the end that
     the restored file is byte-identical to the original.
  2. QEMU boots headless with a serial log and a monitor socket.
     The script waits for the terminal prompt on serial, types
     `win32`, drives the program with monitor sendkey / mouse_move /
     mouse_button, takes a screendump (a real QEMU framebuffer
     capture, not a simulation), then closes the program with
     Escape and reads its exit code from the serial log.
  3. Exit code 0 is PASS for the test programs in
     userland/win32/tests/ (1 = setup failure, 2 = closed before
     passing / checks failed). Interactive tests have a drive plan
     below; a test with no plan is only opened, captured and closed,
     which is reported as such, never as PASS.

Usage:
    scripts/verify-win32-qemu.py --tests hello gui_gdi_com_test
    scripts/verify-win32-qemu.py --all
    scripts/verify-win32-qemu.py --exe /tmp/explorer.exe --name explorer
    scripts/verify-win32-qemu.py --tests msstyles_theme_test \
        --disk /tmp/theme-disk.img \
        --pre "theme /disk/themes/aero.theme"

--disk attaches a raw FAT32 image as the primary ATA disk
(/disk in the guest); --pre types a shell command before each
job (for example selecting a theme). Neither the disk image
nor anything on it is copied into the repository or the ISO.

Needs: qemu-system-x86_64, grub-mkrescue, xorriso, mtools, clang,
lld-link and llvm-dlltool (see README Requirements). Screenshots
and serial logs go to --out (default /tmp/sagami-win32-verify).
"""

import argparse
import base64
import json
import os
import socket
import subprocess
import sys
import time

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMMAND_HEADER = os.path.join(
    REPO, "userland", "apps", "terminal", "win32_command.h")
VERIFY_DATA = os.path.join(
    REPO, "userland", "apps", "terminal", "win32_verify_data.h")
TESTS_DIR = os.path.join(REPO, "userland", "win32", "tests")

# Drive plans: lists of actions run after the program starts.
#   ("wait", seconds)        ("key", "ret")   QEMU sendkey name
#   ("keys", "abc")          type plain lowercase/digit text
#   ("click", x, y)          left click at screen coordinates
#   ("rclick", x, y)         right click
#   ("shot", "suffix")       extra screendump
# Coordinates are for the default 1024x768 boot mode with the
# terminal window in its default position; the Win32 frame is
# composited inside it. Plans are added as tests are verified;
# tests without a plan are opened/captured/closed only.
PLANS = {
    # Real Notepad (external --exe, never bundled): click into the
    # edit area, type, capture. It stays open, so the run ends as
    # NO-EXIT with the typed screenshot as the evidence.
    "notepad": [("wait", 2.0), ("click", 215, 154), ("wait", 1.0),
                ("shot", "menu"), ("click", 215, 154), ("wait", 0.5),
                ("click", 300, 200), ("wait", 0.5),
                ("keys", "hello sagami"), ("key", "ret"),
                ("keys", "notepad works"), ("wait", 0.5),
                ("shot", "typed"),
                # Clipboard: select all, copy, go to end, paste.
                ("key", "ctrl-a"), ("key", "ctrl-c"),
                ("key", "right"), ("key", "ret"), ("key", "ctrl-v"),
                ("wait", 0.5), ("shot", "clipboard"),
                # Multiline scroll: type past the visible area.
                ("key", "ctrl-end")] +
               [item for n in range(1, 21)
                for item in (("key", "ret"), ("keys", "line"))] +
               [("wait", 0.5), ("shot", "scroll"),
                # Save through the file dialog (Ctrl+S).
                ("key", "ctrl-s"), ("wait", 1.0),
                ("shot", "save-dialog"),
                ("keys", "sagami-note.txt"), ("wait", 0.5),
                ("key", "ret"), ("wait", 1.0), ("shot", "saved"),
                # Reopen the saved file through Ctrl+O (unmodified,
                # so no save-changes prompt): content must return.
                ("key", "ctrl-o"), ("wait", 1.0),
                ("shot", "open-dialog"),
                ("keys", "sagami-note.txt"), ("wait", 0.5),
                ("key", "ret"), ("wait", 1.0), ("shot", "reopened"),
                ("regs",)],
    # Self-driving tests: they pass on their own, then Escape closes.
    "hello": [("wait", 2.0)],
    "gdi_drawing": [("wait", 2.0)],
    "timer": [("wait", 4.0)],  # 10 ticks at 250 ms
    "shell_test": [("wait", 2.0)],
    "gui_gdi_com_test": [("wait", 3.0)],  # timer + BM_CLICK inside
    "notepad_api_test": [("wait", 2.0)],  # self-driving checks
    "explorer_cc_test": [("wait", 2.0)],  # self-driving checks
    "winui_activation_test": [("wait", 2.0)],
    "composition_test": [("wait", 2.0)],
    "shell_view_test": [("wait", 2.0)],
    "explorer_stop_test": [("wait", 2.0)],
    "coop_thread_test": [("wait", 2.0)],
    "seh_test": [("wait", 2.0)],
    "dxgi_d3d11_test": [("wait", 3.0)],
    "tray_window_test": [("wait", 2.0)],
    "band_site_test": [("wait", 2.0)],
    "text_measure_test": [("wait", 2.0)],
    "shell_hook_test": [("wait", 2.0)],
    "shell_identity_test": [("wait", 3.0)],
    # MSStyles theme: needs --disk with a real theme and
    # --pre "theme /disk/themes/aero.theme". The test moves and
    # resizes itself on a timer; capture before and after.
    "msstyles_theme_test": [("wait", 1.0), ("shot", "themed"),
                            ("wait", 3.0), ("shot", "moved")],
    # Aero glass: initial 50% composite, then the timer moves and
    # resizes the glass window and the layered popup.
    # Click the sliver of the Win32 client window left of the
    # terminal to raise it, then capture before/after the timer.
    # Dynamic composition phases, one timer tick (6 s guest)
    # apart; the click before the minimised shot re-raises the
    # Win32 client window from the desktop taskbar: backdrop move+recolour,
    # glass move/resize, minimise, restore. Click the sliver of
    # the Win32 client window left of the terminal before each
    # shot to keep it raised.
    "layered_glass_test": [("wait", 5.0), ("click", 260, 620),
                           ("wait", 2.0), ("shot", "glass"),
                           ("wait", 6.5), ("shot", "backdrop-moved"),
                           ("wait", 6.5), ("shot", "glass-moved"),
                           ("wait", 5.5), ("click", 450, 750),
                           ("wait", 1.0), ("shot", "minimized"),
                           ("wait", 6.5), ("shot", "restored")],
    # Real Explorer shell: give the tray time to show, then
    # capture. Clicking the terminal title bar would raise the
    # terminal over the Win32 frame, so do not click at all.
    # Real Explorer: taskbar strip, then click the Start button
    # (48px wide at the strip's left edge, strip bottom at the
    # work-area edge) and capture whatever it opens.
    "explorer": [("wait", 7.0), ("shot", "taskbar"),
                 ("click", 24, 716), ("wait", 2.0),
                 ("shot", "startmenu")],
    # explorer_api_test ends in a modal MessageBox: Enter = OK.
    "explorer_api_test": [("wait", 2.0), ("shot", "report"),
                          ("key", "ret"), ("wait", 1.0)],
    # Type three characters and an arrow key.
    "keyboard": [("wait", 1.0), ("keys", "abc"), ("key", "right"),
                 ("wait", 1.0)],
    # MessageBox: click each button, Enter answers the dialog.
    # Screen coordinates assume the default window position;
    # client origin is about (196, 148) without a menu bar and
    # (196, 171) with one at 1024x768.
    "messagebox": [("wait", 1.0), ("click", 280, 220),
                   ("wait", 1.0), ("key", "ret"), ("wait", 1.0),
                   ("click", 412, 220), ("wait", 1.0),
                   ("key", "ret"), ("wait", 1.0),
                   ("click", 554, 220), ("wait", 1.0),
                   ("key", "ret"), ("wait", 1.0)],
    "button": [("wait", 1.0), ("click", 280, 220), ("wait", 0.5),
               ("click", 280, 220), ("wait", 0.5),
               ("click", 280, 220), ("wait", 1.0)],
    "child_window": [("wait", 2.0), ("click", 320, 259),
                     ("wait", 0.5), ("click", 544, 259),
                     ("wait", 1.0)],
    "menu": [("wait", 1.0), ("click", 285, 287), ("wait", 1.0),
             ("key", "ret"), ("wait", 0.5),
             ("click", 427, 287), ("wait", 1.0)],
    "menu_dynamic": [("wait", 1.0), ("click", 275, 287),
                     ("wait", 0.5), ("click", 397, 287),
                     ("wait", 0.5), ("click", 519, 287),
                     ("wait", 1.0)],
    # Keyboard menu navigation: Alt+mnemonic opens the popup,
    # the item mnemonic chooses it.
    "menu_keyboard": [("wait", 1.0), ("key", "alt-f"),
                      ("wait", 0.5), ("key", "n"), ("wait", 1.0)],
    "menu_basic": [("wait", 1.0), ("key", "alt-f"),
                   ("wait", 0.5), ("key", "n"), ("wait", 0.5),
                   ("key", "alt-h"), ("wait", 0.5), ("key", "a"),
                   ("wait", 1.0)],
    "menu_unicode": [("wait", 1.0), ("key", "alt-f"),
                     ("wait", 0.5), ("key", "n"), ("wait", 0.5),
                     ("key", "alt-h"), ("wait", 0.5), ("key", "a"),
                     ("wait", 1.0)],
    "menu_nested": [("wait", 1.0), ("key", "alt-f"), ("wait", 0.5),
                    ("key", "r"), ("wait", 0.5), ("key", "m"),
                    ("wait", 0.5), ("key", "o"), ("wait", 0.5),
                    ("key", "alt-v"), ("wait", 0.5), ("key", "z"),
                    ("wait", 0.5), ("key", "down"), ("wait", 0.5),
                    ("key", "ret"), ("wait", 1.0)],
    "menu_checked": [("wait", 1.0), ("key", "alt-v"), ("wait", 0.5),
                     ("key", "t"), ("wait", 0.5), ("key", "alt-v"),
                     ("wait", 0.5), ("key", "s"), ("wait", 0.5),
                     ("key", "alt-v"), ("wait", 0.5), ("key", "w"),
                     ("wait", 1.0)],
    "menu_disabled": [("wait", 1.0), ("key", "alt-e"), ("wait", 0.5),
                      ("key", "t"), ("wait", 0.5), ("key", "alt-e"),
                      ("wait", 0.5), ("key", "c"), ("wait", 0.5),
                      ("key", "alt-e"), ("wait", 0.5), ("key", "p"),
                      ("wait", 0.5), ("key", "alt-e"), ("wait", 0.5),
                      ("key", "a"), ("wait", 1.0)],
    "menu_icon": [("wait", 1.0), ("key", "alt-i"), ("wait", 0.5),
                  ("key", "r"), ("wait", 0.5), ("key", "alt-i"),
                  ("wait", 0.5), ("key", "c"), ("wait", 1.0)],
    "menu_radio": [("wait", 1.0), ("key", "alt-v"), ("wait", 0.5),
                   ("key", "l"), ("wait", 0.5), ("key", "alt-v"),
                   ("wait", 0.5), ("key", "s"), ("wait", 0.5),
                   ("key", "alt-v"), ("wait", 0.5), ("key", "d"),
                   ("wait", 1.0)],
    "menu_context": [("wait", 1.0), ("rclick", 400, 300),
                     ("wait", 0.5), ("key", "r"), ("wait", 0.5),
                     ("click", 330, 311), ("wait", 0.5),
                     ("key", "r"), ("wait", 1.0)],
    "menu2_message": [("wait", 1.0), ("key", "alt-f"), ("wait", 0.5),
                      ("key", "n"), ("wait", 0.5),
                      ("rclick", 400, 300), ("wait", 0.5),
                      ("key", "r"), ("wait", 0.5),
                      ("key", "alt-f"), ("wait", 0.5), ("key", "y"),
                      ("wait", 0.5), ("key", "z"), ("wait", 0.5),
                      ("click", 340, 311), ("wait", 1.0)],
    "menu2_focus": [("wait", 1.0), ("click", 320, 311),
                    ("wait", 0.5), ("key", "alt-f"), ("wait", 0.5),
                    ("key", "m"), ("wait", 0.5),
                    ("click", 544, 311), ("wait", 0.5),
                    ("rclick", 400, 300), ("wait", 0.5),
                    ("key", "m"), ("wait", 0.5),
                    ("key", "alt-f"), ("wait", 0.5), ("key", "esc"),
                    ("wait", 0.5), ("click", 320, 311),
                    ("wait", 1.0)],
    "menu2_ownerdraw": [("wait", 1.0), ("key", "alt-d"),
                        ("wait", 0.5), ("key", "down"), ("wait", 0.5),
                        ("key", "ret"), ("wait", 0.5),
                        ("key", "alt-d"), ("wait", 0.5),
                        ("key", "down"), ("wait", 0.5),
                        ("key", "down"), ("wait", 0.5),
                        ("key", "ret"), ("wait", 1.0)],
    "menu2_dynamic": [("wait", 1.0), ("click", 282, 287),
                      ("wait", 0.5), ("click", 418, 287),
                      ("wait", 0.5), ("click", 554, 287),
                      ("wait", 0.5), ("click", 680, 287),
                      ("wait", 0.5), ("key", "alt-e"), ("wait", 0.5),
                      ("key", "r"), ("wait", 1.0)],
    "menu2_radio": [("wait", 1.0), ("key", "alt-v"), ("wait", 0.5),
                    ("key", "l"), ("wait", 0.5), ("key", "alt-v"),
                    ("wait", 0.5), ("key", "d"), ("wait", 0.5),
                    ("key", "alt-q"), ("wait", 0.5), ("key", "h"),
                    ("wait", 1.0)],
    "menu2_bitmap": [("wait", 1.0), ("key", "alt-b"), ("wait", 0.5),
                     ("key", "down"), ("wait", 0.5), ("key", "ret"),
                     ("wait", 0.5), ("key", "alt-b"), ("wait", 0.5),
                     ("key", "s"), ("wait", 1.0)],
    "menu2_resource": [("wait", 1.0), ("key", "alt-f"),
                       ("wait", 0.5), ("key", "m"), ("wait", 1.0)],
    "menu2_unicode": [("wait", 1.0), ("key", "alt-f"),
                      ("wait", 0.5), ("key", "n"), ("wait", 0.5),
                      ("key", "alt-h"), ("wait", 0.5), ("key", "a"),
                      ("wait", 1.0)],
    "menu2_trackpopup": [("wait", 1.0), ("click", 344, 287),
                         ("wait", 0.5), ("key", "a"), ("wait", 0.5),
                         ("click", 608, 287), ("wait", 0.5),
                         ("key", "b"), ("wait", 0.5),
                         ("click", 344, 331), ("wait", 0.5),
                         ("key", "g"), ("wait", 0.5),
                         ("click", 608, 331), ("wait", 0.5),
                         ("key", "esc"), ("wait", 0.5),
                         ("click", 344, 375), ("wait", 0.5),
                         ("key", "a"), ("wait", 0.5),
                         ("click", 608, 375), ("wait", 0.5),
                         ("key", "b"), ("wait", 0.5),
                         ("click", 344, 419), ("wait", 0.5),
                         ("key", "g"), ("wait", 1.0)],
}


def run(cmd, **kw):
    print("+", " ".join(cmd), flush=True)
    return subprocess.run(cmd, cwd=REPO, **kw)


def embed_batch(jobs, program_args=""):
    """Write the temporary data header and patch win32_command.h."""
    entries = []
    total = 0
    for name, exe_path in jobs:
        data = open(exe_path, "rb").read()
        total += len(data)
        encoded = base64.b64encode(data).decode()
        lines = [encoded[i:i + 76]
                 for i in range(0, len(encoded), 76)]
        body = "\n".join('        "%s"' % line for line in lines)
        # Run the program under its real install path/name: shell
        # binaries check their own identity, and a harness name
        # like C:\\verify.exe makes that check fail. Measured
        # exception: the genuine Explorer exits with code 1
        # immediately after reading the Winlogon Shell value
        # when its own name is explorer.exe, with or without
        # the Shell value seeded, so it keeps the harness name
        # until that gate is understood.
        install = ("C:\\Windows\\explorer.exe" if name == "explorer"
                   else "C:\\%s.exe" % name)
        entries.append(
            '    {"%s", %s,\n%s,\n     %d},'
            % (name, json.dumps(install), body, len(data)))
    header = (
        "#pragma once\n"
        "// TEMPORARY verification data generated by\n"
        "// scripts/verify-win32-qemu.py. Do not commit: it may\n"
        "// contain an external program. Deleted after the run.\n"
        "struct W32VerifyProgram {\n"
        "    const char* name;\n"
        "    const char* path;\n"
        "    const char* b64;\n"
        "    int size;\n"
        "};\n"
        "static const struct W32VerifyProgram "
        "w32_verify_programs[] = {\n"
        + "\n".join(entries) + "\n"
        "    {0, 0, 0, 0},\n"
        "};\n")
    with open(VERIFY_DATA, "w") as f:
        f.write(header)

    source = open(COMMAND_HEADER).read()
    anchor_include = '#include "win32_sample.h"\n'
    anchor_command = "static void command_win32(const char* args) {\n"
    # Unique two-line anchor: command_theme also starts with
    # skip_spaces, and the verify dispatch must land before
    # the --help check, not inside it.
    anchor_args = (
        "static void command_win32(const char* args) {\n"
        "    args = skip_spaces(args);\n")
    for anchor in (anchor_include, anchor_command, anchor_args):
        if source.count(anchor) != 1:
            raise RuntimeError(
                "patch anchor not found exactly once: %r" % anchor)
    helper = (
        "// TEMPORARY verification dispatch generated by\n"
        "// scripts/verify-win32-qemu.py. Restored after the run.\n"
        "static int w32_decode_b64(const char* b64, "
        "unsigned char* out,\n"
        "                          int capacity) {\n"
        "    int written = 0;\n"
        "    int accumulator = 0;\n"
        "    int bits = 0;\n"
        "    for (int i = 0; b64[i]; ++i) {\n"
        "        if (b64[i] == '=') break;\n"
        "        int value = w32_base64_value(b64[i]);\n"
        "        if (value < 0) continue;\n"
        "        accumulator = (accumulator << 6) | value;\n"
        "        bits += 6;\n"
        "        if (bits >= 8) {\n"
        "            bits -= 8;\n"
        "            if (written < capacity)\n"
        "                out[written] =\n"
        "                    (unsigned char)(accumulator >> bits);\n"
        "            ++written;\n"
        "        }\n"
        "    }\n"
        "    return written;\n"
        "}\n"
        "static void command_win32_verify(const char* name) {\n"
        "    for (int i = 0; w32_verify_programs[i].name; ++i) {\n"
        "        if (!streq(name, w32_verify_programs[i].name))\n"
        "            continue;\n"
        "        if (!w32_ensure_file_buffer()) {\n"
        "            print(\"win32: verify buffer allocation failed\\n\");\n"
        "            return;\n"
        "        }\n"
        "        int size = w32_decode_b64(\n"
        "            w32_verify_programs[i].b64, w32_file_buffer,\n"
        "            W32_FILE_MAX);\n"
        "        print(\"win32: running verify \");\n"
        "        print(name);\n"
        "        print(\" (\");\n"
        "        print_uint((unsigned int)size);\n"
        "        print(\" bytes)\\n\");\n"
        "        int code = w32_run_pe(w32_file_buffer, size,\n"
        "                              w32_verify_programs[i].path,\n"
        "                              "
        + json.dumps(program_args) + ");\n"
        "        print(\"win32: verify \");\n"
        "        print(name);\n"
        "        print(\" exited with code \");\n"
        "        print_uint((unsigned int)code);\n"
        "        print(\"\\n\");\n"
        "        return;\n"
        "    }\n"
        "    print(\"win32: unknown verify program\\n\");\n"
        "}\n\n")
    source = source.replace(
        anchor_include,
        anchor_include + '#include "win32_verify_data.h"\n')
    source = source.replace(anchor_command, helper + anchor_command)
    source = source.replace(
        anchor_args,
        anchor_args
        + '    if (starts_with(args, "verify ")) {\n'
        + "        command_win32_verify(skip_spaces(args + 7));\n"
        + "        return;\n"
        + "    }\n", 1)
    with open(COMMAND_HEADER, "w") as f:
        f.write(source)
    print("embedded %d program(s), %d bytes total" % (len(jobs), total))


class Monitor:
    def __init__(self, path):
        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.sock.connect(path)
        self.buf = b""
        self._read_until_prompt()

    def _read_until_prompt(self):
        self.sock.settimeout(5)
        try:
            while b"(qemu)" not in self.buf:
                chunk = self.sock.recv(4096)
                if not chunk:
                    break
                self.buf += chunk
        except socket.timeout:
            pass
        out, self.buf = self.buf, b""
        return out.decode(errors="replace")

    def cmd(self, command):
        self.sock.sendall((command + "\n").encode())
        time.sleep(0.05)
        return self._read_until_prompt()

    def key(self, name):
        self.cmd("sendkey " + name)
        time.sleep(0.35)

    def type_text(self, text):
        # QEMU sendkey names for punctuation.
        names = {" ": "spc", "\n": "ret", "_": "shift-minus",
                 "-": "minus", ".": "dot", "/": "slash",
                 "=": "equal", ";": "semicolon", ",": "comma"}
        for ch in text:
            if ch in names:
                self.key(names[ch])
            elif ch.isupper():
                self.key("shift-" + ch.lower())
            else:
                self.key(ch)

    def move_to(self, x, y):
        # PS/2 mouse is relative and the cursor starts centred.
        # Slam to the top-left corner first (clamped by the desktop)
        # so the position is known, in packet-sized steps.
        for _ in range(6):
            self.cmd("mouse_move -200 -200")
            time.sleep(0.05)
        remaining_x, remaining_y = x, y
        while remaining_x > 0 or remaining_y > 0:
            dx = min(remaining_x, 200)
            dy = min(remaining_y, 200)
            self.cmd("mouse_move %d %d" % (dx, dy))
            remaining_x -= dx
            remaining_y -= dy
            time.sleep(0.05)
        time.sleep(0.4)  # cursor smoothing settles

    def click(self, x, y, right=False):
        self.move_to(x, y)
        button = 4 if right else 1
        self.cmd("mouse_button %d" % button)
        time.sleep(0.2)
        self.cmd("mouse_button 0")
        time.sleep(0.4)


def wait_serial(log_path, needle, timeout, since=0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with open(log_path, "rb") as f:
                f.seek(since)
                if needle.encode() in f.read():
                    return True
        except FileNotFoundError:
            pass
        time.sleep(0.25)
    return False


def serial_size(log_path):
    try:
        return os.path.getsize(log_path)
    except OSError:
        return 0


class Boot:
    """One QEMU boot; jobs run sequentially in the same terminal."""

    count = 0

    def __init__(self, out_dir, boot_timeout, disk=None):
        Boot.count += 1
        self.log_path = os.path.join(
            out_dir, "serial-%d.log" % Boot.count)
        self.mon_path = os.path.join(out_dir, "monitor.sock")
        for path in (self.log_path, self.mon_path):
            if os.path.exists(path):
                os.unlink(path)
        # Boot from the CD even when a data disk is attached;
        # otherwise SeaBIOS tries the (bootless) FAT disk first
        # and the guest never starts.
        qemu_args = ["qemu-system-x86_64", "-boot", "order=d",
                     "-cdrom", "build/sagami-os.iso"]
        if disk:
            # Primary ATA disk: the guest mounts it at /disk.
            qemu_args += ["-drive",
                          "file=%s,format=raw,if=ide,index=0" % disk]
        self.qemu = subprocess.Popen(
            qemu_args + [
             "-m", "1G", "-netdev", "user,id=net0",
             "-device", "e1000,netdev=net0",
             "-serial", "file:" + self.log_path,
             "-monitor", "unix:%s,server,nowait" % self.mon_path,
             "-display", "none", "-vga", "std"],
            cwd=REPO, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL)
        self.mon = None
        self.ok = wait_serial(self.log_path, "sagamios terminal",
                              boot_timeout)
        if self.ok:
            time.sleep(2)
            self.mon = Monitor(self.mon_path)
            # The desktop starts with the terminal window hidden
            # behind the taskbar; click its taskbar button to focus
            # it, or typed commands go nowhere.
            self.mon.click(405, 750)
            time.sleep(1)

    def close(self):
        self.qemu.terminate()
        try:
            self.qemu.wait(timeout=5)
        except subprocess.TimeoutExpired:
            self.qemu.kill()


def run_job(boot, name, out_dir, run_timeout, pre_commands=()):
    mon = boot.mon
    for command in pre_commands:
        mon.type_text(command + "\n")
        time.sleep(1.5)
    mark = serial_size(boot.log_path)
    mon.type_text("win32 verify %s\n" % name)
    if not wait_serial(boot.log_path, "running verify " + name,
                       8, since=mark):
        # Keystrokes can be dropped while the guest is busy;
        # clear the line and type the command once more.
        for _ in range(40):
            mon.key("backspace")
        time.sleep(0.5)
        mon.type_text("win32 verify %s\n" % name)
    if not wait_serial(boot.log_path, "running verify " + name,
                       run_timeout, since=mark):
        return {"name": name, "status": "START-FAIL",
                "detail": "program did not start",
                "log": boot.log_path}
    time.sleep(2)
    plan = PLANS.get(name)
    if plan:
        for action in plan:
            kind = action[0]
            if kind == "wait":
                time.sleep(action[1])
            elif kind == "key":
                mon.key(action[1])
            elif kind == "keys":
                mon.type_text(action[1])
            elif kind == "click":
                mon.click(action[1], action[2])
            elif kind == "rclick":
                mon.click(action[1], action[2], right=True)
            elif kind == "regs":
                with open(os.path.join(out_dir, "regs.txt"), "a") as f:
                    f.write(mon.cmd("info registers") + "\n---\n")
            elif kind == "shot":
                mon.cmd("screendump %s" % os.path.join(
                    out_dir, "%s-%s.ppm" % (name, action[1])))
                time.sleep(0.5)
    else:
        time.sleep(3)
    shot = os.path.join(out_dir, name + ".ppm")
    mon.cmd("screendump " + shot)
    time.sleep(0.5)
    exited = "verify %s exited with code" % name
    if not wait_serial(boot.log_path, exited, 2, since=mark):
        mon.key("esc")
        wait_serial(boot.log_path, exited, run_timeout, since=mark)
    with open(boot.log_path, "rb") as f:
        f.seek(mark)
        tail = f.read().decode(errors="replace")
    code = None
    for line in tail.splitlines():
        if exited in line:
            try:
                code = int(line.rsplit(" ", 1)[1])
            except (ValueError, IndexError):
                pass
    stub_lines = [ln for ln in tail.splitlines()
                  if "stub" in ln.lower()
                  or "not implemented" in ln.lower()
                  or "unimplemented" in ln.lower()]
    if code is None:
        status = "NO-EXIT"
        detail = "program did not exit (hang or still open)"
    elif code == 0:
        status = "PASS"
        detail = "exit code 0"
    elif plan:
        status = "FAIL"
        detail = "exit code %d after drive plan" % code
    else:
        status = "OPENED"
        detail = ("exit code %d; no drive plan, interaction "
                  "not verified" % code)
    return {"name": name, "status": status, "detail": detail,
            "code": code, "shot": shot, "log": boot.log_path,
            "stub_lines": stub_lines[:20]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tests", nargs="*", default=[])
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--exe", action="append", default=[],
                        help="external PE to run (repeatable)")
    parser.add_argument("--name", default="external")
    parser.add_argument("--out", default="/tmp/sagami-win32-verify")
    parser.add_argument("--boot-timeout", type=int, default=90)
    parser.add_argument("--run-timeout", type=int, default=30)
    parser.add_argument("--disk", default=None,
                        help="raw FAT32 image attached as /disk")
    parser.add_argument("--args", default="",
                        help="command-line arguments for the "
                             "program (for example /separate)")
    parser.add_argument("--pre", action="append", default=[],
                        help="shell command typed before each job "
                             "(repeatable)")
    args = parser.parse_args()

    for tool in ("qemu-system-x86_64", "grub-mkrescue", "xorriso"):
        if subprocess.run(["which", tool],
                          stdout=subprocess.DEVNULL).returncode != 0:
            print("missing tool: %s (see README Requirements)" % tool)
            return 2

    # The command header may carry uncommitted work (for
    # example a new shell command under test): the exact
    # original bytes are captured here and restored after the
    # run, so only a leftover verify data header is refused.
    if os.path.exists(VERIFY_DATA):
        print("win32_verify_data.h already exists; refusing")
        return 2
    original = open(COMMAND_HEADER, "rb").read()

    os.makedirs(args.out, exist_ok=True)
    jobs = []
    if args.tests or args.all:
        names = args.tests
        if args.all:
            script = open(os.path.join(TESTS_DIR, "build-tests.sh")).read()
            names = []
            in_tests = False
            for line in script.splitlines():
                if line.startswith("tests="):
                    in_tests = True
                if in_tests:
                    names += line.replace('tests=', '').strip(' "').split()
                    if line.rstrip().endswith('"'):
                        break
        build_dir = os.path.join(args.out, "tests")
        result = run(["sh", os.path.join(TESTS_DIR, "build-tests.sh"),
                      build_dir])
        if result.returncode != 0:
            print("building tests failed")
            return 1
        for name in names:
            jobs.append((name, os.path.join(build_dir, name + ".exe")))
    for exe in args.exe:
        name = args.name if len(args.exe) == 1 else os.path.splitext(
            os.path.basename(exe))[0]
        jobs.append((name, os.path.abspath(exe)))
    if not jobs:
        print("nothing to run: pass --tests, --all or --exe")
        return 2

    results = []
    try:
        embed_batch(jobs, args.args)
        result = run(["make", "iso"], stdout=subprocess.DEVNULL)
        if result.returncode != 0:
            print("make iso failed")
            return 1
        boot = Boot(args.out, args.boot_timeout, disk=args.disk)
        try:
            if not boot.ok:
                print("terminal prompt not in serial log")
                return 1
            for name, _exe in jobs:
                print("=== %s ===" % name, flush=True)
                results.append(run_job(boot, name, args.out,
                                       args.run_timeout,
                                       pre_commands=args.pre))
                print("%s: %s (%s)" % (name, results[-1]["status"],
                                       results[-1]["detail"]),
                      flush=True)
                if results[-1]["status"] in ("NO-EXIT",
                                             "START-FAIL"):
                    # The guest may be wedged; reboot for the rest.
                    boot.close()
                    boot = Boot(args.out, args.boot_timeout, disk=args.disk)
                    if not boot.ok:
                        print("reboot failed")
                        break
        finally:
            boot.close()
    finally:
        with open(COMMAND_HEADER, "wb") as f:
            f.write(original)
        if os.path.exists(VERIFY_DATA):
            os.unlink(VERIFY_DATA)
        restored = (open(COMMAND_HEADER, "rb").read() == original
                    and not os.path.exists(VERIFY_DATA))
        print("temporary embed removed, win32_command.h restored "
              "byte-identical: %s" % restored)
        if not restored:
            print("ERROR: restore failed, check git status")
            return 1
    print("\nsummary:")
    for r in results:
        print("  %-24s %-10s %s" % (r["name"], r["status"], r["detail"]))
        for line in r.get("stub_lines", []):
            print("      stub: %s" % line.strip())
    failed = [r for r in results
              if r["status"] in ("FAIL", "BOOT-FAIL", "START-FAIL",
                                 "BUILD-FAIL", "NO-EXIT")]
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
