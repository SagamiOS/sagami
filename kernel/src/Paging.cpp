#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {

namespace {

alignas(4096) uint32_t g_page_directory[1024];
constexpr uint32_t kIdentityPageTables = 256;
constexpr uint32_t kFramebufferPageTables = 16;
constexpr uint32_t kDevicePageTables = 8;
alignas(4096) uint32_t g_identity_page_tables[kIdentityPageTables][1024];
alignas(4096) uint32_t g_framebuffer_identity_page_tables[kFramebufferPageTables][1024];
alignas(4096) uint32_t g_device_identity_page_tables[kDevicePageTables][1024];
alignas(4096) uint32_t g_user_page_table[1024];
constexpr uint32_t kUserExtraPageTables = 32;
alignas(4096) uint32_t g_user_extra_page_tables[kUserExtraPageTables][1024];
alignas(4096) uint32_t g_user_stack_page_table[1024];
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
uint32_t g_framebuffer_physical_address = 0;
uint32_t g_framebuffer_size = 0;
bool g_paging_enabled = false;

struct DeviceMapping {
    uint32_t physical_address = 0;
    uint32_t size = 0;
};

DeviceMapping g_device_mappings[kDevicePageTables] {};
uint32_t g_device_mapping_count = 0;

void loadPageDirectory(uint32_t address) {
    asm volatile("mov %0, %%cr3" : : "r"(address));
}

void enablePaging() {
    uint32_t cr0;
    asm volatile("mov %%cr0, %0" : "=r"(cr0));
    cr0 |= 0x80000000u;
    asm volatile("mov %0, %%cr0" : : "r"(cr0));
}

uint32_t pageDirectoryIndex(uint32_t virtual_address) {
    return virtual_address >> 22;
}

uint32_t pageTableIndex(uint32_t virtual_address) {
    return (virtual_address >> 12) & 0x3FF;
}

void installFramebufferIdentityMapping() {
    if (g_framebuffer_physical_address == 0 || g_framebuffer_size == 0) {
        return;
    }

    const uint32_t first_directory = pageDirectoryIndex(g_framebuffer_physical_address);
    const uint32_t last_address = g_framebuffer_physical_address + g_framebuffer_size - 1;
    const uint32_t last_directory = pageDirectoryIndex(last_address);
    const uint32_t directory_count = last_directory - first_directory + 1;

    for (uint32_t table = 0; table < directory_count && table < kFramebufferPageTables; ++table) {
        const uint32_t directory = first_directory + table;
        const uint32_t base = directory << 22;
        for (uint32_t entry = 0; entry < 1024; ++entry) {
            const uint32_t address = base + entry * kPageSize;
            g_framebuffer_identity_page_tables[table][entry] = address | PagePresent | PageWritable;
        }
        g_page_directory[directory] =
            reinterpret_cast<uint32_t>(g_framebuffer_identity_page_tables[table]) | PagePresent | PageWritable;
    }

    if (g_paging_enabled) {
        for (uint32_t offset = 0; offset < g_framebuffer_size; offset += kPageSize) {
            const uint32_t address = g_framebuffer_physical_address + offset;
            asm volatile("invlpg (%0)" : : "r"(address) : "memory");
        }
    }
}

void installDeviceIdentityMappings() {
    for (uint32_t mapping_index = 0; mapping_index < g_device_mapping_count && mapping_index < kDevicePageTables; ++mapping_index) {
        const DeviceMapping& mapping = g_device_mappings[mapping_index];
        if (mapping.physical_address == 0 || mapping.size == 0) {
            continue;
        }

        const uint32_t first_directory = pageDirectoryIndex(mapping.physical_address);
        const uint32_t base = first_directory << 22;
        for (uint32_t entry = 0; entry < 1024; ++entry) {
            const uint32_t address = base + entry * kPageSize;
            g_device_identity_page_tables[mapping_index][entry] = address | PagePresent | PageWritable;
        }
        g_page_directory[first_directory] =
            reinterpret_cast<uint32_t>(g_device_identity_page_tables[mapping_index]) | PagePresent | PageWritable;

        if (g_paging_enabled) {
            const uint32_t end = mapping.physical_address + mapping.size;
            for (uint32_t address = mapping.physical_address & ~(kPageSize - 1); address < end; address += kPageSize) {
                asm volatile("invlpg (%0)" : : "r"(address) : "memory");
            }
        }
    }
}

} // namespace

void setFramebufferIdentityMapping(uint32_t physical_address, uint32_t size) {
    g_framebuffer_physical_address = physical_address;
    g_framebuffer_size = size;
    if (g_paging_enabled) {
        installFramebufferIdentityMapping();
    }
}

void addDeviceIdentityMapping(uint32_t physical_address, uint32_t size) {
    if (physical_address == 0 || size == 0 || g_device_mapping_count >= kDevicePageTables) {
        return;
    }

    g_device_mappings[g_device_mapping_count++] = {physical_address, size};
    if (g_paging_enabled) {
        installDeviceIdentityMappings();
    }
}

void initializePaging() {
    for (uint32_t i = 0; i < 1024; ++i) {
        g_page_directory[i] = 0;
        g_user_page_table[i] = 0;
        g_user_stack_page_table[i] = 0;
        for (uint32_t table = 0; table < kFramebufferPageTables; ++table) {
            g_framebuffer_identity_page_tables[table][i] = 0;
        }
        for (uint32_t table = 0; table < kDevicePageTables; ++table) {
            g_device_identity_page_tables[table][i] = 0;
        }
        for (uint32_t table = 0; table < kUserExtraPageTables; ++table) {
            g_user_extra_page_tables[table][i] = 0;
        }
    }

    for (uint32_t table = 0; table < kIdentityPageTables; ++table) {
        for (uint32_t entry = 0; entry < 1024; ++entry) {
            const uint32_t address = (table * 1024 + entry) * kPageSize;
            g_identity_page_tables[table][entry] = address | PagePresent | PageWritable;
        }
        g_page_directory[table] =
            reinterpret_cast<uint32_t>(g_identity_page_tables[table]) | PagePresent | PageWritable;
    }

    g_page_directory[pageDirectoryIndex(kUserBase)] =
        reinterpret_cast<uint32_t>(g_user_page_table) | PagePresent | PageWritable | PageUser;
    for (uint32_t table = 0; table < kUserExtraPageTables; ++table) {
        g_page_directory[pageDirectoryIndex(kUserBase) + 1 + table] =
            reinterpret_cast<uint32_t>(g_user_extra_page_tables[table]) | PagePresent | PageWritable | PageUser;
    }
    g_page_directory[pageDirectoryIndex(kUserStackTop)] =
        reinterpret_cast<uint32_t>(g_user_stack_page_table) | PagePresent | PageWritable | PageUser;

    installFramebufferIdentityMapping();
    installDeviceIdentityMappings();

    loadPageDirectory(reinterpret_cast<uint32_t>(g_page_directory));
    enablePaging();
    g_paging_enabled = true;
}

uint32_t allocatePage() {
    for (uint32_t i = 0; i < kPagePoolPages; ++i) {
        if (!testBitmap(i)) {
            setBitmap(i);
            return reinterpret_cast<uint32_t>(&g_page_pool[i * kPageSize]);
        }
    }
    return 0;
}

void freePage(uint32_t physical_address) {
    const uint32_t pool_start = reinterpret_cast<uint32_t>(g_page_pool);
    if (physical_address < pool_start || physical_address >= pool_start + sizeof(g_page_pool)) {
        return;
    }

    const uint32_t index = (physical_address - pool_start) / kPageSize;
    clearBitmap(index);
}

uint32_t allocatedMemoryKib() {
    uint32_t pages = 0;
    for (uint32_t i = 0; i < kPagePoolPages / 32; ++i) {
        pages += bitCount(g_page_bitmap[i]);
    }
    return pages * (kPageSize / 1024);
}

bool mapPage(uint32_t virtual_address, uint32_t physical_address, uint32_t flags) {
    const uint32_t directory = pageDirectoryIndex(virtual_address);
    if (directory >= kIdentityPageTables) {
        return false;
    }

    g_identity_page_tables[directory][pageTableIndex(virtual_address)] =
        (physical_address & 0xFFFFF000u) | (flags & 0xFFFu);
    asm volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
    return true;
}

bool mapUserPage(uint32_t virtual_address, uint32_t physical_address, uint32_t flags) {
    uint32_t* table = nullptr;
    const uint32_t directory = pageDirectoryIndex(virtual_address);
    const uint32_t user_directory = pageDirectoryIndex(kUserBase);

    if (directory == user_directory) {
        table = g_user_page_table;
    } else if (directory > user_directory && directory <= user_directory + kUserExtraPageTables) {
        table = g_user_extra_page_tables[directory - user_directory - 1];
    } else if (directory == pageDirectoryIndex(kUserStackTop)) {
        table = g_user_stack_page_table;
    } else {
        return false;
    }

    table[pageTableIndex(virtual_address)] =
        (physical_address & 0xFFFFF000u) | PagePresent | PageUser | (flags & 0xFFFu);
    asm volatile("invlpg (%0)" : : "r"(virtual_address) : "memory");
    return true;
}

} // namespace sagami::kernel
