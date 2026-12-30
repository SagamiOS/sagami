#include "sagami/kernel/Ps2Keyboard.hpp"

#include "sagami/kernel/Ps2Controller.hpp"

namespace sagami::kernel {
namespace {

bool isJapaneseImeKey(uint8_t code) {
    switch (code) {
    case 0x29: // Zenkaku/Hankaku on JP keyboards; grave on US keyboards.
    case 0x70: // Hiragana/Katakana candidates on some PS/2 sets.
    case 0x73: // Ro on JP keyboards.
    case 0x79: // Henkan on JP keyboards.
    case 0x7B: // Muhenkan on JP keyboards.
    case 0x7D: // Yen on JP keyboards.
        return true;
    default:
        return false;
    }
}

} // namespace

bool Ps2Keyboard::initialize(Ps2Controller& controller) {
    controller.writeCommand(0xAE); // enable first port
    controller.flushOutput();

    controller.writeCommand(0x20); // read controller configuration
    uint8_t status = 0;
    if (!controller.tryReadData(status)) {
        return false;
    }
    status |= 0x01; // IRQ1 enable
    status &= static_cast<uint8_t>(~0x10); // first-port clock enable
    // Translation on: the handler decodes scancode set 1, which is
    // what the controller produces by translating set 2. Firmware
    // may leave translation off, which would scramble every key.
    status |= 0x40;
    controller.writeCommand(0x60); // write configuration
    controller.writeData(status);

    controller.flushOutput();
    controller.writeData(0xF4); // enable scanning
    uint8_t ack = 0;
    return controller.tryReadData(ack) && ack == 0xFA;
}

Key Ps2Keyboard::handleByte(uint8_t scancode) {
    if (scancode == 0xF0) {
        release_prefix_ = true;
        return Key::None;
    }

    if (scancode == 0xE0) {
        extended_ = true;
        return Key::None;
    }

    const bool released = (scancode & 0x80) != 0;
    const uint8_t code = scancode & 0x7F;
    const bool was_extended = extended_;
    extended_ = false;

    if (release_prefix_) {
        release_prefix_ = false;
        return Key::None;
    }

    if (isJapaneseImeKey(code)) {
        return Key::None;
    }

    if (!was_extended && code == 0x2A) {
        left_shift_down_ = !released;
        if (!released && caps_lock_down_) {
            uppercase_enabled_ = !uppercase_enabled_;
        }
        return Key::None;
    }
    if (!was_extended && code == 0x36) {
        right_shift_down_ = !released;
        if (!released && caps_lock_down_) {
            uppercase_enabled_ = !uppercase_enabled_;
        }
        return Key::None;
    }
    if (code == 0x1D) {
        control_down_ = !released;
        return Key::None;
    }
    if (code == 0x38) { // left Alt, or right Alt with the E0 prefix
        bool& alt_down = was_extended ? right_alt_down_ : left_alt_down_;
        const bool was_down = left_alt_down_ || right_alt_down_;
        alt_down = !released;
        // Report the press once (typematic repeats stay silent);
        // keys pressed while Alt is held decode normally below.
        return !released && !was_down ? Key::Alt : Key::None;
    }
    if (!was_extended && code == 0x3A) {
        caps_lock_down_ = !released;
        if (!released && (left_shift_down_ || right_shift_down_)) {
            uppercase_enabled_ = !uppercase_enabled_;
        }
        return Key::None;
    }

    if (released) {
        return Key::None;
    }

    if (was_extended) {
        switch (code) {
        case 0x48: return Key::Up;
        case 0x50: return Key::Down;
        case 0x4B: return Key::Left;
        case 0x4D: return Key::Right;
        case 0x47: return Key::Home;
        case 0x4F: return Key::End;
        case 0x49: return Key::PageUp;
        case 0x51: return Key::PageDown;
        case 0x53: return Key::Delete;
        case 0x52: return Key::Insert;
        default: return Key::None;
        }
    }

    const bool shift_down = left_shift_down_ || right_shift_down_;
    switch (code) {
    case 0x01: return Key::Escape;
    case 0x1C: return Key::Return;
    case 0x39: return Key::Space;
    case 0x0E: return Key::Backspace;
    case 0x0F: return Key::Tab;
    case 0x3B: return Key::F1; case 0x3C: return Key::F2; case 0x3D: return Key::F3; case 0x3E: return Key::F4;
    case 0x3F: return Key::F5; case 0x40: return Key::F6; case 0x41: return Key::F7; case 0x42: return Key::F8;
    case 0x43: return Key::F9; case 0x44: return Key::F10; case 0x57: return Key::F11; case 0x58: return Key::F12;
    case 0x1E: return control_down_ ? Key::CtrlA : applyLetterCase(Key::A); case 0x30: return control_down_ ? Key::CtrlB : applyLetterCase(Key::B); case 0x2E: return control_down_ ? Key::CtrlC : applyLetterCase(Key::C); case 0x20: return control_down_ ? Key::CtrlD : applyLetterCase(Key::D);
    case 0x12: return control_down_ ? Key::CtrlE : applyLetterCase(Key::E); case 0x21: return control_down_ ? Key::CtrlF : applyLetterCase(Key::F); case 0x22: return control_down_ ? Key::CtrlG : applyLetterCase(Key::G); case 0x23: return control_down_ ? Key::CtrlH : applyLetterCase(Key::H);
    case 0x17: return control_down_ ? Key::CtrlI : applyLetterCase(Key::I); case 0x24: return control_down_ ? Key::CtrlJ : applyLetterCase(Key::J); case 0x25: return control_down_ ? Key::CtrlK : applyLetterCase(Key::K); case 0x26: return control_down_ ? Key::CtrlL : applyLetterCase(Key::L);
    case 0x32: return control_down_ ? Key::CtrlM : applyLetterCase(Key::M); case 0x31: return control_down_ ? Key::CtrlN : applyLetterCase(Key::N); case 0x18: return control_down_ ? Key::CtrlO : applyLetterCase(Key::O); case 0x19: return control_down_ ? Key::CtrlP : applyLetterCase(Key::P);
    case 0x10: return control_down_ ? Key::CtrlQ : applyLetterCase(Key::Q); case 0x13: return control_down_ ? Key::CtrlR : applyLetterCase(Key::R); case 0x1F: return control_down_ ? Key::CtrlS : applyLetterCase(Key::S); case 0x14: return control_down_ ? Key::CtrlT : applyLetterCase(Key::T);
    case 0x16: return control_down_ ? Key::CtrlU : applyLetterCase(Key::U); case 0x2F: return control_down_ ? Key::CtrlV : applyLetterCase(Key::V); case 0x11: return control_down_ ? Key::CtrlW : applyLetterCase(Key::W); case 0x2D: return control_down_ ? Key::CtrlX : applyLetterCase(Key::X);
    case 0x15: return control_down_ ? Key::CtrlY : applyLetterCase(Key::Y); case 0x2C: return control_down_ ? Key::CtrlZ : applyLetterCase(Key::Z);
    case 0x02: return shift_down ? Key::Exclamation : Key::Num1; case 0x03: return shift_down ? Key::At : Key::Num2;
    case 0x04: return shift_down ? Key::Hash : Key::Num3; case 0x05: return shift_down ? Key::Dollar : Key::Num4;
    case 0x06: return shift_down ? Key::Percent : Key::Num5; case 0x07: return shift_down ? Key::Caret : Key::Num6;
    case 0x08: return shift_down ? Key::Ampersand : Key::Num7; case 0x09: return shift_down ? Key::Star : Key::Num8;
    case 0x0A: return shift_down ? Key::LeftParen : Key::Num9; case 0x0B: return shift_down ? Key::RightParen : Key::Num0;
    case 0x0C: return shift_down ? Key::Underscore : Key::Minus; case 0x0D: return shift_down ? Key::Plus : Key::Equals;
    case 0x1A: return shift_down ? Key::LeftBrace : Key::LeftBracket; case 0x1B: return shift_down ? Key::RightBrace : Key::RightBracket;
    case 0x27: return shift_down ? Key::Colon : Key::Semicolon; case 0x28: return shift_down ? Key::DoubleQuote : Key::Quote;
    case 0x2B: return shift_down ? Key::Pipe : Key::Backslash;
    case 0x35: return shift_down ? Key::Question : Key::Slash; case 0x34: return shift_down ? Key::GreaterThan : Key::Dot; case 0x33: return shift_down ? Key::LessThan : Key::Comma;
    default: return Key::None;
    }
}

Key Ps2Keyboard::applyLetterCase(Key key) const {
    if (!uppercase_enabled_) {
        return key;
    }
    return static_cast<Key>(static_cast<int>(Key::UpperA) + (static_cast<int>(key) - static_cast<int>(Key::A)));
}

} // namespace sagami::kernel
