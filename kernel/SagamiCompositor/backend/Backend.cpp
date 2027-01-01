#include "SagamiCompositor/backend/Backend.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// backend
// ----------------------------------------------------------------

BackendInfo queryBackend(BackendKind kind) {
    switch (kind) {
    case BackendKind::Software:
        return {kind, "Sagami Compositor (software)", true, false,
                "CPU Source Over / box blur; always available"};
    case BackendKind::Intel:
        return {kind, "Sagami Compositor (Intel)", false, true,
                "GPU not initialised; no compositor blitter"};
    case BackendKind::Nvidia:
        return {kind, "Sagami Compositor (NVIDIA)", false, true,
                "detection only; GPU not initialised"};
    }
    return {BackendKind::Software, "Sagami Compositor (software)",
            true, false, "CPU fallback"};
}

BackendInfo selectBackend(BackendKind preferred) {
    const BackendInfo info = queryBackend(preferred);
    if (info.available) {
        return info;
    }
    return queryBackend(BackendKind::Software);
}

} // namespace sagami::kernel::compositor
