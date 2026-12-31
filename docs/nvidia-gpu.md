# NVIDIA GPU support

Status: **Phase 1, detection only.** SagamiOS can identify an
NVIDIA display controller on the PCI bus, name its architecture
generation from the device ID, and report its BAR layout,
conventional PCI capabilities (PM/MSI/PCIe/MSI-X) and PCIe
link state. Extended capabilities (Resizable BAR etc.) are
reported unknown: they need ECAM/MMCONFIG, which is not
implemented. The display/render fallback architecture
(BasicDisplay/BasicRender) is in `docs/gpu.md`. It
cannot set a mode, load firmware, or accelerate anything on an
NVIDIA GPU. The firmware GOP/VBE framebuffer (or a virtual
BGA/SVGA adapter under QEMU/VMware/VirtualBox) remains the only
display path, exactly as before. Nothing in this document should
be read as "NVIDIA GPUs work"; the unimplemented list at the end
is the honest scope.

Code: `kernel/include/sagami/kernel/NvidiaGpu.hpp`,
`kernel/src/NvidiaGpu.cpp`, wired into the Makefile and
`Hardware.cpp` alongside the Intel detection: an NVIDIA GPU
appears in the `devices` list as driver `nvidia-gpu-detect`
with status `detected`, plus a compact summary section.

## What Phase 1 does

- Matches PCI vendor `0x10DE` with display class `0x03` (VGA
  `0x0300`, 3D `0x0302`, other display `0x0380`). The class check
  is load-bearing: NVIDIA HD-audio and USB functions share device
  ID blocks with GPUs and must not be reported as GPUs.
- Classifies the device ID into a generation (table below) with
  an explicit confidence: `exact-id` (a well-known anchor
  product), `die-cluster` (a narrow ID cluster for one die
  family), `generation-block` (only the generation is known), or
  `unknown`. Unlisted IDs are reported as unknown; neighbouring
  IDs are never extrapolated.
- Records subsystem IDs, command/status, interrupt line/pin, and
  probes every BAR (type, base, size) with the existing
  `pciProbeBar` sizing sequence, which restores the original BAR
  values and command register. MMIO is never mapped or touched.
- Logs the result to serial and keeps it queryable via
  `nvidiaGpuCount()` / `nvidiaGpuAt()`.

Consumer vs workstation (Quadro / RTX Professional) is **not**
inferred from an ID range: workstation parts share dies and ID
blocks with GeForce parts. Only exact anchor IDs carry a segment
(consumer / workstation / datacenter); everything else reports
`segment=unknown` even when the range contains Quadro examples.

## VRAM: aperture is not capacity

The large prefetchable BAR (usually BAR1) is a CPU-addressable
window into video memory, not the video memory itself. Without
Resizable BAR it is commonly a 256 MiB window whether the card
has 2 GiB or 24 GiB installed; with Resizable BAR it can cover
all of VRAM. So Phase 1 reports the aperture size and whether it
exceeds the legacy 256 MiB window (a Resizable BAR *hint*, not
proof of a full mapping), and always reports VRAM capacity as
**unknown** (`vram_known == false`). The real capacity is only
knowable after GPU initialisation (memory-controller registers,
firmware, or VBIOS tables), which Phase 1 does not do. Any UI
built on this must display "VRAM unknown", never the aperture
size dressed up as VRAM.

## Generation table

Ranges are conservative clusters from public listings (pci.ids,
nouveau code names, NVIDIA's open-kernel-module supported list).
Gaps between clusters classify as unknown on purpose; several
bounds are approximate and marked as such. Examples are products
known to live in the range, not a claim about the actual board.
"Professional" means Quadro / RTX A / RTX Ada / RTX PRO /
Tesla-datacenter examples in the same range.

| Device IDs | Generation | Die | Confidence | Consumer examples | Professional examples |
|---|---|---|---|---|---|
| `0x0A20–0x0A7F` | Tesla (pre-Fermi) | GT216/GT218 | generation-block | GT 220, GT 210 | NVS (mobile) |
| `0x06C0–0x06FF` | Fermi | GF100/GF110 | die-cluster | GTX 480, GTX 580 | Quadro 6000/7000, Tesla C2050 |
| `0x0DC0–0x0DFF` | Fermi | GF106/GF108 | die-cluster | GTS 450, GT 430 | Quadro 600 |
| `0x0E20–0x0E2F` | Fermi | GF104 | die-cluster | GTX 460 | Quadro 2000 (approx.) |
| `0x1040–0x104F` | Fermi | GF119 | die-cluster | GT 520, GT 610 | none known |
| `0x1200–0x127F` | Fermi | GF114/GF116/GF117 | die-cluster | GTX 560 Ti, GTX 550 Ti | approx. |
| `0x0FC0–0x0FFF` | Kepler | GK107 | die-cluster | GT 640 | Quadro K600 |
| `0x1000–0x103F` | Kepler | GK110/GK210 | die-cluster | GTX 780, TITAN | Quadro K6000, Tesla K20/K80 |
| `0x1180–0x11FF` | Kepler | GK104/GK106 | die-cluster | GTX 680, GTX 660 | Quadro K5000/K4000 |
| `0x1280–0x12FF` | Kepler | GK208 | generation-block | GT 730, GT 710 | Quadro K420 (approx.) |
| `0x1340–0x13FF` | Maxwell | GM107/GM108/GM204 | generation-block | GTX 750 Ti, GTX 980 | Quadro K620, M5000 |
| `0x1400–0x14FF` | Maxwell | GM206 | die-cluster | GTX 960, GTX 950 | Quadro M2000 |
| `0x17C0–0x17FF` | Maxwell | GM200 | die-cluster | GTX 980 Ti, TITAN X | Quadro M6000 |
| `0x15F0–0x15FF` | Pascal | GP100 | die-cluster | — | Tesla P100, Quadro GP100 |
| `0x1B00–0x1BFF` | Pascal | GP102/GP104 | die-cluster | GTX 1080 Ti, GTX 1080 | Quadro P6000/P5000 |
| `0x1C00–0x1CFF` | Pascal | GP106/GP107 | die-cluster | GTX 1060, GTX 1050 Ti | Quadro P2000/P1000 |
| `0x1D00–0x1D1F` | Pascal | GP108 | die-cluster | GT 1030, MX150/MX250 | Quadro P400 (approx.) |
| `0x1D70–0x1DFF` | Volta | GV100 | die-cluster | TITAN V | Tesla V100, Quadro GV100 |
| `0x1E00–0x1EFF` | Turing | TU102/TU104 | die-cluster | RTX 2080 Ti, RTX 2080 | Quadro RTX 8000/6000/5000 |
| `0x1F00–0x1FFF` | Turing | TU106/TU117 | die-cluster | RTX 2070/2060, GTX 1650 | Quadro RTX 4000, T1000/T600 |
| `0x2180–0x21FF` | Turing | TU116 | die-cluster | GTX 1660 Ti, GTX 1660 | Quadro T2000 (approx.) |
| `0x20B0–0x20FF` | Ampere | GA100 | generation-block | — | A100, A30 |
| `0x2200–0x22FF` | Ampere | GA102 | die-cluster | RTX 3090, RTX 3080 | RTX A6000, A40 |
| `0x2400–0x24FF` | Ampere | GA104 | die-cluster | RTX 3070, RTX 3060 Ti | RTX A4000 |
| `0x2500–0x25FF` | Ampere | GA106/GA107 | generation-block | RTX 3060, RTX 3050 | RTX A2000/A1000 |
| `0x2300–0x23FF` | Hopper | GH100 | generation-block | — | H100/H200 (approx.) |
| `0x2680–0x28FF` | Ada Lovelace | AD1xx (die unknown) | generation-block | RTX 4090/4080/4070/4060 | RTX 6000/5000/4000 Ada |
| `0x2900–0x2FFF` | Blackwell | GB1xx/GB2xx (die unknown) | generation-block | RTX 5090/5080/5070/5060 | RTX PRO 6000 Blackwell, B200/GB200 |

Known gaps that stay **unknown** (not an exhaustive list):
pre-Fermi IDs outside the GT216/GT218 cluster (G80/G9x/GT2xx),
some mobile variants (e.g. Maxwell MX110/MX130 at `0x174D/0x174E`,
GM204M), `0x1D20–0x1D6F`, non-display function blocks, and
everything at `0x3000` and above — later parts (e.g. Blackwell
Ultra datacenter IDs) live there and are deliberately not
claimed as Blackwell.

Exact anchor IDs (checked before ranges) include e.g.
`0x0A20` GT 220, `0x1180` GTX 680, `0x1380` GTX 750 Ti,
`0x1B80` GTX 1080, `0x1DB1` Tesla V100, `0x1E07` RTX 2080 Ti,
`0x2204` RTX 3090, `0x2230` RTX A6000, `0x2684` RTX 4090,
`0x26B1` RTX 6000 Ada, `0x2B85` RTX 5090, `0x2BB1` RTX PRO 6000
Blackwell, `0x2C02` RTX 5080. An anchor names the product, not
the board variant: VRAM size and clocks still vary by subsystem.

> **Fixed:** `kernel/src/VideoDriver.cpp` previously treated
> `0x10DE:0x0A20` as a QEMU BGA-style adapter. `0x0A20` is a
> real GeForce GT 220 (GT216), so that match was removed; only
> `1234:1111` (QEMU/Bochs VGA) takes the BGA MMIO path now, and
> a GT 220 is reported by this detection module instead. The
> fix is verified by code inspection and a QEMU boot (BGA path
> unchanged); a real GT 220 remains unverified hardware.

## QEMU vs real hardware

QEMU has **no emulated NVIDIA GPU**. `-device VGA`, `bochs-display`
(`1234:1111`), `virtio-gpu`, and VMware SVGA (`15AD:0405`) are
not NVIDIA devices and this module correctly ignores them; a
plain QEMU boot should report `nvidia: gpus=0`. The only way an
NVIDIA device appears in QEMU is VFIO PCI passthrough of a real
card, in which case the guest sees real hardware (real BARs,
real ROM, firmware GOP from OVMF) and Phase 1 detection behaves
as on bare metal — still detection only, with the OVMF
framebuffer as the display. Detection results from passthrough
must not be reported as "works in QEMU emulation", and bare-metal
behaviour (firmware BAR assignment, Resizable BAR state, Optimus
muxing on laptops) remains unverified until run on a real PC.
Laptop hybrid graphics deserve care: the NVIDIA dGPU often
enumerates as class `0x0302` (3D controller) with no display
outputs wired to it, and may be powered down (runtime D3) until
woken; Phase 1 reports it as found and does not wake it.

## Driver / Vulkan / DirectX porting evaluation

This is an evaluation, not a plan of record. All options are
large; none is a weekend port, and SagamiOS currently has no
DRM-like GPU subsystem, no userspace graphics stack, and no
shader compiler.

### Kernel driver: nouveau vs NVIDIA open modules

- **nouveau** (Linux kernel driver, dual MIT/GPLv2; Mesa parts
  MIT) is the only fully open path covering Fermi through
  Blackwell. Porting means reimplementing its NVKM core against
  SagamiOS primitives (PCI, MMIO mapping, DMA, interrupts,
  memory management) — nouveau itself is tied to Linux DRM/TTM.
  Reading it as a hardware reference is realistic; lifting code
  wholesale is not, and GPL-licensed parts cannot be copied into
  SagamiOS without relicensing consequences. MIT-licensed Mesa
  components are the reusable side.
- **NVIDIA open GPU kernel modules** are dual MIT/GPLv2, but
  they support **Turing and later only** (they depend on the GSP
  coprocessor), and they are only the kernel shim: the GSP
  firmware and the userspace driver (OpenGL/Vulkan/CUDA) remain
  proprietary and version-locked to the module release. They are
  a hardware-programming reference for GSP RPC, not a usable
  driver stack for SagamiOS.
- **Firmware reality by generation:** Maxwell 2nd-gen (GM2xx),
  Pascal, and Volta need NVIDIA-signed firmware for reclocking
  that was never published; nouveau states there is little hope
  there, so those cards would run at boot clocks. Turing and
  later get full clocks via the proprietary GSP firmware blob
  (redistributed through linux-firmware under NVIDIA's terms —
  check those terms before bundling any blob in a SagamiOS ISO;
  do not extract firmware from a Windows driver package).
  Kepler and GM1xx Maxwell allow manual reclocking in nouveau.
- **Modesetting** (display engine, DP/HDMI link training, EDID)
  is its own subsystem per generation and is required before
  any "native resolution without GOP" claim.

### Vulkan: NVK

Mesa's **NVK** is a conformant Vulkan driver (1.4; Kepler and
later, including consumer Blackwell in recent Mesa) and is
MIT-licensed, but it is not standalone: it needs the nouveau
kernel interface (ioctls, GEM/TTM buffer objects, syncobjs),
Mesa's compiler infrastructure (NAK shader compiler, NIR), and a
POSIX-ish userspace (libc, pthreads, dlopen-style ICD loading).
A SagamiOS Vulkan stack therefore means, in order: a kernel GPU
memory/command-submission interface, a Mesa port or a from-scratch
driver written against NVK/nouveau as reference, and a Vulkan
loader/ICD surface for apps. Each step is a project of its own.

### DirectX: WineD3D / DXVK / vkd3d-proton

All three are translation layers that sit **on top of** a working
Vulkan (or OpenGL) driver; none talks to NVIDIA hardware
directly, so none shortcuts the driver work above.

- **DXVK** (Direct3D 8–11 → Vulkan, zlib license) is the most
  permissively licensed and is built as Windows DLLs; running it
  needs a Win32 DLL environment plus a Vulkan driver underneath.
- **vkd3d-proton** (Direct3D 12 → Vulkan, LGPL-2.1) likewise
  needs Vulkan and a Windows-ABI host; LGPL obligations apply to
  distribution.
- **WineD3D** (DirectDraw/Direct3D → Vulkan/OpenGL, LGPL-2.1)
  is part of Wine and pulls in Wine's user32/gdi32/winex11
  plumbing; it is not a drop-in library.

Realistic order if this is ever pursued: detection (this phase)
→ MMIO/identity + VRAM sizing on one chosen generation →
modesetting → command submission + memory management → Vulkan
(NVK-reference) → DXVK/vkd3d-proton on top. Choosing one target
generation first (Turing/Ampere have GSP firmware and NVK
conformance; Kepler/GM1xx avoid signed firmware but are old)
matters more than breadth.

### License notes (summary, not legal advice)

| Component | License | Consequence for SagamiOS |
|---|---|---|
| nouveau kernel driver | dual MIT/GPLv2 | Reference freely; copying GPL-side code has relicensing consequences |
| Mesa / NVK | MIT (mostly) | Reusable with attribution |
| NVIDIA open kernel modules | dual MIT/GPLv2 | Reference for GSP; userspace + firmware still proprietary |
| GSP / signed firmware blobs | proprietary, redistributable under NVIDIA terms via linux-firmware | Verify terms before bundling; never extract from Windows packages |
| DXVK | zlib | Reusable with attribution |
| vkd3d-proton, WineD3D | LGPL-2.1 | Dynamic-linking / relinking obligations on distribution |
| pci.ids data | check current terms before vendoring the database | This module hand-writes ranges instead of vendoring it |

## Not implemented (Phase 1 exclusions)

- Makefile / `Hardware.cpp` integration (detection not yet run
  by a stock build).
- MMIO register access of any kind, including chip identity
  (`BOOT_0`) readout; generation comes from the PCI ID only.
- VRAM capacity detection (reported unknown, see above).
- Firmware loading (GSP or signed falcon firmware), reclocking,
  power management, runtime-D3 wake for Optimus dGPUs.
- Modesetting, EDID, DP/HDMI, multi-monitor, display output.
- Command submission, DMA, interrupts. (The common GPU memory
  allocator exists, but its device-local pool does not: VRAM
  allocations fail as pool-unavailable. See `docs/gpu.md`.)
- 2D/3D acceleration, Vulkan (skeleton only, zero devices;
  see `docs/vulkan.md`), OpenGL, CUDA, video decode/encode.
- DirectX translation (WineD3D/DXVK/vkd3d-proton) — needs a
  Vulkan driver first.
- SLI/NVLink, virtual GPU (vGPU), ECC reporting.
- A real GT 220 (`0x10DE:0x0A20`) is no longer misclassified
  as BGA (see above), but it is still detection-only.

## Sources

- nouveau project overview and generation support:
  https://nouveau.freedesktop.org/
- NVIDIA open kernel modules (Turing+, GSP dependency, MIT/GPLv2):
  https://download.nvidia.com/XFree86/Linux-x86_64/580.82.09/README/kernel_open.html
- `0x10DE:0x0A20` is GT216 [GeForce GT 220]:
  https://linux-hardware.org/?id=pci:10de-0a20
- Blackwell consumer IDs (RTX 5090 `2B85`, 5080 `2C02`,
  5070 Ti `2C05`, 5070 `2F04`, 5060 Ti `2D04`, 5060 `2D05`):
  https://gpu-unlock.net/gpus/rtx-5090
- RTX PRO 6000 Blackwell `2BB1` and other Blackwell listings:
  https://devicehunt.com/view/type/pci/vendor/10DE?page=7
- Architecture/device-ID examples across generations:
  https://deepwiki.com/EM-GeekLab/nvidia-driver-installer/4.1-cuda-installer
- DXVK (zlib), vkd3d-proton and WineD3D (LGPL-2.1) overview:
  https://emulation.gametechwiki.com/index.php/Wrappers

Device-ID ranges were cross-checked against these public
listings at writing time; ranges marked approximate, and any ID
not covered above, should be treated as unverified until checked
against pci.ids or real hardware.
