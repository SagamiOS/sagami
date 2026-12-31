#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

// GPU memory management, staged honestly.
//
// The range allocator below is the bookkeeping a GPU driver
// needs for any linear memory pool: first-fit allocation with
// alignment, splitting, coalescing on free, and statistics. It
// is pure logic (no MMIO, no page tables) and is unit-tested on
// the host.
//
// What pools exist today matters more than the allocator:
//
// - SystemShared: ordinary system RAM carved out of the frame
//   allocator. This is real, CPU-accessible memory that a future
//   blitter/3D path can stage through, and it is the only pool
//   that can satisfy allocations right now.
// - DeviceLocal: VRAM / local memory behind a GPU aperture.
//   No GPU is initialised yet, so this pool does not exist and
//   allocations against it fail with PoolUnavailable. They are
//   never silently redirected to system memory and reported as
//   VRAM, and the aperture size is never reported as VRAM size.
// - StolenMemory: the Intel firmware DSM reservation. It is
//   reserved in the frame allocator (protected), but using it
//   needs GGTT programming, so allocations fail the same way.
//
// When a GPU driver initialisation step completes, it will
// register a DeviceLocal pool over its aperture here; until
// then the failure is the truthful answer.

enum class GpuMemoryPoolKind : uint8_t {
    SystemShared = 0,
    DeviceLocal,
    StolenMemory,
};

enum class GpuMemoryStatus : uint8_t {
    Ok = 0,
    InvalidArgument,
    OutOfMemory,
    PoolUnavailable, // pool not initialised (e.g. VRAM today)
    NotAllocated,    // free of an unknown / already-freed offset
    TableFull,       // fixed bookkeeping tables exhausted
};

struct GpuMemoryStats {
    uint64_t total_bytes = 0;
    uint64_t used_bytes = 0;
    uint64_t free_bytes = 0;
    uint64_t largest_free_bytes = 0;
    uint32_t allocation_count = 0;
    uint32_t free_block_count = 0;
};

// Fixed-capacity range allocator over [0, size) offsets. The
// caller owns the backing memory; offsets are relative to the
// pool base so the same code serves a CPU pointer (shared pool)
// and a future aperture/GPU address (device pool).
class GpuRangeAllocator {
public:
    static constexpr uint32_t kMaxBlocks = 128;

    GpuRangeAllocator() = default;
    // (Re)initialise over a pool of `size` bytes. Any previous
    // allocations are forgotten; callers must not do this while
    // allocations are live.
    void init(uint64_t size);
    [[nodiscard]] bool ready() const { return size_ != 0; }
    [[nodiscard]] uint64_t size() const { return size_; }

    // Allocate `bytes` with power-of-two `alignment` (1 = none).
    // On success returns Ok and the offset; the allocation is
    // recorded so free() can validate it.
    GpuMemoryStatus alloc(uint64_t bytes, uint64_t alignment,
                          uint64_t& offset_out);
    // Free a previous allocation by its exact offset. Double
    // frees and unknown offsets return NotAllocated and change
    // nothing.
    GpuMemoryStatus free(uint64_t offset);
    [[nodiscard]] GpuMemoryStats stats() const;

private:
    struct Block {
        uint64_t offset = 0;
        uint64_t size = 0;
        bool used = false;
    };
    // Blocks are kept sorted by offset and always partition the
    // pool, so coalescing is a neighbour merge.
    Block blocks_[kMaxBlocks] {};
    uint32_t block_count_ = 0;
    uint64_t size_ = 0;
};

struct GpuMemoryAllocation {
    GpuMemoryPoolKind pool = GpuMemoryPoolKind::SystemShared;
    uint64_t offset = 0;
    uint64_t size = 0;
    // CPU address when the pool is CPU-mapped (shared pool);
    // 0 when it is not. Never a guessed mapping.
    uintptr_t cpu_address = 0;
    // GPU virtual address. Unknown until a GPU address space
    // (GGTT/PPGTT or equivalent) exists; gpu_address_known
    // stays false rather than dressing the offset up as one.
    bool gpu_address_known = false;
    uint64_t gpu_address = 0;
};

// Create the system/shared pool from the frame allocator and
// log the pool state. Safe to call once; later calls are no-ops.
// Device-local and stolen pools are deliberately not created.
void initializeGpuMemory();

[[nodiscard]] bool gpuMemoryPoolAvailable(GpuMemoryPoolKind pool);
[[nodiscard]] GpuMemoryStats gpuMemoryPoolStats(GpuMemoryPoolKind pool);
[[nodiscard]] const char* gpuMemoryPoolName(GpuMemoryPoolKind pool);
[[nodiscard]] const char* gpuMemoryStatusName(GpuMemoryStatus status);

// Allocate from a pool. DeviceLocal/StolenMemory return
// PoolUnavailable until a driver registers them; see above.
GpuMemoryStatus gpuMemoryAlloc(GpuMemoryPoolKind pool, uint64_t bytes,
                               uint64_t alignment,
                               GpuMemoryAllocation& out);
GpuMemoryStatus gpuMemoryFree(const GpuMemoryAllocation& allocation);

} // namespace sagami::kernel
