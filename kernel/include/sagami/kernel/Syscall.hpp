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
};

struct SyscallRegisters {
    uint32_t eax = 0;
    uint32_t ebx = 0;
    uint32_t ecx = 0;
    uint32_t edx = 0;
    uint32_t esi = 0;
    uint32_t edi = 0;
    uint32_t ebp = 0;
};

void initializeSyscalls();
uint32_t dispatchSyscall(SyscallRegisters& registers);
void setTotalMemoryKib(uint32_t total_memory_kib);
uint32_t debugSysWriteCount();
bool debugProcessExited();

} // namespace sagami::kernel
