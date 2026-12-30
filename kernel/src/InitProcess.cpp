#include "sagami/kernel/InitProcess.hpp"

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/Interrupt.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/UserProcess.hpp"

#include <stdint.h>

extern "C" uint8_t sagami_init_elf_start[];
extern "C" uint8_t sagami_init_elf_end[];

namespace sagami::kernel {

namespace {

constexpr uint32_t kUserStackPages = 4;
constexpr uint32_t kUserStackBase = kUserStackTop - kUserStackPages * kPageSize;
UserProcess g_init_process;

void clearPage(uint8_t* page) {
    for (uint32_t i = 0; i < kPageSize; ++i) {
        page[i] = 0;
    }
}

uintptr_t alignDown(uintptr_t value) {
    return value & ~static_cast<uintptr_t>(kPageSize - 1);
}

uintptr_t alignUp(uintptr_t value) {
    return (value + kPageSize - 1) & ~static_cast<uintptr_t>(kPageSize - 1);
}

} // namespace

void runEmbeddedInitProcess() {
    serialWrite("init: parse embedded ELF\n");
    registerProcess("kernel", "running", 0);

    const auto* elf_start = sagami_init_elf_start;
    const auto* elf_end = sagami_init_elf_end;
    const size_t elf_size = static_cast<size_t>(elf_end - elf_start);

    ElfImage image;
    if (parseElfImage(elf_start, elf_size, image) != ElfLoadResult::Ok) {
        serialWrite("init: ELF parse failed\n");
        for (;;) {
            asm volatile("hlt");
        }
    }

    initializePaging();
    serialWrite("init: paging enabled\n");

    for (uint32_t i = 0; i < image.segment_count; ++i) {
        const ElfLoadSegment& segment = image.segments[i];
        const uintptr_t start = alignDown(segment.virtual_address);
        const uintptr_t end = alignUp(segment.virtual_address + segment.memory_size);

        for (uintptr_t address = start; address < end; address += kPageSize) {
            const uintptr_t page = allocatePage();
            if (page == 0) {
                serialWrite("init: out of memory loading segment\n");
                for (;;) {
                    asm volatile("hlt");
                }
            }
            clearPage(reinterpret_cast<uint8_t*>(page));

            for (uint32_t byte = 0; byte < kPageSize; ++byte) {
                const uintptr_t virtual_address = address + byte;
                if (virtual_address < segment.virtual_address) {
                    continue;
                }
                const uintptr_t segment_offset = virtual_address - segment.virtual_address;
                if (segment_offset >= segment.file_size) {
                    continue;
                }
                const size_t file_offset = segment.file_offset + segment_offset;
                if (file_offset < elf_size) {
                    reinterpret_cast<uint8_t*>(page)[byte] = elf_start[file_offset];
                }
            }

            // ELF program flags: PF_X=1, PF_W=2. Writable pages are
            // mapped non-executable by mapUserPage (W^X).
            uint64_t page_flags = PageNoExecute;
            if ((segment.flags & 0x2u) != 0) {
                page_flags |= PageWritable;
            }
            if ((segment.flags & 0x1u) != 0 && (segment.flags & 0x2u) == 0) {
                page_flags = 0; // read + execute
            }
            if (!mapUserPage(address, page, page_flags)) {
                serialWrite("init: segment outside user window\n");
                for (;;) {
                    asm volatile("hlt");
                }
            }
        }
    }

    // Four stack pages with an unmapped guard page below them, so a
    // stack overflow faults instead of running into other mappings.
    unmapUserPage(kUserStackBase - kPageSize);
    uintptr_t stack_top_page = 0;
    for (uint32_t i = 0; i < kUserStackPages; ++i) {
        const uintptr_t stack_page = allocatePage();
        if (stack_page == 0) {
            serialWrite("init: out of memory for user stack\n");
            for (;;) {
                asm volatile("hlt");
            }
        }
        clearPage(reinterpret_cast<uint8_t*>(stack_page));
        mapUserPage(kUserStackBase + i * kPageSize, stack_page,
                    PageWritable | PageNoExecute);
        stack_top_page = stack_page;
    }

    // Initial stack: argc, argv pointers, NULL, envp NULL, then the
    // program name string. rsp points at argc, 16-byte aligned.
    const char* program_name = SAGAMI_INIT_PROGRAM_NAME;
    uint32_t name_length = 0;
    while (program_name[name_length] != '\0') {
        ++name_length;
    }
    uint8_t* stack_bytes = reinterpret_cast<uint8_t*>(stack_top_page);
    const uint32_t string_offset = kPageSize - (name_length + 1);
    for (uint32_t i = 0; i <= name_length; ++i) {
        stack_bytes[string_offset + i] = static_cast<uint8_t>(program_name[i]);
    }
    const uintptr_t name_address = kUserStackTop - (name_length + 1);
    const uintptr_t argv_address = (name_address - 4 * sizeof(uintptr_t)) &
                                   ~static_cast<uintptr_t>(15);
    auto* stack_words = reinterpret_cast<uintptr_t*>(
        stack_bytes + (argv_address - (kUserStackTop - kPageSize)));
    stack_words[0] = 1;             // argc
    stack_words[1] = name_address;  // argv[0]
    stack_words[2] = 0;             // argv[1] = NULL
    stack_words[3] = 0;             // envp[0] = NULL

    serialWrite("init: setup task\n");
    // Four pages: the interrupt stub keeps an FXSAVE area below the
    // frame and syscall handlers run on this stack.
    const uintptr_t kernel_stack_base = allocateFrames(4);
    if (kernel_stack_base == 0) {
        serialWrite("init: out of memory for kernel stack\n");
        for (;;) {
            asm volatile("hlt");
        }
    }
    uint8_t* kernel_stack_top = reinterpret_cast<uint8_t*>(kernel_stack_base + 4 * kPageSize);

    auto* frame = reinterpret_cast<InterruptFrame*>(kernel_stack_top) - 1;
    frame->r15 = 0;
    frame->r14 = 0;
    frame->r13 = 0;
    frame->r12 = 0;
    frame->r11 = 0;
    frame->r10 = 0;
    frame->r9 = 0;
    frame->r8 = 0;
    frame->rbp = 0;
    frame->rdi = 0;
    frame->rsi = 0;
    frame->rdx = 0;
    frame->rcx = 0;
    frame->rbx = 0;
    frame->rax = 0;
    frame->vector = 0;
    frame->error = 0;
    frame->rip = image.entry;
    frame->cs = 0x23;
    frame->rflags = 0x202; // IF = 1
    frame->rsp = argv_address;
    frame->ss = 0x1B;

    // Initial FXSAVE area below the frame, as the interrupt stub
    // expects: pointer slot at frame-8, 512-byte area below it with
    // the reset x87 control word and masked SSE exceptions.
    auto* fx_area = reinterpret_cast<uint8_t*>(
        (reinterpret_cast<uintptr_t>(frame) - 8 - 512) & ~static_cast<uintptr_t>(15));
    for (uint32_t i = 0; i < 512; ++i) {
        fx_area[i] = 0;
    }
    *reinterpret_cast<uint16_t*>(fx_area) = 0x037F;       // FCW
    *reinterpret_cast<uint32_t*>(fx_area + 24) = 0x1F80;  // MXCSR
    *reinterpret_cast<uintptr_t*>(reinterpret_cast<uint8_t*>(frame) - 8) =
        reinterpret_cast<uintptr_t>(fx_area);

    g_init_process = {};
    g_init_process.pid = registerProcess(SAGAMI_INIT_PROGRAM_NAME, "running", static_cast<uint32_t>(elf_size / 1024 + 4));
    g_init_process.entry = image.entry;
    g_init_process.user_stack_top = kUserStackTop;
    g_init_process.active = true;
    g_init_process.esp = reinterpret_cast<uintptr_t>(frame);
    g_init_process.fd_table.initializeStandardFiles();
    setCurrentProcess(&g_init_process);

    addTask(reinterpret_cast<uintptr_t>(frame));
    serialWrite("init: ");
    serialWrite(SAGAMI_INIT_PROGRAM_NAME);
    serialWrite(" task queued esp=");
    serialWriteHex(reinterpret_cast<uintptr_t>(frame));
    serialWrite(" entry=");
    serialWriteHex(image.entry);
    serialWrite("\n");
}

} // namespace sagami::kernel
