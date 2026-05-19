#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kIdentityGigabytes = 64;
constexpr uint32_t kUserExtraTables = 33;
alignas(4096) uint64_t g_pml4[512];
alignas(4096) uint64_t g_pdpt[512];
alignas(4096) uint64_t g_identity_pds[kIdentityGigabytes][512];
alignas(4096) uint64_t g_user_page_tables[kUserExtraTables][512];
alignas(4096) uint64_t g_user_stack_page_table[512];

constexpr uint32_t kPagePoolPages = 2048;
alignas(4096) uint8_t g_page_pool[kPagePoolPages * kPageSize];
uint32_t g_page_bitmap[kPagePoolPages / 32] {};

void setBitmap(uint32_t index) {
    g_page_bitmap[index / 32] |= (1u << (index % 32));
}

void clearBitmap(uint32_t index) {
    g_page_bitmap[index / 32] &= ~(1u << (index % 32));
}

bool testBitmap(uint32_t index) {
    return (g_page_bitmap[index / 32] & (1u << (index % 32))) != 0;
}

uint32_t bitCount(uint32_t value) {
    uint32_t count = 0;
    while (value != 0) {
        count += value & 1u;
        value >>= 1;
    }
    return count;
}

uintptr_t g_framebuffer_physical_address = 0;
uintptr_t g_framebuffer_size = 0;
bool g_paging_enabled = false;

struct DeviceMapping {
    uintptr_t physical_address = 0;
    uint32_t size = 0;
};

constexpr uint32_t kMaxDeviceMappings = 16;
DeviceMapping g_device_mappings[kMaxDeviceMappings] {};
uint32_t g_device_mapping_count = 0;

void loadPageDirectory(uintptr_t address) {
    asm volatile("mov %0, %%cr3" : : "r"(address));
}

void installFramebufferIdentityMapping() {
    if (g_framebuffer_physical_address == 0 || g_framebuffer_size == 0) {
        return;
    }
    const uint64_t start = g_framebuffer_physical_address;
    const uint64_t end = start + g_framebuffer_size;
    for (uint64_t addr = (start & ~0x1FFFFFull); addr < end; addr += 0x200000ull) {
        const uint64_t gb = (addr >> 30) & 0x1FF;
        const uint64_t pd_idx = (addr >> 21) & 0x1FF;
        if (gb < kIdentityGigabytes) {
            g_identity_pds[gb][pd_idx] |= PageWriteThrough;
            if (g_paging_enabled) {
                asm volatile("invlpg (%0)" : : "r"(addr) : "memory");
            }
        }
    }
}

void installDeviceIdentityMappings() {
    for (uint32_t i = 0; i < g_device_mapping_count; ++i) {
        const DeviceMapping& mapping = g_device_mappings[i];
        if (mapping.physical_address == 0 || mapping.size == 0) {
            continue;
        }
        const uint64_t start = mapping.physical_address;
        const uint64_t end = start + mapping.size;
        for (uint64_t addr = (start & ~0x1FFFFFull); addr < end; addr += 0x200000ull) {
            const uint64_t gb = (addr >> 30) & 0x1FF;
            const uint64_t pd_idx = (addr >> 21) & 0x1FF;
            if (gb < kIdentityGigabytes) {
                g_identity_pds[gb][pd_idx] |= PageWriteThrough | PageCacheDisable;
                if (g_paging_enabled) {
                    asm volatile("invlpg (%0)" : : "r"(addr) : "memory");
                }
            }
        }
    }
}

void initializePat() {
    uint32_t low, high;
    asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(0x277));
    low = (low & 0xFFFF00FFu) | 0x0100u;
    asm volatile("wrmsr" : : "a"(low), "d"(high), "c"(0x277));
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
    }

    g_pml4[0] = reinterpret_cast<uintptr_t>(g_pdpt) | PagePresent | PageWritable | PageUser;

    constexpr uint64_t PageHuge = 0x80;
    for (uint64_t gb = 0; gb < kIdentityGigabytes; ++gb) {
        g_pdpt[gb] = reinterpret_cast<uintptr_t>(g_identity_pds[gb]) | PagePresent | PageWritable | PageUser;
        const uint64_t gb_base = gb << 30;
        for (uint64_t entry = 0; entry < 512; ++entry) {
            g_identity_pds[gb][entry] = (gb_base + (entry << 21)) | PagePresent | PageWritable | PageHuge;
        }
    }

    for (uint32_t i = 0; i < kUserExtraTables; ++i) {
        g_identity_pds[1][i] = reinterpret_cast<uintptr_t>(g_user_page_tables[i]) | PagePresent | PageWritable | PageUser;
    }
    g_identity_pds[2][511] = reinterpret_cast<uintptr_t>(g_user_stack_page_table) | PagePresent | PageWritable | PageUser;

    installFramebufferIdentityMapping();
    installDeviceIdentityMappings();

    loadPageDirectory(reinterpret_cast<uintptr_t>(g_pml4));
    g_paging_enabled = true;
}

uintptr_t allocatePage() {
    for (uint32_t i = 0; i < kPagePoolPages; ++i) {
        if (!testBitmap(i)) {
            setBitmap(i);
            return reinterpret_cast<uintptr_t>(&g_page_pool[i * kPageSize]);
        }
    }
    return 0;
}

void freePage(uintptr_t physical_address) {
    const uintptr_t pool_start = reinterpret_cast<uintptr_t>(g_page_pool);
    if (physical_address < pool_start || physical_address >= pool_start + sizeof(g_page_pool)) {
        return;
    }
    const uintptr_t index = (physical_address - pool_start) / kPageSize;
    clearBitmap(static_cast<uint32_t>(index));
}

uint32_t allocatedMemoryKib() {
    return pagePoolUsedPages() * (kPageSize / 1024);
}

uint32_t pagePoolTotalPages() {
    return kPagePoolPages;
}

uint32_t pagePoolUsedPages() {
    uint32_t pages = 0;
    for (uint32_t i = 0; i < kPagePoolPages / 32; ++i) {
        pages += bitCount(g_page_bitmap[i]);
    }
    return pages;
}

uint32_t pagePoolFreePages() {
    return kPagePoolPages - pagePoolUsedPages();
}

bool mapPage(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags) {
    return mapUserPage(virtual_address, physical_address, flags);
}

bool mapUserPage(uintptr_t virtual_address, uintptr_t physical_address, uint32_t flags) {
    uint64_t* table = nullptr;
    const uintptr_t pdpt_idx = (virtual_address >> 30) & 0x1FF;
    const uintptr_t pd_idx = (virtual_address >> 21) & 0x1FF;
    const uintptr_t pt_idx = (virtual_address >> 12) & 0x1FF;

    if (pdpt_idx == 1 && pd_idx < kUserExtraTables) {
        table = g_user_page_tables[pd_idx];
    } else if (pdpt_idx == 2 && pd_idx == 511) {
        table = g_user_stack_page_table;
    } else {
        return false;
    }

    table[pt_idx] = (physical_address & 0xFFFFFFFFFFFFF000ull) | PagePresent | PageUser | (flags & 0xFFFu);
    asm volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
    return true;
}

} // namespace sagami::kernel
