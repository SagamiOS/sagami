#include "sagami/kernel/Scheduler.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {
uint32_t g_task_esps[2] = {0, 0};
uint32_t g_current_task = 0;
bool g_initialized = false;
}

void initializeScheduler() {
    g_initialized = true;
}

void addTask(uint32_t esp) {
    g_task_esps[1] = esp;
}

uint32_t schedule(InterruptFrame* frame) {
    if (!g_initialized) {
        return reinterpret_cast<uint32_t>(frame);
    }

    // Only switch on timer interrupt (vector 32)
    if (frame->vector != 32) {
        return reinterpret_cast<uint32_t>(frame);
    }

    // If there's only one task (the kernel task), don't switch
    if (g_task_esps[1] == 0) {
        return reinterpret_cast<uint32_t>(frame);
    }

    // Save current task
    g_task_esps[g_current_task] = reinterpret_cast<uint32_t>(frame);

    // Switch task (Round Robin between task 0 and 1)
    g_current_task = (g_current_task + 1) % 2;

    return g_task_esps[g_current_task];
}

} // namespace sagami::kernel
