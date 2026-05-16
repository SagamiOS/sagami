#pragma once

#include <stdint.h>

namespace sagami::kernel {

void remapPic();
void setIrqMask(uint8_t irq, bool masked);

} // namespace sagami::kernel
