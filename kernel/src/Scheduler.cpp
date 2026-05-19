#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {
uintptr_t g_task_esps[2] = {0, 0};
uint32_t g_current_task = 0;
bool g_initialized = false;
bool g_logged_user_switch = false;
}

void initializeScheduler() {
    g_initialized = true;
}

void addTask(uintptr_t esp) {
    g_task_esps[1] = esp;
}

uintptr_t schedule(InterruptFrame* frame) {
    if (!g_initialized) {
        return reinterpret_cast<uintptr_t>(frame);
    }

    // Only switch on timer interrupt (vector 32)
    if (frame->vector != 32) {
        return reinterpret_cast<uintptr_t>(frame);
    }

    // If there's only one task (the kernel task), don't switch
    if (g_task_esps[1] == 0) {
        return reinterpret_cast<uintptr_t>(frame);
    }

    // Save current task
    g_task_esps[g_current_task] = reinterpret_cast<uintptr_t>(frame);

    // Switch task (Round Robin between task 0 and 1)
    g_current_task = (g_current_task + 1) % 2;
    if (g_current_task == 1 && !g_logged_user_switch) {
        g_logged_user_switch = true;
        serialWrite("scheduler: switching to user task\n");
    }

    return g_task_esps[g_current_task];
}

} // namespace sagami::kernel
