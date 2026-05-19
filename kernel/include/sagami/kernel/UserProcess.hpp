#pragma once

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/File.hpp"

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

struct UserProcess {
    uint32_t pid = 0;
    uintptr_t entry = 0;
    uintptr_t user_stack_top = 0;
    ElfLoadSegment segments[16] {};
    uint32_t segment_count = 0;
    FileDescriptorTable fd_table;
    uintptr_t esp = 0;
    bool active = false;
};

struct ProcessSnapshot {
    uint32_t pid = 0;
    const char* name = "";
    const char* state = "";
    uint32_t memory_kib = 0;
    uint32_t priority = 0;
};

bool createUserProcessFromElf(const uint8_t* image, size_t size, UserProcess& process);

void cleanupUserProcess(UserProcess& process);
UserProcess* currentProcess();
void setCurrentProcess(UserProcess* process);
uint32_t registerProcess(const char* name, const char* state, uint32_t memory_kib);
uint32_t processCount();
bool processSnapshotAt(uint32_t index, ProcessSnapshot& out);
bool killProcess(uint32_t pid, int32_t exit_code);
bool processExited(uint32_t pid, int32_t* exit_code);

} // namespace sagami::kernel
