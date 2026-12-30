#pragma once

#include "sagami/kernel/Multiboot.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Physical frame allocator driven by the Multiboot2 memory map.
//
// Frames are 4 KiB. Only memory below 4 GiB is managed: several parts of
// the kernel and userland still store physical addresses in 32-bit fields,
// so handing out frames above that limit would truncate them. Memory above
// 4 GiB is reported in the installed total but is not allocated from.
void initializePhysicalMemory(const Multiboot2Info* info);

uintptr_t allocateFrames(uint32_t frame_count);
void freeFrames(uintptr_t physical_address, uint32_t frame_count);

uint32_t physicalMemoryTotalFrames();
uint32_t physicalMemoryUsedFrames();
uint32_t physicalMemoryFreeFrames();
uint32_t installedMemoryKib();

} // namespace sagami::kernel
