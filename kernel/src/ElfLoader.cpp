#include "sagami/kernel/ElfLoader.hpp"

#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {

namespace {

constexpr uint8_t kElfMagic0 = 0x7F;
constexpr uint8_t kElfMagic1 = 'E';
constexpr uint8_t kElfMagic2 = 'L';
constexpr uint8_t kElfMagic3 = 'F';
constexpr uint8_t kElfClass64 = 2;
constexpr uint16_t kElfTypeExecutable = 2;
constexpr uint16_t kElfTypeDynamic = 3;
constexpr uint32_t kProgramInterp = 3;
constexpr uint32_t kProgramNote = 4;
constexpr uint32_t kProgramTls = 7;
constexpr uint32_t kProgramGnuRelro = 0x6474E552;
constexpr uint16_t kElfMachineX86_64 = 62;
constexpr uint32_t kProgramLoad = 1;
constexpr uint8_t kElfDataLittleEndian = 1;
constexpr uint8_t kElfVersion = 1;
constexpr uint32_t kSegmentExecute = 1;
constexpr uint32_t kSegmentWrite = 2;
constexpr uint32_t kSegmentRead = 4;
constexpr uint64_t kMaxSegmentMemory = 64ull * 1024 * 1024;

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
        (header->type != kElfTypeExecutable && header->type != kElfTypeDynamic)) {
        return ElfLoadResult::InvalidHeader;
    }

    if (header->ident[4] != kElfClass64) {
        return ElfLoadResult::UnsupportedClass;
    }

    if (header->machine != kElfMachineX86_64) {
        return ElfLoadResult::UnsupportedMachine;
    }

    if (header->ident[5] != kElfDataLittleEndian || header->ident[6] != kElfVersion ||
        header->version != kElfVersion || header->header_size < sizeof(Elf64Header) ||
        header->program_header_entry_size != sizeof(Elf64ProgramHeader) ||
        header->program_header_count == 0 || header->entry == 0) {
        return ElfLoadResult::InvalidHeader;
    }

    const size_t ph_offset = static_cast<size_t>(header->program_header_offset);
    const size_t ph_size = static_cast<size_t>(header->program_header_entry_size) * header->program_header_count;
    if (!rangeFits(ph_offset, ph_size, size)) {
        return ElfLoadResult::Truncated;
    }

    out_image = {};
    out_image.type = header->type;
    // Position-independent images are relocated into the user window.
    // ET_EXEC images must already be linked inside it; the classic
    // Linux link address (0x400000) is below the window and cannot be
    // mapped without replacing kernel identity pages, so such images
    // are rejected as InvalidSegment below.
    out_image.load_bias = header->type == kElfTypeDynamic ? kUserBase : 0;
    out_image.entry = out_image.load_bias + static_cast<uintptr_t>(header->entry);
    out_image.program_header_count = header->program_header_count;
    out_image.program_header_entry_size = header->program_header_entry_size;
    out_image.linux_personality = header->type == kElfTypeDynamic;

    for (uint16_t i = 0; i < header->program_header_count; ++i) {
        const size_t offset = ph_offset + static_cast<size_t>(i) * header->program_header_entry_size;
        if (!rangeFits(offset, sizeof(Elf64ProgramHeader), size)) {
            return ElfLoadResult::Truncated;
        }

        const auto* program = reinterpret_cast<const Elf64ProgramHeader*>(image + offset);
        if (program->type == kProgramInterp) {
            return ElfLoadResult::UnsupportedInterpreter;
        }
        if (program->type == kProgramNote || program->type == kProgramTls ||
            program->type == kProgramGnuRelro) {
            out_image.linux_personality = true;
        }
        if (program->type != kProgramLoad) {
            continue;
        }

        if (out_image.segment_count >= 16) {
            return ElfLoadResult::TooManySegments;
        }
        if (!rangeFits(static_cast<size_t>(program->offset), static_cast<size_t>(program->file_size), size)) {
            return ElfLoadResult::Truncated;
        }
        if (program->memory_size < program->file_size ||
            program->memory_size > kMaxSegmentMemory ||
            (program->flags & ~(kSegmentExecute | kSegmentWrite | kSegmentRead)) != 0 ||
            ((program->flags & kSegmentWrite) != 0 &&
             (program->flags & kSegmentExecute) != 0)) {
            return ElfLoadResult::InvalidSegment;
        }
        if (program->memory_size > 0) {
            const uint64_t segment_start = out_image.load_bias + program->virtual_address;
            const uint64_t segment_end = segment_start + program->memory_size;
            if (segment_start < kUserBase || segment_end > kUserWindowEnd ||
                segment_end < segment_start) {
                return ElfLoadResult::InvalidSegment;
            }
            if (program->align > 1) {
                if ((program->align & (program->align - 1)) != 0 ||
                    (program->virtual_address % program->align) !=
                        (program->offset % program->align)) {
                    return ElfLoadResult::InvalidSegment;
                }
            }
            // Segments may share a page (Linux linkers pack the RELRO
            // tail and the writable head into one page); the mapping
            // code merges those. Byte ranges must not overlap, though:
            // the later copy would silently overwrite the earlier one.
            for (uint32_t existing = 0; existing < out_image.segment_count; ++existing) {
                const ElfLoadSegment& other = out_image.segments[existing];
                if (other.memory_size == 0) {
                    continue;
                }
                const uint64_t other_start = other.virtual_address;
                const uint64_t other_end = other_start + other.memory_size;
                if (segment_start < other_end && other_start < segment_end) {
                    return ElfLoadResult::InvalidSegment;
                }
            }
            if (segment_end > out_image.image_end) {
                out_image.image_end = static_cast<uintptr_t>(segment_end);
            }
        }
        // AT_PHDR: the program headers are usable in user memory only
        // when a load segment covers their file range.
        if (program->file_size > 0 && ph_offset >= program->offset &&
            ph_offset + ph_size <= program->offset + program->file_size) {
            out_image.program_header_address = static_cast<uintptr_t>(
                out_image.load_bias + program->virtual_address +
                (ph_offset - program->offset));
        }

        out_image.segments[out_image.segment_count++] = {
            .virtual_address = static_cast<uintptr_t>(out_image.load_bias +
                                                      program->virtual_address),
            .file_offset = static_cast<size_t>(program->offset),
            .file_size = static_cast<size_t>(program->file_size),
            .memory_size = static_cast<size_t>(program->memory_size),
            .flags = program->flags,
        };
    }

    if (out_image.segment_count == 0) {
        return ElfLoadResult::InvalidSegment;
    }
    out_image.brk_start =
        (out_image.image_end + kPageSize - 1) & ~static_cast<uintptr_t>(kPageSize - 1);
    for (uint32_t i = 0; i < out_image.segment_count; ++i) {
        const ElfLoadSegment& segment = out_image.segments[i];
        if ((segment.flags & kSegmentExecute) != 0 &&
            out_image.entry >= segment.virtual_address &&
            out_image.entry < segment.virtual_address + segment.memory_size) {
            return ElfLoadResult::Ok;
        }
    }
    return ElfLoadResult::EntryOutsideSegments;
}

} // namespace sagami::kernel
