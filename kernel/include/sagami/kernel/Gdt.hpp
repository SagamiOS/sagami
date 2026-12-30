#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeGdt();
uintptr_t kernelStackTop();

} // namespace sagami::kernel
