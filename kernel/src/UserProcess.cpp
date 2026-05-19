#include "sagami/kernel/UserProcess.hpp"

namespace sagami::kernel {

namespace {
uint32_t g_next_pid = 1;
constexpr uint32_t kDefaultUserStackTop = 0xBFFF0000;
UserProcess* g_current_process = nullptr;
constexpr uint32_t kMaxProcessSnapshots = 16;
ProcessSnapshot g_processes[kMaxProcessSnapshots];
int32_t g_process_exit_codes[kMaxProcessSnapshots] {};
uint32_t g_process_count = 0;
}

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

    process = {};
    process.pid = g_next_pid++;
    process.entry = elf.entry;
    process.user_stack_top = kDefaultUserStackTop;
    process.segment_count = elf.segment_count;

    for (uint32_t i = 0; i < elf.segment_count; ++i) {
        process.segments[i] = elf.segments[i];
    }

    return true;
}

uint32_t registerProcess(const char* name, const char* state, uint32_t memory_kib) {
    if (g_process_count >= kMaxProcessSnapshots) {
        return 0;
    }

    const uint32_t pid = g_next_pid++;
    g_processes[g_process_count] = {pid, name, state, memory_kib, 1};
    g_process_exit_codes[g_process_count] = 0;
    ++g_process_count;
    return pid;
}

uint32_t processCount() {
    return g_process_count;
}

bool processSnapshotAt(uint32_t index, ProcessSnapshot& out) {
    if (index >= g_process_count) {
        return false;
    }

    out = g_processes[index];
    return true;
}

bool killProcess(uint32_t pid, int32_t exit_code) {
    for (uint32_t i = 0; i < g_process_count; ++i) {
        if (g_processes[i].pid == pid) {
            if (g_processes[i].pid == 1) {
                return false;
            }
            g_processes[i].state = "killed";
            g_process_exit_codes[i] = exit_code;
            return true;
        }
    }
    return false;
}

bool processExited(uint32_t pid, int32_t* exit_code) {
    for (uint32_t i = 0; i < g_process_count; ++i) {
        if (g_processes[i].pid == pid) {
            const bool exited = g_processes[i].state != nullptr &&
                                (g_processes[i].state[0] == 'k' || g_processes[i].state[0] == 'e');
            if (exited && exit_code != nullptr) {
                *exit_code = g_process_exit_codes[i];
            }
            return exited;
        }
    }
    return false;
}

} // namespace sagami::kernel
