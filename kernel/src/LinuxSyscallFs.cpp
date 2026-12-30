// Linux-personality filesystem syscalls: open/openat, stat family,
// directory reading, descriptor duplication, pipes, fcntl, ioctl and
// poll. Included by Syscall.cpp (see LinuxSyscallInternal.hpp); the
// dispatch table itself lives in LinuxSyscall.cpp.

#include "sagami/kernel/LinuxSyscallInternal.hpp"

#include "sagami/kernel/MemoryObject.hpp"

namespace sagami::kernel::linux_impl {

namespace {

// Directory descriptors and generated /proc/self files need File
// objects of their own; both come from small static pools.
struct DirSlot {
    File file;
    char path[128] {};
    bool used = false;
};
DirSlot g_dir_slots[8];

int32_t dirRead(File&, char*, uint32_t) {
    return -static_cast<int32_t>(kEISDIR);
}
int32_t dirClose(File& file) {
    auto* slot = static_cast<DirSlot*>(file.private_data);
    if (slot != nullptr) {
        slot->used = false;
    }
    return 0;
}
int32_t dirSeek(File& file, int32_t offset, uint32_t whence) {
    (void)file;
    if (whence == 0 && offset == 0) {
        return 0; // rewinddir; the index lives in the fd metadata
    }
    return -static_cast<int32_t>(kEINVAL);
}
const FileOps g_dir_ops {.read = dirRead, .close = dirClose, .seek = dirSeek};

File* openDirectory(const char* path) {
    for (auto& slot : g_dir_slots) {
        if (!slot.used) {
            slot = {};
            slot.used = true;
            copyStr(slot.path, sizeof(slot.path), path);
            slot.file.ops = &g_dir_ops;
            slot.file.private_data = &slot;
            slot.file.close_on_close = true;
            return &slot.file;
        }
    }
    return nullptr;
}

struct ContentSlot {
    File file;
    char content[2048] {};
    uint32_t length = 0;
    uint32_t offset = 0;
    bool used = false;
};
ContentSlot g_content_slots[4];

int32_t contentRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<ContentSlot*>(file.private_data);
    if (slot == nullptr) {
        return -static_cast<int32_t>(kEFAULT);
    }
    uint32_t count = 0;
    while (count < length && slot->offset < slot->length) {
        buffer[count++] = slot->content[slot->offset++];
    }
    return static_cast<int32_t>(count);
}
int32_t contentClose(File& file) {
    auto* slot = static_cast<ContentSlot*>(file.private_data);
    if (slot != nullptr) {
        slot->used = false;
    }
    return 0;
}
int32_t contentSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<ContentSlot*>(file.private_data);
    if (slot == nullptr) {
        return -static_cast<int32_t>(kEFAULT);
    }
    int64_t base = 0;
    if (whence == 1) {
        base = slot->offset;
    } else if (whence == 2) {
        base = slot->length;
    } else if (whence != 0) {
        return -static_cast<int32_t>(kEINVAL);
    }
    const int64_t target = base + offset;
    if (target < 0) {
        return -static_cast<int32_t>(kEINVAL);
    }
    slot->offset = target > slot->length ? slot->length
                                         : static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}
const FileOps g_content_ops {
    .read = contentRead, .close = contentClose, .seek = contentSeek};

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    out[index] = '\0';
}

void appendHex(char* out, uint32_t& index, uint32_t capacity, uintptr_t value) {
    char digits[16];
    uint32_t count = 0;
    if (value == 0) {
        digits[count++] = '0';
    }
    while (value != 0) {
        const uint32_t digit = static_cast<uint32_t>(value & 0xF);
        digits[count++] = static_cast<char>(digit < 10 ? '0' + digit
                                                       : 'a' + digit - 10);
        value >>= 4;
    }
    while (count > 0 && index + 1 < capacity) {
        out[index++] = digits[--count];
    }
    out[index] = '\0';
}

File* openProcSelfFile(const char* path) {
    UserProcess* process = proc();
    if (process == nullptr) {
        return nullptr;
    }
    for (auto& slot : g_content_slots) {
        if (slot.used) {
            continue;
        }
        slot = {};
        uint32_t index = 0;
        if (strEq(path, "/proc/self/cmdline")) {
            appendText(slot.content, index, sizeof(slot.content), process->name);
            if (index + 1 < sizeof(slot.content)) {
                slot.content[index++] = '\0';
            }
        } else if (strEq(path, "/proc/self/status")) {
            appendText(slot.content, index, sizeof(slot.content), "Name:\t");
            appendText(slot.content, index, sizeof(slot.content), process->name);
            appendText(slot.content, index, sizeof(slot.content),
                       "\nState:\tR (running)\nTgid:\t");
            char pid_text[12] {};
            uint32_t pid = process->pid;
            uint32_t digits = 0;
            if (pid == 0) {
                pid_text[digits++] = '0';
            }
            char reversed[12] {};
            uint32_t reversed_count = 0;
            while (pid > 0) {
                reversed[reversed_count++] = static_cast<char>('0' + pid % 10);
                pid /= 10;
            }
            while (reversed_count > 0) {
                pid_text[digits++] = reversed[--reversed_count];
            }
            pid_text[digits] = '\0';
            appendText(slot.content, index, sizeof(slot.content), pid_text);
            appendText(slot.content, index, sizeof(slot.content),
                       "\nUid:\t0\t0\t0\t0\nGid:\t0\t0\t0\t0\n");
        } else if (strEq(path, "/proc/self/maps")) {
            for (const auto& vma : process->vmas) {
                if (!vma.used) {
                    continue;
                }
                appendHex(slot.content, index, sizeof(slot.content), vma.start);
                appendText(slot.content, index, sizeof(slot.content), "-");
                appendHex(slot.content, index, sizeof(slot.content), vma.end);
                appendText(slot.content, index, sizeof(slot.content), " ");
                char perms[5] = {
                    (vma.prot & kProtRead) != 0 ? 'r' : '-',
                    (vma.prot & kProtWrite) != 0 ? 'w' : '-',
                    (vma.prot & kProtExec) != 0 ? 'x' : '-',
                    'p', '\0'};
                appendText(slot.content, index, sizeof(slot.content), perms);
                appendText(slot.content, index, sizeof(slot.content),
                           " 00000000 00:00 0 \n");
            }
        } else {
            return nullptr;
        }
        slot.length = index;
        slot.used = true;
        slot.file.ops = &g_content_ops;
        slot.file.private_data = &slot;
        slot.file.close_on_close = true;
        return &slot.file;
    }
    return nullptr;
}

bool isProcSelfFile(const char* path) {
    return strEq(path, "/proc/self/cmdline") || strEq(path, "/proc/self/status") ||
           strEq(path, "/proc/self/maps");
}

// /dev/stdin, /dev/stdout, /dev/stderr, /dev/fd/N and /proc/self/fd/N
// open as a duplicate of the named descriptor.
int32_t fdAliasTarget(const char* path) {
    if (strEq(path, "/dev/stdin")) {
        return 0;
    }
    if (strEq(path, "/dev/stdout")) {
        return 1;
    }
    if (strEq(path, "/dev/stderr")) {
        return 2;
    }
    const char* digits = nullptr;
    if (startsWith(path, "/dev/fd/")) {
        digits = path + 8;
    } else if (startsWith(path, "/proc/self/fd/")) {
        digits = path + 14;
    }
    if (digits == nullptr || digits[0] == '\0') {
        return -1;
    }
    int32_t value = 0;
    for (uint32_t i = 0; digits[i] != '\0'; ++i) {
        if (digits[i] < '0' || digits[i] > '9') {
            return -1;
        }
        value = value * 10 + (digits[i] - '0');
    }
    return value;
}

uintptr_t installWithMeta(File* file, FdKind kind, const char* path,
                          uint32_t flags) {
    const int32_t fd = kernelFdTable().install(file);
    if (fd < 0) {
        return error(kEMFILE);
    }
    recordFd(fd, kind, path, flags);
    return static_cast<uintptr_t>(fd);
}

} // namespace

uintptr_t linuxOpenAt(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    const uint32_t flags = static_cast<uint32_t>(has_dirfd ? registers.rdx
                                                           : registers.rsi);
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }

    if (const int32_t alias = fdAliasTarget(path); alias >= 0) {
        File* file = kernelFdTable().duplicate(static_cast<uint32_t>(alias));
        if (file == nullptr) {
            return error(kEBADF);
        }
        const int32_t fd = kernelFdTable().install(file);
        if (fd < 0) {
            return error(kEMFILE);
        }
        copyFdMeta(alias, fd);
        return static_cast<uintptr_t>(fd);
    }

    VfsStat stat;
    const bool exists = vfsStat(path, stat) || isProcSelfFile(path);
    if ((flags & kOCreat) != 0 && (flags & kOExcl) != 0 && exists) {
        return error(kEEXIST);
    }
    if (exists && stat.type == VfsNodeType::Directory) {
        if ((flags & kOAccMode) != 0) {
            return error(kEISDIR);
        }
        File* file = openDirectory(path);
        if (file == nullptr) {
            return error(kEMFILE);
        }
        return installWithMeta(file, FdKind::Directory, path, flags);
    }
    if ((flags & kODirectory) != 0) {
        return error(exists ? kENOTDIR : kENOENT);
    }
    if (isProcSelfFile(path)) {
        File* file = openProcSelfFile(path);
        if (file == nullptr) {
            return error(kEMFILE);
        }
        return installWithMeta(file, FdKind::File, path, flags);
    }

    // vfsOpen forwards the flags to ramfs, whose create/trunc/append
    // bits intentionally match the Linux values.
    File* file = vfsOpen(path, flags);
    if (file == nullptr) {
        if (!exists) {
            // Creating outside /tmp (the only writable mount) fails
            // the same way a read-only filesystem would report it.
            return error((flags & kOCreat) != 0 ? kEACCES : kENOENT);
        }
        return error(kEACCES);
    }
    const FdKind kind = stat.type == VfsNodeType::Device ? FdKind::Device
                                                         : FdKind::File;
    return installWithMeta(file, kind, path, flags);
}

uintptr_t linuxClose(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    if (fd < 0) {
        return error(kEBADF);
    }
    const int32_t result = kernelFdTable().close(static_cast<uint32_t>(fd));
    if (result == 0) {
        clearFdMeta(fd);
    }
    return static_cast<uintptr_t>(static_cast<intptr_t>(result));
}

uintptr_t linuxStatPath(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    const uintptr_t user_stat = has_dirfd ? registers.rdx : registers.rsi;
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    Stat stat;
    if (isProcSelfFile(path) || strEq(path, "/proc/self") ||
        strEq(path, "/proc/self/exe")) {
        const bool is_dir = strEq(path, "/proc/self");
        fillStat(stat, (is_dir ? kSIfDir : kSIfReg) | (is_dir ? 0555u : 0444u),
                 pathInode(path), 0);
    } else if (!statForPath(path, stat)) {
        return error(kENOENT);
    }
    if (!copyToUser(user_stat, &stat, sizeof(stat))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxFstat(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    UserProcess* process = proc();
    if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
        return error(kEBADF);
    }
    Stat stat;
    const FdKind kind = process != nullptr ? process->fd_kind[fd] : FdKind::Unknown;
    const char* path = process != nullptr ? process->fd_path[fd] : "";
    if (kind == FdKind::Pipe) {
        fillStat(stat, kSIfFifo | 0600, static_cast<uint64_t>(fd) + 1, 0);
    } else if (kind == FdKind::Stdio || kind == FdKind::Device ||
               (kind == FdKind::Unknown && fd <= 2)) {
        fillStat(stat, kSIfChr | 0666, static_cast<uint64_t>(fd) + 1, 0);
    } else if (path[0] != '\0' && statForPath(path, stat)) {
        // statForPath filled it.
    } else if (kind == FdKind::Directory) {
        fillStat(stat, kSIfDir | 0555, pathInode(path), 0);
    } else {
        // Memory objects and other anonymous files.
        fillStat(stat, kSIfReg | 0600, static_cast<uint64_t>(fd) + 1, 0);
        if (File* file = kernelFdTable().get(static_cast<uint32_t>(fd))) {
            if (MemoryObject* object = memoryObjectFromFile(*file)) {
                stat.size = object->size;
                stat.blocks = (stat.size + 511) / 512;
            }
        }
    }
    if (!copyToUser(registers.rsi, &stat, sizeof(stat))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxAccess(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    const uint32_t mode = static_cast<uint32_t>(has_dirfd ? registers.rdx
                                                           : registers.rsi);
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    VfsStat stat;
    if (!vfsStat(path, stat) && !isProcSelfFile(path)) {
        return error(kENOENT);
    }
    if ((mode & kW_OK) != 0 && (stat.mode & 0200u) == 0 &&
        !startsWith(path, "/tmp")) {
        return error(kEACCES);
    }
    if ((mode & kR_OK) != 0 && (stat.mode & 0400u) == 0) {
        return error(kEACCES);
    }
    if ((mode & kX_OK) != 0 && stat.type != VfsNodeType::Directory &&
        (stat.mode & 0100u) == 0) {
        return error(kEACCES);
    }
    return 0;
}

uintptr_t linuxReadLinkAt(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    const uintptr_t user_buffer = has_dirfd ? registers.rdx : registers.rsi;
    const uint64_t capacity = has_dirfd ? registers.r10 : registers.rdx;
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    UserProcess* process = proc();
    char target[128] {};
    if (strEq(path, "/proc/self/exe")) {
        target[0] = '/';
        copyStr(target + 1, sizeof(target) - 1,
                process != nullptr ? process->name : "init");
    } else if (const int32_t alias = fdAliasTarget(path); alias >= 0 &&
               process != nullptr &&
               alias < static_cast<int32_t>(FileDescriptorTable::max_files) &&
               process->fd_path[alias][0] != '\0') {
        copyStr(target, sizeof(target), process->fd_path[alias]);
    } else {
        VfsStat stat;
        return error(vfsStat(path, stat) ? kEINVAL : kENOENT);
    }
    uint64_t length = strLen(target);
    if (length > capacity) {
        length = capacity;
    }
    if (length > 0 && !copyToUser(user_buffer, target, static_cast<size_t>(length))) {
        return error(kEFAULT);
    }
    return static_cast<uintptr_t>(length);
}

uintptr_t linuxGetDents64(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    UserProcess* process = proc();
    if (process == nullptr || fd < 0 ||
        kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
        return error(kEBADF);
    }
    if (process->fd_kind[fd] != FdKind::Directory) {
        return error(kENOTDIR);
    }
    const char* path = process->fd_path[fd];
    const uint64_t capacity = registers.rdx;
    uint32_t written = 0;
    // Index 0 and 1 are "." and "..", as Linux reports them.
    while (true) {
        const uint32_t index = process->fd_dir_index[fd];
        char name[32] {};
        uint8_t type = 0; // DT_UNKNOWN
        uint64_t ino = 1;
        if (index == 0) {
            copyStr(name, sizeof(name), ".");
            type = 4; // DT_DIR
            ino = pathInode(path);
        } else if (index == 1) {
            copyStr(name, sizeof(name), "..");
            type = 4;
            ino = 1;
        } else {
            VfsDirEntry entry;
            if (!vfsReadDir(path, index - 2, entry)) {
                break;
            }
            copyStr(name, sizeof(name), entry.name);
            type = entry.type == VfsNodeType::Directory ? 4
                   : entry.type == VfsNodeType::Device  ? 2
                                                        : 8; // DT_REG
            ino = pathInode(entry.name);
        }
        const uint32_t name_length = strLen(name);
        const uint32_t record_length =
            (19 + name_length + 1 + 7) & ~7u;
        if (written + record_length > capacity) {
            if (written == 0) {
                return error(kEINVAL);
            }
            break;
        }
        // struct linux_dirent64: ino, off, reclen, type, name[].
        uint8_t record[64] {};
        for (uint32_t i = 0; i < 8; ++i) {
            record[i] = static_cast<uint8_t>(ino >> (i * 8));
            const uint64_t next = index + 1;
            record[8 + i] = static_cast<uint8_t>(next >> (i * 8));
        }
        record[16] = static_cast<uint8_t>(record_length);
        record[17] = static_cast<uint8_t>(record_length >> 8);
        record[18] = type;
        for (uint32_t i = 0; i < name_length; ++i) {
            record[19 + i] = static_cast<uint8_t>(name[i]);
        }
        if (!copyToUser(registers.rsi + written, record, record_length)) {
            return error(kEFAULT);
        }
        written += record_length;
        process->fd_dir_index[fd] = index + 1;
    }
    return written;
}

uintptr_t linuxMkdirAt(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    if (!startsWith(path, "/tmp")) {
        return error(kEACCES);
    }
    return static_cast<uintptr_t>(static_cast<intptr_t>(ramfsMkdir(path)));
}

uintptr_t linuxUnlinkAt(SyscallRegisters& registers, bool has_dirfd) {
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    const uint32_t flags = has_dirfd ? static_cast<uint32_t>(registers.rdx) : 0;
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    VfsStat stat;
    if (!vfsStat(path, stat)) {
        return error(kENOENT);
    }
    if (stat.type == VfsNodeType::Directory && (flags & kAtRemoveDir) == 0 &&
        has_dirfd) {
        return error(kEISDIR);
    }
    if (!startsWith(path, "/tmp")) {
        return error(kEACCES);
    }
    return static_cast<uintptr_t>(static_cast<intptr_t>(ramfsUnlink(path)));
}

uintptr_t linuxRenameAt(SyscallRegisters& registers) {
    // renameat2's flags argument must be zero; the plain rename and
    // renameat forms pass through here with the registers arranged by
    // the dispatcher (rdi/rsi = old dirfd/path, rdx/r10 = new).
    char old_path[128] {};
    char new_path[128] {};
    int64_t resolved = resolvePath(static_cast<int32_t>(registers.rdi),
                                   registers.rsi, old_path, sizeof(old_path));
    if (resolved < 0) {
        return error(-resolved);
    }
    resolved = resolvePath(static_cast<int32_t>(registers.rdx), registers.r10,
                           new_path, sizeof(new_path));
    if (resolved < 0) {
        return error(-resolved);
    }
    if (!startsWith(old_path, "/tmp") || !startsWith(new_path, "/tmp")) {
        return error(kEACCES);
    }
    return static_cast<uintptr_t>(
        static_cast<intptr_t>(ramfsRename(old_path, new_path)));
}

uintptr_t linuxDup(SyscallRegisters& registers, int32_t forced_fd,
                   bool cloexec) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
        return error(kEBADF);
    }
    if (forced_fd >= 0) {
        if (forced_fd >= static_cast<int32_t>(FileDescriptorTable::max_files)) {
            return error(kEBADF);
        }
        if (forced_fd == fd) {
            return static_cast<uintptr_t>(fd);
        }
    }
    File* file = kernelFdTable().duplicate(static_cast<uint32_t>(fd));
    if (file == nullptr) {
        return error(kEBADF);
    }
    const int32_t result = forced_fd >= 0
                               ? kernelFdTable().installAt(
                                     static_cast<uint32_t>(forced_fd), file)
                               : kernelFdTable().install(file);
    if (result < 0) {
        return error(kEMFILE);
    }
    copyFdMeta(fd, result);
    UserProcess* process = proc();
    if (process != nullptr) {
        if (cloexec) {
            process->fd_flags[result] |= kOCloExec;
        } else if (forced_fd >= 0) {
            process->fd_flags[result] &= ~kOCloExec;
        }
    }
    return static_cast<uintptr_t>(result);
}

uintptr_t linuxPipe(SyscallRegisters& registers, bool pipe2) {
    File* read_end = nullptr;
    File* write_end = nullptr;
    if (!createPipe(read_end, write_end)) {
        return error(kEMFILE);
    }
    const int32_t read_fd = kernelFdTable().install(read_end);
    const int32_t write_fd = kernelFdTable().install(write_end);
    if (read_fd < 0 || write_fd < 0) {
        return error(kEMFILE);
    }
    const uint32_t flags = pipe2 ? static_cast<uint32_t>(registers.rsi) : 0;
    recordFd(read_fd, FdKind::Pipe, "", flags);
    recordFd(write_fd, FdKind::Pipe, "", flags);
    const int32_t out[2] {read_fd, write_fd};
    if (!copyToUser(registers.rdi, out, sizeof(out))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxFcntl(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    UserProcess* process = proc();
    if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
        return error(kEBADF);
    }
    switch (registers.rsi) {
    case kFCmdDupFd:
    case kFCmdDupFdCloExec: {
        // F_DUPFD: lowest free descriptor at or above the argument.
        const int32_t minimum = static_cast<int32_t>(registers.rdx);
        File* file = kernelFdTable().duplicate(static_cast<uint32_t>(fd));
        if (file == nullptr) {
            return error(kEBADF);
        }
        for (int32_t candidate = minimum < 0 ? 0 : minimum;
             candidate < static_cast<int32_t>(FileDescriptorTable::max_files);
             ++candidate) {
            if (kernelFdTable().get(static_cast<uint32_t>(candidate)) == nullptr) {
                kernelFdTable().installAt(static_cast<uint32_t>(candidate), file);
                copyFdMeta(fd, candidate);
                if (process != nullptr &&
                    registers.rsi == kFCmdDupFdCloExec) {
                    process->fd_flags[candidate] |= kOCloExec;
                }
                return static_cast<uintptr_t>(candidate);
            }
        }
        return error(kEMFILE);
    }
    case kFCmdGetFd:
        return process != nullptr &&
                       (process->fd_flags[fd] & kOCloExec) != 0
                   ? kFdCloExec
                   : 0;
    case kFCmdSetFd:
        if (process != nullptr) {
            if ((registers.rdx & kFdCloExec) != 0) {
                process->fd_flags[fd] |= kOCloExec;
            } else {
                process->fd_flags[fd] &= ~kOCloExec;
            }
        }
        return 0;
    case kFCmdGetFl:
        return process != nullptr ? process->fd_flags[fd] : 0;
    case kFCmdSetFl:
        if (process != nullptr) {
            // Only the status flags may change; the access mode is
            // fixed at open time.
            const uint32_t changeable = kOAppend | kONonBlock;
            process->fd_flags[fd] =
                (process->fd_flags[fd] & ~changeable) |
                (static_cast<uint32_t>(registers.rdx) & changeable);
        }
        return 0;
    default:
        return error(kEINVAL);
    }
}

uintptr_t linuxIoctl(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
        return error(kEBADF);
    }
    if (registers.rsi == kFionRead) {
        const int32_t available = 0;
        if (!copyToUser(registers.rdx, &available, sizeof(available))) {
            return error(kEFAULT);
        }
        return 0;
    }
    // No terminal device behind the descriptors: TCGETS, TIOCGWINSZ
    // and friends report ENOTTY, which is what isatty() expects for a
    // pipe or file.
    return error(kENOTTY);
}

uintptr_t linuxPoll(SyscallRegisters& registers) {
    const uint64_t count = registers.rsi;
    if (count > 32) {
        return error(kEINVAL);
    }
    const int64_t timeout_ms = static_cast<int64_t>(registers.rdx);
    const uint64_t deadline =
        timeout_ms < 0 ? ~static_cast<uint64_t>(0)
                       : timerTicks() +
                             (static_cast<uint64_t>(timeout_ms) * 120u + 999u) / 1000u;
    while (true) {
        int32_t ready = 0;
        for (uint64_t i = 0; i < count; ++i) {
            PollFd poll_fd;
            if (!copyFromUser(&poll_fd, registers.rdi + i * sizeof(PollFd),
                              sizeof(PollFd))) {
                return error(kEFAULT);
            }
            poll_fd.revents = 0;
            if (poll_fd.fd >= 0) {
                File* file = kernelFdTable().get(static_cast<uint32_t>(poll_fd.fd));
                if (file == nullptr) {
                    poll_fd.revents = kPollNvalFlag;
                } else if (file->ops != nullptr && file->ops->poll != nullptr) {
                    // Native poll bits: 1 = readable, 2 = writable.
                    const uint32_t native = file->ops->poll(*file);
                    if ((native & 1u) != 0) {
                        poll_fd.revents |= kPollInFlag;
                    }
                    if ((native & 2u) != 0) {
                        poll_fd.revents |= kPollOutFlag;
                    }
                } else {
                    poll_fd.revents = static_cast<int16_t>(
                        poll_fd.events & (kPollInFlag | kPollOutFlag));
                }
                poll_fd.revents = static_cast<int16_t>(
                    poll_fd.revents &
                    (poll_fd.events | kPollErrFlag | kPollHupFlag | kPollNvalFlag));
            }
            if (poll_fd.revents != 0) {
                ++ready;
            }
            if (!copyToUser(registers.rdi + i * sizeof(PollFd), &poll_fd,
                            sizeof(PollFd))) {
                return error(kEFAULT);
            }
        }
        if (ready > 0 || timeout_ms == 0 || timerTicks() >= deadline) {
            return static_cast<uintptr_t>(ready);
        }
        sleepMs(10);
    }
}

uintptr_t linuxStatx(SyscallRegisters& registers) {
    // statx(dirfd, path, flags, mask, buffer)
    char path[128] {};
    const uint32_t flags = static_cast<uint32_t>(registers.rdx);
    Stat stat;
    if ((flags & kAtEmptyPath) != 0) {
        // Stat the descriptor itself, like fstat.
        // Fill from the fd metadata directly.
        UserProcess* process = proc();
        const int32_t fd = static_cast<int32_t>(registers.rdi);
        if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
            return error(kEBADF);
        }
        const char* fd_path = process != nullptr ? process->fd_path[fd] : "";
        if (fd_path[0] == '\0' || !statForPath(fd_path, stat)) {
            fillStat(stat, kSIfChr | 0666, static_cast<uint64_t>(fd) + 1, 0);
        }
    } else {
        const int64_t resolved = resolvePath(
            static_cast<int32_t>(registers.rdi), registers.rsi, path, sizeof(path));
        if (resolved < 0) {
            return error(-resolved);
        }
        if (!statForPath(path, stat) && !isProcSelfFile(path)) {
            return error(kENOENT);
        }
        if (isProcSelfFile(path)) {
            fillStat(stat, kSIfReg | 0444, pathInode(path), 0);
        }
    }
    // struct statx is 256 bytes; fill the basic fields by offset.
    uint8_t buffer[256] {};
    auto put32 = [&](uint32_t offset, uint32_t value) {
        for (uint32_t i = 0; i < 4; ++i) {
            buffer[offset + i] = static_cast<uint8_t>(value >> (i * 8));
        }
    };
    auto put64 = [&](uint32_t offset, uint64_t value) {
        for (uint32_t i = 0; i < 8; ++i) {
            buffer[offset + i] = static_cast<uint8_t>(value >> (i * 8));
        }
    };
    put32(0, 0x7FF); // stx_mask = STATX_BASIC_STATS
    put32(4, 4096);  // stx_blksize
    put32(16, static_cast<uint32_t>(stat.nlink));
    put32(20, stat.uid);
    put32(24, stat.gid);
    buffer[28] = static_cast<uint8_t>(stat.mode);
    buffer[29] = static_cast<uint8_t>(stat.mode >> 8);
    put64(32, stat.ino);
    put64(40, static_cast<uint64_t>(stat.size));
    put64(48, static_cast<uint64_t>(stat.blocks));
    // atime/btime/ctime/mtime timestamps at 64/80/96/112.
    put64(64, static_cast<uint64_t>(stat.mtime));
    put64(80, static_cast<uint64_t>(stat.mtime));
    put64(96, static_cast<uint64_t>(stat.mtime));
    put64(112, static_cast<uint64_t>(stat.mtime));
    if (!copyToUser(registers.r8, buffer, sizeof(buffer))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxStatFs(SyscallRegisters& registers, bool by_fd) {
    if (by_fd) {
        const int32_t fd = static_cast<int32_t>(registers.rdi);
        if (fd < 0 || kernelFdTable().get(static_cast<uint32_t>(fd)) == nullptr) {
            return error(kEBADF);
        }
    } else {
        char path[128] {};
        const int64_t resolved =
            resolvePath(kAtFdcwd, registers.rdi, path, sizeof(path));
        if (resolved < 0) {
            return error(-resolved);
        }
        VfsStat stat;
        if (!vfsStat(path, stat)) {
            return error(kENOENT);
        }
    }
    // struct statfs for x86_64 is 120 bytes of mostly long fields.
    uint8_t buffer[120] {};
    auto put64 = [&](uint32_t offset, uint64_t value) {
        for (uint32_t i = 0; i < 8; ++i) {
            buffer[offset + i] = static_cast<uint8_t>(value >> (i * 8));
        }
    };
    put64(0, 0x01021994); // f_type: tmpfs magic
    put64(8, 4096);       // f_bsize
    put64(16, 32768);     // f_blocks
    put64(24, 32768);     // f_bfree
    put64(32, 32768);     // f_bavail
    put64(40, 1024);      // f_files
    put64(48, 1024);      // f_ffree
    put64(56, 1);         // f_fsid
    put64(64, 255);       // f_namelen
    put64(72, 4096);      // f_frsize
    if (!copyToUser(registers.rsi, buffer, sizeof(buffer))) {
        return error(kEFAULT);
    }
    return 0;
}

} // namespace sagami::kernel::linux_impl
