#pragma once

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/File.hpp"

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

struct UserProcess {
    uint32_t pid = 0;
    uint32_t entry = 0;
    uint32_t user_stack_top = 0;
    ElfLoadSegment segments[16] {};
    uint32_t segment_count = 0;
    FileDescriptorTable fd_table;
    uint32_t esp = 0;
    bool active = false;
};

bool createUserProcessFromElf(const uint8_t* image, size_t size, UserProcess& process);

void cleanupUserProcess(UserProcess& process);
UserProcess* currentProcess();
void setCurrentProcess(UserProcess* process);

} // namespace sagami::kernel
