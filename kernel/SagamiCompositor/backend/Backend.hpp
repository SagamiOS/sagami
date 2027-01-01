#pragma once

#include <stdint.h>

// Backend: which compositor backends actually exist.
// Software always works; the Intel/NVIDIA backends report
// unavailable because no GPU is initialised, and selection
// falls back to software. Nothing here claims hardware
// acceleration.

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// backend: what can actually composite today
// ----------------------------------------------------------------

enum class BackendKind : uint8_t {
    Software = 0,
    Intel,
    Nvidia,
};

struct BackendInfo {
    BackendKind kind = BackendKind::Software;
    const char* name = "";
    bool available = false;
    bool hardware_accelerated = false;
    const char* status = ""; // why available / why not
};

// Honest availability: software always works; Intel/NVIDIA
// report unavailable because no GPU is initialised and there
// is no compositor blitter to submit to.
[[nodiscard]] BackendInfo queryBackend(BackendKind kind);
// Pick preferred when available, otherwise fall back to
// software. Never returns an unavailable backend.
[[nodiscard]] BackendInfo selectBackend(BackendKind preferred);

} // namespace sagami::kernel::compositor
