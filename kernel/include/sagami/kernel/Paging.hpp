#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uintptr_t kPageSize = 4096;
constexpr uintptr_t kKernelBase = 0x00000000;
constexpr uintptr_t kUserBase = 0x40000000;
constexpr uintptr_t kUserStackTop = 0xBFFF0000;

enum PageFlags : uint32_t {
    PagePresent = 1 << 0,
    PageWritable = 1 << 1,
    PageUser = 1 << 2,
    PageWriteThrough = 1 << 3,
    PageCacheDisable = 1 << 4,
};

void initializePaging();
void setFramebufferIdentityMapping(uintptr_t physical_address, uint32_t size);
void addDeviceIdentityMapping(uintptr_t physical_address, uint32_t size);
uintptr_t allocatePage();
void freePage(uintptr_t physical_address);
uint32_t allocatedMemoryKib();
uint32_t pagePoolTotalPages();
uint32_t pagePoolUsedPages();
uint32_t pagePoolFreePages();
bool mapPage(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags);
bool mapUserPage(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags);

} // namespace sagami::kernel
