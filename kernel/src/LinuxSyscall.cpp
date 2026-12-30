// Linux x86-64 syscall compatibility layer.
//
// A process whose ELF image was recognised as Linux (see ElfLoader)
// runs with the Linux syscall ABI: number in rax, arguments in
// rdi/rsi/rdx/r10/r8/r9, negative errno returns. Native programs keep
// the original SagamiOS ABI; the two number spaces overlap, so the
// personality is per-process and decided at load time.
//
// Unsupported calls return -ENOSYS. The supported set and the known
// limitations are documented in docs/linux-compatibility.md.
//
// This file and LinuxSyscallFs.cpp are currently included by
// Syscall.cpp because the Makefile source list is maintained
// separately; add both to KERNEL_CXX_SOURCES and drop the includes
// when that list is next edited.

#include "sagami/kernel/LinuxSyscallInternal.hpp"

#include "sagami/kernel/MemoryObject.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

namespace sagami::kernel::linux_impl {

namespace {

uint32_t g_enosys_log_count = 0;

uintptr_t enosys(uint64_t number) {
    if (g_enosys_log_count < 64) {
        ++g_enosys_log_count;
        serialWrite("linux: ENOSYS syscall ");
        serialWriteHex(static_cast<uintptr_t>(number));
        serialWrite("\n");
    }
    return error(kENOSYS);
}

void clearPage(uintptr_t physical) {
    auto* bytes = reinterpret_cast<uint8_t*>(physical);
    for (uint32_t i = 0; i < kPageSize; ++i) {
        bytes[i] = 0;
    }
}

// ---- plain I/O ----------------------------------------------------

uintptr_t linuxRead(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    File* file = fd < 0 ? nullptr
                        : kernelFdTable().get(static_cast<uint32_t>(fd));
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        return error(kEBADF);
    }
    uint64_t remaining = registers.rdx;
    uintptr_t user = registers.rsi;
    int64_t total = 0;
    while (remaining > 0) {
        const uint32_t chunk = remaining > kBounceSize
                                   ? kBounceSize
                                   : static_cast<uint32_t>(remaining);
        if (!isUserRangeMapped(user, chunk, true)) {
            return total > 0 ? static_cast<uintptr_t>(total) : error(kEFAULT);
        }
        const int32_t count = file->ops->read(*file, bounceBuffer(), chunk);
        if (count < 0) {
            return total > 0 ? static_cast<uintptr_t>(total)
                             : static_cast<uintptr_t>(static_cast<intptr_t>(count));
        }
        if (count == 0) {
            break;
        }
        if (!copyToUser(user, bounceBuffer(), static_cast<size_t>(count))) {
            return error(kEFAULT);
        }
        total += count;
        user += static_cast<uintptr_t>(count);
        remaining -= static_cast<uint64_t>(count);
        if (static_cast<uint32_t>(count) < chunk) {
            break;
        }
    }
    return static_cast<uintptr_t>(total);
}

uintptr_t linuxWrite(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    File* file = fd < 0 ? nullptr
                        : kernelFdTable().get(static_cast<uint32_t>(fd));
    if (file == nullptr || file->ops == nullptr || file->ops->write == nullptr) {
        return error(kEBADF);
    }
    uint64_t remaining = registers.rdx;
    uintptr_t user = registers.rsi;
    int64_t total = 0;
    while (remaining > 0) {
        const uint32_t chunk = remaining > kBounceSize
                                   ? kBounceSize
                                   : static_cast<uint32_t>(remaining);
        if (!copyFromUser(bounceBuffer(), user, chunk)) {
            return total > 0 ? static_cast<uintptr_t>(total) : error(kEFAULT);
        }
        const int32_t count = file->ops->write(*file, bounceBuffer(), chunk);
        if (count < 0) {
            return total > 0 ? static_cast<uintptr_t>(total)
                             : static_cast<uintptr_t>(static_cast<intptr_t>(count));
        }
        if (count == 0) {
            break;
        }
        total += count;
        user += static_cast<uintptr_t>(count);
        remaining -= static_cast<uint64_t>(count);
        if (static_cast<uint32_t>(count) < chunk) {
            break;
        }
    }
    return static_cast<uintptr_t>(total);
}

struct IoVec {
    uintptr_t base = 0;
    uint64_t length = 0;
};

uintptr_t linuxReadWriteV(SyscallRegisters& registers, bool is_write) {
    const uint64_t count = registers.rdx;
    if (count > 1024) {
        return error(kEINVAL);
    }
    int64_t total = 0;
    for (uint64_t i = 0; i < count; ++i) {
        IoVec vec;
        if (!copyFromUser(&vec, registers.rsi + i * sizeof(IoVec), sizeof(vec))) {
            return error(kEFAULT);
        }
        if (vec.length == 0) {
            continue;
        }
        SyscallRegisters inner = registers;
        inner.rsi = vec.base;
        inner.rdx = vec.length;
        const uintptr_t result = is_write ? linuxWrite(inner) : linuxRead(inner);
        const int64_t signed_result = static_cast<int64_t>(result);
        if (signed_result < 0) {
            return total > 0 ? static_cast<uintptr_t>(total) : result;
        }
        total += signed_result;
        if (static_cast<uint64_t>(signed_result) < vec.length) {
            break;
        }
    }
    return static_cast<uintptr_t>(total);
}

uintptr_t linuxLseek(SyscallRegisters& registers) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    File* file = fd < 0 ? nullptr
                        : kernelFdTable().get(static_cast<uint32_t>(fd));
    if (file == nullptr) {
        return error(kEBADF);
    }
    if (file->ops == nullptr || file->ops->seek == nullptr) {
        return error(kESPIPE);
    }
    const int64_t offset = static_cast<int64_t>(registers.rsi);
    if (offset > 0x7FFFFFFFll || offset < -0x7FFFFFFFll) {
        return error(kEINVAL);
    }
    const int32_t result = file->ops->seek(
        *file, static_cast<int32_t>(offset), static_cast<uint32_t>(registers.rdx));
    // Directory rewind also resets the getdents64 index.
    UserProcess* process = proc();
    if (result >= 0 && process != nullptr && registers.rdx == 0 && offset == 0 &&
        process->fd_kind[fd] == FdKind::Directory) {
        process->fd_dir_index[fd] = 0;
    }
    return static_cast<uintptr_t>(static_cast<intptr_t>(result));
}

uintptr_t linuxPreadPwrite(SyscallRegisters& registers, bool is_write) {
    const int32_t fd = static_cast<int32_t>(registers.rdi);
    File* file = fd < 0 ? nullptr
                        : kernelFdTable().get(static_cast<uint32_t>(fd));
    if (file == nullptr) {
        return error(kEBADF);
    }
    if (file->ops == nullptr || file->ops->seek == nullptr) {
        return error(kESPIPE);
    }
    const int32_t current = file->ops->seek(*file, 0, 1);
    if (current < 0) {
        return static_cast<uintptr_t>(static_cast<intptr_t>(current));
    }
    const int64_t offset = static_cast<int64_t>(registers.r10);
    if (offset < 0 || offset > 0x7FFFFFFFll) {
        return error(kEINVAL);
    }
    file->ops->seek(*file, static_cast<int32_t>(offset), 0);
    const uintptr_t result = is_write ? linuxWrite(registers)
                                      : linuxRead(registers);
    file->ops->seek(*file, current, 0);
    return result;
}

// ---- memory -------------------------------------------------------

// Unmaps [start, end), freeing the frames of anonymous/heap/file-copy
// pages. Image, stack and shared-object pages are only unmapped:
// their frames belong to the loader or the memory object.
void unmapRange(UserProcess& process, uintptr_t start, uintptr_t end) {
    for (uintptr_t address = start; address < end; address += kPageSize) {
        const uintptr_t physical = userPagePhysical(address);
        if (physical == 0) {
            continue;
        }
        const UserVma* vma = findVma(process, address);
        const bool owned = vma != nullptr &&
                           (vma->kind == VmaKind::Anonymous ||
                            vma->kind == VmaKind::FileCopy ||
                            vma->kind == VmaKind::Heap);
        unmapUserPage(address);
        if (owned) {
            freePage(physical);
        }
    }
    removeVmaRange(process, start, end);
}

bool mapAnonymousPages(uintptr_t start, uintptr_t length, uint32_t prot) {
    const uint64_t flags = protToPageFlags(prot);
    uintptr_t address = start;
    for (; address < start + length; address += kPageSize) {
        const uintptr_t physical = allocatePage();
        if (physical == 0) {
            break;
        }
        clearPage(physical);
        if (!mapUserPage(address, physical, flags)) {
            freePage(physical);
            break;
        }
    }
    if (address != start + length) {
        for (uintptr_t undo = start; undo < address; undo += kPageSize) {
            const uintptr_t physical = userPagePhysical(undo);
            unmapUserPage(undo);
            if (physical != 0) {
                freePage(physical);
            }
        }
        return false;
    }
    return true;
}

uintptr_t linuxMmap(SyscallRegisters& registers) {
    UserProcess* process = proc();
    if (process == nullptr) {
        return error(kENOMEM);
    }
    const uintptr_t hint = registers.rdi;
    const uint64_t length64 = registers.rsi;
    const uint32_t prot = static_cast<uint32_t>(registers.rdx);
    const uint32_t flags = static_cast<uint32_t>(registers.r10);
    const int32_t fd = static_cast<int32_t>(registers.r8);
    const uint64_t offset = registers.r9;
    if (length64 == 0 || length64 > kUserWindowEnd - kUserBase) {
        return error(kEINVAL);
    }
    const uintptr_t length = alignUpPage(static_cast<uintptr_t>(length64));
    const bool fixed = (flags & kMapFixed) != 0;
    const bool anonymous = (flags & kMapAnonymous) != 0;

    uintptr_t start = 0;
    if (fixed) {
        if ((hint & (kPageSize - 1)) != 0 || hint < kUserBase ||
            hint >= kUserLimit || length > kUserLimit - hint) {
            return error(kEINVAL);
        }
        start = hint;
        unmapRange(*process, start, start + length);
    } else if (hint >= kUserBase && hint < kUserWindowEnd &&
               (hint & (kPageSize - 1)) == 0 &&
               hint + length <= kUserWindowEnd &&
               vmaRangeFree(*process, hint, hint + length)) {
        start = hint;
    } else {
        start = alignUpPage(process->mmap_next);
        while (start + length <= kUserWindowEnd &&
               !vmaRangeFree(*process, start, start + length)) {
            start += kPageSize;
        }
        if (start + length > kUserWindowEnd) {
            return error(kENOMEM);
        }
        process->mmap_next = start + length;
    }

    VmaKind kind = VmaKind::Anonymous;
    if (prot == 0) {
        // PROT_NONE reservation: address space only, no pages. A later
        // mprotect materialises zero pages (see linuxMprotect).
        if (!addVma(*process, start, start + length, prot, kind)) {
            return error(kENOMEM);
        }
        return start;
    }

    if (anonymous) {
        if (!mapAnonymousPages(start, length, prot)) {
            return error(kENOMEM);
        }
    } else {
        File* file = fd < 0 ? nullptr
                            : kernelFdTable().get(static_cast<uint32_t>(fd));
        if (file == nullptr) {
            return error(kEBADF);
        }
        if ((offset & (kPageSize - 1)) != 0) {
            return error(kEINVAL);
        }
        MemoryObject* object = memoryObjectFromFile(*file);
        if (object != nullptr) {
            // memfd-style shared mapping of the object's own pages.
            if (offset + length > object->size) {
                return error(kEINVAL);
            }
            kind = VmaKind::SharedObject;
            const uint64_t page_flags = protToPageFlags(prot);
            for (uintptr_t done = 0; done < length; done += kPageSize) {
                const uint32_t page_index =
                    static_cast<uint32_t>((offset + done) / kPageSize);
                if (!mapUserPage(start + done, object->pages[page_index],
                                 page_flags)) {
                    return error(kENOMEM);
                }
            }
        } else {
            if ((flags & kMapShared) != 0) {
                // Write-back to a regular file is not implemented;
                // say so instead of silently diverging.
                return error(kENODEV);
            }
            if (file->ops == nullptr || file->ops->read == nullptr) {
                return error(kENODEV);
            }
            kind = VmaKind::FileCopy;
            if (!mapAnonymousPages(start, length, prot | kProtWrite)) {
                return error(kENOMEM);
            }
            // Fill from the file, then drop write permission again if
            // the caller did not ask for it.
            int32_t saved_offset = -1;
            if (file->ops->seek != nullptr) {
                saved_offset = file->ops->seek(*file, 0, 1);
                file->ops->seek(*file, static_cast<int32_t>(offset), 0);
            }
            uintptr_t done = 0;
            while (done < length) {
                const uint32_t chunk = length - done > kBounceSize
                                           ? kBounceSize
                                           : static_cast<uint32_t>(length - done);
                const int32_t count =
                    file->ops->read(*file, bounceBuffer(), chunk);
                if (count <= 0) {
                    break;
                }
                const uintptr_t physical = userPagePhysical(start + done);
                auto* destination = reinterpret_cast<uint8_t*>(physical) +
                                    ((start + done) & (kPageSize - 1));
                for (int32_t i = 0; i < count; ++i) {
                    destination[i] = static_cast<uint8_t>(bounceBuffer()[i]);
                }
                done += static_cast<uintptr_t>(count);
            }
            if (saved_offset >= 0) {
                file->ops->seek(*file, saved_offset, 0);
            }
            if ((prot & kProtWrite) == 0) {
                for (uintptr_t address = start; address < start + length;
                     address += kPageSize) {
                    setUserPageFlags(address, protToPageFlags(prot));
                }
            }
        }
    }

    if (!addVma(*process, start, start + length, prot, kind)) {
        return error(kENOMEM);
    }
    return start;
}

uintptr_t linuxMunmap(SyscallRegisters& registers) {
    UserProcess* process = proc();
    const uintptr_t start = registers.rdi;
    if (process == nullptr || (start & (kPageSize - 1)) != 0 ||
        registers.rsi == 0 || start < kUserBase || start >= kUserLimit) {
        return error(kEINVAL);
    }
    const uintptr_t length = alignUpPage(static_cast<uintptr_t>(registers.rsi));
    if (length > kUserLimit - start) {
        return error(kEINVAL);
    }
    unmapRange(*process, start, start + length);
    return 0;
}

uintptr_t linuxMprotect(SyscallRegisters& registers) {
    UserProcess* process = proc();
    const uintptr_t start = registers.rdi;
    const uint32_t prot = static_cast<uint32_t>(registers.rdx);
    if (process == nullptr || (start & (kPageSize - 1)) != 0 ||
        registers.rsi == 0 || start < kUserBase || start >= kUserLimit) {
        return error(kEINVAL);
    }
    const uintptr_t length = alignUpPage(static_cast<uintptr_t>(registers.rsi));
    if (length > kUserLimit - start) {
        return error(kEINVAL);
    }
    for (uintptr_t address = start; address < start + length;
         address += kPageSize) {
        UserVma* vma = findVma(*process, address);
        if (vma == nullptr) {
            return error(kENOMEM);
        }
        if (userPagePhysical(address) == 0) {
            // Materialise a PROT_NONE reservation on first use.
            if (prot == 0) {
                continue;
            }
            const uintptr_t physical = allocatePage();
            if (physical == 0) {
                return error(kENOMEM);
            }
            clearPage(physical);
            if (!mapUserPage(address, physical, protToPageFlags(prot))) {
                freePage(physical);
                return error(kENOMEM);
            }
        } else if (!setUserPageFlags(address, protToPageFlags(prot))) {
            return error(kENOMEM);
        }
    }
    // Record the new protection, splitting VMAs at the range edges.
    const uintptr_t end = start + length;
    for (auto& vma : process->vmas) {
        if (!vma.used || end <= vma.start || start >= vma.end) {
            continue;
        }
        if (start > vma.start && end < vma.end) {
            const uintptr_t tail_start = end;
            const uintptr_t tail_end = vma.end;
            const uint32_t old_prot = vma.prot;
            const VmaKind kind = vma.kind;
            vma.end = start;
            addVma(*process, tail_start, tail_end, old_prot, kind);
            addVma(*process, start, end, prot, kind);
            break;
        }
        if (start > vma.start) {
            const VmaKind kind = vma.kind;
            const uintptr_t vma_end = vma.end;
            vma.end = start;
            addVma(*process, start, vma_end, prot, kind);
        } else if (end < vma.end) {
            const VmaKind kind = vma.kind;
            const uintptr_t vma_start = vma.start;
            vma.start = end;
            addVma(*process, vma_start, end, prot, kind);
        } else {
            vma.prot = prot;
        }
    }
    return 0;
}

uintptr_t linuxBrk(SyscallRegisters& registers) {
    UserProcess* process = proc();
    if (process == nullptr) {
        return error(kENOMEM);
    }
    const uintptr_t requested = registers.rdi;
    if (requested == 0) {
        return process->brk_current;
    }
    if (requested < process->brk_start || requested > kUserWindowEnd) {
        return process->brk_current;
    }
    const uintptr_t old_top = alignUpPage(process->brk_current);
    const uintptr_t new_top = alignUpPage(requested);
    if (new_top > old_top) {
        // The heap must not run into an mmap reservation.
        for (const auto& vma : process->vmas) {
            if (vma.used && vma.kind != VmaKind::Heap &&
                old_top < vma.end && vma.start < new_top) {
                return process->brk_current;
            }
        }
        if (!mapAnonymousPages(old_top, new_top - old_top,
                               kProtRead | kProtWrite)) {
            return process->brk_current;
        }
        addVma(*process, old_top, new_top, kProtRead | kProtWrite,
               VmaKind::Heap);
    } else if (new_top < old_top) {
        unmapRange(*process, new_top, old_top);
    }
    process->brk_current = requested;
    return process->brk_current;
}

// ---- process / misc ------------------------------------------------

uintptr_t linuxExit(SyscallRegisters& registers, bool group) {
    UserProcess* process = proc();
    const int32_t code = static_cast<int32_t>(registers.rdi);
    serialWrite(group ? "linux: exit_group code=" : "linux: exit code=");
    serialWriteHex(static_cast<uintptr_t>(static_cast<uint32_t>(code)));
    serialWrite("\n");
    if (process != nullptr) {
        if (process->clear_child_tid != 0 &&
            isUserRangeMapped(process->clear_child_tid, sizeof(uint32_t), true)) {
            const uint32_t zero = 0;
            copyToUser(process->clear_child_tid, &zero, sizeof(zero));
        }
        // Marks the entry exited, closes descriptors and removes the
        // task; the scheduler resumes the kernel task.
        markProcessExited(process->pid, code);
    }
    return 0;
}

uintptr_t linuxUname(SyscallRegisters& registers) {
    UtsName name;
    // The compatibility layer reports itself as Linux so that
    // userland feature checks behave; the release string carries the
    // SagamiOS name so the origin stays visible.
    copyStr(name.sysname, sizeof(name.sysname), "Linux");
    copyStr(name.nodename, sizeof(name.nodename), "sagamios");
    copyStr(name.release, sizeof(name.release), "5.15.0-sagamios");
    copyStr(name.version, sizeof(name.version), "#1 SMP SagamiOS");
    copyStr(name.machine, sizeof(name.machine), "x86_64");
    copyStr(name.domainname, sizeof(name.domainname), "(none)");
    if (!copyToUser(registers.rdi, &name, sizeof(name))) {
        return error(kEFAULT);
    }
    return 0;
}

uint64_t monotonicNs() {
    return timerTicks() * 1000000000ull / 120u;
}

uintptr_t linuxClockGetTime(SyscallRegisters& registers) {
    Timespec value;
    if (registers.rdi == 0) { // CLOCK_REALTIME
        value.sec = epochSeconds();
        value.nsec = static_cast<int64_t>(monotonicNs() % 1000000000ull);
    } else { // CLOCK_MONOTONIC and friends
        const uint64_t ns = monotonicNs();
        value.sec = static_cast<int64_t>(ns / 1000000000ull);
        value.nsec = static_cast<int64_t>(ns % 1000000000ull);
    }
    if (!copyToUser(registers.rsi, &value, sizeof(value))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxNanoSleep(SyscallRegisters& registers, bool clock_form) {
    Timespec request;
    const uintptr_t user_request = clock_form ? registers.rdx : registers.rdi;
    const uintptr_t user_remaining = clock_form ? registers.r10 : registers.rsi;
    if (!copyFromUser(&request, user_request, sizeof(request))) {
        return error(kEFAULT);
    }
    if (request.sec < 0 || request.nsec < 0 || request.nsec >= 1000000000) {
        return error(kEINVAL);
    }
    const uint64_t milliseconds =
        static_cast<uint64_t>(request.sec) * 1000u +
        static_cast<uint64_t>(request.nsec) / 1000000u;
    sleepMs(milliseconds);
    if (user_remaining != 0) {
        const Timespec zero;
        copyToUser(user_remaining, &zero, sizeof(zero));
    }
    return 0;
}

uintptr_t linuxGetRandom(SyscallRegisters& registers) {
    uint64_t remaining = registers.rsi;
    uintptr_t user = registers.rdi;
    int64_t total = 0;
    static uint64_t state = 0;
    if (state == 0) {
        state = monotonicNs() ^ (static_cast<uint64_t>(epochSeconds()) << 21) ^
                0x9E3779B97F4A7C15ull;
    }
    while (remaining > 0) {
        const uint32_t chunk = remaining > kBounceSize
                                   ? kBounceSize
                                   : static_cast<uint32_t>(remaining);
        for (uint32_t i = 0; i < chunk; ++i) {
            state ^= state << 13;
            state ^= state >> 7;
            state ^= state << 17;
            bounceBuffer()[i] = static_cast<char>(state >> 32);
        }
        if (!copyToUser(user, bounceBuffer(), chunk)) {
            return total > 0 ? static_cast<uintptr_t>(total) : error(kEFAULT);
        }
        total += chunk;
        user += chunk;
        remaining -= chunk;
    }
    return static_cast<uintptr_t>(total);
}

uintptr_t linuxArchPrctl(SyscallRegisters& registers) {
    UserProcess* process = proc();
    if (process == nullptr) {
        return error(kEINVAL);
    }
    switch (registers.rdi) {
    case kArchSetFs: {
        const uintptr_t value = registers.rsi;
        if (value != 0 && (value < kUserBase || value >= kUserLimit)) {
            return error(kEPERM);
        }
        process->fs_base = value;
        asm volatile("wrmsr" : : "c"(0xC0000100u),
                     "a"(static_cast<uint32_t>(value)),
                     "d"(static_cast<uint32_t>(value >> 32)));
        return 0;
    }
    case kArchGetFs:
        if (!copyToUser(registers.rsi, &process->fs_base,
                        sizeof(process->fs_base))) {
            return error(kEFAULT);
        }
        return 0;
    case kArchGetGs: {
        // The kernel per-CPU block lives in KERNEL_GS_BASE while in
        // the kernel and is not user-visible; the user GS base is
        // per-process state (0 unless set).
        const uint64_t value = process->gs_base;
        if (!copyToUser(registers.rsi, &value, sizeof(value))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case kArchSetGs: {
        const uintptr_t value = registers.rsi;
        if (value != 0 && (value < kUserBase || value >= kUserLimit)) {
            return error(kEPERM);
        }
        process->gs_base = value;
        asm volatile("wrmsr" : : "c"(0xC0000102u),
                     "a"(static_cast<uint32_t>(value)),
                     "d"(static_cast<uint32_t>(value >> 32)));
        return 0;
    }
    default:
        return error(kEINVAL);
    }
}

uintptr_t linuxRtSigAction(SyscallRegisters& registers) {
    UserProcess* process = proc();
    const uint64_t signal = registers.rdi;
    if (process == nullptr || signal == 0 || signal >= 64 ||
        registers.r10 != sizeof(uint64_t)) {
        return error(kEINVAL);
    }
    if (signal == 9 || signal == 19) { // SIGKILL / SIGSTOP
        return error(kEINVAL);
    }
    if (registers.rdx != 0) {
        SigAction old;
        old.handler = process->signal_handlers[signal];
        old.flags = process->signal_flags[signal];
        if (!copyToUser(registers.rdx, &old, sizeof(old))) {
            return error(kEFAULT);
        }
    }
    if (registers.rsi != 0) {
        SigAction action;
        if (!copyFromUser(&action, registers.rsi, sizeof(action))) {
            return error(kEFAULT);
        }
        // Handlers are recorded but never invoked: there is no signal
        // delivery yet (see the compatibility document).
        process->signal_handlers[signal] = action.handler;
        process->signal_flags[signal] = action.flags;
    }
    return 0;
}

uintptr_t linuxRtSigProcMask(SyscallRegisters& registers) {
    UserProcess* process = proc();
    if (process == nullptr || registers.r10 != sizeof(uint64_t)) {
        return error(kEINVAL);
    }
    if (registers.rdx != 0 &&
        !copyToUser(registers.rdx, &process->signal_mask,
                    sizeof(process->signal_mask))) {
        return error(kEFAULT);
    }
    if (registers.rsi != 0) {
        uint64_t value = 0;
        if (!copyFromUser(&value, registers.rsi, sizeof(value))) {
            return error(kEFAULT);
        }
        // SIGKILL/SIGSTOP cannot be blocked.
        value &= ~((1ull << 8) | (1ull << 18));
        switch (registers.rdi) {
        case 0: // SIG_BLOCK
            process->signal_mask |= value;
            break;
        case 1: // SIG_UNBLOCK
            process->signal_mask &= ~value;
            break;
        case 2: // SIG_SETMASK
            process->signal_mask = value;
            break;
        default:
            return error(kEINVAL);
        }
    }
    return 0;
}

uintptr_t linuxKill(SyscallRegisters& registers) {
    UserProcess* process = proc();
    const int32_t pid = static_cast<int32_t>(registers.rdi);
    const uint64_t signal = registers.rsi;
    if (signal >= 64) {
        return error(kEINVAL);
    }
    if (process != nullptr &&
        (pid == static_cast<int32_t>(process->pid) || pid == 0)) {
        if (signal == 0) {
            return 0;
        }
        const uint64_t handler = process->signal_handlers[signal];
        const bool blocked =
            (process->signal_mask & (1ull << (signal - 1))) != 0;
        if (handler == 1 || blocked) { // SIG_IGN or blocked: no delivery
            return 0;
        }
        if (handler != 0) {
            // A handler is installed but delivery is not implemented.
            return 0;
        }
        // Default action for the fatal signals; the rest are ignored
        // or stop the process, neither of which exists here yet.
        switch (signal) {
        case 1: case 2: case 3: case 4: case 6: case 7: case 8:
        case 9: case 11: case 13: case 14: case 15:
            registers.rdi = 128 + signal;
            return linuxExit(registers, true);
        default:
            return 0;
        }
    }
    if (signal == 0) {
        ProcessSnapshot snapshot;
        for (uint32_t i = 0; i < processCount(); ++i) {
            if (processSnapshotAt(i, snapshot) &&
                snapshot.pid == static_cast<uint32_t>(pid)) {
                return 0;
            }
        }
        return error(kESRCH);
    }
    return killProcess(static_cast<uint32_t>(pid),
                       -static_cast<int32_t>(signal))
               ? 0
               : error(kESRCH);
}

uintptr_t linuxPrlimit64(SyscallRegisters& registers) {
    // prlimit64(pid, resource, new, old); only self is supported and
    // new limits are accepted but not enforced beyond the fixed
    // tables they describe.
    if (registers.rdx != 0) {
        Rlimit ignored;
        if (!copyFromUser(&ignored, registers.rdx, sizeof(ignored))) {
            return error(kEFAULT);
        }
    }
    if (registers.r10 != 0) {
        Rlimit limit;
        switch (registers.rsi) {
        case 3: // RLIMIT_STACK: the mapped user stack
            limit = {256u * 1024u, 256u * 1024u};
            break;
        case 7: // RLIMIT_NOFILE: the descriptor table size
            limit = {FileDescriptorTable::max_files,
                     FileDescriptorTable::max_files};
            break;
        case 6: // RLIMIT_NPROC
            limit = {16, 16};
            break;
        default:
            limit = {kRlimInfinity, kRlimInfinity};
            break;
        }
        if (!copyToUser(registers.r10, &limit, sizeof(limit))) {
            return error(kEFAULT);
        }
    }
    return 0;
}

uintptr_t linuxGetRlimit(SyscallRegisters& registers) {
    // getrlimit(resource, rlim) shares the prlimit64 reporting.
    SyscallRegisters inner = registers;
    inner.rsi = registers.rdi;
    inner.rdx = 0;
    inner.r10 = registers.rsi;
    return linuxPrlimit64(inner);
}

uintptr_t linuxSysInfo(SyscallRegisters& registers) {
    uint8_t buffer[112] {};
    auto put64 = [&](uint32_t offset, uint64_t value) {
        for (uint32_t i = 0; i < 8; ++i) {
            buffer[offset + i] = static_cast<uint8_t>(value >> (i * 8));
        }
    };
    put64(0, timerTicks() / 120u);                       // uptime
    put64(32, static_cast<uint64_t>(physicalMemoryTotalFrames()) * kPageSize);
    put64(40, static_cast<uint64_t>(physicalMemoryFreeFrames()) * kPageSize);
    buffer[80] = static_cast<uint8_t>(processCount());   // procs
    put64(88, 1);                                        // mem_unit
    if (!copyToUser(registers.rdi, buffer, sizeof(buffer))) {
        return error(kEFAULT);
    }
    return 0;
}

uintptr_t linuxFutex(SyscallRegisters& registers) {
    const uint32_t operation =
        static_cast<uint32_t>(registers.rsi) & ~kFutexPrivateFlag;
    if (operation == kFutexWake) {
        return 0; // no other thread can be waiting
    }
    if (operation == kFutexWait) {
        uint32_t value = 0;
        if (!copyFromUser(&value, registers.rdi, sizeof(value))) {
            return error(kEFAULT);
        }
        if (value != static_cast<uint32_t>(registers.rdx)) {
            return error(kEAGAIN);
        }
        // Single-threaded: nobody can wake this wait, so report a
        // timeout instead of deadlocking the process.
        return error(kETIMEDOUT);
    }
    return enosys(202);
}

uintptr_t linuxMemfdCreate(SyscallRegisters& registers) {
    (void)registers; // name and flags are accepted and ignored
    File* file = createMemoryObjectFile(0);
    if (file == nullptr) {
        return error(kENOMEM);
    }
    const int32_t fd = kernelFdTable().install(file);
    if (fd < 0) {
        return error(kEMFILE);
    }
    recordFd(fd, FdKind::File, "", 0);
    return static_cast<uintptr_t>(fd);
}

uintptr_t linuxTruncate(SyscallRegisters& registers, bool by_fd) {
    const int64_t length = static_cast<int64_t>(by_fd ? registers.rsi
                                                      : registers.rsi);
    if (length < 0) {
        return error(kEINVAL);
    }
    if (by_fd) {
        const int32_t fd = static_cast<int32_t>(registers.rdi);
        File* file = fd < 0 ? nullptr
                            : kernelFdTable().get(static_cast<uint32_t>(fd));
        if (file == nullptr) {
            return error(kEBADF);
        }
        if (file->ops == nullptr || file->ops->truncate == nullptr) {
            return error(kEINVAL);
        }
        return static_cast<uintptr_t>(static_cast<intptr_t>(
            file->ops->truncate(*file, static_cast<uint32_t>(length))));
    }
    char path[128] {};
    const int64_t resolved =
        resolvePath(kAtFdcwd, registers.rdi, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    File* file = vfsOpen(path, kOWrOnly);
    if (file == nullptr) {
        VfsStat stat;
        return error(vfsStat(path, stat) ? kEACCES : kENOENT);
    }
    int32_t result = -static_cast<int32_t>(kEINVAL);
    if (file->ops != nullptr && file->ops->truncate != nullptr) {
        result = file->ops->truncate(*file, static_cast<uint32_t>(length));
    }
    if (file->ops != nullptr && file->ops->close != nullptr) {
        file->ops->close(*file);
    }
    return static_cast<uintptr_t>(static_cast<intptr_t>(result));
}

uintptr_t linuxChdir(SyscallRegisters& registers) {
    UserProcess* process = proc();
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
    if (stat.type != VfsNodeType::Directory) {
        return error(kENOTDIR);
    }
    if (process != nullptr) {
        copyStr(process->cwd, sizeof(process->cwd), path);
    }
    return 0;
}

uintptr_t linuxGetCwd(SyscallRegisters& registers) {
    UserProcess* process = proc();
    const char* cwd = process != nullptr ? process->cwd : "/";
    const uint32_t length = strLen(cwd) + 1;
    if (registers.rsi < length) {
        return error(34); // ERANGE
    }
    if (!copyToUser(registers.rdi, cwd, length)) {
        return error(kEFAULT);
    }
    return registers.rdi;
}

uintptr_t linuxPathExistsOp(SyscallRegisters& registers, bool has_dirfd) {
    // chmod/chown/utimensat family: succeed when the path exists.
    // Permissions and timestamps are not stored by the VFS yet.
    const int32_t dirfd = has_dirfd ? static_cast<int32_t>(registers.rdi)
                                    : kAtFdcwd;
    const uintptr_t user_path = has_dirfd ? registers.rsi : registers.rdi;
    char path[128] {};
    const int64_t resolved = resolvePath(dirfd, user_path, path, sizeof(path));
    if (resolved < 0) {
        return error(-resolved);
    }
    VfsStat stat;
    return vfsStat(path, stat) ? 0 : error(kENOENT);
}

} // namespace

} // namespace sagami::kernel::linux_impl

namespace sagami::kernel {

uintptr_t dispatchLinuxSyscall(SyscallRegisters& registers) {
    using namespace linux_impl;
    UserProcess* process = proc();
    const uint64_t number = registers.rax;
    const uint32_t pid = process != nullptr ? process->pid : 1;

    switch (number) {
    case 0: return linuxRead(registers);                    // read
    case 1: return linuxWrite(registers);                   // write
    case 2: return linuxOpenAt(registers, false);           // open
    case 3: return linuxClose(registers);                   // close
    case 4:                                                 // stat
    case 6: return linuxStatPath(registers, false);         // lstat
    case 5: return linuxFstat(registers);                   // fstat
    case 7: return linuxPoll(registers);                    // poll
    case 8: return linuxLseek(registers);                   // lseek
    case 9: return linuxMmap(registers);                    // mmap
    case 10: return linuxMprotect(registers);               // mprotect
    case 11: return linuxMunmap(registers);                 // munmap
    case 12: return linuxBrk(registers);                    // brk
    case 13: return linuxRtSigAction(registers);            // rt_sigaction
    case 14: return linuxRtSigProcMask(registers);          // rt_sigprocmask
    case 15: return enosys(number);                         // rt_sigreturn
    case 16: return linuxIoctl(registers);                  // ioctl
    case 17: return linuxPreadPwrite(registers, false);     // pread64
    case 18: return linuxPreadPwrite(registers, true);      // pwrite64
    case 19: return linuxReadWriteV(registers, false);      // readv
    case 20: return linuxReadWriteV(registers, true);       // writev
    case 21: return linuxAccess(registers, false);          // access
    case 22: return linuxPipe(registers, false);            // pipe
    case 24: {                                              // sched_yield
        const uint64_t start = timerTicks();
        asm volatile("sti");
        while (timerTicks() == start) {
            asm volatile("hlt");
        }
        asm volatile("cli");
        return 0;
    }
    case 26: return 0;                                      // msync
    case 28: return 0;                                      // madvise
    case 32: return linuxDup(registers, -1, false);         // dup
    case 33: return linuxDup(registers,
                             static_cast<int32_t>(registers.rsi), false); // dup2
    case 35: return linuxNanoSleep(registers, false);       // nanosleep
    case 39: return pid;                                    // getpid
    case 57:                                                // fork
    case 58:                                                // vfork
    case 59: return enosys(number);                         // execve
    case 60: return linuxExit(registers, false);            // exit
    case 61: return error(kECHILD);                         // wait4
    case 62: return linuxKill(registers);                   // kill
    case 63: return linuxUname(registers);                  // uname
    case 72: return linuxFcntl(registers);                  // fcntl
    case 73: return 0;                                      // flock
    case 74:                                                // fsync
    case 75: return 0;                                      // fdatasync
    case 76: return linuxTruncate(registers, false);        // truncate
    case 77: return linuxTruncate(registers, true);         // ftruncate
    case 79: return linuxGetCwd(registers);                 // getcwd
    case 80: return linuxChdir(registers);                  // chdir
    case 82: {                                              // rename
        SyscallRegisters inner = registers;
        inner.rdi = static_cast<uintptr_t>(static_cast<int64_t>(kAtFdcwd));
        inner.rsi = registers.rdi;
        inner.rdx = static_cast<uintptr_t>(static_cast<int64_t>(kAtFdcwd));
        inner.r10 = registers.rsi;
        return linuxRenameAt(inner);
    }
    case 83: return linuxMkdirAt(registers, false);         // mkdir
    case 84: {                                              // rmdir
        SyscallRegisters inner = registers;
        inner.rdx = kAtRemoveDir;
        return linuxUnlinkAt(inner, false);
    }
    case 85: {                                              // creat
        SyscallRegisters inner = registers;
        inner.rsi = kOCreat | kOTrunc | kOWrOnly;
        return linuxOpenAt(inner, false);
    }
    case 87: return linuxUnlinkAt(registers, false);        // unlink
    case 89: return linuxReadLinkAt(registers, false);      // readlink
    case 90:                                                // chmod
    case 92:                                                // chown
    case 94:                                                // lchown
    case 132:                                               // utime
    case 235: return linuxPathExistsOp(registers, false);   // utimes
    case 91:                                                // fchmod
    case 93: return kernelFdTable().get(
                        static_cast<uint32_t>(registers.rdi)) != nullptr
                        ? 0
                        : error(kEBADF);                    // fchown
    case 95: {                                              // umask
        if (process == nullptr) {
            return 0022;
        }
        const uint32_t previous = process->umask_value;
        process->umask_value =
            static_cast<uint32_t>(registers.rdi) & 0777u;
        return previous;
    }
    case 96: {                                              // gettimeofday
        Timeval value;
        value.sec = epochSeconds();
        value.usec = static_cast<int64_t>(monotonicNs() / 1000u % 1000000u);
        if (!copyToUser(registers.rdi, &value, sizeof(value))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case 97: return linuxGetRlimit(registers);              // getrlimit
    case 99: return linuxSysInfo(registers);                // sysinfo
    case 100: {                                             // times
        const int64_t zeros[4] {};
        if (registers.rdi != 0 &&
            !copyToUser(registers.rdi, zeros, sizeof(zeros))) {
            return error(kEFAULT);
        }
        return static_cast<uintptr_t>(timerTicks() * 100u / 120u);
    }
    case 102:                                               // getuid
    case 104:                                               // getgid
    case 107:                                               // geteuid
    case 108: return 0;                                     // getegid
    case 105:                                               // setuid
    case 106:                                               // setgid
    case 113:                                               // setreuid
    case 114:                                               // setregid
    case 117:                                               // setresuid
    case 119: return registers.rdi == 0 || registers.rdi == ~0ull
                        ? 0
                        : error(kEPERM);                    // setresgid
    case 109: return 0;                                     // setpgid
    case 110: return 1;                                     // getppid
    case 111: return pid;                                   // getpgrp
    case 112: return pid;                                   // setsid
    case 115: {                                             // getgroups
        if (registers.rdi == 0) {
            return 1;
        }
        const uint32_t group = 0;
        if (!copyToUser(registers.rsi, &group, sizeof(group))) {
            return error(kEFAULT);
        }
        return 1;
    }
    case 116: return 0;                                     // setgroups
    case 118:                                               // getresuid
    case 120: {                                             // getresgid
        const uint32_t zero = 0;
        if (!copyToUser(registers.rdi, &zero, sizeof(zero)) ||
            !copyToUser(registers.rsi, &zero, sizeof(zero)) ||
            !copyToUser(registers.rdx, &zero, sizeof(zero))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case 121: return pid;                                   // getpgid
    case 124: return pid;                                   // getsid
    case 131: {                                             // sigaltstack
        if (registers.rsi != 0) {
            uint8_t stack[24] {};
            stack[8] = 2; // ss_flags = SS_DISABLE
            if (!copyToUser(registers.rsi, stack, sizeof(stack))) {
                return error(kEFAULT);
            }
        }
        return 0;
    }
    case 135: return registers.rdi == ~0ull ? 0 : 0;        // personality
    case 137: return linuxStatFs(registers, false);         // statfs
    case 138: return linuxStatFs(registers, true);          // fstatfs
    case 140:                                               // sched_getparam
    case 143: {                                             // sched_get_priority_max/min
        if (number == 140) {
            const int32_t priority = 0;
            if (!copyToUser(registers.rsi, &priority, sizeof(priority))) {
                return error(kEFAULT);
            }
            return 0;
        }
        return 0;
    }
    case 144: return 0;                                     // sched_getscheduler
    case 149: return 0;                                     // mlock
    case 150: return 0;                                     // munlock
    case 151: return 0;                                     // mlockall
    case 152: return 0;                                     // munlockall
    case 157: {                                             // prctl
        if (registers.rdi == kPrSetName) {
            return 0;
        }
        if (registers.rdi == kPrGetName) {
            char name[16] {};
            copyStr(name, sizeof(name),
                    process != nullptr ? process->name : "init");
            if (!copyToUser(registers.rsi, name, sizeof(name))) {
                return error(kEFAULT);
            }
            return 0;
        }
        return error(kEINVAL);
    }
    case 158: return linuxArchPrctl(registers);             // arch_prctl
    case 160: return 0;                                     // setrlimit
    case 162: return 0;                                     // sync
    case 186: return pid;                                   // gettid
    case 201: return static_cast<uintptr_t>(epochSeconds()); // time
    case 202: return linuxFutex(registers);                 // futex
    case 203: return 0;                                     // sched_setaffinity
    case 204: {                                             // sched_getaffinity
        if (registers.rsi < sizeof(uint64_t)) {
            return error(kEINVAL);
        }
        const uint64_t mask = 1; // CPU 0 only
        if (!copyToUser(registers.rdx, &mask, sizeof(mask))) {
            return error(kEFAULT);
        }
        return sizeof(mask);
    }
    case 217: return linuxGetDents64(registers);            // getdents64
    case 218: {                                             // set_tid_address
        if (process != nullptr) {
            process->clear_child_tid = registers.rdi;
        }
        return pid;
    }
    case 221: return 0;                                     // fadvise64
    case 228: return linuxClockGetTime(registers);          // clock_gettime
    case 229: {                                             // clock_getres
        const Timespec resolution {0, 1000000000ll / 120};
        if (!copyToUser(registers.rsi, &resolution, sizeof(resolution))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case 230: return linuxNanoSleep(registers, true);       // clock_nanosleep
    case 231: return linuxExit(registers, true);            // exit_group
    case 234: {                                             // tgkill
        SyscallRegisters inner = registers;
        inner.rdi = registers.rsi;
        inner.rsi = registers.rdx;
        return linuxKill(inner);
    }
    case 200: {                                             // tkill
        SyscallRegisters inner = registers;
        inner.rsi = registers.rsi;
        inner.rdi = pid;
        return linuxKill(inner);
    }
    case 257: return linuxOpenAt(registers, true);          // openat
    case 258: return linuxMkdirAt(registers, true);         // mkdirat
    case 260:                                               // fchownat
    case 261:                                               // futimesat
    case 268:                                               // fchmodat
    case 280: return linuxPathExistsOp(registers, true);    // utimensat
    case 262: return linuxStatPath(registers, true);        // newfstatat
    case 263: return linuxUnlinkAt(registers, true);        // unlinkat
    case 264: return linuxRenameAt(registers);              // renameat
    case 267: return linuxReadLinkAt(registers, true);      // readlinkat
    case 269: return linuxAccess(registers, true);          // faccessat
    case 273: {                                             // set_robust_list
        if (process != nullptr) {
            process->robust_list = registers.rdi;
        }
        return 0;
    }
    case 274: {                                             // get_robust_list
        const uintptr_t head = process != nullptr ? process->robust_list : 0;
        const uint64_t length = 24;
        if (!copyToUser(registers.rsi, &head, sizeof(head)) ||
            !copyToUser(registers.rdx, &length, sizeof(length))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case 292: return linuxDup(registers,
                              static_cast<int32_t>(registers.rsi),
                              (registers.rdx & kOCloExec) != 0); // dup3
    case 293: return linuxPipe(registers, true);            // pipe2
    case 302: return linuxPrlimit64(registers);             // prlimit64
    case 306: return 0;                                     // syncfs
    case 309: {                                             // getcpu
        const uint32_t zero = 0;
        if (registers.rdi != 0 &&
            !copyToUser(registers.rdi, &zero, sizeof(zero))) {
            return error(kEFAULT);
        }
        if (registers.rsi != 0 &&
            !copyToUser(registers.rsi, &zero, sizeof(zero))) {
            return error(kEFAULT);
        }
        return 0;
    }
    case 316: {                                             // renameat2
        if (registers.r8 != 0) {
            return error(kEINVAL);
        }
        return linuxRenameAt(registers);
    }
    case 318: return linuxGetRandom(registers);             // getrandom
    case 319: return linuxMemfdCreate(registers);           // memfd_create
    case 324: return 0;                                     // membarrier
    case 332: return linuxStatx(registers);                 // statx
    case 334: return enosys(number);                         // rseq
    case 435: return enosys(number);                         // clone3
    default:
        return enosys(number);
    }
}

} // namespace sagami::kernel
