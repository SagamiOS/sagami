#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct MemoryObject {
    // 16384 pages = 64 MiB per object: a PE image arena or the
    // Win32 heap. The page-pointer array costs 128 KiB of BSS per
    // object slot (16 slots), which is the price of the larger cap.
    static constexpr uint32_t max_pages = 16384;

    uint32_t size = 0;
    uint32_t page_count = 0;
    uintptr_t pages[max_pages] {};
    uint32_t refs = 0;
};

File* createMemoryObjectFile(uint32_t size);
MemoryObject* memoryObjectFromFile(File& file);
bool retainMemoryObjectFile(File& file);
bool mapMemoryObject(MemoryObject& object, uint32_t user_address);
int32_t resizeMemoryObject(MemoryObject& object, uint32_t size);

} // namespace sagami::kernel
