# SagamiOS

SagamiOS is a small experimental x86 operating system with a GRUB Multiboot2
boot path, a framebuffer desktop, PS/2 input, a simple userland, and a
kernel-integrated terminal.

![SagamiOS desktop screenshot](docs/1.png)

## Features

- 32-bit freestanding kernel booted by GRUB Multiboot2
- Framebuffer-based desktop with wallpaper rendering
- Movable, resizable, minimizable, maximizable, and closable windows
- Terminal, Files, Settings, and About windows
- PS/2 keyboard and mouse input, including wheel scrolling
- Custom cursor assets generated from `.cur` files
- DejaVu Sans Mono bitmap font data generated from FreeType
- Userland ELF loading with a small shell
- Basic virtual filesystem and device entries
- RTC-backed date/time display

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

Generated files are written to `build/`, `kernel/generated/`, and
`kernel/include/sagami/kernel/generated/`.

## Requirements

The build is designed for Linux or WSL with common x86 OS development tools.

On Ubuntu / WSL:

```sh
sudo apt update
sudo apt install -y build-essential grub-pc-bin xorriso mtools qemu-system-x86 libfreetype-dev pkg-config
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
The default in the Makefile is `init`, while `run-qemu-wsl.sh` defaults to
`terminal`.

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
```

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
