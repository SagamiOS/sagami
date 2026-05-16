#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

struct ElfLoadSegment {
    uint32_t virtual_address = 0;
    uint32_t file_offset = 0;
    uint32_t file_size = 0;
    uint32_t memory_size = 0;
    uint32_t flags = 0;
};

struct ElfImage {
    uint32_t entry = 0;
    ElfLoadSegment segments[16] {};
    uint32_t segment_count = 0;
};

enum class ElfLoadResult {
    Ok,
    InvalidHeader,
    UnsupportedClass,
    UnsupportedMachine,
    TooManySegments,
    Truncated,
};

ElfLoadResult parseElf32Image(const uint8_t* image, size_t size, ElfImage& out_image);

} // namespace sagami::kernel
