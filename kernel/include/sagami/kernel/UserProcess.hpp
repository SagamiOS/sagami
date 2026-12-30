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

// One mapped range of the user address space. The Linux-personality
// mmap/munmap/mprotect/brk implementation uses this table to know
// which pages it may free (anonymous, file copies, heap) and which it
// must only unmap (image, stack, shared memory objects).
enum class VmaKind : uint32_t {
    Image,
    Stack,
    Heap,
    Anonymous,
    FileCopy,
    SharedObject,
};

struct UserVma {
    uintptr_t start = 0;
    uintptr_t end = 0;
    uint32_t prot = 0; // Linux PROT_READ/WRITE/EXEC bits
    VmaKind kind = VmaKind::Anonymous;
    bool used = false;
};

// What a descriptor refers to, for Linux fstat/getdents64. Recorded
// when the descriptor is created through the Linux layer; native
// descriptors stay Unknown.
enum class FdKind : uint32_t {
    Unknown,
    Stdio,
    File,
    Directory,
    Device,
    Pipe,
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

    // Linux personality state (unused for native programs).
    bool linux_personality = false;
    uintptr_t load_bias = 0;
    uintptr_t brk_start = 0;
    uintptr_t brk_current = 0;
    uintptr_t mmap_next = 0; // bump pointer for anonymous mappings
    uintptr_t fs_base = 0;   // arch_prctl ARCH_SET_FS value
    uintptr_t gs_base = 0;   // user GS base (Win32 TEB; 0 = none)
    uintptr_t clear_child_tid = 0;
    uintptr_t robust_list = 0;
    uint64_t signal_mask = 0;
    uint64_t signal_handlers[64] {};
    uint64_t signal_flags[64] {};
    uint32_t umask_value = 0022;
    char cwd[128] {}; // initialised to "/" by the loader
    UserVma vmas[64] {};
    FdKind fd_kind[FileDescriptorTable::max_files] {};
    char fd_path[FileDescriptorTable::max_files][128] {};
    uint32_t fd_dir_index[FileDescriptorTable::max_files] {};
    uint32_t fd_flags[FileDescriptorTable::max_files] {}; // Linux O_* flags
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
