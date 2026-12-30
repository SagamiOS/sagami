#pragma once

// Shared helpers for the Linux-personality syscall implementation
// (LinuxSyscall.cpp and LinuxSyscallFs.cpp, both included by
// Syscall.cpp until the build lists them as their own translation
// units). Everything here is inline and only used by those two files.

#include "sagami/kernel/File.hpp"
#include "sagami/kernel/LinuxAbi.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Syscall.hpp"
#include "sagami/kernel/UserAccess.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Vfs.hpp"

namespace sagami::kernel::linux_impl {

using namespace linux_abi;

inline UserProcess* proc() {
    return currentProcess();
}

inline uint32_t strLen(const char* text) {
    uint32_t length = 0;
    while (text != nullptr && text[length] != '\0') {
        ++length;
    }
    return length;
}

inline bool strEq(const char* lhs, const char* rhs) {
    if (lhs == nullptr || rhs == nullptr) {
        return false;
    }
    for (uint32_t i = 0;; ++i) {
        if (lhs[i] != rhs[i]) {
            return false;
        }
        if (lhs[i] == '\0') {
            return true;
        }
    }
}

inline bool startsWith(const char* text, const char* prefix) {
    for (uint32_t i = 0; prefix[i] != '\0'; ++i) {
        if (text[i] != prefix[i]) {
            return false;
        }
    }
    return true;
}

inline void copyStr(char* out, uint32_t capacity, const char* input) {
    if (capacity == 0) {
        return;
    }
    uint32_t i = 0;
    for (; i + 1 < capacity && input != nullptr && input[i] != '\0'; ++i) {
        out[i] = input[i];
    }
    out[i] = '\0';
}

// Single bounce buffer for user/kernel copies. Syscalls run on one CPU
// with interrupts masked except where a handler explicitly waits, and
// waiting handlers do not hold data in this buffer.
inline char* bounceBuffer() {
    static char buffer[4096];
    return buffer;
}
constexpr uint32_t kBounceSize = 4096;

// Copies a user path and resolves it against dirfd/cwd, normalising
// "." and ".." components. Returns 0 or a negative errno.
inline int64_t resolvePath(int32_t dirfd, uintptr_t user_path, char* out,
                           uint32_t capacity) {
    char raw[128] {};
    if (!copyUserString(user_path, raw, sizeof(raw))) {
        return -kEFAULT;
    }
    if (raw[0] == '\0') {
        return -kENOENT;
    }
    char joined[256] {};
    uint32_t length = 0;
    auto append = [&](const char* text) {
        for (uint32_t i = 0; text[i] != '\0' && length + 1 < sizeof(joined); ++i) {
            joined[length++] = text[i];
        }
        joined[length] = '\0';
    };
    if (raw[0] != '/') {
        UserProcess* process = proc();
        const char* base = "/";
        if (dirfd != kAtFdcwd) {
            if (process == nullptr || dirfd < 0 ||
                dirfd >= static_cast<int32_t>(FileDescriptorTable::max_files) ||
                process->fd_path[dirfd][0] == '\0') {
                return -kEBADF;
            }
            base = process->fd_path[dirfd];
        } else if (process != nullptr) {
            base = process->cwd;
        }
        append(base);
        if (length == 0 || joined[length - 1] != '/') {
            append("/");
        }
    }
    append(raw);

    // Normalise into out, component by component.
    uint32_t out_length = 0;
    out[0] = '\0';
    uint32_t i = 0;
    while (joined[i] != '\0') {
        while (joined[i] == '/') {
            ++i;
        }
        if (joined[i] == '\0') {
            break;
        }
        uint32_t component_start = i;
        while (joined[i] != '\0' && joined[i] != '/') {
            ++i;
        }
        const uint32_t component_length = i - component_start;
        if (component_length == 1 && joined[component_start] == '.') {
            continue;
        }
        if (component_length == 2 && joined[component_start] == '.' &&
            joined[component_start + 1] == '.') {
            while (out_length > 0 && out[out_length - 1] != '/') {
                --out_length;
            }
            if (out_length > 0) {
                --out_length; // the slash before the popped component
            }
            out[out_length] = '\0';
            continue;
        }
        if (out_length + 1 + component_length >= capacity) {
            return -kENAMETOOLONG;
        }
        out[out_length++] = '/';
        for (uint32_t j = 0; j < component_length; ++j) {
            out[out_length++] = joined[component_start + j];
        }
        out[out_length] = '\0';
    }
    if (out_length == 0) {
        if (capacity < 2) {
            return -kENAMETOOLONG;
        }
        out[0] = '/';
        out[1] = '\0';
    }
    return 0;
}

inline void recordFd(int32_t fd, FdKind kind, const char* path, uint32_t flags) {
    UserProcess* process = proc();
    if (process == nullptr || fd < 0 ||
        fd >= static_cast<int32_t>(FileDescriptorTable::max_files)) {
        return;
    }
    process->fd_kind[fd] = kind;
    copyStr(process->fd_path[fd], sizeof(process->fd_path[fd]), path);
    process->fd_dir_index[fd] = 0;
    process->fd_flags[fd] = flags;
}

inline void clearFdMeta(int32_t fd) {
    UserProcess* process = proc();
    if (process == nullptr || fd < 0 ||
        fd >= static_cast<int32_t>(FileDescriptorTable::max_files)) {
        return;
    }
    process->fd_kind[fd] = FdKind::Unknown;
    process->fd_path[fd][0] = '\0';
    process->fd_dir_index[fd] = 0;
    process->fd_flags[fd] = 0;
}

inline void copyFdMeta(int32_t from, int32_t to) {
    UserProcess* process = proc();
    if (process == nullptr || from < 0 || to < 0 ||
        from >= static_cast<int32_t>(FileDescriptorTable::max_files) ||
        to >= static_cast<int32_t>(FileDescriptorTable::max_files)) {
        return;
    }
    process->fd_kind[to] = process->fd_kind[from];
    copyStr(process->fd_path[to], sizeof(process->fd_path[to]),
            process->fd_path[from]);
    process->fd_dir_index[to] = 0;
    process->fd_flags[to] = process->fd_flags[from];
}

inline uint64_t pathInode(const char* path) {
    // Stable-enough inode numbers: FNV-1a over the path.
    uint64_t hash = 1469598103934665603ull;
    for (uint32_t i = 0; path[i] != '\0'; ++i) {
        hash ^= static_cast<uint8_t>(path[i]);
        hash *= 1099511628211ull;
    }
    return (hash & 0xFFFFFFFFFFull) + 1;
}

inline int64_t epochSeconds() {
    // Days-from-civil (Howard Hinnant's algorithm) on the RTC date.
    const DateTime now = readRtcDateTime();
    int64_t year = now.year;
    const uint32_t month = now.month;
    const uint32_t day = now.day;
    year -= month <= 2 ? 1 : 0;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const uint32_t yoe = static_cast<uint32_t>(year - era * 400);
    const uint32_t doy = (153 * (month > 2 ? month - 3 : month + 9) + 2) / 5 + day - 1;
    const uint32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    const int64_t days = era * 146097 + static_cast<int64_t>(doe) - 719468;
    return days * 86400 + now.hour * 3600 + now.minute * 60 + now.second;
}

inline void fillStat(Stat& out, uint32_t mode, uint64_t ino, int64_t size) {
    out = {};
    out.dev = 1;
    out.ino = ino;
    out.nlink = (mode & 0170000u) == kSIfDir ? 2 : 1;
    out.mode = mode;
    out.uid = 0;
    out.gid = 0;
    out.rdev = (mode & 0170000u) == kSIfChr ? 0x105 : 0; // /dev/console-ish
    out.size = size;
    out.blksize = 4096;
    out.blocks = (size + 511) / 512;
    const int64_t now = epochSeconds();
    out.atime = now;
    out.mtime = now;
    out.ctime = now;
}

inline bool statForPath(const char* path, Stat& out) {
    VfsStat stat;
    if (!vfsStat(path, stat)) {
        return false;
    }
    uint32_t type_bits = kSIfReg;
    if (stat.type == VfsNodeType::Directory) {
        type_bits = kSIfDir;
    } else if (stat.type == VfsNodeType::Device) {
        type_bits = kSIfChr;
    }
    fillStat(out, type_bits | (stat.mode & 07777u), pathInode(path), stat.size);
    return true;
}

inline void sleepMs(uint64_t milliseconds) {
    // Timer runs at 120 Hz; syscalls enter with IF masked, so enable
    // interrupts while waiting (same pattern as the native sleep).
    const uint64_t ticks = (milliseconds * 120u + 999u) / 1000u;
    const uint64_t deadline = timerTicks() + ticks;
    asm volatile("sti");
    while (timerTicks() < deadline) {
        asm volatile("hlt");
    }
    asm volatile("cli");
}

inline uintptr_t alignDownPage(uintptr_t value) {
    return value & ~static_cast<uintptr_t>(kPageSize - 1);
}
inline uintptr_t alignUpPage(uintptr_t value) {
    return (value + kPageSize - 1) & ~static_cast<uintptr_t>(kPageSize - 1);
}

// VMA table maintenance, shared by mmap/munmap/mprotect/brk.
inline UserVma* findVma(UserProcess& process, uintptr_t address) {
    for (auto& vma : process.vmas) {
        if (vma.used && address >= vma.start && address < vma.end) {
            return &vma;
        }
    }
    return nullptr;
}

inline bool vmaRangeFree(UserProcess& process, uintptr_t start, uintptr_t end) {
    for (const auto& vma : process.vmas) {
        if (vma.used && start < vma.end && vma.start < end) {
            return false;
        }
    }
    return true;
}

inline bool addVma(UserProcess& process, uintptr_t start, uintptr_t end,
                   uint32_t prot, VmaKind kind) {
    // Merge with an adjacent identical range when possible.
    for (auto& vma : process.vmas) {
        if (vma.used && vma.kind == kind && vma.prot == prot && vma.end == start) {
            vma.end = end;
            return true;
        }
        if (vma.used && vma.kind == kind && vma.prot == prot && vma.start == end) {
            vma.start = start;
            return true;
        }
    }
    for (auto& vma : process.vmas) {
        if (!vma.used) {
            vma = {start, end, prot, kind, true};
            return true;
        }
    }
    return false;
}

// Removes [start, end) from the VMA table, splitting a range that
// straddles the hole. Returns false only when a split needs a slot
// and the table is full.
inline bool removeVmaRange(UserProcess& process, uintptr_t start, uintptr_t end) {
    for (auto& vma : process.vmas) {
        if (!vma.used || end <= vma.start || start >= vma.end) {
            continue;
        }
        if (start <= vma.start && end >= vma.end) {
            vma.used = false;
        } else if (start <= vma.start) {
            vma.start = end;
        } else if (end >= vma.end) {
            vma.end = start;
        } else {
            const uintptr_t tail_start = end;
            const uintptr_t tail_end = vma.end;
            const uint32_t prot = vma.prot;
            const VmaKind kind = vma.kind;
            vma.end = start;
            if (!addVma(process, tail_start, tail_end, prot, kind)) {
                return false;
            }
        }
    }
    return true;
}

inline uint64_t protToPageFlags(uint32_t prot) {
    uint64_t flags = PageNoExecute;
    if ((prot & kProtWrite) != 0) {
        flags |= PageWritable;
    }
    if ((prot & kProtExec) != 0 && (prot & kProtWrite) == 0) {
        flags = 0; // read + execute
    }
    return flags;
}

// Filesystem-side handlers, implemented in LinuxSyscallFs.cpp.
uintptr_t linuxOpenAt(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxClose(SyscallRegisters& registers);
uintptr_t linuxStatPath(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxFstat(SyscallRegisters& registers);
uintptr_t linuxAccess(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxReadLinkAt(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxGetDents64(SyscallRegisters& registers);
uintptr_t linuxMkdirAt(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxUnlinkAt(SyscallRegisters& registers, bool has_dirfd);
uintptr_t linuxRenameAt(SyscallRegisters& registers);
uintptr_t linuxDup(SyscallRegisters& registers, int32_t forced_fd, bool cloexec);
uintptr_t linuxPipe(SyscallRegisters& registers, bool pipe2);
uintptr_t linuxFcntl(SyscallRegisters& registers);
uintptr_t linuxIoctl(SyscallRegisters& registers);
uintptr_t linuxPoll(SyscallRegisters& registers);
uintptr_t linuxStatx(SyscallRegisters& registers);
uintptr_t linuxStatFs(SyscallRegisters& registers, bool by_fd);

} // namespace sagami::kernel::linux_impl
