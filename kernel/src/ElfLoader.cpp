#include "sagami/kernel/ElfLoader.hpp"

namespace sagami::kernel {

namespace {

constexpr uint8_t kElfMagic0 = 0x7F;
constexpr uint8_t kElfMagic1 = 'E';
constexpr uint8_t kElfMagic2 = 'L';
constexpr uint8_t kElfMagic3 = 'F';
constexpr uint8_t kElfClass64 = 2;
constexpr uint16_t kElfTypeExecutable = 2;
constexpr uint16_t kElfMachineX86_64 = 62;
constexpr uint32_t kProgramLoad = 1;

struct Elf64Header {
    uint8_t ident[16];
    uint16_t type;
    uint16_t machine;
    uint32_t version;
    uint64_t entry;
    uint64_t program_header_offset;
    uint64_t section_header_offset;
    uint32_t flags;
    uint16_t header_size;
    uint16_t program_header_entry_size;
    uint16_t program_header_count;
    uint16_t section_header_entry_size;
    uint16_t section_header_count;
    uint16_t section_name_index;
} __attribute__((packed));

struct Elf64ProgramHeader {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t virtual_address;
    uint64_t physical_address;
    uint64_t file_size;
    uint64_t memory_size;
    uint64_t align;
} __attribute__((packed));

bool rangeFits(size_t offset, size_t length, size_t size) {
    return offset <= size && length <= size - offset;
}

} // namespace

ElfLoadResult parseElfImage(const uint8_t* image, size_t size, ElfImage& out_image) {
    if (!rangeFits(0, sizeof(Elf64Header), size)) {
        return ElfLoadResult::Truncated;
    }

    const auto* header = reinterpret_cast<const Elf64Header*>(image);
    if (header->ident[0] != kElfMagic0 || header->ident[1] != kElfMagic1 ||
        header->ident[2] != kElfMagic2 || header->ident[3] != kElfMagic3 ||
        header->type != kElfTypeExecutable) {
        return ElfLoadResult::InvalidHeader;
    }

    if (header->ident[4] != kElfClass64) {
        return ElfLoadResult::UnsupportedClass;
    }

    if (header->machine != kElfMachineX86_64) {
        return ElfLoadResult::UnsupportedMachine;
    }

    const size_t ph_offset = static_cast<size_t>(header->program_header_offset);
    const size_t ph_size = static_cast<size_t>(header->program_header_entry_size) * header->program_header_count;
    if (!rangeFits(ph_offset, ph_size, size)) {
        return ElfLoadResult::Truncated;
    }

    out_image = {};
    out_image.entry = static_cast<uintptr_t>(header->entry);

    for (uint16_t i = 0; i < header->program_header_count; ++i) {
        const size_t offset = ph_offset + static_cast<size_t>(i) * header->program_header_entry_size;
        if (!rangeFits(offset, sizeof(Elf64ProgramHeader), size)) {
            return ElfLoadResult::Truncated;
        }

        const auto* program = reinterpret_cast<const Elf64ProgramHeader*>(image + offset);
        if (program->type != kProgramLoad) {
            continue;
        }

        if (out_image.segment_count >= 16) {
            return ElfLoadResult::TooManySegments;
        }
        if (!rangeFits(static_cast<size_t>(program->offset), static_cast<size_t>(program->file_size), size)) {
            return ElfLoadResult::Truncated;
        }

        out_image.segments[out_image.segment_count++] = {
            .virtual_address = static_cast<uintptr_t>(program->virtual_address),
            .file_offset = static_cast<size_t>(program->offset),
            .file_size = static_cast<size_t>(program->file_size),
            .memory_size = static_cast<size_t>(program->memory_size),
            .flags = program->flags,
        };
    }

    return ElfLoadResult::Ok;
}

} // namespace sagami::kernel
