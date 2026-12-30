#pragma once

#include "sagami/kernel/Interrupt.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct UserProcess;

// Round-robin scheduler over a small task table. Task 0 is the kernel
// desktop loop (process == nullptr); user tasks carry their process so
// the current-process pointer and descriptor table follow the switch.
void initializeScheduler();
bool addTask(uintptr_t frame, UserProcess* process);
void removeTaskForProcess(UserProcess* process);
uintptr_t schedule(InterruptFrame* frame);

} // namespace sagami::kernel
