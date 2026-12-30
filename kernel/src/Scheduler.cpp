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
        g_current_task = next;
        setCurrentProcess(g_tasks[next].process);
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
