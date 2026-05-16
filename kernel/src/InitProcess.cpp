#include "sagami/kernel/InitProcess.hpp"

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/Interrupt.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"

#include <stdint.h>

extern "C" uint8_t sagami_init_elf_start[];
extern "C" uint8_t sagami_init_elf_end[];

namespace sagami::kernel {

namespace {

constexpr uint32_t kUserStackPage = kUserStackTop - kPageSize;

void clearPage(uint8_t* page) {
    for (uint32_t i = 0; i < kPageSize; ++i) {
        page[i] = 0;
    }
}

void copyBytes(uint8_t* destination, const uint8_t* source, uint32_t count) {
    for (uint32_t i = 0; i < count; ++i) {
        destination[i] = source[i];
    }
}

uint32_t alignDown(uint32_t value) {
    return value & ~(kPageSize - 1);
}

uint32_t alignUp(uint32_t value) {
    return (value + kPageSize - 1) & ~(kPageSize - 1);
}

} // namespace

void runEmbeddedInitProcess() {
    serialWrite("init: parse embedded ELF\n");

    const auto* elf_start = sagami_init_elf_start;
    const auto* elf_end = sagami_init_elf_end;
    const uint32_t elf_size = static_cast<uint32_t>(elf_end - elf_start);

    ElfImage image;
    if (parseElf32Image(elf_start, elf_size, image) != ElfLoadResult::Ok) {
        serialWrite("init: ELF parse failed\n");
        for (;;) {
            asm volatile("hlt");
        }
    }

    initializePaging();
    serialWrite("init: paging enabled\n");

    for (uint32_t i = 0; i < image.segment_count; ++i) {
        const ElfLoadSegment& segment = image.segments[i];
        const uint32_t start = alignDown(segment.virtual_address);
        const uint32_t end = alignUp(segment.virtual_address + segment.memory_size);

        for (uint32_t address = start; address < end; address += kPageSize) {
            const uint32_t page = allocatePage();
            clearPage(reinterpret_cast<uint8_t*>(page));

            const uint32_t segment_offset = address - start;
            const uint32_t file_base = segment.file_offset + segment_offset;
            if (segment_offset < segment.file_size) {
                uint32_t copy_size = kPageSize;
                if (segment.file_size - segment_offset < copy_size) {
                    copy_size = segment.file_size - segment_offset;
                }
                copyBytes(reinterpret_cast<uint8_t*>(page), elf_start + file_base, copy_size);
            }

            mapUserPage(address, page, PageWritable);
        }
    }

    const uint32_t stack_page = allocatePage();
    clearPage(reinterpret_cast<uint8_t*>(stack_page));
    mapUserPage(kUserStackPage, stack_page, PageWritable);

    serialWrite("init: setup task\n");
    uint32_t kernel_stack_base = allocatePage();
    uint8_t* kernel_stack_top = reinterpret_cast<uint8_t*>(kernel_stack_base + kPageSize);
    
    auto* frame = reinterpret_cast<InterruptFrame*>(kernel_stack_top) - 1;
    frame->gs = 0x23;
    frame->fs = 0x23;
    frame->es = 0x23;
    frame->ds = 0x23;
    frame->edi = 0;
    frame->esi = 0;
    frame->ebp = 0;
    frame->esp_ignored = 0;
    frame->ebx = 0;
    frame->edx = 0;
    frame->ecx = 0;
    frame->eax = 0;
    frame->vector = 0;
    frame->error = 0;
    frame->eip = image.entry;
    frame->cs = 0x1B;
    frame->eflags = 0x202; // IF = 1
    frame->user_esp = kUserStackTop - 16;
    frame->user_ss = 0x23;
    
    addTask(reinterpret_cast<uint32_t>(frame));
}

} // namespace sagami::kernel
