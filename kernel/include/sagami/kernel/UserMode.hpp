#pragma once

#include <stdint.h>

namespace sagami::kernel {

struct UserModeContext {
    uintptr_t entry = 0;
    uintptr_t stack = 0;
};

extern "C" void enterUserMode(const UserModeContext& context);

} // namespace sagami::kernel
