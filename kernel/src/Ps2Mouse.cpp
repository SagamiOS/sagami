#include "sagami/kernel/Ps2Mouse.hpp"

#include "sagami/kernel/Ps2Controller.hpp"

namespace sagami::kernel {

namespace {

int32_t signExtendMouse(uint8_t value, bool sign) {
    return sign ? static_cast<int32_t>(static_cast<int16_t>(0xFF00 | value)) : value;
}

} // namespace

void Ps2Mouse::initialize(Ps2Controller& controller) {
    controller.writeCommand(0xA8);

    controller.writeCommand(0x20);
    uint8_t status = controller.readData();
    status |= 0x02;
    status &= static_cast<uint8_t>(~0x20);

    controller.writeCommand(0x60);
    controller.writeData(status);

    writeMouse(controller, 0xF6);
    controller.readData();

    writeMouse(controller, 0xF3);
    controller.readData();
    writeMouse(controller, 200);
    controller.readData();
    writeMouse(controller, 0xF3);
    controller.readData();
    writeMouse(controller, 100);
    controller.readData();
    writeMouse(controller, 0xF3);
    controller.readData();
    writeMouse(controller, 80);
    controller.readData();
    writeMouse(controller, 0xF2);
    controller.readData();
    const uint8_t mouse_id = controller.readData();
    has_wheel_ = mouse_id == 3 || mouse_id == 4;

    writeMouse(controller, 0xE6);
    controller.readData();
    writeMouse(controller, 0xE8);
    controller.readData();
    writeMouse(controller, 0x03);
    controller.readData();
    writeMouse(controller, 0xF3);
    controller.readData();
    writeMouse(controller, 200);
    controller.readData();
    writeMouse(controller, 0xF4);
    controller.readData();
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

void Ps2Mouse::writeMouse(Ps2Controller& controller, uint8_t value) {
    controller.writeCommand(0xD4);
    controller.writeData(value);
}

} // namespace sagami::kernel
