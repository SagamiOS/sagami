#pragma once

#include <stdint.h>

namespace sagami::kernel {

class Ps2Controller;

struct MousePacket {
    int32_t dx = 0;
    int32_t dy = 0;
    int32_t wheel = 0;
    bool left = false;
    bool right = false;
    bool middle = false;
    bool valid = false;
};

class Ps2Mouse {
public:
    void initialize(Ps2Controller& controller);
    MousePacket handleByte(uint8_t data);

private:
    void writeMouse(Ps2Controller& controller, uint8_t value);

    uint8_t packet_[4] {};
    uint8_t index_ = 0;
    bool has_wheel_ = false;
};

} // namespace sagami::kernel
