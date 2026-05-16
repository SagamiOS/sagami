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

volatile uint32_t g_debug_sys_write_count = 0;
volatile bool g_process_exited = false;
uint32_t g_total_memory_kib = 0;

uint32_t sysExit(SyscallRegisters&) {
    g_process_exited = true;
    serialWrite("sys_exit\n");
    if (UserProcess* current = currentProcess()) {
        cleanupUserProcess(*current);
    }
    return 0;
}

uint32_t sysWrite(SyscallRegisters& registers) {
    const uint32_t fd = registers.ebx;
    const auto* buffer = reinterpret_cast<const char*>(registers.ecx);
    const uint32_t length = registers.edx;

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->write == nullptr) {
        return static_cast<uint32_t>(-9); // EBADF
    }

    const uint32_t address = registers.ecx;
    if (buffer == nullptr || address < kUserBase || length > 4096 || address + length < address) {
        return static_cast<uint32_t>(-14); // EFAULT
    }

    g_debug_sys_write_count = g_debug_sys_write_count + 1;
    return static_cast<uint32_t>(file->ops->write(*file, buffer, length));
}

uint32_t sysMmap(SyscallRegisters& registers) {
    const uint32_t requested_address = registers.ebx;
    const uint32_t length = registers.ecx;
    const uint32_t fd = registers.edx;

    if (requested_address < kUserBase || length == 0) {
        return static_cast<uint32_t>(-22); // EINVAL
    }

    File* file = kernelFdTable().get(fd);
    if (file == nullptr) {
        return static_cast<uint32_t>(-9); // EBADF
    }

    MemoryObject* object = memoryObjectFromFile(*file);
    if (object == nullptr || length > object->size) {
        return static_cast<uint32_t>(-22);
    }

    if (!mapMemoryObject(*object, requested_address)) {
        return static_cast<uint32_t>(-12); // ENOMEM
    }

    return requested_address;
}

uint32_t sysRead(SyscallRegisters& registers) {
    const uint32_t fd = registers.ebx;
    auto* buffer = reinterpret_cast<char*>(registers.ecx);
    const uint32_t length = registers.edx;

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        return static_cast<uint32_t>(-9);
    }

    const uint32_t address = registers.ecx;
    if (buffer == nullptr || address < kUserBase || length > 4096 || address + length < address) {
        return static_cast<uint32_t>(-14);
    }

    return static_cast<uint32_t>(file->ops->read(*file, buffer, length));
}

uint32_t sysPoll(SyscallRegisters& registers) {
    const uint32_t fd = registers.ebx;
    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->poll == nullptr) {
        return static_cast<uint32_t>(-9);
    }
    return file->ops->poll(*file);
}

uint32_t sysSocket(SyscallRegisters& registers) {
    auto* out = reinterpret_cast<int32_t*>(registers.ebx);
    const uint32_t address = registers.ebx;
    if (out == nullptr || address < kUserBase) {
        return static_cast<uint32_t>(-14);
    }

    SocketPairResult result = createSocketPair();
    if (result.fd0 < 0 || result.fd1 < 0) {
        return static_cast<uint32_t>(-24);
    }

    out[0] = result.fd0;
    out[1] = result.fd1;
    return 0;
}

bool copyUserString(uint32_t user_address, char* out, uint32_t out_capacity) {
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

uint32_t sysOpen(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.ebx, path, sizeof(path))) {
        return static_cast<uint32_t>(-14); // EFAULT
    }

    File* file = vfsOpen(path, registers.ecx);
    if (file == nullptr) {
        return static_cast<uint32_t>(-2); // ENOENT
    }

    const int32_t fd = kernelFdTable().install(file);
    return static_cast<uint32_t>(fd);
}

uint32_t sysClose(SyscallRegisters& registers) {
    return static_cast<uint32_t>(kernelFdTable().close(registers.ebx));
}

uint32_t sysMemfdCreate(SyscallRegisters& registers) {
    const uint32_t size = registers.ebx;
    File* file = createMemoryObjectFile(size);
    if (file == nullptr) {
        return static_cast<uint32_t>(-12);
    }

    return static_cast<uint32_t>(kernelFdTable().install(file));
}

uint32_t sysSendFd(SyscallRegisters& registers) {
    return static_cast<uint32_t>(socketSendFd(registers.ebx, registers.ecx));
}

uint32_t sysRecvFd(SyscallRegisters& registers) {
    return static_cast<uint32_t>(socketRecvFd(registers.ebx));
}

uint32_t sysFtruncate(SyscallRegisters& registers) {
    File* file = kernelFdTable().get(registers.ebx);
    if (file == nullptr || file->ops == nullptr || file->ops->truncate == nullptr) {
        return static_cast<uint32_t>(-9);
    }
    return static_cast<uint32_t>(file->ops->truncate(*file, registers.ecx));
}

uint32_t sysSystemInfo(SyscallRegisters& registers) {
    auto* info = reinterpret_cast<KernelSystemInfo*>(registers.ebx);
    const uint32_t address = registers.ebx;
    if (info == nullptr || address < kUserBase) {
        return static_cast<uint32_t>(-14);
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
    return 0;
}

uint32_t sysReboot(SyscallRegisters&) {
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

uint32_t sysShutdown(SyscallRegisters&) {
    serialWrite("sys_shutdown\n");
    asm volatile("cli");

    acpiPowerOff();

    // ACPI power-off ports used by QEMU/Bochs and VirtualBox.
    out16(0x604, 0x2000);
    out16(0xB004, 0x2000);
    out16(0x4004, 0x3400);

    for (;;) {
        asm volatile("hlt");
    }
}

using Handler = uint32_t (*)(SyscallRegisters&);

Handler g_handlers[17] {};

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
}

uint32_t dispatchSyscall(SyscallRegisters& registers) {
    const uint32_t number = registers.eax;
    if (number >= 17 || g_handlers[number] == nullptr) {
        return static_cast<uint32_t>(-38);
    }

    return g_handlers[number](registers);
}

uint32_t debugSysWriteCount() {
    return g_debug_sys_write_count;
}

void setTotalMemoryKib(uint32_t total_memory_kib) {
    g_total_memory_kib = total_memory_kib;
}

bool debugProcessExited() {
    return g_process_exited;
}

} // namespace sagami::kernel
