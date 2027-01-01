# SagamiOS

SagamiOS is a small experimental x86-64 operating system with a GRUB
Multiboot2 boot path, a framebuffer desktop, PS/2 input, a simple userland,
and a kernel-integrated terminal. GRUB enters the kernel in 32-bit protected
mode, and the boot stub switches the CPU to 64-bit long mode before calling
the kernel.

![SagamiOS desktop screenshot](docs/1.png)

## Features

- 64-bit freestanding kernel (long mode) booted by GRUB Multiboot2
- 4-level paging with an identity-mapped kernel and a separate user region
- ELF64 userland programs loaded from an image embedded in the kernel
- Framebuffer-based desktop with wallpaper rendering
- Movable, resizable, minimizable, maximizable, and closable windows
- Draggable desktop icons (native and Python apps on one grid):
  drag to move, release to snap to the nearest free cell so icons
  never overlap, click without moving to launch. Positions are
  saved to `/tmp/desktop-icons.txt` on every drop and reloaded when
  the desktop restarts; the only writable filesystem is the `/tmp`
  tmpfs, so positions do not survive a reboot yet
- Google Material Icons (Apache-2.0, see NOTICE) for window buttons,
  titlebars, the topbar, taskbar, desktop and context menu, drawn by
  a hand-written SVG path parser/rasteriser (`kernel/src/SvgPath.cpp`,
  ported from the SagamiOS-Rust parser via SagamiLinux)
- Bundled desktop apps with a shared flat theme (Light / Blue /
  Graphite), status bars and keyboard control: Terminal (session tab,
  clear / scroll / history actions), Files (real VFS browsing with
  selection, preview, and create/delete in `/tmp`), Settings (theme,
  display modes, input and live system values), About (overview /
  system / storage tabs with live values), System Monitor (process
  table with End Task, memory meter and history graph), Paint
  (96x64 canvas, pen / eraser / fill / line, undo, save/load to
  `/tmp/paint.sgp`), Minesweeper (three difficulties, flags, chord,
  timer and best times) and the DOOM client window
- PS/2 keyboard and mouse input, including wheel scrolling
- Custom cursor assets generated from `.cur` files
- Two bitmap fonts baked from TrueType at build time with FreeType:
  M PLUS 1 Medium (proportional) for the desktop UI and tkinter, and
  Cascadia Mono for terminal text. Cascadia Mono is the open font
  closest to Consolas, the face Windows cmd uses; Consolas itself
  cannot be redistributed. Both fonts are SIL OFL 1.1 (see
  fonts/MPLUS1-OFL.txt and fonts/CascadiaMono-OFL.txt) and are stored
  base64-encoded in fonts/ so the repository stays text-only.
  Glyphs cover printable ASCII plus kana and common Japanese
  punctuation (Noto Sans CJK JP subset); kanji glyphs are not
  included yet and render as "?"
- Userland ELF loading with a small shell
- Basic virtual filesystem and device entries
- Writable ramfs at `/tmp` (create/write/truncate/rename/unlink, lost
  on reboot), `/dev/null`, `/dev/zero`, `/dev/full`, `/dev/random`,
  `/dev/urandom`, `/dev/tty`, `/dev/rtc`, and `/proc` + `/etc` files
  (cpuinfo, uptime, mounts, loadavg, interrupts, os-release, ...)
- Syscalls: mkdir/unlink/rename/getpid/dup/access/getuid/getgid/
  yield/getrandom/umask/lseek/pipe on top of the original set
- Network stack: ARP, IPv4, ICMP echo/ping, UDP, DHCP client
  (bound at boot, gateway ping checked), DNS resolver with TTL
  cache, and a TCP client with retransmission
- USB: common core with UHCI/OHCI/EHCI/xHCI host controllers,
  hubs with hot-plug, HID keyboard/mouse/tablet, mass storage
  (BOT/SCSI), CDC-ACM/FTDI serial, and printer class drivers
- DOOM: key release/repeat, mouse, sound effects and MUS music
  through `/dev/dsp`, settings/saves persisted in ramfs
- Shell commands: touch/mkdir/rm/mv/cp/head/tail/wc/grep/seq/rev/
  basename/dirname/df/id/arch/nproc/hexdump/cal/env/hostname and
  `echo text > /tmp/file` redirection
- Python: a built-in `python` shell command (REPL, `-c`, script
  files) running an original Python 3 subset interpreter with
  classes/inheritance/`super()`, a tkinter-compatible GUI API
  (`class App(tk.Tk)`, Toplevel, Menu, Scrollbar, PhotoImage;
  `python --gui-demo`), and a PyQt5/PyQt6-compatible GUI API
  (`QApplication`, `QMainWindow`, widgets, layouts,
  signals/slots, dialogs; `python --pyqt-demo`; not Qt itself),
  plus six bundled apps (Notepad, Calculator, Todo, Clock,
  PyFiles, PyQt demo) launchable from the desktop
  icons, the right-click menu, or `python --app NAME`;
  see `userland/python/README.md`
- Win32 compatibility: real 64-bit PE programs run through a
  PE loader plus user32/gdi32/kernel32 compatibility layer in the
  terminal (`win32` runs a bundled sample .exe, `win32 path.exe`
  runs one from the filesystem); the program's own window is drawn
  with a Windows 7 Aero frame. x64 SEH (including C++ exceptions
  through `__C_specific_handler`), cooperative threads, COM
  activation for the built-in shell classes, and a DXGI/D3D11
  subset (device/context, swap chain, CPU rasteriser; DXBC
  shaders are validated, not executed) are implemented.
  Layered windows (`SetLayeredWindowAttributes`,
  `UpdateLayeredWindow` per-pixel alpha), DWM blur-behind,
  translucent Aero captions and soft window shadows composite
  on the CPU through per-window surfaces; see
  `docs/compositor.md`. A real
  Windows Notepad.exe (your own licensed copy, never bundled)
  starts in QEMU with menu bar, text input, Ctrl+S/O, file
  dialogs, clipboard, multi-line scrolling, font scaling,
  selection and caret; see `docs/notepad-compatibility.md`
  (301/301 imports implemented). A real Windows 10 Explorer.exe
  (also never bundled) loads, runs its shell thread, and creates
  the `Shell_TrayWnd` window: its `WM_CREATE` handler now runs
  through Start/TrayButton/search-control child creation,
  composition-host initialisation, the Search registry watcher,
  MUI string-block synthesis for tray button titles, the News
  and interests control (Storage/FileIO/Json) and TrayNotify
  child creation, but still returns -1 before sizing/showing
  the tray (1,115 of 1,292 imports implemented), and the
  taskbar is not
  yet sized, shown or painted, and the desktop icons and file
  manager window are not reached; see
  `docs/explorer-compatibility.md`. 32-bit/.NET programs are not
  supported yet; see `docs/win32-compatibility.md`
- Display and rendering are two independent basic systems
  (BasicDisplay / BasicRender, modelled on Microsoft's Basic
  Display Adapter / Basic Render Driver): the firmware or
  virtual framebuffer guarantees scanout and a software
  renderer guarantees drawing, with vendor drivers able to
  replace either side later. Intel/NVIDIA GPUs are identified
  in detail (generation, BARs, PCI capabilities, link state,
  Intel stolen memory reserved), and HD Graphics 620 has
  initialisation precondition checks plus an opt-in read-only
  MMIO probe, but no GPU is initialised: no modesetting,
  hardware acceleration, Vulkan (skeleton only, zero devices)
  or DirectX 9-12 on real GPUs yet, and real Intel/NVIDIA
  hardware is unverified; see `docs/gpu.md`
- Linux compatibility: statically linked Linux x86-64 ELF programs
  (ET_EXEC and PIE) run under a Linux syscall personality with
  argc/argv/envp/auxv; a glibc static-PIE hello (printf/malloc/
  fopen) is verified in QEMU. Dynamic linking, fork/exec, threads
  and signal delivery are not supported yet; see
  `docs/linux-compatibility.md`
- RTC-backed date/time display
- SMP application-processor startup (APs park; scheduler is BSP-only)
- SMEP/SMAP with stac/clac user-copy windows where the CPU supports them
- UHCI USB boot keyboard/mouse, AHCI SATA disk read/write, HD Audio
  output (48 kHz s16 stereo) drivers, all polling-based
- DOOM (doomgeneric) as a userland program; see `userland/doom/`

## Repository Layout

```text
apps/        Application entry points
cursors/     Cursor assets used by the desktop
docs/        Documentation and screenshots
fonts/       Font assets
grub/        GRUB configuration
kernel/      Kernel source, architecture code, and linker script
scripts/     Convenience build/run scripts
tools/       Asset generation tools
userland/    User programs and syscall helpers
wallpaper/   Wallpaper assets
```

Generated files are written to `build/` (including `build/generated/`).

## Requirements

The build is designed for Linux or WSL with common x86 OS development tools.

On Ubuntu / WSL:

```sh
sudo apt update
sudo apt install -y build-essential grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86 libfreetype-dev pkg-config
```

The generated font data requires FreeType development files. QEMU is only
needed when running the OS locally.

## Build

Build the kernel ELF:

```sh
make
```

Build a bootable ISO:

```sh
make iso
```

The ISO is written to:

```text
build/sagami-os.iso
```

## Run in QEMU

The recommended launcher builds the terminal userland program into the kernel
image, creates the ISO, and starts QEMU:

```sh
./scripts/run-qemu-wsl.sh
```

You can also run the Makefile target directly:

```sh
make run-qemu
```

For UEFI firmware, use the OVMF target instead:

```sh
make run-qemu-uefi
```

This needs `grub-efi-amd64-bin` at ISO build time and an OVMF firmware
image at `/usr/share/OVMF/OVMF_CODE.fd` (override with `OVMF_CODE=...`).
`GRUB_MKRESCUE=...` overrides the `grub-mkrescue` binary used for the ISO.

## Windows

On Windows, `run.bat` boots the ISO in QEMU for Windows (legacy BIOS
by default, `run.bat uefi` for UEFI; it finds QEMU in `PATH` or in
`C:\Program Files\qemu` automatically), and `build.bat` builds the ISO
inside WSL2. Writing the ISO to a USB stick for a real PC (Rufus, DD
Image mode) is covered there too. See
[docs/windows.md](docs/windows.md) for the full guide.

## Boot Smoke Test

```sh
make test-qemu
```

This builds the ISO, boots it headless in QEMU, and checks the serial log
for the terminal prompt without CPU exceptions. The same check runs in CI.
Builds are reproducible by default; set `SOURCE_DATE_EPOCH` to stamp the
build ID from a fixed time.

## Display Resolution

SagamiOS asks GRUB for a 1024x768x32 graphics mode by default and keeps that
framebuffer for the kernel. The Settings app shows the active resolution.

You can request a specific boot framebuffer mode when building:

```sh
BOOT_WIDTH=1280 BOOT_HEIGHT=720 make iso
```

Changing physical resolution after boot is not implemented yet. That will need
a native VBE/GOP or device-specific mode-setting driver instead of only using
the framebuffer handed over by GRUB.

## Userland Program Selection

`USER_PROGRAM` selects the userland ELF that is embedded as the init program.
The Makefile default is `terminal`.

Examples:

```sh
USER_PROGRAM=terminal SAGAMI_RUN_INIT_ELF=1 make iso
USER_PROGRAM=probe SAGAMI_RUN_INIT_ELF=1 make iso
```

Application sources are resolved from `apps/<name>.c` first, then from
`userland/<name>/main.c`.

## Terminal Commands

The built-in terminal currently supports:

```text
help       show commands
clear      clear the terminal
echo       print text
date       show current date and time
uname      show system name
pwd        show current directory
ls         list virtual filesystem entries
ls /dev    list virtual devices
cat        show known virtual files
sysinfo    show system summary
reboot     reboot the system
whoami     show current user
python     Python REPL, or python file.py / python -c "code"
win32      run a 64-bit Win32 program (bundled sample if no path)
```

## Python

The terminal includes a `python` command (alias `python3`) backed by
a small original Python 3 subset interpreter in `userland/python/`
(not CPython or MicroPython; no third-party code). It supports an
interactive REPL, `-c` one-liners, and running script files such as
`/tmp/hello.py` with arguments in `sys.argv`:

```text
python --demo
python --gui-demo
python --pyqt-demo
python --apps
python --app notepad   # or just: notepad / calc / todo / clock / pyfiles
echo print('hello') > /tmp/hello.py
python /tmp/hello.py
python -c "print(sum(range(101)))"
```

Variables, arithmetic, `if`/`for`/`while`, functions with recursion
and closures, classes with inheritance and `super()`,
lists/strings/dicts/sets, comprehensions, f-strings,
`try`/`except`, file I/O under `/tmp`, and the `math`, `sys`, `os`,
`time`, `random`, and `string` modules work. `import tkinter`
also works, including the usual `class App(tk.Tk)` pattern:
GUI programs (Label/Button/Entry/Canvas/Toplevel/Menu/Scrollbar/
PhotoImage, pack/grid/place, messagebox, mainloop) open in the
desktop client window with real pointer and keyboard input.
`from PyQt6.QtWidgets import ...` (and the PyQt5 spellings) also
works: QApplication/QMainWindow, the common widgets, box/grid/
form layouts, signals/slots with `pyqtSignal`, menus, timers and
the standard dialogs, as a Python-level compatibility layer on
top of the tkinter layer. Buttons draw the light Fusion-style
bevel real PyQt uses (gradient face, hover lightening, sunken
pressed/checked state, blue default-button border, grey disabled
label; flat tool buttons gain a face on hover), while tkinter
buttons get the same bevel in the dark desktop theme. It is not
Qt/PyQt itself and does not
cover QtNetwork/QtSql/model-view/.ui files; the exact range is
documented in `userland/python/README.md`.
Generators, `async`, and the wider standard library do not;
`userland/python/README.md` documents the exact supported range.

Six practical programs are bundled in
`userland/python/apps/` and embedded into the shell: **Notepad**
(open/save/find/word count), **Calculator** (keypad, history saved
to `/tmp/calc-history.txt`), **Todo** (tasks persisted in
`/tmp/todo.txt`), **Clock** (analog/digital RTC clock, stopwatch,
timer), **PyFiles** (browse/preview/create/rename/delete), and a
**PyQt demo** (`python --pyqt-demo`).
Launch them from the desktop icons above the taskbar, from the
right-click menu, with `python --app NAME`, or with the shell
commands `notepad`, `calc`, `todo`, `clock`, `pyfiles`. A desktop
launch queues behind a running program and runs at the next shell
prompt; while a client window (DOOM or a Python GUI) is open, the
icon brings that window forward instead. Saved data lives on the
ramfs under `/tmp`, so it is cleared on reboot.

## Linux compatibility

Statically linked Linux x86-64 ELF programs run under a Linux
syscall personality (read/write/openat/mmap/brk/arch_prctl/uname
and more, with `-ENOSYS` for the rest), including PIE binaries
and a glibc static-PIE program using printf/malloc/fopen.
`docs/linux-compatibility.md` lists what works and what does not
(dynamic linking, fork/exec, threads, signal delivery, sockets).

## DOOM

DOOM runs as the embedded userland program with a WAD supplied as a
Multiboot2 module, composited by the desktop inside its own window
(windowed mode; the window opens on the first frame and receives
keyboard input while focused). No WAD is bundled: use Freedoom
(freely licensed) or your own IWAD.

```sh
make USER_PROGRAM=doom DOOM_WAD=/path/to/freedoom1.wad iso
make run-qemu
```

The first build fetches the doomgeneric sources (GPL-2.0-or-later,
not vendored in this Apache-2.0 tree) into `build/doomgeneric/`.
See `userland/doom/README.md` for licensing and controls. Verified
in QEMU with Freedoom Phase 1 reaching gameplay in the DOOM window; sound and
savegames are not wired up yet.

## Clean

Remove build products and generated assets:

```sh
make clean
```

## License

SagamiOS is licensed under the Apache License 2.0. In short, you may use,
modify, and distribute the source code, including for private or commercial
projects, as long as you follow the license terms and keep the required notices.
See [LICENSE](LICENSE) for the full text.

## Notes

SagamiOS is currently under active development. Many parts of the system are
still experimental, including the desktop, terminal, filesystem, and userland
ABI, so behavior may change frequently as the OS evolves.
