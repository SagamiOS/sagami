#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uint32_t kPageSize = 4096;
constexpr uint32_t kKernelBase = 0x00000000;
constexpr uint32_t kUserBase = 0x40000000;
constexpr uint32_t kUserStackTop = 0xBFFF0000;

enum PageFlags : uint32_t {
    PagePresent = 1 << 0,
    PageWritable = 1 << 1,
    PageUser = 1 << 2,
};

void initializePaging();
void setFramebufferIdentityMapping(uint32_t physical_address, uint32_t size);
void addDeviceIdentityMapping(uint32_t physical_address, uint32_t size);
uint32_t allocatePage();
void freePage(uint32_t physical_address);
uint32_t allocatedMemoryKib();
bool mapPage(uint32_t virtual_address, uint32_t physical_address, uint32_t flags);
bool mapUserPage(uint32_t virtual_address, uint32_t physical_address, uint32_t flags);

} // namespace sagami::kernel
