#pragma once

// Surface pool: fixed-size slots carved out of one
// caller-provided backing buffer. The pool never allocates;
// handles are generation-tagged so stale or double releases
// are rejected instead of corrupting the pool.

#include "SagamiCompositor/surface/Surface.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// surface pool: fixed slots over caller-provided memory
// ----------------------------------------------------------------

struct SurfaceHandle {
    uint32_t index = 0xFFFFFFFFu;
    uint32_t generation = 0;
    [[nodiscard]] bool valid() const { return index != 0xFFFFFFFFu; }
};

struct SurfacePoolStats {
    uint32_t slot_count = 0;
    uint32_t slots_in_use = 0;
    uint32_t slot_bytes = 0;
    uint32_t acquire_count = 0;
    uint32_t release_count = 0;
};

// Fixed-slot pool. Every slot is slot_bytes large, so a surface
// fits when width*height*4 <= slot_bytes; larger requests fail
// with PoolExhausted rather than allocating. This trades
// flexibility for a hard memory bound and zero fragmentation,
// which is the right shape for shadow/blur scratch surfaces.
class SurfacePool {
public:
    static constexpr uint32_t max_slots = 32;

    // backing must outlive the pool and hold
    // slot_count*slot_bytes bytes, 4-byte aligned. slot_bytes
    // is rounded up to a multiple of 4.
    [[nodiscard]] Status init(uint8_t* backing, size_t backing_bytes,
                              uint32_t slot_bytes, uint32_t slot_count);
    // Fails with InvalidArgument while slots are checked out
    // (leak), leaving the pool usable so the caller can release
    // the stragglers and retry.
    [[nodiscard]] Status shutdown();
    [[nodiscard]] bool initialized() const { return backing_ != nullptr; }

    [[nodiscard]] Status acquire(uint32_t width, uint32_t height,
                                 PixelFormat format, bool clear,
                                 Surface& out, SurfaceHandle& handle);
    [[nodiscard]] Status release(SurfaceHandle handle);
    [[nodiscard]] SurfacePoolStats stats() const;

private:
    struct Slot {
        bool in_use = false;
        uint32_t generation = 0;
    };
    uint8_t* backing_ = nullptr;
    uint32_t slot_bytes_ = 0;
    uint32_t slot_count_ = 0;
    uint32_t acquire_count_ = 0;
    uint32_t release_count_ = 0;
    Slot slots_[max_slots] {};
};

} // namespace sagami::kernel::compositor
