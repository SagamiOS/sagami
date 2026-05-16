#pragma once

#include <stdint.h>

namespace sagami::kernel {

struct UserModeContext {
    uint32_t entry = 0;
    uint32_t stack = 0;
};

extern "C" void enterUserMode(const UserModeContext& context);

} // namespace sagami::kernel
