#pragma once

#include <stdint.h>

// Status codes shared by every Sagami Compositor module.

namespace sagami::kernel::compositor {

enum class Status : uint8_t {
    Ok = 0,
    NotInitialized,
    InvalidArgument,
    PoolExhausted,
    NotAllocated,       // stale / double-released pool handle
    BackendUnavailable, // requested GPU backend does not exist
    Unsupported,
};

[[nodiscard]] const char* statusName(Status status);

} // namespace sagami::kernel::compositor
