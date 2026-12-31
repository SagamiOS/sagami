# GPU support overview

SagamiOS display and rendering are two independent systems,
modelled on the roles of Microsoft's Basic Display Adapter and
Basic Render Driver. The design goal is that the desktop is
guaranteed with no vendor GPU driver at all, and Intel/NVIDIA
drivers can be added later on either side independently:

- **BasicDisplay** (`kernel/src/BasicDisplay.cpp`) owns
  scanout: mode information, present / dirty-rect updates, and
  mode setting. Today the active driver is the firmware
  GOP/VBE framebuffer, or a virtual BGA/SVGA adapter under a
  hypervisor. Intel/NVIDIA native display drivers are
  registered as unavailable (GPU not initialised / detection
  only) and only take over after a real initialisation and
  modeset succeed.
- **BasicRender** (`kernel/src/BasicRender.cpp`) owns drawing:
  fill, blend and blit over the framebuffer. Today the active
  renderer is "Sagami Basic Render (software)" — CPU rendering,
  explicitly not hardware acceleration. Intel/NVIDIA hardware
  renderers are registered as unavailable for the same reason.

Selection in both registries is highest-priority *available*
driver, so the basic paths are the guaranteed fallback: a
vendor driver that fails to initialise can never take the
desktop away. The active drivers and their status are logged
to serial (`basic-display:`, `basic-render:`) and shown in the
`devices` list.

## Stage status

| Stage | Status |
| --- | --- |
| 1. Detailed GPU information | Implemented: PCI IDs, BAR layout, conventional capabilities (PM/MSI/PCIe/MSI-X), PCIe link state, Intel DSM, NVIDIA aperture. Extended capabilities (Resizable BAR etc.) are reported **unknown**: they need ECAM/MMCONFIG, which is not implemented. VRAM capacity is unknown; an aperture is a window, not a size. |
| 2. GPU memory management | Range allocator (alloc/free/alignment/coalescing/stats, host-tested) plus a 1 MiB system/shared pool from RAM. Device-local (VRAM) and stolen-memory pools do not exist yet and allocations against them fail as `pool-unavailable` — never silently served from RAM and called VRAM. Intel DSM is explicitly reserved in the frame allocator so it cannot be handed out. |
| 3. Intel initialisation | First safe stage, HD Graphics 620 (`8086:5916`) only: precondition checks from PCI config (BAR0 16 MiB GTTMMADR, identity-map range, memory decode, D0), plus an opt-in read-only display-register probe after paging is enabled (`make SAGAMI_INTEL_GPU_MMIO_PROBE=1`, clean rebuild). No MMIO writes, no GGTT, no reset, no modeset. Terminal state is "probe-ok-not-initialised". Real hardware is unverified. |
| 4. 2D acceleration | CPU 2D through BasicRender: clipped fill/blend/blit, present through BasicDisplay, per-dirty-rect copy/present. This is software rendering, labelled as such; there is no GPU blitter submission. |
| 5. Vulkan | Honest skeleton only: instance-version enumeration answers, instance creation fails with `VK_ERROR_INCOMPATIBLE_DRIVER`, zero physical devices. No ICD, no loader, no 3D applications. See `docs/vulkan.md`. |

NVIDIA support remains detection-only at every stage; see
`docs/nvidia-gpu.md`. Intel details are in
`docs/intel-gpu.md`.

## QEMU vs real hardware

QEMU has no Intel or NVIDIA GPU device (VFIO passthrough
aside), so the correct QEMU result is "none detected" for both,
BasicDisplay on the QEMU/Bochs VGA (`1234:1111`) or firmware
framebuffer, and BasicRender in software. That verifies the
fallback path and the reporting, not any real GPU. Real
Intel/NVIDIA hardware behaviour — including the opt-in MMIO
probe — is unverified until measured on a real machine, and
nothing here should be read as claiming otherwise.

## Tests

`make test-host-gpu` runs host unit tests for the pure logic:
capability parsing, the range allocator, CPU 2D operations,
driver selection/fallback, Intel probe preconditions, and the
Vulkan skeleton's honest failures. Passing proves the logic,
not real hardware.
