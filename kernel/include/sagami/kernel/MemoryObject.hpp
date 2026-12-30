#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct MemoryObject {
    static constexpr uint32_t max_pages = 8192;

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
