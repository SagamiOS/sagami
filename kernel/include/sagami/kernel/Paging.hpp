#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uintptr_t kPageSize = 4096;
constexpr uintptr_t kKernelBase = 0x00000000;
constexpr uintptr_t kUserBase = 0x40000000;
// User mappings live in the 1 GiB..1 GiB+256 MiB window plus the stack
// window below kUserStackTop. Everything outside is supervisor-only.
// The 256 MiB window holds the loaded image, its brk heap and the
// Linux-personality mmap arena (see docs/linux-compatibility.md).
// The Win32 runtime lays its PE image (64 MiB), heap (64 MiB) and
// program-file buffer (48 MiB) out inside the upper half; the old
// 128 MiB window capped PE files at 8 MiB and images at 32 MiB,
// which a GPUI-class application exceeds.
constexpr uintptr_t kUserWindowEnd = 0x50000000;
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
// Physical frame behind a user page, or 0 when the page is not mapped.
// Lets the ELF loader merge page-sharing segments and lets munmap free
// anonymous pages without a separate bookkeeping table.
uintptr_t userPagePhysical(uintptr_t virtual_address);
// Raw leaf entry for a user page, or 0 when unmapped.
uint64_t userPageEntry(uintptr_t virtual_address);
// Replaces the permission bits of a mapped user page, keeping its frame.
// Writable pages stay non-executable (W^X), as in mapUserPage.
bool setUserPageFlags(uintptr_t virtual_address, uint64_t flags);

} // namespace sagami::kernel
