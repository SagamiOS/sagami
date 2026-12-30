#include "sagami/kernel/Ps2Controller.hpp"

#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kDataPort = 0x60;
constexpr uint16_t kStatusPort = 0x64;
constexpr uint16_t kCommandPort = 0x64;
constexpr uint8_t kStatusOutputFull = 1 << 0;
constexpr uint8_t kStatusInputFull = 1 << 1;
constexpr uint8_t kStatusMouseData = 1 << 5;

}

Ps2Byte Ps2Controller::poll() {
    const uint8_t status = in8(kStatusPort);
    if ((status & kStatusOutputFull) == 0) {
        return {};
    }

    const uint8_t value = in8(kDataPort);
    return {
        .source = (status & kStatusMouseData) != 0 ? Ps2ByteSource::Mouse : Ps2ByteSource::Keyboard,
        .value = value,
    };
}

void Ps2Controller::waitInput() {
    for (uint32_t i = 0; i < 100000; ++i) {
        if ((in8(kStatusPort) & kStatusInputFull) == 0) {
            return;
        }
    }
}

void Ps2Controller::waitOutput() {
    for (uint32_t i = 0; i < 100000; ++i) {
        if ((in8(kStatusPort) & kStatusOutputFull) != 0) {
            return;
        }
    }
}

void Ps2Controller::writeCommand(uint8_t command) {
    waitInput();
    out8(kCommandPort, command);
}

void Ps2Controller::writeData(uint8_t value) {
    waitInput();
    out8(kDataPort, value);
}

uint8_t Ps2Controller::readData() {
    waitOutput();
    return in8(kDataPort);
}

bool Ps2Controller::tryReadData(uint8_t& value) {
    for (uint32_t i = 0; i < 100000; ++i) {
        if ((in8(kStatusPort) & kStatusOutputFull) != 0) {
            value = in8(kDataPort);
            return true;
        }
        ioWait();
    }
    return false;
}

void Ps2Controller::flushOutput() {
    for (uint32_t i = 0; i < 64; ++i) {
        if ((in8(kStatusPort) & kStatusOutputFull) == 0) {
            return;
        }
        (void)in8(kDataPort);
    }
}

} // namespace sagami::kernel
