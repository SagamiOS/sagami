# Intel GPU support

The long-term goal is a native Intel GPU driver with DirectX 9-12
compatibility on top of it. That is a multi-year-scale stack
(kernel driver, memory management, command submission, shader
compiler, and a DirectX translation layer per API generation),
so it is being built in phases. This page records what each phase
does and, just as importantly, what it does not do yet.

## Phase 1: detection (implemented)

Phase 1 identifies Intel GPUs and reports them honestly. It does
not drive them:

- PCI scan for vendor `0x8086` with display class `0x03` (any
  subclass). Virtual adapters are a separate path and are never
  reported as Intel GPUs: QEMU/Bochs VGA (`1234:1111`),
  VirtualBox VGA (`80EE:BEEF`) and VMware SVGA (`15AD:0405`)
  keep their existing BGA/SVGA handling in `VideoDriver.cpp`.
- Generation identification from the device ID, using a table of
  324 known IDs in `kernel/drivers/Video/IntelGpu.cpp` (product
  names and codenames follow Intel's published PCI ID tables).
  An unlisted Intel display controller is still reported, with
  generation and codename **unknown** rather than guessed. In
  particular, Xe2 parts (Lunar Lake, Battlemage) are not in the
  table yet and currently report as unknown models.
- BAR probing for every implemented BAR: type (I/O vs memory,
  32/64-bit, prefetchable), firmware-assigned base, and decoded
  size, using the standard write-all-ones sizing sequence with
  decode disabled and the original BAR values and command
  register restored afterwards. MMIO registers are never read
  or written.
- For integrated parts, the firmware Data Stolen Memory (DSM)
  reservation is decoded from the GMCH graphics-mode-select field
  and the BDSM base register (config `0x5C`, or `0xC0`/`0xC4` on
  Gen11 and later). When the fields decode to no reservation or
  to an implausible value, DSM is reported as unknown, not zero.
- Reporting paths: the serial log (`intel-gpu: ...` lines), and
  the hardware device list (the `devices` virtual file), where an
  Intel GPU appears as driver `intel-gpu-detect` with status
  `detected` — never `driver` — plus a compact summary section.

Example serial output on a Kaby Lake machine (illustrative, not a
measurement from a specific PC):

```text
intel-gpu: 00:02.0 8086:5916 rev 0x02 class 0300 Intel HD Graphics 620 gen=Gen9 codename=Kaby Lake form=integrated subsystem=... command=... irq=... status=detection-only (Phase 1; no acceleration, no modesetting)
intel-gpu:   BAR0 GTTMMADR (MMIO+GTT) mem64 base=... size=16 MiB
intel-gpu:   BAR2 GMADR aperture mem64 prefetchable base=... size=256 MiB (aperture window, not total GPU memory)
intel-gpu:   BAR4 IOBAR io base=... size=64 B
intel-gpu:   DSM base=... size=32 MiB gmch=...
```

On a machine with no Intel GPU (including QEMU, which has no
Intel GPU device) the log says so explicitly:

```text
intel-gpu: none detected (no PCI 8086 class 03 device); display stays on the firmware framebuffer or virtual GPU
```

### What the numbers mean

- **BAR0** on integrated parts up to Gen12 Xe-LP is GTTMMADR:
  MMIO registers plus the global GTT. Phase 1 reports its size
  only; nothing is mapped or touched.
- **BAR2** is an aperture: a CPU-visible window (into system
  memory through the GTT on integrated parts, into local memory
  on Arc). Its size is **not** the total GPU memory. Integrated
  GPUs have no dedicated VRAM; Arc cards may expose only a
  256 MiB window into several GiB of local memory when resizable
  BAR is off. Total local memory is unknown in Phase 1.
- **DSM** is system memory the firmware reserved for the GPU
  before boot. It is one piece of GPU memory on integrated
  parts, not a VRAM total either.

### Identified generations

| Generation | Codenames | Product families |
| --- | --- | --- |
| Gen6 | Sandy Bridge | HD Graphics 2000/3000 (identified for completeness; Phase 1 target starts at Gen7) |
| Gen7 | Ivy Bridge, Haswell, Bay Trail | HD Graphics 2500/4000/4200/4400/4600/5000, Iris/Iris Pro 5100/5200 |
| Gen8 | Broadwell, Cherryview | HD Graphics 5300/5500/5600/6000, Iris/Iris Pro 6100/6200 |
| Gen9 | Skylake, Apollo Lake, Gemini Lake, Kaby Lake, Coffee Lake, Whiskey Lake, Comet Lake | HD/UHD Graphics 500-630, Iris/Iris Plus/Iris Pro 540-655 |
| Gen11 | Ice Lake, Elkhart Lake, Jasper Lake | HD/UHD Graphics, Iris Plus Graphics |
| Gen12 Xe-LP | Tiger Lake, Rocket Lake, Alder Lake-S/P/N, Twin Lake, Raptor Lake-S/P/U, DG1 | Iris Xe/UHD Graphics 710-770, Iris Xe MAX |
| Xe-HPG | DG2 Alchemist | Arc A310-A770, Arc A350M-A770M, Arc Pro A30M-A60 |
| Xe-LPG | Meteor Lake, Arrow Lake-U/H/S | Arc Graphics, Intel Graphics |

"Identified" means the name and generation are reported.
It does **not** mean the GPU can be modeset or accelerated yet;
every row above is detection-only in Phase 1.

## Not implemented yet

- Modesetting / display engine (pipes, planes, DDI, DP/HDMI,
  EDID): the firmware GOP/VBE framebuffer remains the display
  path on real hardware, at the firmware's resolution.
- MMIO register access, GTT/GGTT programming, stolen-memory use.
- Command submission (rings, GuC/HuC firmware), interrupts,
  power management, reset/recovery.
- 2D/3D acceleration, shader compilation, video decode.
- DirectX 9, 10, 11 and 12 compatibility layers. These sit on
  top of a working GPU driver and are separate, large pieces of
  work; no DirectX claim is made until each one actually runs.
- Loading Intel's Windows driver binaries is not a goal and is
  not attempted.

## Planned phases

1. **Detection** (this phase): PCI identification, generation
   table, BAR/DSM reporting.
2. **MMIO and memory**: map GTTMMADR, read identity/fuse
   registers, program the GGTT, use stolen memory for a
   scanout buffer, with per-generation register layouts.
3. **Display engine**: pipe/plane programming and connector
   bring-up (DP/HDMI), EDID, native resolution modesetting
   without relying on the firmware framebuffer.
4. **Command submission**: ring buffers, batch execution,
   fences/interrupts, GuC submission where required, reset and
   hang recovery.
5. **Acceleration**: blitter and 3D pipeline, shader compiler,
   per-generation ISA.
6. **DirectX compatibility**: D3D9 first (fixed-function era
   mapping), then D3D10/11, then D3D12, each verified against
   real applications rather than declared from API coverage.

Each phase is only claimed when it is verified on real hardware
or, where applicable, in QEMU. QEMU has no Intel GPU, so Intel
detection can only be fully verified on a real PC; in QEMU the
correct Phase 1 result is "none detected" plus the existing
virtual-GPU path continuing to work.

## References

- Intel GPU software documentation, supported hardware tables:
  <https://dgpu-docs.intel.com/legacy/supported-hardware/i915-driver-gpus.html>
  and
  <https://dgpu-docs.intel.com/legacy/supported-hardware/legacy-gpus.html>
- GMCH/BDSM register layout as used by the Linux i915 driver and
  QEMU's IGD passthrough code (`IGD_GMCH 0x50`, `IGD_BDSM 0x5c`,
  `IGD_BDSM_GEN11 0xc0`).
