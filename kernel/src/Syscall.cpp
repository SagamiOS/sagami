#include "sagami/kernel/Syscall.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/MemoryObject.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Socket.hpp"
#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/UserAccess.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Vfs.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/Io.hpp"
namespace sagami::kernel {

namespace {

volatile bool g_process_exited = false;

uintptr_t sysExit(SyscallRegisters& registers) {
    g_process_exited = true;
    serialWrite("sys_exit\n");
    if (UserProcess* current = currentProcess()) {
        // Marks the entry exited, closes descriptors and removes the
        // task; the scheduler then resumes the kernel task instead of
        // returning into the exited process.
        markProcessExited(current->pid, static_cast<int32_t>(registers.rbx));
    }
    return 0;
}

// 16 KiB: streaming a megabyte theme file in 4 KiB reads made
// every chunk re-walk the FAT chain; larger reads plus the
// FAT sector cache keep that load interactive.
constexpr uint32_t kMaxIoLength = 16384;
// Single CPU and syscalls run with interrupts masked, so one shared
// bounce buffer is enough for user/kernel copies.
char g_io_buffer[kMaxIoLength];

uintptr_t sysWrite(SyscallRegisters& registers) {
    const uint32_t fd = static_cast<uint32_t>(registers.rbx);
    if (registers.rdx > kMaxIoLength) {
        return static_cast<uintptr_t>(-22); // EINVAL
    }
    const uint32_t length = static_cast<uint32_t>(registers.rdx);

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->write == nullptr) {
        return static_cast<uintptr_t>(-9); // EBADF
    }
    if (!copyFromUser(g_io_buffer, registers.r10, length)) {
        return static_cast<uintptr_t>(-14); // EFAULT
    }
    return static_cast<uintptr_t>(file->ops->write(*file, g_io_buffer, length));
}

uintptr_t sysMmap(SyscallRegisters& registers) {
    const uintptr_t requested_address = registers.rbx;
    const uint32_t length = static_cast<uint32_t>(registers.r10);
    const uint32_t fd = static_cast<uint32_t>(registers.rdx);

    if (requested_address < kUserBase || requested_address >= kUserLimit ||
        (requested_address & (kPageSize - 1)) != 0 || length == 0 ||
        registers.r10 > 0xFFFFFFFFu) {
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

uintptr_t sysMprotect(SyscallRegisters& registers) {
    const uintptr_t address = registers.rbx & ~(kPageSize - 1);
    const uintptr_t length = registers.r10;
    const uint32_t prot = static_cast<uint32_t>(registers.rdx);
    if (length == 0 || address < kUserBase || address >= kUserLimit ||
        length > kUserLimit - address || (prot & ~7u) != 0) {
        return static_cast<uintptr_t>(-22); // EINVAL
    }
    const uintptr_t end = (registers.rbx + length + kPageSize - 1) &
                          ~(kPageSize - 1);
    uint64_t flags = 0;
    if ((prot & 2u) != 0) flags |= PageWritable;
    if ((prot & 4u) == 0) flags |= PageNoExecute;
    for (uintptr_t page = address; page < end; page += kPageSize) {
        if (!setUserPageFlags(page, flags)) {
            return static_cast<uintptr_t>(-14); // EFAULT
        }
    }
    return 0;
}

uintptr_t sysSetUserGsBase(SyscallRegisters& registers) {
    const uintptr_t value = registers.rbx;
    if (value != 0 && (value < kUserBase || value >= kUserLimit)) {
        return static_cast<uintptr_t>(-22); // EINVAL
    }
    UserProcess* current = currentProcess();
    if (current == nullptr) {
        return static_cast<uintptr_t>(-1); // EPERM
    }
    current->gs_base = value;
    // Kernel GS is active here, so the user GS base lives in
    // KERNEL_GS_BASE; swapgs on the way back to ring 3 installs it.
    asm volatile("wrmsr" : : "c"(0xC0000102u),
                 "a"(static_cast<uint32_t>(value)),
                 "d"(static_cast<uint32_t>(value >> 32)));
    return 0;
}

uintptr_t sysRead(SyscallRegisters& registers) {
    const uint32_t fd = static_cast<uint32_t>(registers.rbx);
    if (registers.rdx > kMaxIoLength) {
        return static_cast<uintptr_t>(-22);
    }
    const uint32_t length = static_cast<uint32_t>(registers.rdx);

    File* file = kernelFdTable().get(fd);
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        return static_cast<uintptr_t>(-9);
    }
    if (!isUserRangeMapped(registers.r10, length, true)) {
        return static_cast<uintptr_t>(-14);
    }
    const int32_t count = file->ops->read(*file, g_io_buffer, length);
    if (count > 0 && !copyToUser(registers.r10, g_io_buffer, static_cast<uint32_t>(count))) {
        return static_cast<uintptr_t>(-14);
    }
    return static_cast<uintptr_t>(count);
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
    if (!isUserRangeMapped(registers.rbx, sizeof(int32_t) * 2, true)) {
        return static_cast<uintptr_t>(-14);
    }
    SocketPairResult result = createSocketPair();
    if (result.fd0 < 0 || result.fd1 < 0) {
        return static_cast<uintptr_t>(-24);
    }
    const int32_t out[2] {result.fd0, result.fd1};
    if (!copyToUser(registers.rbx, out, sizeof(out))) {
        return static_cast<uintptr_t>(-14);
    }
    return 0;
}

uintptr_t sysOpen(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) {
        return static_cast<uintptr_t>(-14); // EFAULT
    }

    File* file = vfsOpen(path, static_cast<uint32_t>(registers.r10));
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
    return static_cast<uintptr_t>(socketSendFd(static_cast<uint32_t>(registers.rbx), static_cast<int32_t>(registers.r10)));
}

uintptr_t sysRecvFd(SyscallRegisters& registers) {
    return static_cast<uintptr_t>(socketRecvFd(static_cast<uint32_t>(registers.rbx)));
}

uintptr_t sysFtruncate(SyscallRegisters& registers) {
    File* file = kernelFdTable().get(static_cast<uint32_t>(registers.rbx));
    if (file == nullptr || file->ops == nullptr || file->ops->truncate == nullptr) {
        return static_cast<uintptr_t>(-9);
    }
    return static_cast<uintptr_t>(file->ops->truncate(*file, static_cast<uint32_t>(registers.r10)));
}

uintptr_t sysSystemInfo(SyscallRegisters& registers) {
    KernelSystemInfo info {};
    info.uptime_seconds = static_cast<uint32_t>(timerTicks()) / 120u;
    info.total_memory_kib = installedMemoryKib();
    info.used_memory_kib = physicalMemoryUsedFrames() * 4;
    const DateTime date_time = readRtcDateTime();
    info.year = date_time.year;
    info.month = date_time.month;
    info.day = date_time.day;
    info.hour = date_time.hour;
    info.minute = date_time.minute;
    info.second = date_time.second;
    info.page_total = physicalMemoryTotalFrames();
    info.page_used = physicalMemoryUsedFrames();
    info.page_free = physicalMemoryFreeFrames();
    info.process_count = processCount();
    if (!copyToUser(registers.rbx, &info, sizeof(info))) {
        return static_cast<uintptr_t>(-14);
    }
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
    KernelProcessInfo info {};
    if (!copyFromUser(&info, registers.rbx, sizeof(info))) {
        return static_cast<uintptr_t>(-14);
    }
    ProcessSnapshot snapshot;
    if (!processSnapshotAt(info.index, snapshot)) {
        return static_cast<uintptr_t>(-2);
    }
    info.pid = snapshot.pid;
    info.memory_kib = snapshot.memory_kib;
    info.priority = snapshot.priority;
    copyKernelString(info.name, sizeof(info.name), snapshot.name);
    copyKernelString(info.state, sizeof(info.state), snapshot.state);
    if (!copyToUser(registers.rbx, &info, sizeof(info))) {
        return static_cast<uintptr_t>(-14);
    }
    return 0;
}

uintptr_t sysSleep(SyscallRegisters& registers) {
    // Timer runs at 120 Hz. Syscalls enter with IF masked by SFMASK;
    // enable interrupts while waiting so the timer can advance, then
    // restore the masked state the return path expects.
    const uint64_t ticks = (registers.rbx * 120u + 999u) / 1000u;
    const uint64_t deadline = timerTicks() + ticks;
    asm volatile("sti");
    while (timerTicks() < deadline) {
        asm volatile("hlt");
    }
    asm volatile("cli");
    return 0;
}

uintptr_t sysClockMs(SyscallRegisters&) {
    return static_cast<uintptr_t>(timerTicks() * 1000u / 120u);
}

uintptr_t sysPythonAppLaunch(SyscallRegisters&) {
    return static_cast<uintptr_t>(
        static_cast<intptr_t>(consumePythonAppLaunch()));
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
    VfsStat stat;
    if (!vfsStat(path, stat)) {
        return static_cast<uintptr_t>(-2);
    }
    KernelStat out {};
    out.type = static_cast<uint32_t>(stat.type);
    out.size = stat.size;
    out.mode = stat.mode;
    if (!copyToUser(registers.r10, &out, sizeof(out))) {
        return static_cast<uintptr_t>(-14);
    }
    return 0;
}

uintptr_t sysReadDir(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) {
        return static_cast<uintptr_t>(-14);
    }
    VfsDirEntry entry;
    if (!vfsReadDir(path, static_cast<uint32_t>(registers.r10), entry)) {
        return static_cast<uintptr_t>(-2);
    }
    KernelDirEntry out {};
    copyKernelString(out.name, sizeof(out.name), entry.name);
    out.type = static_cast<uint32_t>(entry.type);
    out.size = entry.size;
    if (!copyToUser(registers.rdx, &out, sizeof(out))) {
        return static_cast<uintptr_t>(-14);
    }
    return 0;
}

uintptr_t sysReboot(SyscallRegisters&) {
    serialWrite("sys_reboot\n");
    asm volatile("cli");

    acpiReset();
    for (uint32_t i = 0; i < 100000; ++i) {
        ioWait();
    }

    // Intel PCH reset control register.
    out8(0xCF9, 0x02);
    out8(0xCF9, 0x06);
    for (uint32_t i = 0; i < 100000; ++i) {
        ioWait();
    }

    // 8042 reset pulse, where a PS/2 controller exists.
    for (uint32_t i = 0; i < 100000; ++i) {
        if ((in8(0x64) & 0x02) == 0) {
            break;
        }
    }
    out8(0x64, 0xFE);
    for (uint32_t i = 0; i < 100000; ++i) {
        ioWait();
    }

    // Last resort: triple fault through a null IDT.
    struct {
        uint16_t limit;
        uint64_t base;
    } __attribute__((packed)) null_idt {0, 0};
    asm volatile("lidt %0; int3" : : "m"(null_idt));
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


uintptr_t sysMkdir(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) return static_cast<uintptr_t>(-14);
    if (!(path[0] == '/' && path[1] == 't' && path[2] == 'm' && path[3] == 'p')) return static_cast<uintptr_t>(-13);
    return static_cast<uintptr_t>(ramfsMkdir(path));
}


uintptr_t sysUnlink(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) return static_cast<uintptr_t>(-14);
    if (!(path[0] == '/' && path[1] == 't' && path[2] == 'm' && path[3] == 'p')) return static_cast<uintptr_t>(-13);
    return static_cast<uintptr_t>(ramfsUnlink(path));
}


uintptr_t sysRename(SyscallRegisters& registers) {
    char old_path[128] {};
    char new_path[128] {};
    if (!copyUserString(registers.rbx, old_path, sizeof(old_path)) ||
        !copyUserString(registers.r10, new_path, sizeof(new_path))) {
        return static_cast<uintptr_t>(-14);
    }
    auto isTmp = [](const char* p) { return p[0] == '/' && p[1] == 't' && p[2] == 'm' && p[3] == 'p'; };
    if (!isTmp(old_path) || !isTmp(new_path)) return static_cast<uintptr_t>(-13);
    return static_cast<uintptr_t>(ramfsRename(old_path, new_path));
}


uintptr_t sysGetPid(SyscallRegisters&) {
    UserProcess* current = currentProcess();
    return current != nullptr ? current->pid : 1;
}


uintptr_t sysDup(SyscallRegisters& registers) {
    File* file = kernelFdTable().duplicate(static_cast<uint32_t>(registers.rbx));
    if (file == nullptr) return static_cast<uintptr_t>(-9);
    return static_cast<uintptr_t>(kernelFdTable().install(file));
}


uintptr_t sysAccess(SyscallRegisters& registers) {
    char path[128] {};
    if (!copyUserString(registers.rbx, path, sizeof(path))) return static_cast<uintptr_t>(-14);
    VfsStat stat;
    if (!vfsStat(path, stat)) return static_cast<uintptr_t>(-2);
    const uint32_t mode = static_cast<uint32_t>(registers.r10);
    if ((mode & 2u) != 0 && (stat.mode & 0200u) == 0) return static_cast<uintptr_t>(-13);
    if ((mode & 4u) != 0 && (stat.mode & 0400u) == 0) return static_cast<uintptr_t>(-13);
    if ((mode & 1u) != 0 && (stat.mode & 0100u) == 0) return static_cast<uintptr_t>(-13);
    return 0;
}


uintptr_t sysGetUid(SyscallRegisters&) { return 0; }


uintptr_t sysGetGid(SyscallRegisters&) { return 0; }


uintptr_t sysYield(SyscallRegisters&) {
    // Hand the rest of this tick to another task: enable interrupts
    // and halt until the next timer tick reschedules.
    const uint64_t start = timerTicks();
    asm volatile("sti");
    while (timerTicks() == start) asm volatile("hlt");
    asm volatile("cli");
    return 0;
}


uintptr_t sysGetRandom(SyscallRegisters& registers) {
    if (registers.r10 > 4096) return static_cast<uintptr_t>(-22);
    const uint32_t length = static_cast<uint32_t>(registers.r10);
    static uint64_t state = 0;
    if (state == 0) {
        const DateTime now = readRtcDateTime();
        state = timerTicks() ^ (static_cast<uint64_t>(now.second) << 32) ^
                (static_cast<uint64_t>(now.minute) << 16) ^ 0x9E3779B97F4A7C15ull;
    }
    for (uint32_t i = 0; i < length; ++i) {
        state ^= state << 13; state ^= state >> 7; state ^= state << 17;
        g_io_buffer[i] = static_cast<char>(state >> 32);
    }
    if (!copyToUser(registers.rbx, g_io_buffer, length)) return static_cast<uintptr_t>(-14);
    return length;
}


uint32_t g_umask = 0022;
uintptr_t sysUmask(SyscallRegisters& registers) {
    const uint32_t previous = g_umask;
    g_umask = static_cast<uint32_t>(registers.rbx) & 0777u;
    return previous;
}


uintptr_t sysLseek(SyscallRegisters& registers) {
    File* file = kernelFdTable().get(static_cast<uint32_t>(registers.rbx));
    if (file == nullptr || file->ops == nullptr || file->ops->seek == nullptr) {
        return static_cast<uintptr_t>(-29); // ESPIPE
    }
    return static_cast<uintptr_t>(file->ops->seek(
        *file, static_cast<int32_t>(registers.r10), static_cast<uint32_t>(registers.rdx)));
}


uintptr_t sysPipe(SyscallRegisters& registers) {
    File* read_end = nullptr;
    File* write_end = nullptr;
    if (!createPipe(read_end, write_end)) return static_cast<uintptr_t>(-24);
    const int32_t read_fd = kernelFdTable().install(read_end);
    const int32_t write_fd = kernelFdTable().install(write_end);
    if (read_fd < 0 || write_fd < 0) return static_cast<uintptr_t>(-24);
    const int32_t out[2] {read_fd, write_fd};
    if (!copyToUser(registers.rbx, out, sizeof(out))) return static_cast<uintptr_t>(-14);
    return 0;
}

using Handler = uintptr_t (*)(SyscallRegisters&);

Handler g_handlers[64] {};

struct PerCpu {
    uint64_t kernel_rsp = 0;
    uint64_t user_rsp = 0;
};

PerCpu g_per_cpu;

void writeMsr(uint32_t msr, uint64_t value) {
    asm volatile("wrmsr" : : "c"(msr), "a"(static_cast<uint32_t>(value)),
                 "d"(static_cast<uint32_t>(value >> 32)));
}

extern "C" void syscallEntry();

} // namespace

// Read and written from syscall.S; keep the name and type stable.
volatile uint8_t g_kernel_gs asm("g_kernel_gs") = 1;

void enterKernelGs() {
    if (g_kernel_gs == 0) {
        asm volatile("swapgs" ::: "memory");
        g_kernel_gs = 1;
    }
}

void switchToUserGs() {
    if (g_kernel_gs != 0) {
        asm volatile("swapgs" ::: "memory");
        g_kernel_gs = 0;
    }
}

void initializeSyscalls() {
    // SYSCALL/SYSRET setup. STAR bases: syscall CS/SS = 0x08/0x10,
    // sysret SS/CS = 0x18/0x20 (plus RPL 3). SFMASK clears IF, DF,
    // TF and AC on entry.
    g_per_cpu.kernel_rsp = kernelStackTop();
    g_per_cpu.user_rsp = 0;
    writeMsr(0xC0000101, reinterpret_cast<uintptr_t>(&g_per_cpu)); // GS base
    writeMsr(0xC0000102, 0);                                        // kernel GS base (user)
    g_kernel_gs = 1;
    writeMsr(0xC0000081, (0x10ull << 48) | (0x08ull << 32));        // STAR
    writeMsr(0xC0000082, reinterpret_cast<uintptr_t>(&syscallEntry)); // LSTAR
    writeMsr(0xC0000084, 0x200 | 0x400 | 0x100 | 0x40000);          // SFMASK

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
    g_handlers[static_cast<uint32_t>(SyscallNumber::ClockMs)] = sysClockMs;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Pipe)] = sysPipe;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Lseek)] = sysLseek;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Umask)] = sysUmask;
    g_handlers[static_cast<uint32_t>(SyscallNumber::GetRandom)] = sysGetRandom;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Yield)] = sysYield;
    g_handlers[static_cast<uint32_t>(SyscallNumber::GetGid)] = sysGetGid;
    g_handlers[static_cast<uint32_t>(SyscallNumber::GetUid)] = sysGetUid;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Access)] = sysAccess;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Dup)] = sysDup;
    g_handlers[static_cast<uint32_t>(SyscallNumber::GetPid)] = sysGetPid;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Rename)] = sysRename;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Unlink)] = sysUnlink;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Mkdir)] = sysMkdir;
    g_handlers[static_cast<uint32_t>(SyscallNumber::PythonAppLaunch)] =
        sysPythonAppLaunch;
    g_handlers[static_cast<uint32_t>(SyscallNumber::Mprotect)] = sysMprotect;
    g_handlers[static_cast<uint32_t>(SyscallNumber::SetUserGsBase)] =
        sysSetUserGsBase;
}

uintptr_t dispatchSyscall(SyscallRegisters& registers) {
    // The native and Linux number spaces overlap (Linux write is 1,
    // native exit is 1), so the personality decided at ELF load time
    // selects the dispatcher.
    if (UserProcess* current = currentProcess();
        current != nullptr && current->linux_personality) {
        return dispatchLinuxSyscall(registers);
    }
    const uint32_t number = static_cast<uint32_t>(registers.rax);
    if (number >= 64 || g_handlers[number] == nullptr) {
        return static_cast<uintptr_t>(-38);
    }

    return g_handlers[number](registers);
}

uint32_t debugSysWriteCount() {
    return 0;
}


bool debugProcessExited() {
    return g_process_exited;
}

} // namespace sagami::kernel
