#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializePit(uint32_t frequency_hz);
uint64_t timerTicks();
void timerIrqHandler();

} // namespace sagami::kernel
