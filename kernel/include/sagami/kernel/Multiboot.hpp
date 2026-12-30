#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uint32_t kMultiboot2BootloaderMagic = 0x36D76289;
constexpr uint32_t kMultiboot2TagTypeEnd = 0;
constexpr uint32_t kMultiboot2TagTypeModule = 3;
constexpr uint32_t kMultiboot2TagTypeBasicMemoryInfo = 4;
constexpr uint32_t kMultiboot2TagTypeMemoryMap = 6;
constexpr uint32_t kMultiboot2TagTypeFramebuffer = 8;
constexpr uint32_t kMultiboot2MemoryAvailable = 1;

struct Multiboot2Info {
    uint32_t total_size;
    uint32_t reserved;
} __attribute__((packed));

struct Multiboot2Tag {
    uint32_t type;
    uint32_t size;
} __attribute__((packed));

struct Multiboot2ModuleTag {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    // Null-terminated command line follows.
} __attribute__((packed));

struct Multiboot2BasicMemoryInfoTag {
    uint32_t type;
    uint32_t size;
    uint32_t mem_lower_kib;
    uint32_t mem_upper_kib;
} __attribute__((packed));

struct Multiboot2MemoryMapTag {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
} __attribute__((packed));

struct Multiboot2MemoryMapEntry {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t reserved;
} __attribute__((packed));

struct Multiboot2FramebufferTag {
    uint32_t type;
    uint32_t size;
    uint64_t framebuffer_addr;
    uint32_t framebuffer_pitch;
    uint32_t framebuffer_width;
    uint32_t framebuffer_height;
    uint8_t framebuffer_bpp;
    uint8_t framebuffer_type;
    uint16_t reserved;
    uint8_t color_info[6];
} __attribute__((packed));

} // namespace sagami::kernel
