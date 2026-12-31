#include "sagami/kernel/GpuMemory.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {
namespace {

bool isPowerOfTwo(uint64_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

uint64_t alignUp(uint64_t value, uint64_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

// Spinlock for the global pools. APs currently park and the
// scheduler is BSP-only, but allocator state must stay coherent
// if a second CPU ever allocates; the lock is uncontended today.
struct SpinLock {
    volatile uint32_t state = 0;
    void lock() {
        while (__atomic_exchange_n(&state, 1u, __ATOMIC_ACQUIRE) != 0) {
            asm volatile("pause");
        }
    }
    void unlock() {
        __atomic_store_n(&state, 0u, __ATOMIC_RELEASE);
    }
};

struct Pool {
    GpuRangeAllocator allocator;
    uintptr_t cpu_base = 0;
    bool available = false;
};

Pool g_pools[3] {};
SpinLock g_lock;
bool g_initialized = false;

// 1 MiB of shared staging memory: enough for command/vertex
// staging experiments, small enough for low-memory machines.
// It is ordinary RAM from the frame allocator, not VRAM.
constexpr uint32_t kSharedPoolFrames = 256;

#ifndef SAGAMI_HOST_TEST
void writeDecimal(uint64_t value) {
    char buffer[20] {};
    uint32_t index = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && index < sizeof(buffer)) {
        buffer[index++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (index > 0) {
        char text[2] {buffer[--index], '\0'};
        serialWrite(text);
    }
}
#endif

} // namespace

void GpuRangeAllocator::init(uint64_t size) {
    size_ = size;
    block_count_ = size == 0 ? 0 : 1;
    blocks_[0] = {0, size, false};
    for (uint32_t i = 1; i < kMaxBlocks; ++i) {
        blocks_[i] = {};
    }
}

GpuMemoryStatus GpuRangeAllocator::alloc(uint64_t bytes,
                                         uint64_t alignment,
                                         uint64_t& offset_out) {
    offset_out = 0;
    if (bytes == 0 || !isPowerOfTwo(alignment) ||
        alignment > (1ull << 31)) {
        return GpuMemoryStatus::InvalidArgument;
    }
    if (size_ == 0) {
        return GpuMemoryStatus::PoolUnavailable;
    }
    if (bytes > size_) {
        return GpuMemoryStatus::OutOfMemory;
    }
    for (uint32_t i = 0; i < block_count_; ++i) {
        Block& block = blocks_[i];
        if (block.used) {
            continue;
        }
        const uint64_t start = alignUp(block.offset, alignment);
        const uint64_t padding = start - block.offset;
        if (padding > block.size || bytes > block.size - padding) {
            continue;
        }
        const uint64_t tail = block.size - padding - bytes;
        const uint32_t extra = (padding != 0 ? 1u : 0u) +
                               (tail != 0 ? 1u : 0u);
        if (block_count_ + extra > kMaxBlocks) {
            return GpuMemoryStatus::TableFull;
        }
        // Split into [padding][allocation][tail], keeping the
        // array sorted by offset.
        for (uint32_t j = block_count_ + extra; j-- > i + extra;) {
            blocks_[j] = blocks_[j - extra];
        }
        uint32_t at = i;
        if (padding != 0) {
            blocks_[at++] = {block.offset, padding, false};
        }
        blocks_[at++] = {start, bytes, true};
        if (tail != 0) {
            blocks_[at++] = {start + bytes, tail, false};
        }
        block_count_ += extra;
        offset_out = start;
        return GpuMemoryStatus::Ok;
    }
    return GpuMemoryStatus::OutOfMemory;
}

GpuMemoryStatus GpuRangeAllocator::free(uint64_t offset) {
    for (uint32_t i = 0; i < block_count_; ++i) {
        if (blocks_[i].offset != offset) {
            continue;
        }
        if (!blocks_[i].used) {
            return GpuMemoryStatus::NotAllocated;
        }
        blocks_[i].used = false;
        // Coalesce with free neighbours on both sides.
        if (i + 1 < block_count_ && !blocks_[i + 1].used) {
            blocks_[i].size += blocks_[i + 1].size;
            for (uint32_t j = i + 1; j + 1 < block_count_; ++j) {
                blocks_[j] = blocks_[j + 1];
            }
            --block_count_;
        }
        if (i > 0 && !blocks_[i - 1].used) {
            blocks_[i - 1].size += blocks_[i].size;
            for (uint32_t j = i; j + 1 < block_count_; ++j) {
                blocks_[j] = blocks_[j + 1];
            }
            --block_count_;
        }
        return GpuMemoryStatus::Ok;
    }
    return GpuMemoryStatus::NotAllocated;
}

GpuMemoryStats GpuRangeAllocator::stats() const {
    GpuMemoryStats result {};
    result.total_bytes = size_;
    for (uint32_t i = 0; i < block_count_; ++i) {
        if (blocks_[i].used) {
            result.used_bytes += blocks_[i].size;
            ++result.allocation_count;
        } else {
            result.free_bytes += blocks_[i].size;
            ++result.free_block_count;
            if (blocks_[i].size > result.largest_free_bytes) {
                result.largest_free_bytes = blocks_[i].size;
            }
        }
    }
    return result;
}

void initializeGpuMemory() {
    if (g_initialized) {
        return;
    }
    g_initialized = true;
#ifdef SAGAMI_HOST_TEST
    // Host tests exercise GpuRangeAllocator directly; there is
    // no frame allocator to carve a shared pool from.
    return;
#else
    const uintptr_t base = allocateFrames(kSharedPoolFrames);
    Pool& shared = g_pools[static_cast<uint32_t>(
        GpuMemoryPoolKind::SystemShared)];
    if (base != 0) {
        shared.allocator.init(
            static_cast<uint64_t>(kSharedPoolFrames) * 4096ull);
        shared.cpu_base = base;
        shared.available = true;
    }
    serialWrite("gpu-memory: shared(system RAM) pool ");
    if (shared.available) {
        writeDecimal(kSharedPoolFrames * 4u);
        serialWrite(" KiB at ");
        serialWriteHex(base);
    } else {
        serialWrite("unavailable (frame allocation failed)");
    }
    // No GPU is initialised, so there is no VRAM pool to offer.
    // Say so instead of letting the aperture size pose as VRAM.
    serialWrite("; device-local(VRAM) pool unavailable "
                "(no GPU initialised); stolen-memory pool "
                "unavailable (reserved only, GGTT not "
                "programmed)\n");
    if (shared.available) {
        // Boot self-test: one aligned allocation and free, so
        // the pool path is exercised in QEMU where no GPU
        // exists. Failure is logged, never hidden.
        GpuMemoryAllocation probe {};
        const GpuMemoryStatus alloc_status = gpuMemoryAlloc(
            GpuMemoryPoolKind::SystemShared, 4096, 4096, probe);
        const GpuMemoryStatus free_status =
            alloc_status == GpuMemoryStatus::Ok
                ? gpuMemoryFree(probe)
                : alloc_status;
        serialWrite("gpu-memory: shared pool self-test ");
        serialWrite(free_status == GpuMemoryStatus::Ok ? "ok\n"
                                                       : "FAILED\n");
    }
#endif
}

bool gpuMemoryPoolAvailable(GpuMemoryPoolKind pool) {
    return g_pools[static_cast<uint32_t>(pool)].available;
}

GpuMemoryStats gpuMemoryPoolStats(GpuMemoryPoolKind pool) {
    g_lock.lock();
    const GpuMemoryStats result =
        g_pools[static_cast<uint32_t>(pool)].allocator.stats();
    g_lock.unlock();
    return result;
}

const char* gpuMemoryPoolName(GpuMemoryPoolKind pool) {
    switch (pool) {
    case GpuMemoryPoolKind::SystemShared:
        return "system-shared";
    case GpuMemoryPoolKind::DeviceLocal:
        return "device-local(VRAM)";
    case GpuMemoryPoolKind::StolenMemory:
        return "stolen-memory";
    }
    return "unknown";
}

const char* gpuMemoryStatusName(GpuMemoryStatus status) {
    switch (status) {
    case GpuMemoryStatus::Ok:
        return "ok";
    case GpuMemoryStatus::InvalidArgument:
        return "invalid-argument";
    case GpuMemoryStatus::OutOfMemory:
        return "out-of-memory";
    case GpuMemoryStatus::PoolUnavailable:
        return "pool-unavailable";
    case GpuMemoryStatus::NotAllocated:
        return "not-allocated";
    case GpuMemoryStatus::TableFull:
        return "table-full";
    }
    return "unknown";
}

GpuMemoryStatus gpuMemoryAlloc(GpuMemoryPoolKind pool, uint64_t bytes,
                               uint64_t alignment,
                               GpuMemoryAllocation& out) {
    out = {};
    out.pool = pool;
    out.size = bytes;
    g_lock.lock();
    Pool& entry = g_pools[static_cast<uint32_t>(pool)];
    if (!entry.available) {
        g_lock.unlock();
        return GpuMemoryStatus::PoolUnavailable;
    }
    uint64_t offset = 0;
    const GpuMemoryStatus status =
        entry.allocator.alloc(bytes, alignment, offset);
    if (status == GpuMemoryStatus::Ok) {
        out.offset = offset;
        out.cpu_address = entry.cpu_base != 0
                              ? entry.cpu_base +
                                    static_cast<uintptr_t>(offset)
                              : 0;
    }
    g_lock.unlock();
    return status;
}

GpuMemoryStatus gpuMemoryFree(const GpuMemoryAllocation& allocation) {
    g_lock.lock();
    Pool& entry =
        g_pools[static_cast<uint32_t>(allocation.pool)];
    const GpuMemoryStatus status =
        entry.available ? entry.allocator.free(allocation.offset)
                        : GpuMemoryStatus::PoolUnavailable;
    g_lock.unlock();
    return status;
}

} // namespace sagami::kernel
