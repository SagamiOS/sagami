#include "SagamiCompositor/compositor/Compositor.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// compositor state and damage
// ----------------------------------------------------------------

Status Compositor::init(uint32_t width, uint32_t height,
                        BackendKind preferred) {
    if (width < 1 || height < 1 || width > kMaxDimension ||
        height > kMaxDimension) {
        return Status::InvalidArgument;
    }
    width_ = width;
    height_ = height;
    backend_ = selectBackend(preferred);
    damage_.reset(width, height);
    state_ = CompositorState::Ready;
    return Status::Ok;
}

void Compositor::shutdown() {
    state_ = CompositorState::Uninitialized;
    backend_ = {};
    width_ = 0;
    height_ = 0;
    damage_.reset(0, 0);
}

void Compositor::addDamage(Rect rect) {
    if (!initialized()) {
        return;
    }
    // 64-bit intersect first: DirtyRegion::add clamps in 32-bit
    // and a rect near INT32_MAX would wrap there.
    const Rect clipped = intersectRect(
        rect, {0, 0, static_cast<int32_t>(width_),
               static_cast<int32_t>(height_)});
    if (!rectEmpty(clipped)) {
        damage_.add(clipped);
    }
}

void Compositor::addFullDamage() {
    if (initialized()) {
        damage_.addFullScreen();
    }
}

void Compositor::clearDamage() { damage_.clear(); }

Status Compositor::composite(Surface& destination,
                             const Layer* layers,
                             uint32_t layer_count,
                             CompositeStats* stats) {
    if (!initialized()) {
        return Status::NotInitialized;
    }
    if (!destination.valid() || destination.width != width_ ||
        destination.height != height_) {
        return Status::InvalidArgument;
    }
    if (damage_.empty()) {
        return Status::Ok; // nothing damaged, nothing to draw
    }
    const Status status = compositeLayersDirty(
        destination, layers, layer_count, damage_, stats);
    if (status == Status::Ok) {
        damage_.clear();
    }
    return status;
}

Status Compositor::compositeFull(Surface& destination,
                                 const Layer* layers,
                                 uint32_t layer_count,
                                 CompositeStats* stats) {
    if (!initialized()) {
        return Status::NotInitialized;
    }
    if (!destination.valid() || destination.width != width_ ||
        destination.height != height_) {
        return Status::InvalidArgument;
    }
    const Status status = compositeLayers(
        destination, layers, layer_count, destination.bounds(), stats);
    if (status == Status::Ok) {
        damage_.clear();
    }
    return status;
}

} // namespace sagami::kernel::compositor
