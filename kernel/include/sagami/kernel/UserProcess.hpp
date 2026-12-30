#pragma once

#include "sagami/kernel/ElfLoader.hpp"
#include "sagami/kernel/File.hpp"

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

enum class ProcessState : uint32_t {
    Running,
    Exited,
    Killed,
};

struct UserProcess {
    uint32_t pid = 0;
    uintptr_t entry = 0;
    uintptr_t user_stack_top = 0;
    ElfLoadSegment segments[16] {};
    uint32_t segment_count = 0;
    FileDescriptorTable fd_table;
    uintptr_t kernel_frame = 0;
    ProcessState state = ProcessState::Running;
    int32_t exit_code = 0;
    char name[24] {};
};

struct ProcessSnapshot {
    uint32_t pid = 0;
    const char* name = "";
    const char* state = "";
    uint32_t memory_kib = 0;
    uint32_t priority = 0;
};

bool createUserProcessFromElf(const uint8_t* image, size_t size, UserProcess& process);

// Closes every descriptor the process owns. Safe to call more than once.
void cleanupUserProcess(UserProcess& process);
UserProcess* currentProcess();
void setCurrentProcess(UserProcess* process);

// Process table. Entries own their name storage; exited entries stay
// visible until reaped by processExited (the waitpid path).
uint32_t registerProcess(const char* name, uint32_t memory_kib);
uint32_t registerUserProcess(UserProcess& process, const char* name, uint32_t memory_kib);
uint32_t processCount();
bool processSnapshotAt(uint32_t index, ProcessSnapshot& out);
bool killProcess(uint32_t pid, int32_t exit_code);
void markProcessExited(uint32_t pid, int32_t exit_code);
bool processExited(uint32_t pid, int32_t* exit_code);

} // namespace sagami::kernel
