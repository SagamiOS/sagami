#include "sagami/kernel/Scheduler.hpp"

#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/UserProcess.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMaxTasks = 8;

struct Task {
    uintptr_t frame = 0;
    UserProcess* process = nullptr;
    bool active = false;
};

Task g_tasks[kMaxTasks];
uint32_t g_task_count = 0;
uint32_t g_current_task = 0;
bool g_initialized = false;
bool g_logged_user_switch = false;

// FS base is per-process state (Linux TLS via arch_prctl). The kernel
// itself never uses FS, so it runs with a base of 0; a user task's
// base is saved on switch-out and restored on switch-in.
constexpr uint32_t kMsrFsBase = 0xC0000100;

uintptr_t readFsBase() {
    uint32_t low = 0;
    uint32_t high = 0;
    asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(kMsrFsBase));
    return (static_cast<uintptr_t>(high) << 32) | low;
}

void writeFsBase(uintptr_t value) {
    asm volatile("wrmsr" : : "c"(kMsrFsBase),
                 "a"(static_cast<uint32_t>(value)),
                 "d"(static_cast<uint32_t>(value >> 32)));
}

// User GS base (Win32 TEB) is per-process state too. The scheduler
// runs with kernel GS active, so the incoming task's user GS goes
// into KERNEL_GS_BASE and swapgs installs it on ring-3 resume.
void writeUserGsBase(uintptr_t value) {
    asm volatile("wrmsr" : : "c"(0xC0000102u),
                 "a"(static_cast<uint32_t>(value)),
                 "d"(static_cast<uint32_t>(value >> 32)));
}

} // namespace

void initializeScheduler() {
    g_tasks[0] = {0, nullptr, true}; // kernel desktop loop
    g_task_count = 1;
    g_current_task = 0;
    g_initialized = true;
}

bool addTask(uintptr_t frame, UserProcess* process) {
    if (g_task_count >= kMaxTasks) {
        return false;
    }
    g_tasks[g_task_count++] = {frame, process, true};
    return true;
}

void removeTaskForProcess(UserProcess* process) {
    if (process == nullptr) {
        return;
    }
    for (uint32_t i = 1; i < g_task_count; ++i) {
        if (g_tasks[i].process == process) {
            g_tasks[i].active = false;
            g_tasks[i].frame = 0;
        }
    }
}

uintptr_t schedule(InterruptFrame* frame) {
    if (!g_initialized) {
        return reinterpret_cast<uintptr_t>(frame);
    }

    const bool current_active = g_tasks[g_current_task].active;
    // Switch on the timer tick, or immediately when the current task
    // has exited or been killed during this interrupt/syscall.
    if (frame->vector != 32 && current_active) {
        return reinterpret_cast<uintptr_t>(frame);
    }
    if (current_active) {
        g_tasks[g_current_task].frame = reinterpret_cast<uintptr_t>(frame);
    }

    for (uint32_t step = 1; step <= g_task_count; ++step) {
        const uint32_t next = (g_current_task + step) % g_task_count;
        if (!g_tasks[next].active || g_tasks[next].frame == 0) {
            continue;
        }
        if (next == g_current_task && current_active) {
            return reinterpret_cast<uintptr_t>(frame);
        }
        if (UserProcess* outgoing = g_tasks[g_current_task].process) {
            outgoing->fs_base = readFsBase();
        }
        g_current_task = next;
        setCurrentProcess(g_tasks[next].process);
        writeFsBase(g_tasks[next].process != nullptr
                        ? g_tasks[next].process->fs_base
                        : 0);
        writeUserGsBase(g_tasks[next].process != nullptr
                            ? g_tasks[next].process->gs_base
                            : 0);
        if (g_tasks[next].process != nullptr && !g_logged_user_switch) {
            g_logged_user_switch = true;
            serialWrite("scheduler: switching to user task\n");
        }
        return g_tasks[next].frame;
    }

    // No runnable task with a saved frame: stay on the current frame
    // rather than jumping to a stale one.
    return reinterpret_cast<uintptr_t>(frame);
}

} // namespace sagami::kernel
