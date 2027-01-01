#include "SagamiCompositor/surface/SurfacePool.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// surface pool
// ----------------------------------------------------------------

Status SurfacePool::init(uint8_t* backing, size_t backing_bytes,
                         uint32_t slot_bytes, uint32_t slot_count) {
    if (backing_ != nullptr) {
        return Status::InvalidArgument; // shut down first
    }
    if (backing == nullptr || slot_count < 1 ||
        slot_count > max_slots || slot_bytes < 4 ||
        (reinterpret_cast<uintptr_t>(backing) & 0x3u) != 0) {
        return Status::InvalidArgument;
    }
    slot_bytes = (slot_bytes + 3u) & ~3u;
    if (static_cast<uint64_t>(slot_bytes) * slot_count >
        static_cast<uint64_t>(backing_bytes)) {
        return Status::InvalidArgument;
    }
    backing_ = backing;
    slot_bytes_ = slot_bytes;
    slot_count_ = slot_count;
    acquire_count_ = 0;
    release_count_ = 0;
    for (Slot& slot : slots_) {
        slot = {};
    }
    return Status::Ok;
}

Status SurfacePool::shutdown() {
    if (backing_ == nullptr) {
        return Status::NotInitialized;
    }
    for (uint32_t i = 0; i < slot_count_; ++i) {
        if (slots_[i].in_use) {
            return Status::InvalidArgument; // leaked slot(s)
        }
    }
    backing_ = nullptr;
    slot_bytes_ = 0;
    slot_count_ = 0;
    return Status::Ok;
}

Status SurfacePool::acquire(uint32_t width, uint32_t height,
                            PixelFormat format, bool clear,
                            Surface& out, SurfaceHandle& handle) {
    if (backing_ == nullptr) {
        return Status::NotInitialized;
    }
    if (width < 1 || height < 1 || width > kMaxDimension ||
        height > kMaxDimension ||
        static_cast<uint64_t>(width) * height * 4u > slot_bytes_) {
        // Too large for a slot is exhaustion, not a bad size:
        // the caller can fall back to its own buffer.
        if (width >= 1 && height >= 1 && width <= kMaxDimension &&
            height <= kMaxDimension) {
            return Status::PoolExhausted;
        }
        return Status::InvalidArgument;
    }
    for (uint32_t i = 0; i < slot_count_; ++i) {
        if (slots_[i].in_use) {
            continue;
        }
        uint8_t* slot_memory =
            backing_ + static_cast<size_t>(i) * slot_bytes_;
        if (clear) {
            __builtin_memset(slot_memory, 0,
                             static_cast<size_t>(width) * height * 4u);
        }
        Surface surface {};
        const Status status = makeSurface(
            reinterpret_cast<uint32_t*>(slot_memory), width, height,
            format, surface);
        if (status != Status::Ok) {
            return status;
        }
        slots_[i].in_use = true;
        ++slots_[i].generation;
        ++acquire_count_;
        out = surface;
        handle = {i, slots_[i].generation};
        return Status::Ok;
    }
    return Status::PoolExhausted;
}

Status SurfacePool::release(SurfaceHandle handle) {
    if (backing_ == nullptr) {
        return Status::NotInitialized;
    }
    if (handle.index >= slot_count_ ||
        !slots_[handle.index].in_use ||
        slots_[handle.index].generation != handle.generation) {
        return Status::NotAllocated; // stale or double release
    }
    slots_[handle.index].in_use = false;
    ++release_count_;
    return Status::Ok;
}

SurfacePoolStats SurfacePool::stats() const {
    SurfacePoolStats result {};
    result.slot_count = slot_count_;
    result.slot_bytes = slot_bytes_;
    result.acquire_count = acquire_count_;
    result.release_count = release_count_;
    for (uint32_t i = 0; i < slot_count_; ++i) {
        if (slots_[i].in_use) {
            ++result.slots_in_use;
        }
    }
    return result;
}

} // namespace sagami::kernel::compositor
