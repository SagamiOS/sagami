#include "sagami/kernel/Ps2Mouse.hpp"

#include "sagami/kernel/Ps2Controller.hpp"

namespace sagami::kernel {

namespace {

int32_t signExtendMouse(uint8_t value, bool sign) {
    return sign ? static_cast<int32_t>(static_cast<int16_t>(0xFF00 | value)) : value;
}

} // namespace

bool Ps2Mouse::initialize(Ps2Controller& controller) {
    controller.writeCommand(0xA8); // enable second port
    controller.flushOutput();

    controller.writeCommand(0x20); // read controller configuration
    uint8_t status = 0;
    if (!controller.tryReadData(status)) {
        return false;
    }
    status |= 0x02; // IRQ12 enable
    status &= static_cast<uint8_t>(~0x20); // second-port clock enable
    controller.writeCommand(0x60); // write configuration
    controller.writeData(status);

    // Every command below is ACKed (0xFA) by a present mouse. The
    // first missing ACK means no PS/2 mouse (common when the
    // touchpad is I2C and the mouse is USB): stop instead of
    // timing out on each of a dozen commands.
    const auto command = [&controller](uint8_t value) {
        controller.writeCommand(0xD4); // write to second port
        controller.writeData(value);
        uint8_t ack = 0;
        return controller.tryReadData(ack) && ack == 0xFA;
    };

    controller.flushOutput();
    if (!command(0xF6)) { // set defaults
        controller.writeCommand(0xA7); // disable second port again
        return false;
    }
    // IntelliMouse wheel detection: sample-rate sequence 200/100/80,
    // then read the device ID (3/4 = wheel mouse).
    if (!command(0xF3) || !command(200) || !command(0xF3) ||
        !command(100) || !command(0xF3) || !command(80) ||
        !command(0xF2)) {
        return false;
    }
    uint8_t mouse_id = 0;
    if (!controller.tryReadData(mouse_id)) {
        return false;
    }
    has_wheel_ = mouse_id == 3 || mouse_id == 4;

    if (!command(0xE6) || // scaling 1:1
        !command(0xE8) || !command(0x03) || // resolution 8 counts/mm
        !command(0xF3) || !command(200) || // sample rate 200/s
        !command(0xF4)) { // enable data reporting
        return false;
    }
    return true;
}

MousePacket Ps2Mouse::handleByte(uint8_t data) {
    if (index_ == 0 && (data & 0x08) == 0) {
        return {};
    }

    packet_[index_++] = data;
    const uint8_t packet_size = has_wheel_ ? 4 : 3;
    if (index_ < packet_size) {
        return {};
    }

    index_ = 0;
    const uint8_t flags = packet_[0];

    MousePacket packet;
    packet.left = (flags & 0x01) != 0;
    packet.right = (flags & 0x02) != 0;
    packet.middle = (flags & 0x04) != 0;
    packet.dx = signExtendMouse(packet_[1], (flags & 0x10) != 0);
    packet.dy = -signExtendMouse(packet_[2], (flags & 0x20) != 0);
    if (has_wheel_) {
        const int8_t wheel = static_cast<int8_t>(static_cast<uint8_t>(packet_[3] << 4)) >> 4;
        packet.wheel = wheel;
    }
    packet.valid = (flags & 0xC0) == 0;
    return packet;
}


} // namespace sagami::kernel
