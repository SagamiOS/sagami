#include "sagami/kernel/IntelGpuInit.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {
namespace {

// The one device this stage accepts. Widening this list needs
// the same per-device register verification, not a guess that
// a neighbouring Gen9 part shares every offset.
constexpr uint16_t kSupportedDeviceId = 0x5916; // HD Graphics 620
constexpr uint64_t kExpectedBar0Size = 16ull * 1024 * 1024;
constexpr uint64_t kIdentityMapLimit = 64ull * 1024 * 1024 * 1024;
// Below 16 MiB the identity map uses 4 KiB kernel pages and the
// device-mapping helper cannot mark the range uncacheable.
constexpr uint64_t kMinimumBar0Base = 16ull * 1024 * 1024;

#ifdef SAGAMI_INTEL_GPU_MMIO_PROBE
constexpr bool kOptInCompiled = SAGAMI_INTEL_GPU_MMIO_PROBE != 0;
#else
constexpr bool kOptInCompiled = false;
#endif

IntelGpuInitReport g_report {};
bool g_evaluated = false;
volatile uint32_t g_probe_claimed = 0;

#ifndef SAGAMI_HOST_TEST
void writeHex32(uint32_t value) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    serialWrite("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        char text[2] {kDigits[(value >> shift) & 0xFu], '\0'};
        serialWrite(text);
    }
}

void logBlockers(uint32_t blockers) {
    struct Entry {
        uint32_t bit;
        const char* name;
    };
    constexpr Entry kEntries[] = {
        {kIntelBlockerBar0Missing, "bar0-missing"},
        {kIntelBlockerBar0NotMemory, "bar0-not-memory"},
        {kIntelBlockerBar0Unassigned, "bar0-unassigned"},
        {kIntelBlockerBar0Size, "bar0-size-not-16MiB"},
        {kIntelBlockerBar0Range, "bar0-outside-identity-map"},
        {kIntelBlockerMemoryDecodeOff, "memory-decode-off"},
        {kIntelBlockerPowerState, "not-D0"},
    };
    bool first = true;
    for (const Entry& entry : kEntries) {
        if ((blockers & entry.bit) == 0) {
            continue;
        }
        serialWrite(first ? "" : ",");
        serialWrite(entry.name);
        first = false;
    }
    if (first) {
        serialWrite("none");
    }
}
#endif

} // namespace

IntelGpuInitReport intelGpuEvaluateInit(const IntelGpuInfo& info,
                                        bool opt_in_compiled) {
    IntelGpuInitReport report {};
    report.device_id = info.pci.device_id;
    report.opt_in_compiled = opt_in_compiled;
    report.bus_master = decodePciCommand(info.command).bus_master;
    if (info.pci.device_id != kSupportedDeviceId ||
        info.model == nullptr ||
        info.model->generation != IntelGpuGeneration::Gen9 ||
        info.model->form_factor != IntelGpuFormFactor::Integrated) {
        report.state = IntelGpuInitState::UnsupportedDevice;
        return report;
    }
    uint32_t blockers = kIntelBlockerNone;
    if (!info.bar_present[0]) {
        blockers |= kIntelBlockerBar0Missing;
    } else {
        const PciBarInfo& bar0 = info.bars[0];
        if (bar0.io) {
            blockers |= kIntelBlockerBar0NotMemory;
        }
        if (bar0.base == 0) {
            blockers |= kIntelBlockerBar0Unassigned;
        }
        if (!bar0.size_known || bar0.size != kExpectedBar0Size) {
            blockers |= kIntelBlockerBar0Size;
        }
        if (bar0.base < kMinimumBar0Base ||
            bar0.base + kExpectedBar0Size > kIdentityMapLimit ||
            (bar0.base & 0x1FFFFFull) != 0) {
            blockers |= kIntelBlockerBar0Range;
        }
    }
    if (!decodePciCommand(info.command).memory_decode) {
        blockers |= kIntelBlockerMemoryDecodeOff;
    }
    if (info.capabilities.pm_present &&
        info.capabilities.pm_power_state != 0) {
        blockers |= kIntelBlockerPowerState;
    }
    report.blockers = blockers;
    report.state = blockers == kIntelBlockerNone
                       ? IntelGpuInitState::ReadyToProbe
                       : IntelGpuInitState::Blocked;
    return report;
}

void initializeIntelGpuInit() {
    g_report = {};
    g_evaluated = true;
    for (uint32_t i = 0; i < intelGpuCount(); ++i) {
        IntelGpuInfo info {};
        if (!intelGpuAt(i, info)) {
            continue;
        }
        IntelGpuInitReport report =
            intelGpuEvaluateInit(info, kOptInCompiled);
        // Prefer a supported device's report over an
        // unsupported one's when several GPUs are present.
        if (g_report.state == IntelGpuInitState::NotPresent ||
            report.state != IntelGpuInitState::UnsupportedDevice) {
            g_report = report;
        }
        if (report.state == IntelGpuInitState::ReadyToProbe ||
            report.state == IntelGpuInitState::Blocked) {
            break;
        }
    }
#ifndef SAGAMI_HOST_TEST
    serialWrite("intel-gpu-init: state=");
    serialWrite(intelGpuInitStateName(g_report.state));
    if (g_report.state == IntelGpuInitState::Blocked) {
        serialWrite(" blockers=");
        logBlockers(g_report.blockers);
    }
    if (g_report.state == IntelGpuInitState::ReadyToProbe) {
        serialWrite(kOptInCompiled
                        ? " (read-only MMIO probe deferred until "
                          "paging is enabled)"
                        : " (MMIO probe not compiled in; rebuild "
                          "with SAGAMI_INTEL_GPU_MMIO_PROBE=1 to "
                          "opt in)");
    }
    serialWrite(" bus-master=");
    serialWrite(g_report.bus_master ? "on" : "off");
    serialWrite("; no MMIO writes, no GGTT, no modeset, GPU not "
                "initialised\n");
#endif
}

void intelGpuProbeMmioAfterPaging() {
    // Claim once, even under SMP: a second caller must not
    // repeat the probe.
    if (__atomic_exchange_n(&g_probe_claimed, 1u,
                            __ATOMIC_ACQUIRE) != 0) {
        return;
    }
    if (!g_evaluated) {
        initializeIntelGpuInit();
    }
#ifdef SAGAMI_HOST_TEST
    return;
#else
    if (g_report.state != IntelGpuInitState::ReadyToProbe) {
        return; // already logged at evaluation time
    }
    if (!kOptInCompiled) {
        serialWrite("intel-gpu-init: MMIO probe skipped "
                    "(opt-in not compiled in)\n");
        return;
    }
    IntelGpuInfo info {};
    bool found = false;
    for (uint32_t i = 0; i < intelGpuCount(); ++i) {
        if (intelGpuAt(i, info) &&
            info.pci.device_id == kSupportedDeviceId) {
            found = true;
            break;
        }
    }
    if (!found || !info.bar_present[0]) {
        g_report.state = IntelGpuInitState::ProbeUnreliable;
        serialWrite("intel-gpu-init: probe target vanished\n");
        return;
    }
    const uintptr_t mmio = static_cast<uintptr_t>(info.bars[0].base);
    // Mark the 2 MiB MMIO window uncacheable before reading;
    // the GGTT half of BAR0 is not mapped for access or touched.
    addDeviceIdentityMapping(mmio, 0x200000);
    auto read32 = [mmio](uint32_t offset) {
        return *reinterpret_cast<volatile uint32_t*>(mmio + offset);
    };
    // Always-powered display registers (i915 definitions).
    // GT registers below 0x40000 need forcewake and are avoided.
    g_report.vga_control = read32(0x41000);       // CPU_VGACNTRL
    g_report.pipe_conf[0] = read32(0x70008);      // PIPECONF A
    g_report.pipe_conf[1] = read32(0x71008);      // PIPECONF B
    g_report.pipe_conf[2] = read32(0x72008);      // PIPECONF C
    g_report.plane_ctl[0] = read32(0x70180);      // PLANE_CTL_1 A
    g_report.plane_ctl[1] = read32(0x71180);      // PLANE_CTL_1 B
    g_report.plane_ctl[2] = read32(0x72180);      // PLANE_CTL_1 C
    g_report.plane_surf_a = read32(0x7019C);      // PLANE_SURF_1 A
    g_report.plane_size_a = read32(0x70190);      // PLANE_SIZE_1 A
    const bool all_ones =
        g_report.vga_control == 0xFFFFFFFFu &&
        g_report.pipe_conf[0] == 0xFFFFFFFFu &&
        g_report.plane_ctl[0] == 0xFFFFFFFFu;
    if (all_ones) {
        g_report.state = IntelGpuInitState::ProbeUnreliable;
        serialWrite("intel-gpu-init: MMIO reads returned "
                    "all-ones (device not answering); GPU not "
                    "initialised\n");
        return;
    }
    g_report.state = IntelGpuInitState::ProbeOkNotInitialized;
    serialWrite("intel-gpu-init: read-only probe ok "
                "(GPU still not initialised) vga=");
    writeHex32(g_report.vga_control);
    const char* pipe_names[3] = {"A", "B", "C"};
    for (int pipe = 0; pipe < 3; ++pipe) {
        serialWrite(" pipe");
        serialWrite(pipe_names[pipe]);
        serialWrite("=");
        writeHex32(g_report.pipe_conf[pipe]);
        serialWrite((g_report.pipe_conf[pipe] & 0x80000000u) != 0
                        ? "(on)"
                        : "(off)");
        serialWrite(" plane=");
        writeHex32(g_report.plane_ctl[pipe]);
        serialWrite((g_report.plane_ctl[pipe] & 0x80000000u) != 0
                        ? "(on)"
                        : "(off)");
    }
    serialWrite(" surfA=");
    writeHex32(g_report.plane_surf_a);
    serialWrite(" sizeA=");
    writeHex32(g_report.plane_size_a);
    serialWrite("\n");
#endif
}

const IntelGpuInitReport& intelGpuInitReport() {
    return g_report;
}

const char* intelGpuInitStateName(IntelGpuInitState state) {
    switch (state) {
    case IntelGpuInitState::NotPresent:
        return "not-present";
    case IntelGpuInitState::UnsupportedDevice:
        return "unsupported-device(detection-only)";
    case IntelGpuInitState::Blocked:
        return "blocked";
    case IntelGpuInitState::ReadyToProbe:
        return "ready-to-probe";
    case IntelGpuInitState::ProbeOkNotInitialized:
        return "probe-ok-not-initialised";
    case IntelGpuInitState::ProbeUnreliable:
        return "probe-unreliable";
    }
    return "unknown";
}

} // namespace sagami::kernel
