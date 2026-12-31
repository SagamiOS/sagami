#include "sagami/kernel/Paging.hpp"

#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

extern "C" uint8_t __text_start[];
extern "C" uint8_t __text_end[];
extern "C" uint8_t __rodata_start[];
extern "C" uint8_t __rodata_end[];

namespace sagami::kernel {
namespace {

constexpr uint32_t kIdentityGigabytes = 64;
constexpr uint32_t kUserExtraTables = 128; // 128 * 2 MiB = 256 MiB user window
// The first 16 MiB (kernel image) is mapped with 4 KiB pages so text,
// rodata and data can carry different permissions. The rest of the
// identity map uses 2 MiB supervisor pages, writable and non-executable.
constexpr uint32_t kKernelSplitMegabytes = 16;
constexpr uint64_t kPageHuge = 0x80;
constexpr uint64_t kAddressMask = 0x000FFFFFFFFFF000ull;

alignas(4096) uint64_t g_pml4[512];
alignas(4096) uint64_t g_pdpt[512];
alignas(4096) uint64_t g_identity_pds[kIdentityGigabytes][512];
alignas(4096) uint64_t g_kernel_pts[kKernelSplitMegabytes / 2][512];
alignas(4096) uint64_t g_user_page_tables[kUserExtraTables][512];
alignas(4096) uint64_t g_user_stack_page_table[512];

uintptr_t g_framebuffer_physical_address = 0;
uintptr_t g_framebuffer_size = 0;
bool g_paging_enabled = false;
// False when EFER.NXE is off (CPU without NX): bit 63 in a PTE is
// reserved then and would fault, so NX bits are stripped instead.
bool g_nx_enabled = true;

struct DeviceMapping {
    uintptr_t physical_address = 0;
    uint32_t size = 0;
};

constexpr uint32_t kMaxDeviceMappings = 16;
DeviceMapping g_device_mappings[kMaxDeviceMappings] {};
uint32_t g_device_mapping_count = 0;

void invalidate(uintptr_t address) {
    if (g_paging_enabled) {
        asm volatile("invlpg (%0)" : : "r"(address) : "memory");
    }
}

uint64_t kernelPageFlags(uintptr_t address) {
    const uintptr_t text_start = reinterpret_cast<uintptr_t>(__text_start);
    const uintptr_t text_end = reinterpret_cast<uintptr_t>(__text_end);
    const uintptr_t rodata_start = reinterpret_cast<uintptr_t>(__rodata_start);
    const uintptr_t rodata_end = reinterpret_cast<uintptr_t>(__rodata_end);
    if (address >= text_start && address < text_end) {
        return PagePresent; // read + execute, not writable
    }
    if (address >= rodata_start && address < rodata_end) {
        return PagePresent | PageNoExecute; // read-only
    }
    return PagePresent | PageWritable | PageNoExecute;
}

void installIdentityRange(uintptr_t physical_address, uintptr_t size, uint64_t extra_flags) {
    if (physical_address == 0 || size == 0) {
        return;
    }
    const uint64_t start = physical_address & ~0x1FFFFFull;
    const uint64_t end = physical_address + size;
    for (uint64_t addr = start; addr < end; addr += 0x200000ull) {
        const uint64_t gb = (addr >> 30) & 0x1FF;
        const uint64_t pd_idx = (addr >> 21) & 0x1FF;
        if (gb >= kIdentityGigabytes) {
            continue;
        }
        uint64_t& entry = g_identity_pds[gb][pd_idx];
        if ((entry & kPageHuge) != 0) {
            entry |= extra_flags |
                     (g_nx_enabled ? static_cast<uint64_t>(PageNoExecute)
                                   : 0);
            entry &= ~PageUser;
            invalidate(addr);
        }
    }
}

void installFramebufferIdentityMapping() {
    installIdentityRange(g_framebuffer_physical_address, g_framebuffer_size,
                         PageWriteThrough);
}

void installDeviceIdentityMappings() {
    for (uint32_t i = 0; i < g_device_mapping_count; ++i) {
        installIdentityRange(g_device_mappings[i].physical_address,
                             g_device_mappings[i].size,
                             PageWriteThrough | PageCacheDisable);
    }
}

void initializePat() {
    // PAT MSR exists only when CPUID leaf 1 EDX bit 16 is set;
    // touching it otherwise faults. Without PAT the framebuffer
    // mapping stays write-through, which is slower but correct.
    uint32_t eax, ebx, ecx, edx;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                 : "a"(1));
    if ((edx & (1u << 16)) == 0) {
        return;
    }
    uint32_t low, high;
    asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(0x277));
    low = (low & 0xFFFF00FFu) | 0x0100u;
    asm volatile("wrmsr" : : "a"(low), "d"(high), "c"(0x277));
}

// CPUID leaf 7 subleaf 0 EBX feature bits, or 0 when leaf 7 is absent.
// Bit 7 = SMEP, bit 20 = SMAP.
uint32_t cpuLeaf7Ebx() {
    uint32_t eax, ebx, ecx, edx;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(0));
    if (eax < 7) {
        return 0;
    }
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(7), "c"(0));
    return ebx;
}

uint64_t* userPageTableFor(uintptr_t virtual_address) {
    const uintptr_t pdpt_idx = (virtual_address >> 30) & 0x1FF;
    const uintptr_t pd_idx = (virtual_address >> 21) & 0x1FF;
    if (pdpt_idx == 1 && pd_idx < kUserExtraTables) {
        return g_user_page_tables[pd_idx];
    }
    if (pdpt_idx == 2 && pd_idx == 511) {
        return g_user_stack_page_table;
    }
    return nullptr;
}

} // namespace

void setFramebufferIdentityMapping(uintptr_t physical_address, uint32_t size) {
    g_framebuffer_physical_address = physical_address;
    g_framebuffer_size = size;
    if (g_paging_enabled) {
        installFramebufferIdentityMapping();
    }
}

void addDeviceIdentityMapping(uintptr_t physical_address, uint32_t size) {
    if (physical_address == 0 || size == 0 || g_device_mapping_count >= kMaxDeviceMappings) {
        return;
    }
    g_device_mappings[g_device_mapping_count++] = {physical_address, size};
    if (g_paging_enabled) {
        installDeviceIdentityMappings();
    }
}

void initializePaging() {
    initializePat();
    {
        uint32_t low, high;
        asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(0xC0000080));
        g_nx_enabled = (low & (1u << 11)) != 0;
    }

    for (uint32_t i = 0; i < 512; ++i) {
        g_pml4[i] = 0;
        g_pdpt[i] = 0;
        g_user_stack_page_table[i] = 0;
        for (uint32_t gb = 0; gb < kIdentityGigabytes; ++gb) {
            g_identity_pds[gb][i] = 0;
        }
        for (uint32_t t = 0; t < kUserExtraTables; ++t) {
            g_user_page_tables[t][i] = 0;
        }
        for (uint32_t t = 0; t < kKernelSplitMegabytes / 2; ++t) {
            g_kernel_pts[t][i] = 0;
        }
    }

    // PML4[0] must carry the user bit for the user windows below it;
    // the PDPT and leaf entries decide what user mode can actually reach.
    g_pml4[0] = reinterpret_cast<uintptr_t>(g_pdpt) | PagePresent | PageWritable | PageUser;

    for (uint64_t gb = 0; gb < kIdentityGigabytes; ++gb) {
        const bool user_window = (gb == 1 || gb == 2);
        g_pdpt[gb] = reinterpret_cast<uintptr_t>(g_identity_pds[gb]) | PagePresent |
                     PageWritable | (user_window ? static_cast<uint64_t>(PageUser) : 0);
        const uint64_t gb_base = gb << 30;
        for (uint64_t entry = 0; entry < 512; ++entry) {
            g_identity_pds[gb][entry] = (gb_base + (entry << 21)) | PagePresent |
                                        PageWritable | kPageHuge | PageNoExecute;
        }
    }

    // Kernel image: 4 KiB pages with per-section permissions (W^X).
    for (uint32_t table = 0; table < kKernelSplitMegabytes / 2; ++table) {
        const uintptr_t table_base = static_cast<uintptr_t>(table) * 0x200000;
        g_identity_pds[0][table] = reinterpret_cast<uintptr_t>(g_kernel_pts[table]) |
                                   PagePresent | PageWritable;
        for (uint32_t entry = 0; entry < 512; ++entry) {
            const uintptr_t address = table_base + entry * kPageSize;
            g_kernel_pts[table][entry] = address | kernelPageFlags(address);
        }
    }

    for (uint32_t i = 0; i < kUserExtraTables; ++i) {
        g_identity_pds[1][i] = reinterpret_cast<uintptr_t>(g_user_page_tables[i]) |
                               PagePresent | PageWritable | PageUser;
    }
    g_identity_pds[2][511] = reinterpret_cast<uintptr_t>(g_user_stack_page_table) |
                             PagePresent | PageWritable | PageUser;

    if (!g_nx_enabled) {
        for (auto& pd : g_identity_pds) {
            for (uint64_t& entry : pd) {
                entry &= ~static_cast<uint64_t>(PageNoExecute);
            }
        }
        for (auto& pt : g_kernel_pts) {
            for (uint64_t& entry : pt) {
                entry &= ~static_cast<uint64_t>(PageNoExecute);
            }
        }
    }

    installFramebufferIdentityMapping();
    installDeviceIdentityMappings();

    const uintptr_t pml4_address = reinterpret_cast<uintptr_t>(g_pml4);
    asm volatile("mov %0, %%cr3" : : "r"(pml4_address) : "memory");
    g_paging_enabled = true;

    // CR0.WP: supervisor writes honour read-only pages (text/rodata).
    uintptr_t cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= (1ull << 16);
    asm volatile("mov %0, %%cr0" : : "r"(cr0) : "memory");

    const uint32_t leaf7_ebx = cpuLeaf7Ebx();
    const bool has_smep = (leaf7_ebx & (1u << 7)) != 0;
    const bool has_smap = (leaf7_ebx & (1u << 20)) != 0;
    if (has_smep || has_smap) {
        uintptr_t cr4;
        asm volatile("mov %%cr4, %0" : "=r"(cr4));
        if (has_smep) {
            cr4 |= (1ull << 20); // SMEP: kernel must not execute user pages
        }
        if (has_smap) {
            cr4 |= (1ull << 21); // SMAP: kernel must not access user pages
                                 // outside an explicit stac/clac window
                                 // (see UserAccess.cpp)
        }
        asm volatile("mov %0, %%cr4" : : "r"(cr4) : "memory");
        if (has_smap) {
            // Start from AC = 0 so SMAP is actually enforced until the
            // first deliberate stac in the user-copy helpers.
            asm volatile("clac" ::: "memory");
        }
    }
    serialWrite("paging: SMEP=");
    serialWrite(has_smep ? "on" : "off");
    serialWrite(" SMAP=");
    serialWrite(has_smap ? "on" : "off");
    serialWrite("\n");
}

uintptr_t allocatePage() {
    return allocateFrames(1);
}

void freePage(uintptr_t physical_address) {
    freeFrames(physical_address, 1);
}

bool mapUserPage(uintptr_t virtual_address, uintptr_t physical_address, uint64_t flags) {
    uint64_t* table = userPageTableFor(virtual_address);
    if (table == nullptr) {
        return false;
    }
    const uintptr_t pt_idx = (virtual_address >> 12) & 0x1FF;
    uint64_t entry = (physical_address & kAddressMask) | PagePresent | PageUser |
                     (flags & (PageWritable | PageWriteThrough | PageCacheDisable |
                               PageNoExecute));
    if ((entry & PageWritable) != 0 && g_nx_enabled) {
        entry |= PageNoExecute; // W^X for user pages
    }
    if (!g_nx_enabled) {
        entry &= ~static_cast<uint64_t>(PageNoExecute);
    }
    table[pt_idx] = entry;
    invalidate(virtual_address);
    return true;
}

bool unmapUserPage(uintptr_t virtual_address) {
    uint64_t* table = userPageTableFor(virtual_address);
    if (table == nullptr) {
        return false;
    }
    table[(virtual_address >> 12) & 0x1FF] = 0;
    invalidate(virtual_address);
    return true;
}

uintptr_t userPagePhysical(uintptr_t virtual_address) {
    const uint64_t entry = userPageEntry(virtual_address);
    if ((entry & PagePresent) == 0) {
        return 0;
    }
    return static_cast<uintptr_t>(entry & kAddressMask);
}

uint64_t userPageEntry(uintptr_t virtual_address) {
    const uint64_t* table = userPageTableFor(virtual_address);
    if (table == nullptr) {
        return 0;
    }
    return table[(virtual_address >> 12) & 0x1FF];
}

bool setUserPageFlags(uintptr_t virtual_address, uint64_t flags) {
    uint64_t* table = userPageTableFor(virtual_address);
    if (table == nullptr) {
        return false;
    }
    uint64_t& entry = table[(virtual_address >> 12) & 0x1FF];
    if ((entry & PagePresent) == 0) {
        return false;
    }
    entry = (entry & kAddressMask) | PagePresent | PageUser |
            (flags & (PageWritable | PageWriteThrough | PageCacheDisable |
                      PageNoExecute));
    if ((entry & PageWritable) != 0 && g_nx_enabled) {
        entry |= PageNoExecute; // W^X for user pages
    }
    if (!g_nx_enabled) {
        entry &= ~static_cast<uint64_t>(PageNoExecute);
    }
    invalidate(virtual_address);
    return true;
}

bool isUserRangeMapped(uintptr_t virtual_address, uintptr_t length, bool writable) {
    if (length == 0) {
        return virtual_address >= kUserBase && virtual_address < kUserLimit;
    }
    if (virtual_address < kUserBase || virtual_address >= kUserLimit ||
        length > kUserLimit - virtual_address) {
        return false;
    }
    const uintptr_t first_page = virtual_address & ~(kPageSize - 1);
    const uintptr_t last_page = (virtual_address + length - 1) & ~(kPageSize - 1);
    for (uintptr_t page = first_page;; page += kPageSize) {
        const uint64_t* table = userPageTableFor(page);
        if (table == nullptr) {
            return false;
        }
        const uint64_t entry = table[(page >> 12) & 0x1FF];
        if ((entry & PagePresent) == 0 || (entry & PageUser) == 0) {
            return false;
        }
        if (writable && (entry & PageWritable) == 0) {
            return false;
        }
        if (page == last_page) {
            return true;
        }
    }
}

} // namespace sagami::kernel
