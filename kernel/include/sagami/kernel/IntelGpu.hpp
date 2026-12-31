#pragma once

#include "sagami/kernel/GpuInfo.hpp"
#include "sagami/kernel/Pci.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Intel GPU support, Phase 1: detection only.
//
// This module identifies Intel display controllers on the PCI bus
// (vendor 0x8086, class 0x03), names the generation from the device
// ID, and reports the BAR layout and, for integrated parts, the
// firmware-reserved stolen memory (DSM). It does not touch MMIO
// registers, does not set modes, and provides no acceleration:
// the firmware GOP/VBE framebuffer (or a virtual BGA/SVGA adapter
// under QEMU/VMware/VirtualBox) remains the only display path.
// See docs/intel-gpu.md for the phase plan and the supported list.

enum class IntelGpuGeneration : uint8_t {
    Unknown = 0,
    // Sandy Bridge. Older than the Phase 1 target range (Gen7+);
    // identified so such machines report a name instead of
    // "unknown", still detection only.
    Gen6,
    Gen7,       // Ivy Bridge / Haswell / Bay Trail
    Gen8,       // Broadwell / Cherryview
    Gen9,       // Skylake / Kaby Lake / Coffee Lake / Comet Lake,
                // Apollo Lake / Gemini Lake
    Gen11,      // Ice Lake / Elkhart Lake / Jasper Lake
    Gen12XeLp,  // Tiger Lake / Rocket Lake / Alder Lake /
                // Raptor Lake / DG1
    XeHpg,      // DG2 Alchemist (Arc A-series)
    XeLpg,      // Meteor Lake / Arrow Lake
};

enum class IntelGpuFormFactor : uint8_t {
    Unknown = 0,
    Integrated,
    Discrete,
};

struct IntelGpuModel {
    uint16_t device_id = 0;
    IntelGpuGeneration generation = IntelGpuGeneration::Unknown;
    IntelGpuFormFactor form_factor = IntelGpuFormFactor::Unknown;
    // Product name without the "Intel" prefix, e.g. "HD Graphics 620".
    const char* name = "Graphics";
    const char* codename = "unknown";
};

struct IntelGpuInfo {
    PciDevice pci;
    // nullptr when the device ID is not in the known table. Such a
    // device is still reported (BARs included) as an unknown Intel
    // display controller; generation/codename stay unknown rather
    // than guessed.
    const IntelGpuModel* model = nullptr;
    uint16_t subsystem_vendor_id = 0;
    uint16_t subsystem_device_id = 0;
    uint16_t command = 0;
    uint16_t status = 0;
    uint8_t interrupt_line = 0;
    uint8_t interrupt_pin = 0;
    // Probed BARs. bars[i] is meaningful only when bar_present[i];
    // the upper half of a 64-bit BAR is never reported separately.
    PciBarInfo bars[6] {};
    bool bar_present[6] {};
    // Integrated GPUs only: Data Stolen Memory reserved by firmware.
    // stolen_known is false for discrete parts, unknown models, and
    // when the GMCH/BDSM fields decode to no reservation; in that
    // case the size is unknown, not zero.
    bool stolen_known = false;
    uint64_t stolen_base = 0;
    uint64_t stolen_size = 0;
    uint32_t gmch_raw = 0;
    // Conventional PCI capabilities (PM/MSI/PCIe/MSI-X) and link
    // state. Extended capabilities (ReBAR etc.) stay unknown:
    // they need ECAM, which is not implemented. See GpuInfo.hpp.
    PciCapabilityInfo capabilities;
    // True once the DSM range has been explicitly reserved in
    // the physical-memory allocator, so no other allocation can
    // be handed frames the firmware set aside for the GPU. This
    // is protection, not use: nothing reads or writes DSM yet.
    bool stolen_reserved = false;
};

// True for PCI vendor 0x8086 with display class 0x03 (any subclass:
// VGA 0x00, 3D 0x02, other 0x80). Virtual adapters (Bochs/QEMU
// 1234:1111, VirtualBox 80EE:BEEF, VMware 15AD:0405) are not Intel
// GPUs and return false.
[[nodiscard]] bool isIntelGpuPciDevice(const PciDevice& device);

// Known-model lookup by device ID; nullptr when unlisted.
[[nodiscard]] const IntelGpuModel* intelGpuLookupModel(uint16_t device_id);

// Scan PCI, probe every Intel GPU found, store the results and log
// them to serial. Safe to call again; results are replaced. BAR
// probing restores the original BAR values and command register
// and never maps or touches MMIO.
void initializeIntelGpus();

[[nodiscard]] uint32_t intelGpuCount();
[[nodiscard]] bool intelGpuAt(uint32_t index, IntelGpuInfo& out);
[[nodiscard]] const char* intelGpuGenerationName(IntelGpuGeneration generation);
[[nodiscard]] const char* intelGpuFormFactorName(IntelGpuFormFactor form_factor);

// Phase 1 status, spelled out so callers cannot over-claim.
[[nodiscard]] const char* intelGpuSupportStatus();

} // namespace sagami::kernel
