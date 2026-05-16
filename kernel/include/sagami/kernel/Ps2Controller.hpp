#pragma once

#include <stdint.h>

namespace sagami::kernel {

enum class Ps2ByteSource {
    None,
    Keyboard,
    Mouse,
};

struct Ps2Byte {
    Ps2ByteSource source = Ps2ByteSource::None;
    uint8_t value = 0;
};

class Ps2Controller {
public:
    Ps2Byte poll();

    void waitInput();
    void waitOutput();
    void writeCommand(uint8_t command);
    void writeData(uint8_t value);
    uint8_t readData();
};

} // namespace sagami::kernel
