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
    // Bounded read: false when no byte arrives in time. Real
    // hardware may have no keyboard/mouse on a port, and waiting
    // forever (or reading a floating 0xFF as an ACK) must not
    // happen during initialisation.
    bool tryReadData(uint8_t& value);
    // Discard stale output bytes (firmware keystrokes, BAT results)
    // so a following config/ACK read gets the byte it asked for.
    void flushOutput();
};

} // namespace sagami::kernel
