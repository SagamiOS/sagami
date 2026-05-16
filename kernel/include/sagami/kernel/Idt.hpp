#pragma once

#include <stdint.h>

namespace sagami::kernel {

using IrqHandler = void (*)();

void initializeIdt();
void setIrqHandler(uint8_t irq, IrqHandler handler);

} // namespace sagami::kernel
