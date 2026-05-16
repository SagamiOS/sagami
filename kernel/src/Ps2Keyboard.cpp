#include "sagami/kernel/Ps2Keyboard.hpp"

#include "sagami/kernel/Ps2Controller.hpp"

namespace sagami::kernel {

void Ps2Keyboard::initialize(Ps2Controller& controller) {
    controller.writeCommand(0xAE);

    controller.writeCommand(0x20);
    uint8_t status = controller.readData();
    status |= 0x01;
    status &= static_cast<uint8_t>(~0x10);
    controller.writeCommand(0x60);
    controller.writeData(status);

    controller.writeData(0xF4);
    controller.readData();
}

Key Ps2Keyboard::handleByte(uint8_t scancode) {
    if (scancode == 0xE0) {
        extended_ = true;
        return Key::None;
    }

    const bool released = (scancode & 0x80) != 0;
    const uint8_t code = scancode & 0x7F;
    const bool was_extended = extended_;
    extended_ = false;

    if (released) {
        return Key::None;
    }

    if (was_extended) {
        switch (code) {
        case 0x48: return Key::Up;
        case 0x50: return Key::Down;
        case 0x4B: return Key::Left;
        case 0x4D: return Key::Right;
        default: return Key::None;
        }
    }

    switch (code) {
    case 0x01: return Key::Escape;
    case 0x1C: return Key::Return;
    case 0x39: return Key::Space;
    case 0x0E: return Key::Backspace;
    case 0x1E: return Key::A; case 0x30: return Key::B; case 0x2E: return Key::C; case 0x20: return Key::D;
    case 0x12: return Key::E; case 0x21: return Key::F; case 0x22: return Key::G; case 0x23: return Key::H;
    case 0x17: return Key::I; case 0x24: return Key::J; case 0x25: return Key::K; case 0x26: return Key::L;
    case 0x32: return Key::M; case 0x31: return Key::N; case 0x18: return Key::O; case 0x19: return Key::P;
    case 0x10: return Key::Q; case 0x13: return Key::R; case 0x1F: return Key::S; case 0x14: return Key::T;
    case 0x16: return Key::U; case 0x2F: return Key::V; case 0x11: return Key::W; case 0x2D: return Key::X;
    case 0x15: return Key::Y; case 0x2C: return Key::Z;
    case 0x02: return Key::Num1; case 0x03: return Key::Num2; case 0x04: return Key::Num3; case 0x05: return Key::Num4;
    case 0x06: return Key::Num5; case 0x07: return Key::Num6; case 0x08: return Key::Num7; case 0x09: return Key::Num8;
    case 0x0A: return Key::Num9; case 0x0B: return Key::Num0;
    case 0x35: return Key::Slash; case 0x34: return Key::Dot; case 0x33: return Key::Comma;
    default: return Key::None;
    }
}

} // namespace sagami::kernel
