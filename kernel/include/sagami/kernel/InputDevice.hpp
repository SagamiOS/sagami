#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class UserInputEventType : uint32_t {
    Key = 1,
    Pointer = 2,
    // Pointer over the client window: code/value are the absolute
    // position in client-frame coordinates, dx/dy the movement.
    PointerAbs = 3,
};

struct UserInputEvent {
    uint32_t type = 0;
    int32_t code = 0;
    int32_t value = 0;
    int32_t dx = 0;
    int32_t dy = 0;
    uint32_t buttons = 0;
};

File* inputDeviceFile();

} // namespace sagami::kernel
