#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeSerial();
void serialWrite(const char* text);
void serialWriteHex(uint32_t value);

} // namespace sagami::kernel
