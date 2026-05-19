#pragma once
#include "sagami/kernel/Interrupt.hpp"
#include <stdint.h>

namespace sagami::kernel {

void initializeScheduler();
uintptr_t schedule(InterruptFrame* frame);

// Temporary way to add a task until we have a proper process manager
void addTask(uintptr_t esp);

} // namespace sagami::kernel
