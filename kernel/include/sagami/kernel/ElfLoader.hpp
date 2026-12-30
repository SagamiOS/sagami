#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

struct ElfLoadSegment {
    // Load address after the load bias has been applied.
    uintptr_t virtual_address = 0;
    size_t file_offset = 0;
    size_t file_size = 0;
    size_t memory_size = 0;
    uint32_t flags = 0;
};

struct ElfImage {
    uintptr_t entry = 0;
    ElfLoadSegment segments[16] {};
    uint32_t segment_count = 0;
    // ET_EXEC (2) or ET_DYN (3). ET_DYN images are position
    // independent: their segment addresses in the file are relative
    // to load_bias, which the loader fixes at kUserBase.
    uint16_t type = 0;
    uintptr_t load_bias = 0;
    // Address of the program headers in user memory (for AT_PHDR),
    // or 0 when no load segment covers them.
    uintptr_t program_header_address = 0;
    uint16_t program_header_count = 0;
    uint16_t program_header_entry_size = 0;
    // True when the image should run with the Linux syscall ABI
    // instead of the native one. ET_DYN is always Linux (native
    // programs are ET_EXEC linked at kUserBase); an ET_EXEC image is
    // Linux when it carries a PT_NOTE, PT_TLS or PT_GNU_RELRO header,
    // none of which the native linker scripts produce.
    bool linux_personality = false;
    // One past the last byte of the highest load segment, and the
    // page-aligned heap start (initial brk) derived from it.
    uintptr_t image_end = 0;
    uintptr_t brk_start = 0;
};

enum class ElfLoadResult {
    Ok,
    InvalidHeader,
    UnsupportedClass,
    UnsupportedMachine,
    TooManySegments,
    Truncated,
    InvalidSegment,
    EntryOutsideSegments,
    // PT_INTERP present: dynamically linked images need a runtime
    // linker, which is not implemented yet.
    UnsupportedInterpreter,
};

ElfLoadResult parseElfImage(const uint8_t* image, size_t size, ElfImage& out_image);

} // namespace sagami::kernel
