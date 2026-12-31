#include "sagami/kernel/InitProcess.hpp"

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/IntelGpuInit.hpp"
#include "sagami/kernel/Interrupt.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/UserProcess.hpp"

#include <stdint.h>

extern "C" uint8_t sagami_init_elf_start[];
extern "C" uint8_t sagami_init_elf_end[];

namespace sagami::kernel {

namespace {

// 256 KiB of user stack. Linux C libraries expect noticeably more
// than the old 16 KiB (printf, locale setup, TLS), and the stack
// window has room: it spans the top 2 MiB below kUserLimit.
constexpr uint32_t kUserStackPages = 64;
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

[[noreturn]] void haltWith(const char* message) {
    serialWrite(message);
    for (;;) {
        asm volatile("hlt");
    }
}

void addVma(UserProcess& process, uintptr_t start, uintptr_t end,
            uint32_t prot, VmaKind kind) {
    for (auto& vma : process.vmas) {
        if (!vma.used) {
            vma = {start, end, prot, kind, true};
            return;
        }
    }
}

// Builds the Linux initial stack in the top stack page:
//   strings (argv[0], environment, platform), 16 random bytes,
//   auxv pairs, envp pointers + NULL, argv pointers + NULL, argc.
// rsp points at argc and is 16-byte aligned. Native programs read
// only argc/argv through start.S and ignore the rest.
uintptr_t buildInitialStack(uintptr_t stack_top_page, const ElfImage& image,
                            const char* program_name) {
    uint8_t* stack_bytes = reinterpret_cast<uint8_t*>(stack_top_page);
    uintptr_t cursor = kUserStackTop; // user address, grows downward

    auto pushBytes = [&](const void* data, uint32_t length) {
        cursor -= length;
        const uint32_t offset =
            static_cast<uint32_t>(cursor - (kUserStackTop - kPageSize));
        const auto* source = static_cast<const uint8_t*>(data);
        for (uint32_t i = 0; i < length; ++i) {
            stack_bytes[offset + i] = source[i];
        }
        return cursor;
    };
    auto pushString = [&](const char* text) {
        uint32_t length = 0;
        while (text[length] != '\0') {
            ++length;
        }
        return pushBytes(text, length + 1);
    };

    const uintptr_t platform_address = pushString("x86_64");
    const char* environment[] = {
        "PATH=/bin:/usr/bin",
        "HOME=/root",
        "USER=root",
        "TERM=linux",
        "LANG=C.UTF-8",
    };
    constexpr uint32_t kEnvironmentCount =
        sizeof(environment) / sizeof(environment[0]);
    uintptr_t environment_addresses[kEnvironmentCount] {};
    for (uint32_t i = kEnvironmentCount; i > 0; --i) {
        environment_addresses[i - 1] = pushString(environment[i - 1]);
    }
    const uintptr_t name_address = pushString(program_name);

    // AT_RANDOM bytes. Seeded from the RTC and tick counter; this is
    // stack-canary material, not a cryptographic source.
    uint8_t random_bytes[16] {};
    const DateTime now = readRtcDateTime();
    uint64_t state = timerTicks() ^ (static_cast<uint64_t>(now.second) << 40) ^
                     (static_cast<uint64_t>(now.minute) << 24) ^
                     (static_cast<uint64_t>(now.hour) << 8) ^
                     0x9E3779B97F4A7C15ull;
    for (uint32_t i = 0; i < sizeof(random_bytes); ++i) {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        random_bytes[i] = static_cast<uint8_t>(state >> 32);
    }
    const uintptr_t random_address = pushBytes(random_bytes, sizeof(random_bytes));

    cursor &= ~static_cast<uintptr_t>(15);

    // Auxiliary vector (type, value) pairs.
    struct AuxEntry {
        uintptr_t type;
        uintptr_t value;
    };
    uint32_t hwcap_eax = 0;
    uint32_t hwcap_ebx = 0;
    uint32_t hwcap_ecx = 0;
    uint32_t hwcap = 0;
    asm volatile("cpuid"
                 : "=a"(hwcap_eax), "=b"(hwcap_ebx), "=c"(hwcap_ecx),
                   "=d"(hwcap)
                 : "a"(1u), "c"(0u));
    const AuxEntry auxv[] = {
        {6, kPageSize},                                // AT_PAGESZ
        {3, image.program_header_address},             // AT_PHDR
        {4, image.program_header_entry_size},          // AT_PHENT
        {5, image.program_header_count},               // AT_PHNUM
        {9, image.entry},                              // AT_ENTRY
        {7, 0},                                        // AT_BASE (no interpreter)
        {8, 0},                                        // AT_FLAGS
        {11, 0},                                       // AT_UID
        {12, 0},                                       // AT_EUID
        {13, 0},                                       // AT_GID
        {14, 0},                                       // AT_EGID
        {17, 100},                                     // AT_CLKTCK
        {23, 0},                                       // AT_SECURE
        {25, random_address},                          // AT_RANDOM
        {15, platform_address},                        // AT_PLATFORM
        {31, name_address},                            // AT_EXECFN
        {16, hwcap},                                   // AT_HWCAP
        {0, 0},                                        // AT_NULL
    };
    constexpr uint32_t kAuxCount = sizeof(auxv) / sizeof(auxv[0]);

    const uint32_t word_count = 1 + 2 + (kEnvironmentCount + 1) + kAuxCount * 2;
    cursor = (cursor - word_count * sizeof(uintptr_t)) &
             ~static_cast<uintptr_t>(15);
    auto* words = reinterpret_cast<uintptr_t*>(
        stack_bytes + (cursor - (kUserStackTop - kPageSize)));
    uint32_t index = 0;
    words[index++] = 1;            // argc
    words[index++] = name_address; // argv[0]
    words[index++] = 0;            // argv[1] = NULL
    for (uint32_t i = 0; i < kEnvironmentCount; ++i) {
        words[index++] = environment_addresses[i];
    }
    words[index++] = 0; // envp terminator
    for (uint32_t i = 0; i < kAuxCount; ++i) {
        words[index++] = auxv[i].type;
        words[index++] = auxv[i].value;
    }
    return cursor;
}

} // namespace

void runEmbeddedInitProcess() {
    serialWrite("init: parse embedded ELF\n");
    registerProcess("kernel", 0);

    const auto* elf_start = sagami_init_elf_start;
    const auto* elf_end = sagami_init_elf_end;
    const size_t elf_size = static_cast<size_t>(elf_end - elf_start);

    ElfImage image;
    const ElfLoadResult parse_result = parseElfImage(elf_start, elf_size, image);
    if (parse_result != ElfLoadResult::Ok) {
        serialWrite("init: ELF parse failed result=");
        serialWriteHex(static_cast<uintptr_t>(parse_result));
        serialWrite(parse_result == ElfLoadResult::UnsupportedInterpreter
                        ? " (PT_INTERP: dynamic linking not supported)\n"
                        : "\n");
        haltWith("init: cannot start embedded program\n");
    }

    initializePaging();
    serialWrite("init: paging enabled\n");
    // The opt-in Intel GPU MMIO probe is deferred to here: GPU
    // detection runs before paging, when a BAR above the boot
    // identity map would fault if read. No-op unless the probe
    // was compiled in and preconditions passed.
    intelGpuProbeMmioAfterPaging();

    g_init_process = UserProcess{};
    g_init_process.linux_personality = image.linux_personality;
    g_init_process.load_bias = image.load_bias;
    g_init_process.brk_start = image.brk_start;
    g_init_process.brk_current = image.brk_start;
    // The mmap bump arena starts past a heap reservation, so brk can
    // grow without immediately colliding with anonymous mappings.
    const uintptr_t arena_floor = 0x43000000;
    const uintptr_t after_image = alignUp(image.brk_start) + 0x200000;
    g_init_process.mmap_next =
        after_image > arena_floor ? after_image : arena_floor;
    g_init_process.cwd[0] = '/';
    g_init_process.cwd[1] = '\0';

    for (uint32_t i = 0; i < image.segment_count; ++i) {
        const ElfLoadSegment& segment = image.segments[i];
        if (segment.memory_size == 0) {
            continue;
        }
        const uintptr_t start = alignDown(segment.virtual_address);
        const uintptr_t end = alignUp(segment.virtual_address + segment.memory_size);

        for (uintptr_t address = start; address < end; address += kPageSize) {
            // Linux linkers pack adjacent segments into shared pages
            // (RELRO tail + writable head); reuse the frame and merge
            // permissions instead of replacing the page.
            uintptr_t page = userPagePhysical(address);
            const bool shared_page = page != 0;
            if (!shared_page) {
                page = allocatePage();
                if (page == 0) {
                    haltWith("init: out of memory loading segment\n");
                }
                clearPage(reinterpret_cast<uint8_t*>(page));
            }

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

            // ELF program flags: PF_X=1, PF_W=2, PF_R=4. Writable
            // pages are mapped non-executable by mapUserPage (W^X).
            uint64_t page_flags = PageNoExecute;
            if ((segment.flags & 0x2u) != 0) {
                page_flags |= PageWritable;
            }
            if ((segment.flags & 0x1u) != 0 && (segment.flags & 0x2u) == 0) {
                page_flags = 0; // read + execute
            }
            if (shared_page) {
                const uint64_t existing = userPageEntry(address);
                if ((existing & PageWritable) != 0) {
                    page_flags |= PageWritable | PageNoExecute;
                }
                if (!setUserPageFlags(address, page_flags)) {
                    haltWith("init: segment outside user window\n");
                }
            } else if (!mapUserPage(address, page, page_flags)) {
                haltWith("init: segment outside user window\n");
            }
        }

        uint32_t prot = 0;
        if ((segment.flags & 0x4u) != 0) {
            prot |= 1; // PROT_READ
        }
        if ((segment.flags & 0x2u) != 0) {
            prot |= 2; // PROT_WRITE
        }
        if ((segment.flags & 0x1u) != 0) {
            prot |= 4; // PROT_EXEC
        }
        addVma(g_init_process, start, end, prot, VmaKind::Image);
    }

    // Stack pages with an unmapped guard page below them, so a stack
    // overflow faults instead of running into other mappings.
    unmapUserPage(kUserStackBase - kPageSize);
    uintptr_t stack_top_page = 0;
    for (uint32_t i = 0; i < kUserStackPages; ++i) {
        const uintptr_t stack_page = allocatePage();
        if (stack_page == 0) {
            haltWith("init: out of memory for user stack\n");
        }
        clearPage(reinterpret_cast<uint8_t*>(stack_page));
        mapUserPage(kUserStackBase + i * kPageSize, stack_page,
                    PageWritable | PageNoExecute);
        stack_top_page = stack_page;
    }
    addVma(g_init_process, kUserStackBase, kUserStackTop,
           1 | 2, VmaKind::Stack);

    const uintptr_t stack_pointer = buildInitialStack(
        stack_top_page, image, SAGAMI_INIT_PROGRAM_NAME);

    serialWrite("init: setup task\n");
    // Four pages: the interrupt stub keeps an FXSAVE area below the
    // frame and syscall handlers run on this stack.
    const uintptr_t kernel_stack_base = allocateFrames(4);
    if (kernel_stack_base == 0) {
        haltWith("init: out of memory for kernel stack\n");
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
    frame->rsp = stack_pointer;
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

    g_init_process.entry = image.entry;
    g_init_process.user_stack_top = kUserStackTop;
    g_init_process.kernel_frame = reinterpret_cast<uintptr_t>(frame);
    g_init_process.segment_count = image.segment_count;
    for (uint32_t i = 0; i < image.segment_count; ++i) {
        g_init_process.segments[i] = image.segments[i];
    }
    g_init_process.fd_table.initializeStandardFiles();
    g_init_process.fd_kind[0] = FdKind::Stdio;
    g_init_process.fd_kind[1] = FdKind::Stdio;
    g_init_process.fd_kind[2] = FdKind::Stdio;
    registerUserProcess(g_init_process, SAGAMI_INIT_PROGRAM_NAME,
                        static_cast<uint32_t>(elf_size / 1024 + 4));

    addTask(reinterpret_cast<uintptr_t>(frame), &g_init_process);
    serialWrite("init: ");
    serialWrite(SAGAMI_INIT_PROGRAM_NAME);
    serialWrite(image.linux_personality ? " (linux personality)" : " (native)");
    serialWrite(" task queued frame=");
    serialWriteHex(reinterpret_cast<uintptr_t>(frame));
    serialWrite(" entry=");
    serialWriteHex(image.entry);
    serialWrite(" bias=");
    serialWriteHex(image.load_bias);
    serialWrite("\n");
}

} // namespace sagami::kernel
