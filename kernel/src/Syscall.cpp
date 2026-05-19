#include "sagami/kernel/Syscall.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/MemoryObject.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Socket.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Vfs.hpp"
#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

volatile bool g_process_exited = false;
uint32_t g_total_memory_kib = 0;

uintptr_t sysExit(SyscallRegisters&) {
    g_process_exited = true;
    serialWrite("sys_exit\n");
    if (UserProcess* current = currentProcess()) {
        cleanupUserProcess(*current);
    }
    return 0;
}

uintptr_t sysWrite(SyscallRegisters& registers) {
    const uint32_t fd = static_cast<uint32_t>(registers.rbx);
    const auto* buffer = reinterpret_cast<const char*>(registers.rcx);
    const uint32_t length = static_cast<uint32_t>(registers.rdx);

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->write == nullptr) {
        return static_cast<uintptr_t>(-9); // EBADF
    }

    const uintptr_t address = registers.rcx;
    if (buffer == nullptr || address < kUserBase || length > 4096 || address + length < address) {
        return static_cast<uintptr_t>(-14); // EFAULT
    }

    return static_cast<uintptr_t>(file->ops->write(*file, buffer, length));
}

uintptr_t sysMmap(SyscallRegisters& registers) {
    const uintptr_t requested_address = registers.rbx;
    const uint32_t length = static_cast<uint32_t>(registers.rcx);
    const uint32_t fd = static_cast<uint32_t>(registers.rdx);

    if (requested_address < kUserBase || length == 0) {
        return static_cast<uintptr_t>(-22); // EINVAL
    }

    File* file = kernelFdTable().get(fd);
    if (file == nullptr) {
        return static_cast<uintptr_t>(-9); // EBADF
    }

    MemoryObject* object = memoryObjectFromFile(*file);
    if (object == nullptr || length > object->size) {
        return static_cast<uintptr_t>(-22);
    }

    if (!mapMemoryObject(*object, requested_address)) {
        return static_cast<uintptr_t>(-12); // ENOMEM
    }

    return requested_address;
}

uintptr_t sysRead(SyscallRegisters& registers) {
    const uint32_t fd = static_cast<uint32_t>(registers.rbx);
    auto* buffer = reinterpret_cast<char*>(registers.rcx);
    const uint32_t length = static_cast<uint32_t>(registers.rdx);

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        return static_cast<uintptr_t>(-9);
    }

    const uintptr_t address = registers.rcx;
    if (buffer == nullptr || address < kUserBase || length > 4096 || address + length < address) {
        return static_cast<uintptr_t>(-14);
    }

    return static_cast<uintptr_t>(file->ops->read(*file, buffer, length));
}

uintptr_t sysPoll(SyscallRegisters& registers) {
    const uint32_t fd = static_cast<uint32_t>(registers.rbx);
    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->poll == nullptr) {
        return static_cast<uintptr_t>(-9);
    }
    return file->ops->poll(*file);
}

uintptr_t sysSocket(SyscallRegisters& registers) {
    auto* out = reinterpret_cast<int32_t*>(registers.rbx);
    const uintptr_t address = registers.rbx;
    if (out == nullptr || address < kUserBase) {
        return static_cast<uintptr_t>(-14);
    }

    SocketPairResult result = createSocketPair();
    if (result.fd0 < 0 || result.fd1 < 0) {
        return static_cast<uintptr_t>(-24);
    }

    out[0] = result.fd0;
    out[1] = result.fd1;
    return 0;
}

bool copyUserString(uintptr_t user_address, char* out, uint32_t out_capacity) {
    if (user_address < kUserBase || out_capacity == 0) {
        return false;
    }

    const auto* input = reinterpret_cast<const char*>(user_address);
    for (uint32_t i = 0; i < out_capacity; ++i) {
        out[i] = input[i];
        if (out[i] == '\0') {
            return true;
        }
    }

    out[out_capacity - 1] = '\0';
    return false;
}

uintptr_t sysOpen(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) {
        return static_cast<uintptr_t>(-14); // EFAULT
    }

    File* file = vfsOpen(path, static_cast<uint32_t>(registers.rcx));
    if (file == nullptr) {
        return static_cast<uintptr_t>(-2); // ENOENT
    }

    const int32_t fd = kernelFdTable().install(file);
    return static_cast<uintptr_t>(fd);
}

uintptr_t sysClose(SyscallRegisters& registers) {
    return static_cast<uintptr_t>(kernelFdTable().close(static_cast<uint32_t>(registers.rbx)));
}

uintptr_t sysMemfdCreate(SyscallRegisters& registers) {
    const uint32_t size = static_cast<uint32_t>(registers.rbx);
    File* file = createMemoryObjectFile(size);
    if (file == nullptr) {
        return static_cast<uintptr_t>(-12);
    }

    return static_cast<uintptr_t>(kernelFdTable().install(file));
}

uintptr_t sysSendFd(SyscallRegisters& registers) {
    return static_cast<uintptr_t>(socketSendFd(static_cast<uint32_t>(registers.rbx), static_cast<int32_t>(registers.rcx)));
}

uintptr_t sysRecvFd(SyscallRegisters& registers) {
    return static_cast<uintptr_t>(socketRecvFd(static_cast<uint32_t>(registers.rbx)));
}

uintptr_t sysFtruncate(SyscallRegisters& registers) {
    File* file = kernelFdTable().get(static_cast<uint32_t>(registers.rbx));
    if (file == nullptr || file->ops == nullptr || file->ops->truncate == nullptr) {
        return static_cast<uintptr_t>(-9);
    }
    return static_cast<uintptr_t>(file->ops->truncate(*file, static_cast<uint32_t>(registers.rcx)));
}

uintptr_t sysSystemInfo(SyscallRegisters& registers) {
    auto* info = reinterpret_cast<KernelSystemInfo*>(registers.rbx);
    const uintptr_t address = registers.rbx;
    if (info == nullptr || address < kUserBase) {
        return static_cast<uintptr_t>(-14);
    }

    info->uptime_seconds = static_cast<uint32_t>(timerTicks()) / 120u;
    info->total_memory_kib = g_total_memory_kib;
    info->used_memory_kib = allocatedMemoryKib();
    const DateTime date_time = readRtcDateTime();
    info->year = date_time.year;
    info->month = date_time.month;
    info->day = date_time.day;
    info->hour = date_time.hour;
    info->minute = date_time.minute;
    info->second = date_time.second;
    info->page_total = pagePoolTotalPages();
    info->page_used = pagePoolUsedPages();
    info->page_free = pagePoolFreePages();
    info->process_count = processCount();
    return 0;
}

void copyKernelString(char* out, uint32_t capacity, const char* input) {
    if (capacity == 0) {
        return;
    }

    uint32_t i = 0;
    for (; i + 1 < capacity && input != nullptr && input[i] != '\0'; ++i) {
        out[i] = input[i];
    }
    out[i] = '\0';
}

uintptr_t sysProcessInfo(SyscallRegisters& registers) {
    auto* info = reinterpret_cast<KernelProcessInfo*>(registers.rbx);
    const uintptr_t address = registers.rbx;
    if (info == nullptr || address < kUserBase) {
        return static_cast<uintptr_t>(-14);
    }

    ProcessSnapshot snapshot;
    if (!processSnapshotAt(info->index, snapshot)) {
        return static_cast<uintptr_t>(-2);
    }

    info->pid = snapshot.pid;
    info->memory_kib = snapshot.memory_kib;
    info->priority = snapshot.priority;
    copyKernelString(info->name, sizeof(info->name), snapshot.name);
    copyKernelString(info->state, sizeof(info->state), snapshot.state);
    return 0;
}

uintptr_t sysSleep(SyscallRegisters& registers) {
    (void)registers;
    return 0;
}

uintptr_t sysKill(SyscallRegisters& registers) {
    return killProcess(static_cast<uint32_t>(registers.rbx), -9) ? 0 : static_cast<uintptr_t>(-3);
}

uintptr_t sysWaitPid(SyscallRegisters& registers) {
    int32_t exit_code = 0;
    if (!processExited(static_cast<uint32_t>(registers.rbx), &exit_code)) {
        return static_cast<uintptr_t>(-11);
    }
    return static_cast<uintptr_t>(exit_code);
}

uintptr_t sysStat(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) {
        return static_cast<uintptr_t>(-14);
    }

    auto* out = reinterpret_cast<KernelStat*>(registers.rcx);
    if (out == nullptr || registers.rcx < kUserBase) {
        return static_cast<uintptr_t>(-14);
    }

    VfsStat stat;
    if (!vfsStat(path, stat)) {
        return static_cast<uintptr_t>(-2);
    }
    out->type = static_cast<uint32_t>(stat.type);
    out->size = stat.size;
    out->mode = stat.mode;
    return 0;
}

uintptr_t sysReadDir(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) {
        return static_cast<uintptr_t>(-14);
    }

    auto* out = reinterpret_cast<KernelDirEntry*>(registers.rdx);
    if (out == nullptr || registers.rdx < kUserBase) {
        return static_cast<uintptr_t>(-14);
    }

    VfsDirEntry entry;
    if (!vfsReadDir(path, static_cast<uint32_t>(registers.rcx), entry)) {
        return static_cast<uintptr_t>(-2);
    }
    copyKernelString(out->name, sizeof(out->name), entry.name);
    out->type = static_cast<uint32_t>(entry.type);
    out->size = entry.size;
    return 0;
}

uintptr_t sysReboot(SyscallRegisters&) {
    serialWrite("sys_reboot\n");
    asm volatile("cli");

    out8(0xCF9, 0x02);
    out8(0xCF9, 0x06);

    for (uint32_t i = 0; i < 100000; ++i) {
        if ((in8(0x64) & 0x02) == 0) {
            break;
        }
    }
    out8(0x64, 0xFE);
    for (;;) {
        asm volatile("hlt");
    }
}

uintptr_t sysShutdown(SyscallRegisters&) {
    serialWrite("sys_shutdown\n");
    asm volatile("cli");

    acpiPowerOff();

    out16(0x604, 0x2000);
    out16(0xB004, 0x2000);
    out16(0x4004, 0x3400);

    for (;;) {
        asm volatile("hlt");
    }
}

using Handler = uintptr_t (*)(SyscallRegisters&);

Handler g_handlers[23] {};

} // namespace

void initializeSyscalls() {
    g_handlers[static_cast<uint32_t>(SyscallNumber::Exit)] = sysExit;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Write)] = sysWrite;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Mmap)] = sysMmap;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Poll)] = sysPoll;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Socket)] = sysSocket;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Open)] = sysOpen;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Close)] = sysClose;
    g_handlers[static_cast<uint32_t>(SyscallNumber::MemfdCreate)] = sysMemfdCreate;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Read)] = sysRead;
    g_handlers[static_cast<uint32_t>(SyscallNumber::SocketPair)] = sysSocket;
    g_handlers[static_cast<uint32_t>(SyscallNumber::SendFd)] = sysSendFd;
    g_handlers[static_cast<uint32_t>(SyscallNumber::RecvFd)] = sysRecvFd;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Ftruncate)] = sysFtruncate;
    g_handlers[static_cast<uint32_t>(SyscallNumber::SystemInfo)] = sysSystemInfo;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Reboot)] = sysReboot;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Shutdown)] = sysShutdown;
    g_handlers[static_cast<uint32_t>(SyscallNumber::ProcessInfo)] = sysProcessInfo;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Sleep)] = sysSleep;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Kill)] = sysKill;
    g_handlers[static_cast<uint32_t>(SyscallNumber::WaitPid)] = sysWaitPid;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Stat)] = sysStat;
    g_handlers[static_cast<uint32_t>(SyscallNumber::ReadDir)] = sysReadDir;
}

uintptr_t dispatchSyscall(SyscallRegisters& registers) {
    const uint32_t number = static_cast<uint32_t>(registers.rax);
    if (number >= 23 || g_handlers[number] == nullptr) {
        return static_cast<uintptr_t>(-38);
    }

    return g_handlers[number](registers);
}

uint32_t debugSysWriteCount() {
    return 0;
}

void setTotalMemoryKib(uint32_t total_memory_kib) {
    g_total_memory_kib = total_memory_kib;
}

bool debugProcessExited() {
    return g_process_exited;
}

} // namespace sagami::kernel
