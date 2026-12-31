#pragma once

#include "sagami/kernel/IntelGpu.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Intel GPU initialisation, first safe stage: precondition
// checking plus an opt-in, read-only MMIO probe.
//
// Scope is deliberately narrow. The only device this stage
// accepts is 8086:5916 (HD Graphics 620, Kaby Lake, Gen9
// integrated). Other Intel GPUs stay detection-only until their
// register layout is verified the same way; a generation name
// is not proof that offsets match.
//
// What this stage does:
// - Verifies, from PCI config space alone, that BAR0 is the
//   expected 16 MiB GTTMMADR window (2 MiB MMIO + 6 MiB
//   reserved + 8 MiB GGTT at BAR0+0x800000), that firmware
//   assigned it inside the identity-mapped range, that memory
//   decode is on, and that the device is in D0.
// - If (and only if) the build opted in with
//   SAGAMI_INTEL_GPU_MMIO_PROBE=1, reads a small set of
//   always-powered display registers after paging is enabled:
//   CPU_VGACNTRL, PIPECONF and PLANE_CTL for pipes A/B/C, and
//   plane A surface/size. These offsets are from the i915
//   register definitions; GT registers below 0x40000 need
//   forcewake and are not touched, and there is no single
//   identity register to read (the PCI ID is the identity).
//
// What it never does: write MMIO, program the GGTT, reset the
// GPU, change modes, flip planes, or claim initialisation.
// The terminal state is ProbeOkNotInitialized: the display
// registers answered plausibly, and everything a real driver
// still needs (forcewake, GGTT, rings, GuC, display engine)
// remains unimplemented and unverified on real hardware.
//
// Timing: GPU detection runs before paging is enabled, when
// only the boot identity map exists; a BAR at or above 4 GiB
// would fault if read then. The MMIO probe is therefore
// deferred to intelGpuProbeMmioAfterPaging(), called once
// paging (64 GiB identity map) is up.

enum class IntelGpuInitState : uint8_t {
    NotPresent = 0,       // no Intel GPU detected
    UnsupportedDevice,    // Intel GPU, but not 8086:5916
    Blocked,              // 5916, but a precondition failed
    ReadyToProbe,         // preconditions met, probe not run
    ProbeOkNotInitialized,
    ProbeUnreliable,      // MMIO read back all-ones / implausible
};

// Why a 5916 is Blocked (bitmask; 0 = nothing blocking).
enum IntelGpuInitBlocker : uint32_t {
    kIntelBlockerNone = 0,
    kIntelBlockerBar0Missing = 1u << 0,
    kIntelBlockerBar0NotMemory = 1u << 1,
    kIntelBlockerBar0Unassigned = 1u << 2,
    kIntelBlockerBar0Size = 1u << 3,     // not the 16 MiB window
    kIntelBlockerBar0Range = 1u << 4,    // outside identity map
    kIntelBlockerMemoryDecodeOff = 1u << 5,
    kIntelBlockerPowerState = 1u << 6,   // PM state is not D0
};

struct IntelGpuInitReport {
    IntelGpuInitState state = IntelGpuInitState::NotPresent;
    uint32_t blockers = kIntelBlockerNone;
    uint16_t device_id = 0;
    bool opt_in_compiled = false;
    bool bus_master = false; // reported; DMA needs it, probe does not
    // Probe results, valid only in ProbeOkNotInitialized.
    uint32_t vga_control = 0;
    uint32_t pipe_conf[3] {};
    uint32_t plane_ctl[3] {};
    uint32_t plane_surf_a = 0;
    uint32_t plane_size_a = 0;
};

// Pure precondition evaluation over an already-probed
// IntelGpuInfo. No PCI or MMIO access, so it is host-testable.
[[nodiscard]] IntelGpuInitReport intelGpuEvaluateInit(
    const IntelGpuInfo& info, bool opt_in_compiled);

// Evaluate the detected Intel GPUs (if any), store the report
// and log it. Called from hardware initialisation; reads no
// MMIO regardless of the opt-in flag.
void initializeIntelGpuInit();

// Deferred read-only MMIO probe. Must be called after
// initializePaging(); without the compile-time opt-in it only
// logs that the probe is disabled. Safe to call once.
void intelGpuProbeMmioAfterPaging();

[[nodiscard]] const IntelGpuInitReport& intelGpuInitReport();
[[nodiscard]] const char* intelGpuInitStateName(
    IntelGpuInitState state);

} // namespace sagami::kernel
