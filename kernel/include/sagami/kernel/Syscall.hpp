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
    ClockMs = 23,
    Mkdir = 24,
    Unlink = 25,
    Rename = 26,
    GetPid = 27,
    Dup = 28,
    Access = 29,
    GetUid = 30,
    GetGid = 31,
    Yield = 32,
    GetRandom = 33,
    Umask = 34,
    Lseek = 35,
    Pipe = 36,
    // Desktop -> shell: consume a pending bundled Python app launch
    // request (index into the shell app table, or -1 when none).
    PythonAppLaunch = 37,
    // Change page permissions (prot: 1 read, 2 write, 4 exec).
    // Writable pages stay non-executable (W^X). The Win32 loader uses
    // this to make PE code pages executable after loading them.
    Mprotect = 38,
    // Set the calling process's user GS base (0 clears it). The
    // Win32 runtime points GS at a TEB block so real Windows
    // programs can read gs:0x30 (TEB self) and gs:0x60 (PEB) the
    // way their CRT startup does. Per-process, restored on every
    // task switch like the FS base.
    SetUserGsBase = 39,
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

// Native syscall ABI: number in rax, arguments in rbx, r10, rdx. r10
// carries the second argument because SYSCALL overwrites rcx with the
// return address (the same reason Linux uses r10 for its fourth).
// Linux-personality processes use the Linux register assignment
// instead (rdi, rsi, rdx, r10, r8, r9); the full set is carried here
// so both dispatchers see every argument register.
struct SyscallRegisters {
    uintptr_t rax = 0;
    uintptr_t rbx = 0;
    uintptr_t r10 = 0;
    uintptr_t rdx = 0;
    uintptr_t rsi = 0;
    uintptr_t rdi = 0;
    uintptr_t rbp = 0;
    uintptr_t r8 = 0;
    uintptr_t r9 = 0;
};

void initializeSyscalls();
// GS base discipline: kernel GS while in the kernel, 0 in user mode.
// interruptDispatch calls these around frame resumes; direct ring-3
// entry points must call switchToUserGs before iretq.
void enterKernelGs();
void switchToUserGs();
uintptr_t dispatchSyscall(SyscallRegisters& registers);
// Linux x86-64 syscall ABI for processes with the Linux personality
// (see docs/linux-compatibility.md). Implemented in LinuxSyscall.cpp.
uintptr_t dispatchLinuxSyscall(SyscallRegisters& registers);
uint32_t debugSysWriteCount();
bool debugProcessExited();

} // namespace sagami::kernel
