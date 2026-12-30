#include "sagami/kernel/UserProcess.hpp"

#include "sagami/kernel/Scheduler.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMaxProcesses = 16;
constexpr uintptr_t kDefaultUserStackTop = 0xBFFF0000;

struct ProcessEntry {
    uint32_t pid = 0;
    char name[24] {};
    ProcessState state = ProcessState::Running;
    int32_t exit_code = 0;
    uint32_t memory_kib = 0;
    uint32_t priority = 1;
    UserProcess* process = nullptr;
};

ProcessEntry g_processes[kMaxProcesses];
uint32_t g_process_count = 0;
uint32_t g_next_pid = 1;
UserProcess* g_current_process = nullptr;

void copyName(char* out, uint32_t capacity, const char* name) {
    uint32_t i = 0;
    for (; i + 1 < capacity && name != nullptr && name[i] != '\0'; ++i) {
        out[i] = name[i];
    }
    out[i] = '\0';
}

ProcessEntry* findEntry(uint32_t pid) {
    for (uint32_t i = 0; i < g_process_count; ++i) {
        if (g_processes[i].pid == pid) {
            return &g_processes[i];
        }
    }
    return nullptr;
}

const char* stateName(ProcessState state) {
    switch (state) {
    case ProcessState::Exited:
        return "exited";
    case ProcessState::Killed:
        return "killed";
    case ProcessState::Running:
    default:
        return "running";
    }
}

uint32_t addEntry(UserProcess* process, const char* name, uint32_t memory_kib) {
    if (g_process_count >= kMaxProcesses) {
        return 0;
    }
    ProcessEntry& entry = g_processes[g_process_count++];
    entry = {};
    entry.pid = g_next_pid++;
    copyName(entry.name, sizeof(entry.name), name);
    entry.memory_kib = memory_kib;
    entry.process = process;
    if (process != nullptr) {
        process->pid = entry.pid;
        process->state = ProcessState::Running;
        copyName(process->name, sizeof(process->name), name);
    }
    return entry.pid;
}

void finishEntry(ProcessEntry& entry, ProcessState state, int32_t exit_code) {
    if (entry.state != ProcessState::Running) {
        return;
    }
    entry.state = state;
    entry.exit_code = exit_code;
    if (entry.process != nullptr) {
        entry.process->state = state;
        entry.process->exit_code = exit_code;
        cleanupUserProcess(*entry.process);
        removeTaskForProcess(entry.process);
    }
}

} // namespace

UserProcess* currentProcess() {
    return g_current_process;
}

void setCurrentProcess(UserProcess* process) {
    g_current_process = process;
}

void cleanupUserProcess(UserProcess& process) {
    for (uint32_t i = 0; i < FileDescriptorTable::max_files; ++i) {
        process.fd_table.close(i);
    }
}

bool createUserProcessFromElf(const uint8_t* image, size_t size, UserProcess& process) {
    ElfImage elf;
    if (parseElfImage(image, size, elf) != ElfLoadResult::Ok) {
        return false;
    }

    process = UserProcess{};
    process.entry = elf.entry;
    process.linux_personality = elf.linux_personality;
    process.load_bias = elf.load_bias;
    process.brk_start = elf.brk_start;
    process.brk_current = elf.brk_start;
    process.cwd[0] = '/';
    process.user_stack_top = kDefaultUserStackTop;
    process.segment_count = elf.segment_count;
    for (uint32_t i = 0; i < elf.segment_count; ++i) {
        process.segments[i] = elf.segments[i];
    }
    return true;
}

uint32_t registerProcess(const char* name, uint32_t memory_kib) {
    return addEntry(nullptr, name, memory_kib);
}

uint32_t registerUserProcess(UserProcess& process, const char* name, uint32_t memory_kib) {
    return addEntry(&process, name, memory_kib);
}

uint32_t processCount() {
    return g_process_count;
}

bool processSnapshotAt(uint32_t index, ProcessSnapshot& out) {
    if (index >= g_process_count) {
        return false;
    }
    const ProcessEntry& entry = g_processes[index];
    out = {entry.pid, entry.name, stateName(entry.state), entry.memory_kib, entry.priority};
    return true;
}

bool killProcess(uint32_t pid, int32_t exit_code) {
    ProcessEntry* entry = findEntry(pid);
    if (entry == nullptr || entry->pid == 1 || entry->state != ProcessState::Running) {
        return false;
    }
    finishEntry(*entry, ProcessState::Killed, exit_code);
    return true;
}

void markProcessExited(uint32_t pid, int32_t exit_code) {
    ProcessEntry* entry = findEntry(pid);
    if (entry != nullptr) {
        finishEntry(*entry, ProcessState::Exited, exit_code);
    }
}

bool processExited(uint32_t pid, int32_t* exit_code) {
    for (uint32_t i = 0; i < g_process_count; ++i) {
        if (g_processes[i].pid != pid) {
            continue;
        }
        if (g_processes[i].state == ProcessState::Running) {
            return false;
        }
        if (exit_code != nullptr) {
            *exit_code = g_processes[i].exit_code;
        }
        // Reap: the entry disappears once its exit has been collected.
        for (uint32_t j = i + 1; j < g_process_count; ++j) {
            g_processes[j - 1] = g_processes[j];
        }
        --g_process_count;
        return true;
    }
    return false;
}

} // namespace sagami::kernel
