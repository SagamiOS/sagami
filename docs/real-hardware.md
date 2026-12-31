# SagamiOS on a real PC

SagamiOS is developed and tested in QEMU. The boot path and drivers
are written to also run on real x86-64 PCs, but real-hardware
behaviour is **not verified** for any specific machine: firmware
varies, and a PC may boot to the desktop with some devices missing,
or not boot at all. This page describes what to expect and how to
maximise the chance of a successful boot.

## Boot media

`make iso` produces a hybrid ISO (`build/sagami-os.iso`) with both a
legacy BIOS (El Torito/MBR) and a UEFI (ESP) GRUB boot entry, as
long as `grub-efi-amd64-bin` was installed at build time; the build
now fails instead of silently producing a BIOS-only image
(`BIOS_ONLY=1 make iso` overrides).

Write the ISO to a USB stick **byte-for-byte** (Rufus "DD Image
mode", or `dd` on Linux). Extracting the files onto a FAT stick
(ISO Image mode) does not preserve the hybrid layout. Writing the
stick erases it.

## Firmware settings

- **Secure Boot must be off** for UEFI boot: the GRUB image in the
  ISO is not signed. Alternatively use the legacy BIOS/CSM entry
  if the firmware offers one. Many recent laptops are UEFI-only
  (no CSM), so disabling Secure Boot is the usual path.
- Pick the USB stick in the firmware boot menu. On UEFI machines
  the entry is usually labelled `UEFI: <stick>`.
- The GRUB menu shows for 3 seconds. The default entry uses the
  firmware's native display mode. If the screen stays black or the
  desktop looks wrong, reboot and choose
  **SagamiOS (1024x768 display)**.
- For SATA disks to be seen, the storage controller must be in
  **AHCI mode**, not RAID/RST mode (common on Intel laptops; the
  setting is often called "SATA Operation"). Changing it can make
  an installed Windows unbootable until it is changed back, so note
  the original value. NVMe and eMMC storage are not driven at all;
  SagamiOS runs from RAM and does not need the internal disk.

## What the boot screen tells you

After GRUB, SagamiOS draws a short stage list (memory/ACPI,
interrupt controller, display, USB, storage, audio/network,
desktop) into the firmware framebuffer. If booting stops, the
last stage shown is where it stopped. A fatal kernel exception
shows a red screen with the vector and instruction pointer; a
photo of either screen is the most useful bug report.

## Hardware support expectations

| Area | Expected behaviour on a real PC |
| --- | --- |
| CPU | Any x86-64 CPU with PAE/SSE (all Intel/AMD since ~2006). Extra cores are started and parked; the scheduler uses one core. |
| RAM | 1 GiB or more recommended. Memory above 4 GiB is recognised but the allocator manages the first 4 GiB. |
| Display | The firmware GOP (UEFI) or VBE (BIOS) framebuffer at its native resolution, 32 bpp direct colour. There is no native GPU driver and no resolution change after boot (except on QEMU/VMware BGA adapters), so a 1920x1080 panel runs at 1920x1080 and rendering is done by the CPU. Intel GPUs (HD/UHD/Iris/Iris Xe/Arc) are detected and reported in the serial log and the `devices` list (Phase 1, detection only; see `docs/intel-gpu.md`), but are not modeset or accelerated yet. |
| Keyboard | PS/2 keyboard when present (many laptops), otherwise a USB HID keyboard on UHCI/OHCI/EHCI/xHCI. |
| Pointer | PS/2 mouse, or USB HID mouse/tablet. I2C touchpads (common on recent laptops) are **not** supported; use a USB mouse. |
| Storage | AHCI SATA disks are detected and read (first controller). Legacy IDE primary master is read when present. NVMe, eMMC, RAID/RST-mode SATA and USB mass-storage boot are not supported as system disks. Nothing is written to internal disks by the desktop or shell. |
| Network | Only old Intel e1000-class wired adapters (the QEMU default). Intel I219/I211, Realtek, and all Wi-Fi adapters are not driven. |
| Audio | HD Audio codecs are probed for 48 kHz stereo output. Intel DSP/SST audio configurations may produce no sound. |
| Power | ACPI power-off is attempted from the desktop; if it does not work, hold the power button. Suspend/resume is not supported. |

## Troubleshooting

| Symptom | Likely cause / next step |
| --- | --- |
| Stick not in boot menu | Rewrite in DD Image mode; try another USB port (USB 2.0 ports are the most compatible); check whether the firmware only lists UEFI entries. |
| Firmware refuses the stick / "security violation" | Secure Boot is on. Disable it, or use the legacy BIOS entry. |
| GRUB menu, then black screen | Display mode problem. Reboot and pick the 1024x768 entry. Try an external monitor if the internal panel stays dark. |
| Boot stage list stops at one stage | That subsystem hung during initialisation. Note the stage; disconnecting USB devices and retrying is a useful test for the USB stage. |
| Desktop appears, keyboard/mouse dead | The internal keyboard may be PS/2 (should work) but the touchpad is probably I2C (not supported). Plug in a USB keyboard/mouse; hot-plug is polled. |
| No disk shown | Storage is NVMe/eMMC or SATA in RAID/RST mode (see above). This does not affect running from RAM. |
| Clock is wrong | The RTC is read as UTC and shown as JST; firmware clocks set to local time will be offset. |

## Safety notes

SagamiOS runs from RAM; the writable filesystem is a ramdisk lost
on reboot, and no desktop/shell feature writes to internal disks.
The kernel does reset USB/AHCI/HDA controllers it drives, which
disconnects devices the firmware was using (for example a USB
keyboard stops working in the firmware sense and is re-enumerated
by SagamiOS). As with any experimental OS, try it on a spare
machine or with backups of anything important.
