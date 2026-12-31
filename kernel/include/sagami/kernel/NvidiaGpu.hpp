#pragma once

#include "sagami/kernel/GpuInfo.hpp"
#include "sagami/kernel/Pci.hpp"

#include <stdint.h>

namespace sagami::kernel {

// NVIDIA GPU support, Phase 1: detection only.
//
// This module identifies NVIDIA display controllers on the PCI bus
// (vendor 0x10DE, class 0x03), names the architecture generation
// from the device ID range, and reports the BAR layout including
// the framebuffer aperture. It does not touch MMIO registers, does
// not load firmware (no GSP), does not set modes, and provides no
// acceleration: the firmware GOP/VBE framebuffer (or a virtual
// BGA/SVGA adapter under QEMU/VMware/VirtualBox) remains the only
// display path. See docs/nvidia-gpu.md for the phase plan, the
// supported list, and what is explicitly not implemented.

enum class NvidiaGpuGeneration : uint8_t {
    Unknown = 0,
    // Pre-Fermi (G80/G9x/GT2xx, nouveau "NV50" family). Older than
    // the Phase 1 target range; identified only where a device ID
    // cluster is well known, still detection only.
    Tesla,
    Fermi,       // GF1xx, GeForce GTX 400/500
    Kepler,      // GK1xx/GK2xx, GeForce GTX 600/700
    Maxwell,     // GM1xx/GM2xx, GeForce GTX 750/900
    Pascal,      // GP1xx, GeForce GTX 1000
    Volta,       // GV100, TITAN V / Tesla V100 / Quadro GV100
    Turing,      // TU1xx, GeForce GTX 16 / RTX 20
    Ampere,      // GA1xx, GeForce RTX 30
    // Datacenter only (GH100, H100). Listed so such a device is
    // named instead of guessed as Ampere or Ada; detection only.
    Hopper,
    AdaLovelace, // AD1xx, GeForce RTX 40
    Blackwell,   // GB2xx (consumer) / GB1xx (datacenter), RTX 50
};

// How much trust a device-ID range match deserves. PCI device IDs
// are allocated in clusters per die, but the clusters have gaps,
// mobile/workstation variants interleave with consumer ones, and
// some IDs in a block belong to non-display functions (HD audio,
// USB) that the class-code check filters out. A range match is
// therefore a generation hint, never proof of an exact product.
enum class NvidiaGpuIdConfidence : uint8_t {
    // No known range covers this ID. Generation stays Unknown;
    // do not guess from neighbouring IDs.
    Unknown = 0,
    // The ID falls in a block that public listings (pci.ids,
    // nouveau code names, NVIDIA's open-module supported list)
    // associate with one generation, but the exact die/product
    // inside the block is not determined.
    GenerationBlock,
    // The ID falls in a narrow cluster documented for one die
    // family (e.g. 0x1B80-0x1BFF is GP102/GP104). Exact product
    // and VRAM size still are not determined.
    DieCluster,
    // The exact device ID is a well-known anchor product. Even
    // then, board variants (VRAM size, clocks) differ by
    // subsystem ID and are not reported here.
    ExactId,
};

// Consumer vs workstation/datacenter cannot be read off a device
// ID range: Quadro/RTX Professional parts share dies and ID blocks
// with GeForce parts (the "GL" variants sit inside the same
// clusters). Only exact anchor IDs below carry a segment, and
// everything else reports Unknown rather than a guess.
enum class NvidiaGpuSegment : uint8_t {
    Unknown = 0,
    Consumer,       // GeForce (anchor IDs only)
    Workstation,    // Quadro / RTX A / RTX Ada / RTX PRO (anchors)
    Datacenter,     // Tesla / A100 / H100 / B200 class (anchors)
};

struct NvidiaGpuClassification {
    NvidiaGpuGeneration generation = NvidiaGpuGeneration::Unknown;
    NvidiaGpuIdConfidence confidence = NvidiaGpuIdConfidence::Unknown;
    NvidiaGpuSegment segment = NvidiaGpuSegment::Unknown;
    // Die family for the matched range, e.g. "GP102/GP104".
    // "unknown" when no range matched or only a generation block
    // matched (Blackwell block, Ada block).
    const char* chip_family = "unknown";
    // Example products that live in this range, consumer first.
    // Examples only: the actual board may be any product in the
    // range, including ones not listed.
    const char* consumer_examples = "unknown";
    // Workstation/datacenter examples in the same range, or
    // "none known" / "unknown". Presence here does not mean this
    // device is a workstation part; see NvidiaGpuSegment.
    const char* professional_examples = "unknown";
    // Exact product name when confidence is ExactId, else nullptr.
    const char* exact_product = nullptr;
};

// VRAM reporting, kept honest on purpose.
//
// A PCI BAR describes an aperture: a window the CPU can address.
// On NVIDIA parts the large prefetchable BAR (usually BAR1) is a
// window into video memory. Without Resizable BAR it is commonly
// a 256 MiB window no matter how much VRAM is installed; with
// Resizable BAR it can cover all of VRAM. Either way the aperture
// size alone does not reveal the installed VRAM: a 256 MiB
// aperture is seen on both 2 GiB and 24 GiB cards, and a large
// aperture only suggests (does not prove) a full mapping.
// The real VRAM size is known only after GPU initialisation
// (memory controller / firmware / VBIOS tables), which Phase 1
// does not do. So vram_known is always false in Phase 1 and
// vram_bytes stays 0; callers must display "unknown", not the
// aperture size dressed up as VRAM.
struct NvidiaGpuVramInfo {
    // Largest prefetchable memory BAR, the framebuffer aperture
    // candidate. aperture_known is false when no such BAR decoded
    // a size; aperture_bytes is then 0 and means unknown.
    bool aperture_known = false;
    uint8_t aperture_bar_index = 0xFF;
    uint64_t aperture_base = 0;
    uint64_t aperture_bytes = 0;
    // True when the aperture is larger than the legacy 256 MiB
    // window, which usually means Resizable BAR mapped more (or
    // all) of VRAM. A hint only: it is not proof that the whole
    // VRAM is mapped, and never a VRAM size.
    bool aperture_above_legacy_window = false;
    // Always false / 0 in Phase 1. See the comment above.
    bool vram_known = false;
    uint64_t vram_bytes = 0;
};

struct NvidiaGpuInfo {
    PciDevice pci;
    NvidiaGpuClassification classification;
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
    NvidiaGpuVramInfo vram;
    // Conventional PCI capabilities (PM/MSI/PCIe/MSI-X) and link
    // state. Extended capabilities (ReBAR etc.) stay unknown:
    // they need ECAM, which is not implemented. See GpuInfo.hpp.
    PciCapabilityInfo capabilities;
};

// True for PCI vendor 0x10DE with display class 0x03 (any
// subclass: VGA 0x00, 3D 0x02, other display 0x80). The class
// check matters: NVIDIA HD-audio and USB functions share device
// ID blocks with GPUs but are class 0x04/0x0C and return false.
// Note: 0x10DE:0x0A20 is a real GeForce GT 220 (GT216, Tesla
// generation), not a virtual adapter; it returns true here.
[[nodiscard]] bool isNvidiaGpuPciDevice(const PciDevice& device);

// Classify a device ID by range. Pure lookup, no PCI access, so
// it can be unit-tested off hardware. Unlisted IDs classify as
// Unknown with confidence Unknown; nothing is extrapolated.
[[nodiscard]] NvidiaGpuClassification nvidiaGpuClassify(uint16_t device_id);

// Scan PCI, probe every NVIDIA GPU found, store the results and
// log them to serial. Safe to call again; results are replaced.
// BAR probing restores the original BAR values and command
// register and never maps or touches MMIO.
void initializeNvidiaGpus();

[[nodiscard]] uint32_t nvidiaGpuCount();
[[nodiscard]] bool nvidiaGpuAt(uint32_t index, NvidiaGpuInfo& out);
[[nodiscard]] const char* nvidiaGpuGenerationName(NvidiaGpuGeneration generation);
[[nodiscard]] const char* nvidiaGpuConfidenceName(NvidiaGpuIdConfidence confidence);
[[nodiscard]] const char* nvidiaGpuSegmentName(NvidiaGpuSegment segment);

// Phase 1 status, spelled out so callers cannot over-claim.
[[nodiscard]] const char* nvidiaGpuSupportStatus();

} // namespace sagami::kernel
