#pragma once

#include <stdint.h>

namespace sagami::kernel {

enum class SyscallNumber : uint32_t {
    Exit = 1,
    Write = 2,
    Mmap = 3,
    Poll = 4,
    Socket = 5,
    Open = 6,
    Close = 7,
    MemfdCreate = 8,
    Read = 9,
    SocketPair = 10,
    SendFd = 11,
    RecvFd = 12,
    Ftruncate = 13,
    SystemInfo = 14,
    Reboot = 15,
    Shutdown = 16,
    ProcessInfo = 17,
    Sleep = 18,
    Kill = 19,
    WaitPid = 20,
    Stat = 21,
    ReadDir = 22,
};

struct KernelSystemInfo {
    uint32_t uptime_seconds = 0;
    uint32_t total_memory_kib = 0;
    uint32_t used_memory_kib = 0;
    uint16_t year = 2000;
    uint8_t month = 1;
    uint8_t day = 1;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
    uint32_t page_total = 0;
    uint32_t page_used = 0;
    uint32_t page_free = 0;
    uint32_t process_count = 0;
};

struct KernelProcessInfo {
    uint32_t index = 0;
    uint32_t pid = 0;
    uint32_t memory_kib = 0;
    uint32_t priority = 0;
    char name[24] {};
    char state[16] {};
};

struct KernelStat {
    uint32_t type = 0;
    uint32_t size = 0;
    uint32_t mode = 0;
};

struct KernelDirEntry {
    char name[32] {};
    uint32_t type = 0;
    uint32_t size = 0;
};

struct SyscallRegisters {
    uintptr_t rax = 0;
    uintptr_t rbx = 0;
    uintptr_t rcx = 0;
    uintptr_t rdx = 0;
    uintptr_t rsi = 0;
    uintptr_t rdi = 0;
    uintptr_t rbp = 0;
};

void initializeSyscalls();
uintptr_t dispatchSyscall(SyscallRegisters& registers);
void setTotalMemoryKib(uint32_t total_memory_kib);
uint32_t debugSysWriteCount();
bool debugProcessExited();

} // namespace sagami::kernel
