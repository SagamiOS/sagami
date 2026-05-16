#include "sagami/kernel/UserProcess.hpp"

namespace sagami::kernel {

namespace {
uint32_t g_next_pid = 1;
constexpr uint32_t kDefaultUserStackTop = 0xBFFF0000;
UserProcess* g_current_process = nullptr;
}

UserProcess* currentProcess() {
    return g_current_process;
}

void setCurrentProcess(UserProcess* process) {
    g_current_process = process;
}

void cleanupUserProcess(UserProcess& process) {
    for (uint32_t i = 0; i < FileDescriptorTable::max_files; ++i) {
        process.fd_table.close(i);
    }
}

bool createUserProcessFromElf(const uint8_t* image, size_t size, UserProcess& process) {
    ElfImage elf;
    if (parseElf32Image(image, size, elf) != ElfLoadResult::Ok) {
        return false;
    }

    process = {};
    process.pid = g_next_pid++;
    process.entry = elf.entry;
    process.user_stack_top = kDefaultUserStackTop;
    process.segment_count = elf.segment_count;

    for (uint32_t i = 0; i < elf.segment_count; ++i) {
        process.segments[i] = elf.segments[i];
    }

    return true;
}

} // namespace sagami::kernel
