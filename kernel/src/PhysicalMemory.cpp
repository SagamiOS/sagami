#include "sagami/kernel/PhysicalMemory.hpp"

#include "sagami/kernel/Serial.hpp"

extern "C" uint8_t __kernel_start[];
extern "C" uint8_t __kernel_end[];

namespace sagami::kernel {
namespace {

constexpr uintptr_t kFrameSize = 4096;
constexpr uintptr_t kManagedLimit = 0x100000000ull; // 4 GiB
constexpr uint32_t kMaxFrames = static_cast<uint32_t>(kManagedLimit / kFrameSize);

// One bit per frame: 128 KiB of BSS for the whole 4 GiB managed range.
// A set bit means "not available" (reserved or allocated).
uint32_t g_bitmap[kMaxFrames / 32];
// Frames handed out by allocateFrames. Kept separate so freeFrames can
// reject reserved frames and double frees instead of corrupting counts.
uint32_t g_allocated[kMaxFrames / 32];
uint32_t g_total_frames = 0;
uint32_t g_used_frames = 0;
uint32_t g_installed_kib = 0;
bool g_initialized = false;

uintptr_t alignDown(uintptr_t value) {
    return value & ~(kFrameSize - 1);
}

uintptr_t alignUp(uintptr_t value) {
    return (value + kFrameSize - 1) & ~(kFrameSize - 1);
}

bool testBit(uint32_t frame) {
    return (g_bitmap[frame / 32] & (1u << (frame % 32))) != 0;
}

void setBit(uint32_t frame) {
    g_bitmap[frame / 32] |= (1u << (frame % 32));
}

void clearBit(uint32_t frame) {
    g_bitmap[frame / 32] &= ~(1u << (frame % 32));
}

// Marks [start, end) available. Only frames fully inside the range and
// below the managed limit become allocatable.
void markAvailable(uint64_t start, uint64_t end) {
    if (end > kManagedLimit) {
        end = kManagedLimit;
    }
    const uint64_t first = alignUp(static_cast<uintptr_t>(start));
    const uint64_t last = alignDown(static_cast<uintptr_t>(end));
    for (uint64_t addr = first; addr < last; addr += kFrameSize) {
        const uint32_t frame = static_cast<uint32_t>(addr / kFrameSize);
        if (testBit(frame)) {
            clearBit(frame);
            ++g_total_frames;
        }
    }
}

// Marks [start, end) reserved, removing it from the allocatable pool.
void markReserved(uint64_t start, uint64_t end) {
    if (start >= kManagedLimit) {
        return;
    }
    if (end > kManagedLimit) {
        end = kManagedLimit;
    }
    const uint64_t first = alignDown(static_cast<uintptr_t>(start));
    const uint64_t last = alignUp(static_cast<uintptr_t>(end));
    for (uint64_t addr = first; addr < last; addr += kFrameSize) {
        const uint32_t frame = static_cast<uint32_t>(addr / kFrameSize);
        if (!testBit(frame)) {
            setBit(frame);
            if (g_total_frames > 0) {
                --g_total_frames;
            }
        }
    }
}

template <typename Fn>
void forEachTag(const Multiboot2Info* info, Fn fn) {
    if (info == nullptr) {
        return;
    }
    const uintptr_t start = reinterpret_cast<uintptr_t>(info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(info) + info->total_size;
    for (uintptr_t scan = start; scan + sizeof(Multiboot2Tag) <= end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd || tag->size < sizeof(Multiboot2Tag)) {
            break;
        }
        fn(scan, tag);
        scan += (tag->size + 7u) & ~static_cast<uintptr_t>(7);
    }
}

} // namespace

void initializePhysicalMemory(const Multiboot2Info* info) {
    for (uint32_t i = 0; i < kMaxFrames / 32; ++i) {
        g_bitmap[i] = 0xFFFFFFFFu;
        g_allocated[i] = 0;
    }
    g_total_frames = 0;
    g_used_frames = 0;
    g_installed_kib = 0;

    bool saw_memory_map = false;
    uint64_t highest_available_end = 0;
    uint64_t available_kib = 0;
    uint32_t basic_memory_kib = 0;

    forEachTag(info, [&](uintptr_t scan, const Multiboot2Tag* tag) {
        if (tag->type == kMultiboot2TagTypeBasicMemoryInfo &&
            tag->size >= sizeof(Multiboot2BasicMemoryInfoTag)) {
            const auto* memory = reinterpret_cast<const Multiboot2BasicMemoryInfoTag*>(tag);
            basic_memory_kib = memory->mem_upper_kib + 1024u;
        } else if (tag->type == kMultiboot2TagTypeMemoryMap &&
                   tag->size >= sizeof(Multiboot2MemoryMapTag)) {
            const auto* map = reinterpret_cast<const Multiboot2MemoryMapTag*>(tag);
            if (map->entry_size < sizeof(Multiboot2MemoryMapEntry)) {
                return;
            }
            saw_memory_map = true;
            const uintptr_t entries_end = scan + tag->size;
            for (uintptr_t entry_addr = scan + sizeof(Multiboot2MemoryMapTag);
                 entry_addr + sizeof(Multiboot2MemoryMapEntry) <= entries_end;
                 entry_addr += map->entry_size) {
                const auto* entry = reinterpret_cast<const Multiboot2MemoryMapEntry*>(entry_addr);
                if (entry->type != kMultiboot2MemoryAvailable || entry->length == 0) {
                    continue;
                }
                const uint64_t entry_end = entry->base_addr + entry->length;
                if (entry_end <= entry->base_addr) {
                    continue;
                }
                if (entry_end > highest_available_end) {
                    highest_available_end = entry_end;
                }
                available_kib += entry->length / 1024u;
                markAvailable(entry->base_addr, entry_end);
            }
        }
    });

    if (!saw_memory_map && basic_memory_kib > 1024u) {
        // Fallback for bootloaders without a memory map: conventional
        // memory above 1 MiB is contiguous up to mem_upper.
        markAvailable(0x100000, static_cast<uint64_t>(basic_memory_kib) * 1024u);
        highest_available_end = static_cast<uint64_t>(basic_memory_kib) * 1024u;
    }

    // Firmware memory maps can contain overlapping entries. A second
    // pass removes every non-available range (reserved, ACPI NVS /
    // reclaimable, bad memory, EFI runtime) so reserved wins over
    // available wherever they overlap; allocating a frame the
    // firmware still uses would corrupt ACPI/runtime state.
    forEachTag(info, [](uintptr_t scan, const Multiboot2Tag* tag) {
        if (tag->type != kMultiboot2TagTypeMemoryMap ||
            tag->size < sizeof(Multiboot2MemoryMapTag)) {
            return;
        }
        const auto* map = reinterpret_cast<const Multiboot2MemoryMapTag*>(tag);
        if (map->entry_size < sizeof(Multiboot2MemoryMapEntry)) {
            return;
        }
        const uintptr_t entries_end = scan + tag->size;
        for (uintptr_t entry_addr = scan + sizeof(Multiboot2MemoryMapTag);
             entry_addr + sizeof(Multiboot2MemoryMapEntry) <= entries_end;
             entry_addr += map->entry_size) {
            const auto* entry =
                reinterpret_cast<const Multiboot2MemoryMapEntry*>(entry_addr);
            if (entry->type == kMultiboot2MemoryAvailable ||
                entry->length == 0) {
                continue;
            }
            const uint64_t entry_end = entry->base_addr + entry->length;
            if (entry_end > entry->base_addr) {
                markReserved(entry->base_addr, entry_end);
            }
        }
    });

    // Reserved ranges, removed after the available ranges are known so
    // they win even where the firmware reports the memory as available.
    markReserved(0, 0x100000); // real-mode area, VGA, BIOS data
    // The user virtual window replaces the identity map for these
    // physical ranges (see Paging.cpp), so frames there could not be
    // reached through the identity map the kernel uses to clear and
    // fill allocated pages. Keep them out of the allocator.
    markReserved(0x40000000, 0x50000000); // user image/heap/mmap window
    markReserved(0xBFE00000, 0xC0000000); // user stack window
    markReserved(reinterpret_cast<uintptr_t>(__kernel_start),
                 reinterpret_cast<uintptr_t>(__kernel_end));
    if (info != nullptr) {
        const uintptr_t info_addr = reinterpret_cast<uintptr_t>(info);
        markReserved(info_addr, info_addr + info->total_size);
    }
    forEachTag(info, [](uintptr_t, const Multiboot2Tag* tag) {
        if (tag->type == kMultiboot2TagTypeModule &&
            tag->size >= sizeof(Multiboot2ModuleTag)) {
            const auto* module = reinterpret_cast<const Multiboot2ModuleTag*>(tag);
            markReserved(module->mod_start, module->mod_end);
        }
        if (tag->type == kMultiboot2TagTypeFramebuffer &&
            tag->size >= sizeof(Multiboot2FramebufferTag)) {
            const auto* fb = reinterpret_cast<const Multiboot2FramebufferTag*>(tag);
            markReserved(fb->framebuffer_addr,
                         fb->framebuffer_addr +
                             static_cast<uint64_t>(fb->framebuffer_pitch) * fb->framebuffer_height);
        }
    });

    if (available_kib > 0) {
        // Sum of available ranges, not the highest address: the
        // MMIO hole below 4 GiB would otherwise inflate the total
        // (an 8 GiB PC reporting 10 GiB).
        g_installed_kib = available_kib > 0xFFFFFFFFull
                              ? 0xFFFFFFFFu
                              : static_cast<uint32_t>(available_kib);
    } else if (highest_available_end > 0) {
        const uint64_t total_kib = highest_available_end / 1024u;
        g_installed_kib = total_kib > 0xFFFFFFFFull ? 0xFFFFFFFFu
                                                    : static_cast<uint32_t>(total_kib);
    } else {
        g_installed_kib = basic_memory_kib;
    }

    g_initialized = true;
    serialWrite("pmm: usable frames=");
    serialWriteHex(g_total_frames);
    serialWrite(" installed KiB=");
    serialWriteHex(g_installed_kib);
    serialWrite("\n");
}

void reservePhysicalRange(uint64_t base, uint64_t size) {
    if (!g_initialized || size == 0 || base >= kManagedLimit) {
        return;
    }
    const uint64_t end = base + size;
    // Overflow wraps to a small end; treat that as "to the limit"
    // rather than reserving nothing.
    markReserved(base, end > base ? end : kManagedLimit);
}

uintptr_t allocateFrames(uint32_t frame_count) {
    if (!g_initialized || frame_count == 0 || frame_count > g_total_frames - g_used_frames) {
        return 0;
    }

    uint32_t run_start = 0;
    uint32_t run_length = 0;
    for (uint32_t frame = 0; frame < kMaxFrames; ++frame) {
        if (testBit(frame)) {
            run_length = 0;
            run_start = frame + 1;
            continue;
        }
        if (run_length == 0) {
            run_start = frame;
        }
        ++run_length;
        if (run_length == frame_count) {
            for (uint32_t i = 0; i < frame_count; ++i) {
                setBit(run_start + i);
                g_allocated[(run_start + i) / 32] |= (1u << ((run_start + i) % 32));
            }
            g_used_frames += frame_count;
            return static_cast<uintptr_t>(run_start) * kFrameSize;
        }
    }
    return 0;
}

void freeFrames(uintptr_t physical_address, uint32_t frame_count) {
    if (!g_initialized || frame_count == 0) {
        return;
    }
    const uint32_t first = static_cast<uint32_t>(alignDown(physical_address) / kFrameSize);
    for (uint32_t i = 0; i < frame_count && first + i < kMaxFrames; ++i) {
        const uint32_t frame = first + i;
        if ((g_allocated[frame / 32] & (1u << (frame % 32))) != 0) {
            g_allocated[frame / 32] &= ~(1u << (frame % 32));
            clearBit(frame);
            if (g_used_frames > 0) {
                --g_used_frames;
            }
        }
    }
}

uint32_t physicalMemoryTotalFrames() {
    return g_total_frames;
}

uint32_t physicalMemoryUsedFrames() {
    return g_used_frames;
}

uint32_t physicalMemoryFreeFrames() {
    return g_total_frames - g_used_frames;
}

uint32_t installedMemoryKib() {
    return g_installed_kib;
}

} // namespace sagami::kernel
