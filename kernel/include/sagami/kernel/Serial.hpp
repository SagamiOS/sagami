#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeSerial();
void serialWrite(const char* text);
void serialWriteHex(uintptr_t value);

} // namespace sagami::kernel
