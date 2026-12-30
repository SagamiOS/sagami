# SagamiOS on Windows

This guide covers the three ways to use SagamiOS from Windows:

1. **Try it in QEMU** — no build needed if you have a `sagami-os.iso`.
2. **Build it yourself** — the build runs inside WSL2 (`build.bat`).
3. **Boot it on a real PC** — write the ISO to a USB stick with Rufus.

> Status: the batch files below follow the standard QEMU for Windows
> layout (`C:\Program Files\qemu`, firmware in `share\`) and the same
> QEMU options as the Linux/WSL launcher, but they have not yet been
> verified end-to-end on a Windows machine. If a step behaves
> differently on your PC, please report the exact message you saw.

## 1. Try it in QEMU

### Install QEMU

QEMU does not publish its own Windows installer; the
[QEMU download page](https://www.qemu.org/download/#windows) links to
the 64-bit Windows builds at <https://qemu.weilnetz.de/w64/>. Either
install from there, or use winget:

```bat
winget install --id SoftwareFreedomConservancy.QEMU -e
```

Keep the default install folder (`C:\Program Files\qemu`) unless you
have a reason to change it. You do **not** need to add QEMU to `PATH`:
`run.bat` looks in `PATH` first and then in the usual install folders
(`C:\Program Files\qemu`, `C:\msys64\ucrt64\bin`, and a few others).
MSYS2 users can instead install `mingw-w64-ucrt-x86_64-qemu` with
pacman; that location is searched too.

### Get an ISO

Either use a prebuilt `sagami-os.iso`, or build one (section 2).
Place it at `build\sagami-os.iso` or next to `run.bat`, or pass its
path explicitly.

### Run

Double-click `run.bat`, or from a terminal in this folder:

```bat
run.bat                 :: legacy BIOS boot (default)
run.bat uefi            :: UEFI boot (OVMF/EDK2 firmware)
run.bat bios D:\isos\sagami-os.iso
run.bat uefi D:\isos\sagami-os.iso -m 2G
```

Anything after the ISO path is passed to QEMU unchanged. The guest
gets 1 GB of RAM, an e1000 network card on QEMU user networking, and
its serial log goes to the console window. Close the QEMU window to
stop SagamiOS.

**BIOS vs UEFI:** both boot the same ISO — `grub-mkrescue` produces a
hybrid image with a BIOS (El Torito/MBR) and a UEFI (ESP) boot entry,
as long as `grub-efi-amd64-bin` was installed when the ISO was built.
UEFI mode needs the firmware file that ships with QEMU for Windows,
`share\edk2-x86_64-code.fd` under the QEMU folder; `run.bat` finds it
automatically and keeps a writable copy of the variable store at
`%TEMP%\sagami-os-ovmf-vars.fd` (delete that file to reset UEFI
variables). If the firmware is missing, `run.bat uefi` says so and
BIOS mode still works.

Optional environment variables:

| Variable | Meaning |
| --- | --- |
| `QEMU` | Full path to `qemu-system-x86_64.exe`, overrides the search |
| `OVMF_CODE` | Full path to the UEFI firmware file (`edk2-x86_64-code.fd` / `OVMF_CODE.fd`) |
| `SAGAMI_MEMORY` | Guest memory, default `1G` |
| `SAGAMI_ACCEL` | QEMU accelerator, e.g. `whpx` (see below) |
| `SAGAMI_NO_PAUSE` | Set to `1` to never pause before the window closes |

Example:

```bat
set QEMU=D:\tools\qemu\qemu-system-x86_64.exe
run.bat uefi
```

**Acceleration (optional, untested):** by default QEMU uses TCG
software emulation, which is slow but works everywhere. If the
*Windows Hypervisor Platform* Windows feature is enabled, you can try
hardware acceleration with `set SAGAMI_ACCEL=whpx` before `run.bat`.
If QEMU then fails to start, clear it again with `set SAGAMI_ACCEL=`.

**Paths with commas:** QEMU option parsing treats commas specially, so
keep the ISO and QEMU paths free of commas. Spaces are fine.

## 2. Build it yourself (WSL2)

The SagamiOS build needs a Linux toolchain (gcc, GRUB, xorriso,
FreeType), so on Windows it runs inside WSL2. There is no native
Windows (MSVC/MinGW) build.

One-time setup, from an administrator PowerShell or Command Prompt:

```bat
wsl --install -d Ubuntu
```

Restart Windows if asked, open Ubuntu once to create your Linux user,
then install the build tools inside Ubuntu:

```sh
sudo apt update
sudo apt install -y build-essential grub-pc-bin grub-efi-amd64-bin xorriso mtools qemu-system-x86 libfreetype-dev pkg-config
```

(`grub-efi-amd64-bin` is what gives the ISO its UEFI boot entry;
without it the ISO boots with legacy BIOS only. `qemu-system-x86`
inside WSL is optional — `run.bat` uses the Windows QEMU.)

Then, in this folder on Windows:

```bat
build.bat           :: builds build\sagami-os.iso
build.bat check     :: only checks WSL and the build tools
build.bat clean     :: removes build products
build.bat iso BOOT_WIDTH=1280 BOOT_HEIGHT=720
run.bat             :: boot the result
```

`build.bat` never installs anything by itself: if tools are missing
it prints the `apt` command above and stops.

Notes:

- Building in a folder on a Windows drive (`C:\...`, `D:\...`) works,
  but building inside the WSL filesystem (for example `~/sagami-os`
  in Ubuntu) is noticeably faster. If you clone inside WSL, copy
  `build/sagami-os.iso` out afterwards, or start it from WSL with
  `./scripts/run-qemu-wsl.sh`.
- Line endings are pinned by `.gitattributes` (`.bat` files CRLF,
  shell scripts and the Makefile LF), so a Windows Git checkout with
  `core.autocrlf` enabled does not break the WSL build.

## 3. Boot it on a real PC (USB stick)

SagamiOS is experimental. Try it in QEMU first, and use a spare USB
stick: **writing the ISO erases everything on the stick.**

1. Get `sagami-os.iso` (prebuilt, or `build.bat` above).
2. Install [Rufus](https://rufus.ie/) and insert the USB stick.
3. In Rufus, select the stick under **Device** — double-check it is
   the stick and not another drive.
4. Under **Boot selection**, choose `sagami-os.iso`.
5. Click **START**. If Rufus asks about the write mode for this
   ISOHybrid image, choose **DD Image mode**: it writes the image
   byte-for-byte, which preserves the GRUB BIOS+UEFI hybrid layout
   exactly as built. (ISO Image mode extracts the files and installs
   its own bootloader; that is not what this image expects.)
6. Confirm the data-loss warning, wait for the write to finish, then
   eject the stick safely.
7. Boot the target PC from the stick: open its boot menu (often
   `F12`, `F8`, `Esc`, or `Del` during power-on — it varies by
   vendor) and pick the USB device. On UEFI PCs, pick the entry
   **without** a "UEFI:" prefix for legacy BIOS boot, or the
   "UEFI: <stick>" entry for UEFI boot; both are on the stick.

Cautions:

- **Secure Boot:** the GRUB image in the ISO is not signed for Secure
  Boot. If the PC refuses to boot the stick in UEFI mode, either use
  the legacy BIOS/CSM entry or temporarily disable Secure Boot in the
  firmware setup.
- After DD-mode writing, Windows may show the stick as tiny,
  unformatted, or ask to format it — that is expected; do not format
  it if you still want to boot from it. To reuse the stick normally
  afterwards, run Rufus again with **Boot selection: Non bootable**,
  or repartition it in Disk Management.
- Hardware support is limited (PS/2 and USB HID input, firmware
  framebuffer display, AHCI SATA read, HD Audio, e1000-class
  networking in QEMU). I2C touchpads, NVMe/eMMC storage, Wi-Fi and
  most modern wired network adapters are not driven, and SATA
  controllers must be in AHCI mode, not RAID/RST. A real PC may
  boot to the desktop with some devices not working, or not boot
  at all; real-hardware behaviour is not verified for any specific
  machine. Nothing is written to the PC's disks: the writable
  filesystem is a ramdisk that is lost on reboot. See
  [real-hardware.md](real-hardware.md) for firmware settings,
  expectations and troubleshooting.

## Troubleshooting

| Symptom | What to check |
| --- | --- |
| `qemu-system-x86_64.exe was not found` | Install QEMU (section 1), or `set QEMU=<full path>` |
| `sagami-os.iso was not found` | Build it with `build.bat`, or pass the ISO path: `run.bat bios D:\sagami-os.iso` |
| `UEFI firmware was not found` | Reinstall QEMU with default components, set `OVMF_CODE`, or use `run.bat bios` |
| QEMU window opens but stays black | Wait a few seconds for GRUB; try the other mode (`bios` vs `uefi`) |
| `wsl.exe was not found` / no distribution | `wsl --install -d Ubuntu`, start Ubuntu once, retry `build.bat` |
| Build lists missing tools | Run the printed `apt install` command inside Ubuntu |
| USB stick does not boot | Rewrite with Rufus in DD Image mode; check boot-menu entry and Secure Boot (section 3) |
