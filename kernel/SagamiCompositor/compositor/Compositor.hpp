#pragma once

// Compositor: state, dirty-region damage tracking and
// Z-order compositing of layers onto a destination surface.

#include "SagamiCompositor/backend/Backend.hpp"
#include "SagamiCompositor/blending/Blending.hpp"
#include "SagamiCompositor/compositor/Status.hpp"
#include "sagami/kernel/DirtyRegion.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// compositor: state, damage tracking, Z-order composite
// ----------------------------------------------------------------

enum class CompositorState : uint8_t {
    Uninitialized = 0,
    Ready,
};

class Compositor {
public:
    // preferred is honoured only when that backend is actually
    // available; otherwise the software backend is selected and
    // backend() says so. Re-initialising resets damage.
    [[nodiscard]] Status init(uint32_t width, uint32_t height,
                              BackendKind preferred);
    void shutdown();
    [[nodiscard]] CompositorState state() const { return state_; }
    [[nodiscard]] bool initialized() const {
        return state_ == CompositorState::Ready;
    }
    [[nodiscard]] const BackendInfo& backend() const { return backend_; }
    [[nodiscard]] uint32_t width() const { return width_; }
    [[nodiscard]] uint32_t height() const { return height_; }

    // Damage tracking, reusing the desktop DirtyRegion. Rects
    // are intersected with the compositor bounds in 64-bit
    // arithmetic before being handed to DirtyRegion (whose own
    // clamp is 32-bit), so hostile coordinates cannot wrap.
    void addDamage(Rect rect);
    void addFullDamage();
    void clearDamage();
    [[nodiscard]] bool hasDamage() const { return !damage_.empty(); }
    [[nodiscard]] const DirtyRegion& damage() const { return damage_; }

    // Composite only the damaged rects, then clear damage on
    // success. With no damage this is a no-op success.
    [[nodiscard]] Status composite(Surface& destination,
                                   const Layer* layers,
                                   uint32_t layer_count,
                                   CompositeStats* stats = nullptr);
    // Composite the whole destination regardless of damage,
    // then clear damage on success.
    [[nodiscard]] Status compositeFull(Surface& destination,
                                       const Layer* layers,
                                       uint32_t layer_count,
                                       CompositeStats* stats = nullptr);

private:
    CompositorState state_ = CompositorState::Uninitialized;
    BackendInfo backend_ {};
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    DirtyRegion damage_ {};
};

} // namespace sagami::kernel::compositor
