#include "sagami/kernel/NvidiaGpu.hpp"

#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kNvidiaVendorId = 0x10DE;
constexpr uint8_t kDisplayClass = 0x03;
constexpr uint64_t kLegacyApertureWindow = 256ull * 1024 * 1024;
constexpr uint32_t kMaxNvidiaGpus = 8;

NvidiaGpuInfo g_gpus[kMaxNvidiaGpus] {};
uint32_t g_gpu_count = 0;

// Exact anchor IDs: individual products whose device ID is widely
// documented in pci.ids / vendor listings. Anchors are checked
// before ranges so a known workstation part inside a consumer
// range still reports its segment. This is deliberately a short
// list, not a product database: absence here means "not an
// anchor", not "not a real product".
struct Anchor {
    uint16_t device_id;
    NvidiaGpuGeneration generation;
    NvidiaGpuSegment segment;
    const char* chip_family;
    const char* product;
};

constexpr Anchor kAnchors[] = {
    {0x0A20, NvidiaGpuGeneration::Tesla, NvidiaGpuSegment::Consumer,
     "GT216", "GeForce GT 220"},
    {0x06CD, NvidiaGpuGeneration::Fermi, NvidiaGpuSegment::Consumer,
     "GF110", "GeForce GTX 580"},
    {0x0E22, NvidiaGpuGeneration::Fermi, NvidiaGpuSegment::Consumer,
     "GF104", "GeForce GTX 460"},
    {0x103A, NvidiaGpuGeneration::Kepler, NvidiaGpuSegment::Workstation,
     "GK110GL", "Quadro K6000"},
    {0x1180, NvidiaGpuGeneration::Kepler, NvidiaGpuSegment::Consumer,
     "GK104", "GeForce GTX 680"},
    {0x1380, NvidiaGpuGeneration::Maxwell, NvidiaGpuSegment::Consumer,
     "GM107", "GeForce GTX 750 Ti"},
    {0x13C0, NvidiaGpuGeneration::Maxwell, NvidiaGpuSegment::Consumer,
     "GM204", "GeForce GTX 980"},
    {0x1401, NvidiaGpuGeneration::Maxwell, NvidiaGpuSegment::Consumer,
     "GM206", "GeForce GTX 960"},
    {0x17C8, NvidiaGpuGeneration::Maxwell, NvidiaGpuSegment::Consumer,
     "GM200", "GeForce GTX 980 Ti"},
    {0x1B06, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Consumer,
     "GP102", "GeForce GTX 1080 Ti"},
    {0x1B30, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Workstation,
     "GP102GL", "Quadro P6000"},
    {0x1B80, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Consumer,
     "GP104", "GeForce GTX 1080"},
    {0x1C03, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Consumer,
     "GP106", "GeForce GTX 1060"},
    {0x1C82, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Consumer,
     "GP107", "GeForce GTX 1050 Ti"},
    {0x1D01, NvidiaGpuGeneration::Pascal, NvidiaGpuSegment::Consumer,
     "GP108", "GeForce GT 1030"},
    {0x1D81, NvidiaGpuGeneration::Volta, NvidiaGpuSegment::Consumer,
     "GV100", "TITAN V"},
    {0x1DB1, NvidiaGpuGeneration::Volta, NvidiaGpuSegment::Datacenter,
     "GV100", "Tesla V100"},
    {0x1E07, NvidiaGpuGeneration::Turing, NvidiaGpuSegment::Consumer,
     "TU102", "GeForce RTX 2080 Ti"},
    {0x2182, NvidiaGpuGeneration::Turing, NvidiaGpuSegment::Consumer,
     "TU116", "GeForce GTX 1660 Ti"},
    {0x20B0, NvidiaGpuGeneration::Ampere, NvidiaGpuSegment::Datacenter,
     "GA100", "A100"},
    {0x2204, NvidiaGpuGeneration::Ampere, NvidiaGpuSegment::Consumer,
     "GA102", "GeForce RTX 3090"},
    {0x2230, NvidiaGpuGeneration::Ampere, NvidiaGpuSegment::Workstation,
     "GA102GL", "RTX A6000"},
    {0x2330, NvidiaGpuGeneration::Hopper, NvidiaGpuSegment::Datacenter,
     "GH100", "H100"},
    {0x2484, NvidiaGpuGeneration::Ampere, NvidiaGpuSegment::Consumer,
     "GA104", "GeForce RTX 3070"},
    {0x2684, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Consumer,
     "AD102", "GeForce RTX 4090"},
    {0x26B1, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Workstation,
     "AD102GL", "RTX 6000 Ada Generation"},
    {0x2704, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Consumer,
     "AD103", "GeForce RTX 4080"},
    {0x2786, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Consumer,
     "AD104", "GeForce RTX 4070"},
    {0x2803, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Consumer,
     "AD106", "GeForce RTX 4060 Ti"},
    {0x2882, NvidiaGpuGeneration::AdaLovelace, NvidiaGpuSegment::Consumer,
     "AD107", "GeForce RTX 4060"},
    {0x2B85, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB202", "GeForce RTX 5090"},
    {0x2BB1, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Workstation,
     "GB202GL", "RTX PRO 6000 Blackwell"},
    {0x2C02, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB203", "GeForce RTX 5080"},
    {0x2C05, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB203", "GeForce RTX 5070 Ti"},
    {0x2D04, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB206", "GeForce RTX 5060 Ti"},
    {0x2D05, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB206", "GeForce RTX 5060"},
    {0x2F04, NvidiaGpuGeneration::Blackwell, NvidiaGpuSegment::Consumer,
     "GB205", "GeForce RTX 5070"},
};

// Device-ID ranges, first match wins, narrow clusters before any
// broader block they sit next to. Bounds are conservative: gaps
// between clusters classify as Unknown on purpose. Several bounds
// are approximate (marked in docs/nvidia-gpu.md); an ID near a
// bound may belong to a mobile or workstation variant of the same
// generation, which is why confidence is reported alongside.
struct Range {
    uint16_t first;
    uint16_t last;
    NvidiaGpuGeneration generation;
    NvidiaGpuIdConfidence confidence;
    const char* chip_family;
    const char* consumer_examples;
    const char* professional_examples;
};

constexpr Range kRanges[] = {
    // Tesla (pre-Fermi). Only the GT216/GT218 cluster is claimed;
    // older G80/G9x/GT2xx IDs are left Unknown rather than
    // sweeping the whole low ID space, which also contains
    // chipset and non-display functions.
    {0x0A20, 0x0A7F, NvidiaGpuGeneration::Tesla,
     NvidiaGpuIdConfidence::GenerationBlock, "GT216/GT218",
     "GeForce GT 220 / GT 210", "NVS (mobile)"},
    // Fermi.
    {0x06C0, 0x06FF, NvidiaGpuGeneration::Fermi,
     NvidiaGpuIdConfidence::DieCluster, "GF100/GF110",
     "GeForce GTX 480 / 580", "Quadro 6000 / 7000, Tesla C2050"},
    {0x0DC0, 0x0DFF, NvidiaGpuGeneration::Fermi,
     NvidiaGpuIdConfidence::DieCluster, "GF106/GF108",
     "GeForce GTS 450 / GT 430", "Quadro 600"},
    {0x0E20, 0x0E2F, NvidiaGpuGeneration::Fermi,
     NvidiaGpuIdConfidence::DieCluster, "GF104",
     "GeForce GTX 460", "Quadro 2000 (approx. range)"},
    {0x1040, 0x104F, NvidiaGpuGeneration::Fermi,
     NvidiaGpuIdConfidence::DieCluster, "GF119",
     "GeForce GT 520 / GT 610", "none known"},
    {0x1200, 0x127F, NvidiaGpuGeneration::Fermi,
     NvidiaGpuIdConfidence::DieCluster, "GF114/GF116/GF117",
     "GeForce GTX 560 Ti / 550 Ti", "Quadro 2000D (approx.)"},
    // Kepler.
    {0x0FC0, 0x0FFF, NvidiaGpuGeneration::Kepler,
     NvidiaGpuIdConfidence::DieCluster, "GK107",
     "GeForce GT 640", "Quadro K600"},
    {0x1000, 0x103F, NvidiaGpuGeneration::Kepler,
     NvidiaGpuIdConfidence::DieCluster, "GK110/GK210",
     "GeForce GTX 780 / TITAN", "Quadro K6000, Tesla K20/K80"},
    {0x1180, 0x11FF, NvidiaGpuGeneration::Kepler,
     NvidiaGpuIdConfidence::DieCluster, "GK104/GK106",
     "GeForce GTX 680 / 660", "Quadro K5000 / K4000"},
    {0x1280, 0x12FF, NvidiaGpuGeneration::Kepler,
     NvidiaGpuIdConfidence::GenerationBlock, "GK208",
     "GeForce GT 730 / GT 710", "Quadro K420 (approx. range)"},
    // Maxwell. Public listings put the first Maxwell ID at
    // 0x1340 (GM108); nothing Kepler-or-older sits at/above it.
    {0x1340, 0x13FF, NvidiaGpuGeneration::Maxwell,
     NvidiaGpuIdConfidence::GenerationBlock, "GM107/GM108/GM204",
     "GeForce GTX 750 Ti / 980", "Quadro K620 / M5000"},
    {0x1400, 0x14FF, NvidiaGpuGeneration::Maxwell,
     NvidiaGpuIdConfidence::DieCluster, "GM206",
     "GeForce GTX 960 / 950", "Quadro M2000"},
    {0x17C0, 0x17FF, NvidiaGpuGeneration::Maxwell,
     NvidiaGpuIdConfidence::DieCluster, "GM200",
     "GeForce GTX 980 Ti / TITAN X", "Quadro M6000"},
    // Pascal.
    {0x15F0, 0x15FF, NvidiaGpuGeneration::Pascal,
     NvidiaGpuIdConfidence::DieCluster, "GP100",
     "none (datacenter/workstation die)",
     "Tesla P100, Quadro GP100"},
    {0x1B00, 0x1BFF, NvidiaGpuGeneration::Pascal,
     NvidiaGpuIdConfidence::DieCluster, "GP102/GP104",
     "GeForce GTX 1080 Ti / 1080", "Quadro P6000 / P5000"},
    {0x1C00, 0x1CFF, NvidiaGpuGeneration::Pascal,
     NvidiaGpuIdConfidence::DieCluster, "GP106/GP107",
     "GeForce GTX 1060 / 1050 Ti", "Quadro P2000 / P1000"},
    {0x1D00, 0x1D1F, NvidiaGpuGeneration::Pascal,
     NvidiaGpuIdConfidence::DieCluster, "GP108",
     "GeForce GT 1030, MX150/MX250", "Quadro P400 (approx.)"},
    // Volta. Lower bound is approximate (Quadro GV100 sits below
    // the TITAN V / V100 IDs); 0x1D20-0x1D6F stays Unknown.
    {0x1D70, 0x1DFF, NvidiaGpuGeneration::Volta,
     NvidiaGpuIdConfidence::DieCluster, "GV100",
     "TITAN V", "Tesla V100, Quadro GV100"},
    // Turing.
    {0x1E00, 0x1EFF, NvidiaGpuGeneration::Turing,
     NvidiaGpuIdConfidence::DieCluster, "TU102/TU104",
     "GeForce RTX 2080 Ti / 2080", "Quadro RTX 8000/6000/5000"},
    {0x1F00, 0x1FFF, NvidiaGpuGeneration::Turing,
     NvidiaGpuIdConfidence::DieCluster, "TU106/TU117",
     "GeForce RTX 2070 / 2060, GTX 1650",
     "Quadro RTX 4000, T1000/T600"},
    {0x2180, 0x21FF, NvidiaGpuGeneration::Turing,
     NvidiaGpuIdConfidence::DieCluster, "TU116",
     "GeForce GTX 1660 Ti / 1660", "Quadro T2000 (approx.)"},
    // Ampere.
    {0x20B0, 0x20FF, NvidiaGpuGeneration::Ampere,
     NvidiaGpuIdConfidence::GenerationBlock, "GA100",
     "none (datacenter die)", "A100 / A30"},
    {0x2200, 0x22FF, NvidiaGpuGeneration::Ampere,
     NvidiaGpuIdConfidence::DieCluster, "GA102",
     "GeForce RTX 3090 / 3080", "RTX A6000, A40"},
    {0x2400, 0x24FF, NvidiaGpuGeneration::Ampere,
     NvidiaGpuIdConfidence::DieCluster, "GA104",
     "GeForce RTX 3070 / 3060 Ti", "RTX A4000"},
    {0x2500, 0x25FF, NvidiaGpuGeneration::Ampere,
     NvidiaGpuIdConfidence::GenerationBlock, "GA106/GA107",
     "GeForce RTX 3060 / 3050", "RTX A2000 / A1000"},
    // Hopper (datacenter only).
    {0x2300, 0x23FF, NvidiaGpuGeneration::Hopper,
     NvidiaGpuIdConfidence::GenerationBlock, "GH100",
     "none (datacenter die)", "H100 / H200 (approx. range)"},
    // Ada Lovelace. One block: die boundaries inside it are not
    // claimed. Public listings end Ada below 0x2900.
    {0x2680, 0x28FF, NvidiaGpuGeneration::AdaLovelace,
     NvidiaGpuIdConfidence::GenerationBlock, "AD1xx (die unknown)",
     "GeForce RTX 4090 / 4080 / 4070 / 4060",
     "RTX 6000/5000/4000 Ada Generation"},
    // Blackwell. The whole 0x2900-0x2FFF block is Blackwell in
    // NVIDIA's open-module supported list (datacenter GB1xx at
    // the bottom, consumer GB2xx above); the exact die of an
    // unlisted ID inside the block is not determined. IDs at
    // 0x3000 and above are NOT claimed (later parts such as
    // Blackwell Ultra live there) and classify as Unknown.
    {0x2900, 0x2FFF, NvidiaGpuGeneration::Blackwell,
     NvidiaGpuIdConfidence::GenerationBlock, "GB1xx/GB2xx (die unknown)",
     "GeForce RTX 5090 / 5080 / 5070 / 5060",
     "RTX PRO 6000 Blackwell, B200/GB200"},
};

void probeBars(NvidiaGpuInfo& info) {
    bool skip_upper_half = false;
    for (uint8_t i = 0; i < 6; ++i) {
        if (skip_upper_half) {
            skip_upper_half = false;
            continue;
        }
        PciBarInfo bar {};
        if (!pciProbeBar(info.pci, i, bar)) {
            continue;
        }
        info.bars[i] = bar;
        info.bar_present[i] = true;
        skip_upper_half = bar.is64;
    }
}

void deriveVramInfo(NvidiaGpuInfo& info) {
    // Aperture only; vram_known stays false (see header comment).
    for (uint8_t i = 0; i < 6; ++i) {
        if (!info.bar_present[i]) {
            continue;
        }
        const PciBarInfo& bar = info.bars[i];
        if (bar.io || !bar.prefetchable || !bar.size_known) {
            continue;
        }
        if (!info.vram.aperture_known ||
            bar.size > info.vram.aperture_bytes) {
            info.vram.aperture_known = true;
            info.vram.aperture_bar_index = i;
            info.vram.aperture_base = bar.base;
            info.vram.aperture_bytes = bar.size;
        }
    }
    info.vram.aperture_above_legacy_window =
        info.vram.aperture_known &&
        info.vram.aperture_bytes > kLegacyApertureWindow;
}

void logGpu(const NvidiaGpuInfo& info) {
    serialWrite("nvidia: gpu ");
    serialWriteHex(info.pci.bus);
    serialWrite(":");
    serialWriteHex(info.pci.slot);
    serialWrite(".");
    serialWriteHex(info.pci.function);
    serialWrite(" id=10de:");
    serialWriteHex(info.pci.device_id);
    serialWrite(" class=");
    serialWriteHex(info.pci.class_code);
    serialWrite("/");
    serialWriteHex(info.pci.subclass);
    serialWrite(" gen=");
    serialWrite(nvidiaGpuGenerationName(info.classification.generation));
    serialWrite(" chip=");
    serialWrite(info.classification.chip_family);
    serialWrite(" confidence=");
    serialWrite(nvidiaGpuConfidenceName(info.classification.confidence));
    if (info.classification.exact_product != nullptr) {
        serialWrite(" product=");
        serialWrite(info.classification.exact_product);
    }
    serialWrite(" segment=");
    serialWrite(nvidiaGpuSegmentName(info.classification.segment));
    serialWrite("\n");
    for (uint8_t i = 0; i < 6; ++i) {
        if (!info.bar_present[i]) {
            continue;
        }
        const PciBarInfo& bar = info.bars[i];
        serialWrite("nvidia:   bar");
        serialWriteHex(i);
        serialWrite(bar.io ? " io" : " mem");
        if (bar.is64) {
            serialWrite("64");
        }
        if (bar.prefetchable) {
            serialWrite(" prefetch");
        }
        serialWrite(" base=");
        serialWriteHex(static_cast<uintptr_t>(bar.base));
        serialWrite(" size=");
        if (bar.size_known) {
            serialWriteHex(static_cast<uintptr_t>(bar.size));
        } else {
            serialWrite("unknown");
        }
        serialWrite("\n");
    }
    serialWrite("nvidia:   fb aperture=");
    if (info.vram.aperture_known) {
        serialWriteHex(static_cast<uintptr_t>(info.vram.aperture_bytes));
        serialWrite(info.vram.aperture_above_legacy_window
                        ? " (above legacy 256MiB window; "
                          "Resizable BAR hint only)"
                        : " (legacy window)");
    } else {
        serialWrite("unknown");
    }
    serialWrite(" vram=unknown (not probed in Phase 1)\n");
    const PciCommandState command = decodePciCommand(info.command);
    serialWrite("nvidia:   decode mem=");
    serialWrite(command.memory_decode ? "on" : "off");
    serialWrite(" io=");
    serialWrite(command.io_decode ? "on" : "off");
    serialWrite(" bus-master=");
    serialWrite(command.bus_master ? "on" : "off");
    serialWrite(" intx=");
    serialWrite(command.intx_disabled ? "disabled" : "enabled");
    serialWrite("\n");
    logPciCapabilities("nvidia:   ", info.capabilities);
}

void scanCallback(const PciDevice& device, void*) {
    if (!isNvidiaGpuPciDevice(device)) {
        return;
    }
    if (g_gpu_count >= kMaxNvidiaGpus) {
        serialWrite("nvidia: more GPUs than storage, extra ignored id=");
        serialWriteHex(device.device_id);
        serialWrite("\n");
        return;
    }
    NvidiaGpuInfo& info = g_gpus[g_gpu_count];
    info = NvidiaGpuInfo {};
    info.pci = device;
    info.classification = nvidiaGpuClassify(device.device_id);
    const uint32_t subsystem =
        pciReadConfig32(device.bus, device.slot, device.function, 0x2C);
    info.subsystem_vendor_id = static_cast<uint16_t>(subsystem & 0xFFFFu);
    info.subsystem_device_id = static_cast<uint16_t>(subsystem >> 16);
    const uint32_t command_status =
        pciReadConfig32(device.bus, device.slot, device.function, 0x04);
    info.command = static_cast<uint16_t>(command_status & 0xFFFFu);
    info.status = static_cast<uint16_t>(command_status >> 16);
    const uint32_t interrupt =
        pciReadConfig32(device.bus, device.slot, device.function, 0x3C);
    info.interrupt_line = static_cast<uint8_t>(interrupt & 0xFFu);
    info.interrupt_pin = static_cast<uint8_t>((interrupt >> 8) & 0xFFu);
    probeBars(info);
    deriveVramInfo(info);
    info.capabilities = probePciCapabilities(device);
    ++g_gpu_count;
    logGpu(info);
}

} // namespace

bool isNvidiaGpuPciDevice(const PciDevice& device) {
    return device.vendor_id == kNvidiaVendorId &&
           device.class_code == kDisplayClass;
}

NvidiaGpuClassification nvidiaGpuClassify(uint16_t device_id) {
    for (const Anchor& anchor : kAnchors) {
        if (anchor.device_id != device_id) {
            continue;
        }
        NvidiaGpuClassification result;
        result.generation = anchor.generation;
        result.confidence = NvidiaGpuIdConfidence::ExactId;
        result.segment = anchor.segment;
        result.chip_family = anchor.chip_family;
        result.exact_product = anchor.product;
        result.consumer_examples =
            anchor.segment == NvidiaGpuSegment::Consumer ? anchor.product
                                                         : "unknown";
        result.professional_examples =
            anchor.segment == NvidiaGpuSegment::Consumer ? "unknown"
                                                         : anchor.product;
        return result;
    }
    for (const Range& range : kRanges) {
        if (device_id < range.first || device_id > range.last) {
            continue;
        }
        NvidiaGpuClassification result;
        result.generation = range.generation;
        result.confidence = range.confidence;
        // Segment is never inferred from a range; see header.
        result.segment = NvidiaGpuSegment::Unknown;
        result.chip_family = range.chip_family;
        result.consumer_examples = range.consumer_examples;
        result.professional_examples = range.professional_examples;
        return result;
    }
    return NvidiaGpuClassification {};
}

void initializeNvidiaGpus() {
    g_gpu_count = 0;
    pciScan(scanCallback, nullptr);
    serialWrite("nvidia: detection complete, gpus=");
    serialWriteHex(g_gpu_count);
    serialWrite(" (Phase 1: detection only, no modeset/accel)\n");
}

uint32_t nvidiaGpuCount() {
    return g_gpu_count;
}

bool nvidiaGpuAt(uint32_t index, NvidiaGpuInfo& out) {
    if (index >= g_gpu_count) {
        return false;
    }
    out = g_gpus[index];
    return true;
}

const char* nvidiaGpuGenerationName(NvidiaGpuGeneration generation) {
    switch (generation) {
        case NvidiaGpuGeneration::Tesla: return "Tesla (pre-Fermi)";
        case NvidiaGpuGeneration::Fermi: return "Fermi";
        case NvidiaGpuGeneration::Kepler: return "Kepler";
        case NvidiaGpuGeneration::Maxwell: return "Maxwell";
        case NvidiaGpuGeneration::Pascal: return "Pascal";
        case NvidiaGpuGeneration::Volta: return "Volta";
        case NvidiaGpuGeneration::Turing: return "Turing";
        case NvidiaGpuGeneration::Ampere: return "Ampere";
        case NvidiaGpuGeneration::Hopper: return "Hopper";
        case NvidiaGpuGeneration::AdaLovelace: return "Ada Lovelace";
        case NvidiaGpuGeneration::Blackwell: return "Blackwell";
        case NvidiaGpuGeneration::Unknown: return "unknown";
    }
    return "unknown";
}

const char* nvidiaGpuConfidenceName(NvidiaGpuIdConfidence confidence) {
    switch (confidence) {
        case NvidiaGpuIdConfidence::ExactId: return "exact-id";
        case NvidiaGpuIdConfidence::DieCluster: return "die-cluster";
        case NvidiaGpuIdConfidence::GenerationBlock:
            return "generation-block";
        case NvidiaGpuIdConfidence::Unknown: return "unknown";
    }
    return "unknown";
}

const char* nvidiaGpuSegmentName(NvidiaGpuSegment segment) {
    switch (segment) {
        case NvidiaGpuSegment::Consumer: return "consumer";
        case NvidiaGpuSegment::Workstation: return "workstation";
        case NvidiaGpuSegment::Datacenter: return "datacenter";
        case NvidiaGpuSegment::Unknown: return "unknown";
    }
    return "unknown";
}

const char* nvidiaGpuSupportStatus() {
    return "detection only (Phase 1): no modeset, no acceleration, "
           "no firmware load; firmware framebuffer remains in use";
}

} // namespace sagami::kernel
