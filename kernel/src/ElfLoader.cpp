#include "sagami/kernel/ElfLoader.hpp"

namespace sagami::kernel {

namespace {

constexpr uint8_t kElfMagic0 = 0x7F;
constexpr uint8_t kElfMagic1 = 'E';
constexpr uint8_t kElfMagic2 = 'L';
constexpr uint8_t kElfMagic3 = 'F';
constexpr uint8_t kElfClass32 = 1;
constexpr uint16_t kElfTypeExecutable = 2;
constexpr uint16_t kElfMachine386 = 3;
constexpr uint32_t kProgramLoad = 1;

struct Elf32Header {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint32_t entry;
    uint32_t program_header_offset;
    uint32_t section_header_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_header_entry_size;
    uint16_t program_header_count;
    uint16_t section_header_entry_size;
    uint16_t section_header_count;
    uint16_t section_name_index;
} __attribute__((packed));

struct Elf32ProgramHeader {
    uint32_t type;
    uint32_t offset;
    uint32_t virtual_address;
    uint32_t physical_address;
    uint32_t file_size;
    uint32_t memory_size;
    uint32_t flags;
    uint32_t align;
} __attribute__((packed));

bool rangeFits(size_t offset, size_t length, size_t size) {
    return offset <= size && length <= size - offset;
}

} // namespace

ElfLoadResult parseElf32Image(const uint8_t* image, size_t size, ElfImage& out_image) {
    if (!rangeFits(0, sizeof(Elf32Header), size)) {
        return ElfLoadResult::Truncated;
    }

    const auto* header = reinterpret_cast<const Elf32Header*>(image);
    if (header->ident[0] != kElfMagic0 || header->ident[1] != kElfMagic1 ||
        header->ident[2] != kElfMagic2 || header->ident[3] != kElfMagic3 ||
        header->type != kElfTypeExecutable) {
        return ElfLoadResult::InvalidHeader;
    }

    if (header->ident[4] != kElfClass32) {
        return ElfLoadResult::UnsupportedClass;
    }

    if (header->machine != kElfMachine386) {
        return ElfLoadResult::UnsupportedMachine;
    }

    const size_t ph_offset = header->program_header_offset;
    const size_t ph_size = static_cast<size_t>(header->program_header_entry_size) * header->program_header_count;
    if (!rangeFits(ph_offset, ph_size, size)) {
        return ElfLoadResult::Truncated;
    }

    out_image = {};
    out_image.entry = header->entry;

    for (uint16_t i = 0; i < header->program_header_count; ++i) {
        const size_t offset = ph_offset + static_cast<size_t>(i) * header->program_header_entry_size;
        if (!rangeFits(offset, sizeof(Elf32ProgramHeader), size)) {
            return ElfLoadResult::Truncated;
        }

        const auto* program = reinterpret_cast<const Elf32ProgramHeader*>(image + offset);
        if (program->type != kProgramLoad) {
            continue;
        }

        if (out_image.segment_count >= 16) {
            return ElfLoadResult::TooManySegments;
        }
        if (!rangeFits(program->offset, program->file_size, size)) {
            return ElfLoadResult::Truncated;
        }

        out_image.segments[out_image.segment_count++] = {
            .virtual_address = program->virtual_address,
            .file_offset = program->offset,
            .file_size = program->file_size,
            .memory_size = program->memory_size,
            .flags = program->flags,
        };
    }

    return ElfLoadResult::Ok;
}

} // namespace sagami::kernel
