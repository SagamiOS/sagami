#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uintptr_t kPageSize = 4096;
constexpr uintptr_t kKernelBase = 0x00000000;
constexpr uintptr_t kUserBase = 0x40000000;
// User mappings live in the 1 GiB..1 GiB+66 MiB window plus the stack
// window below kUserStackTop. Everything outside is supervisor-only.
constexpr uintptr_t kUserLimit = 0xC0000000;
constexpr uintptr_t kUserStackTop = 0xBFFF0000;

enum PageFlags : uint64_t {
    PagePresent = 1ull << 0,
    PageWritable = 1ull << 1,
    PageUser = 1ull << 2,
    PageWriteThrough = 1ull << 3,
    PageCacheDisable = 1ull << 4,
    PageNoExecute = 1ull << 63,
};

void initializePaging();
void setFramebufferIdentityMapping(uintptr_t physical_address, uint32_t size);
void addDeviceIdentityMapping(uintptr_t physical_address, uint32_t size);
uintptr_t allocatePage();
void freePage(uintptr_t physical_address);
bool mapUserPage(uintptr_t virtual_address, uintptr_t physical_address, uint64_t flags);
bool unmapUserPage(uintptr_t virtual_address);
bool isUserRangeMapped(uintptr_t virtual_address, uintptr_t length, bool writable);

} // namespace sagami::kernel
