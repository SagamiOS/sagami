#include "UsbInternal.hpp"

#include "sagami/kernel/InputQueue.hpp"

// Boot-protocol HID keyboard/mouse. Report-protocol devices (tablets,
// gamepads, composite HID without a boot interface) are not claimed;
// the core logs them as having no driver.

namespace sagami::kernel {
namespace {

Key keyForUsage(uint8_t usage, bool shift, bool caps_lock) {
    if (usage >= 0x04 && usage <= 0x1D) { // a..z
        const bool upper = shift != caps_lock;
        const uint32_t base = upper ? static_cast<uint32_t>(Key::UpperA)
                                    : static_cast<uint32_t>(Key::A);
        return static_cast<Key>(base + (usage - 0x04));
    }
    if (usage >= 0x1E && usage <= 0x27) { // 1..9, 0
        if (!shift) {
            const uint32_t base = static_cast<uint32_t>(Key::Num1);
            return static_cast<Key>(base + (usage - 0x1E));
        }
        constexpr Key kShifted[10] = {
            Key::Exclamation, Key::At, Key::Hash, Key::Dollar, Key::Percent,
            Key::Caret, Key::Ampersand, Key::Star, Key::LeftParen,
            Key::RightParen,
        };
        return kShifted[usage - 0x1E];
    }
    switch (usage) {
    case 0x28: return Key::Return;
    case 0x29: return Key::Escape;
    case 0x2A: return Key::Backspace;
    case 0x2C: return Key::Space;
    case 0x2D: return shift ? Key::Underscore : Key::Minus;
    case 0x2E: return shift ? Key::Plus : Key::Equals;
    case 0x2F: return shift ? Key::LeftBrace : Key::LeftBracket;
    case 0x30: return shift ? Key::RightBrace : Key::RightBracket;
    case 0x31: return shift ? Key::Pipe : Key::Backslash;
    case 0x33: return shift ? Key::Colon : Key::Semicolon;
    case 0x34: return shift ? Key::DoubleQuote : Key::Quote;
    case 0x35: return shift ? Key::Tilde : Key::Grave;
    case 0x36: return shift ? Key::LessThan : Key::Comma;
    case 0x37: return shift ? Key::GreaterThan : Key::Dot;
    case 0x38: return shift ? Key::Question : Key::Slash;
    case 0x4F: return Key::Right;
    case 0x50: return Key::Left;
    case 0x51: return Key::Down;
    case 0x52: return Key::Up;
    default: return Key::None;
    }
}

void decodeKeyboardReport(UsbDevice& device, const uint8_t* report,
                          uint32_t length) {
    if (length < 8) {
        return;
    }
    const uint8_t modifiers = report[0];
    const bool shift = (modifiers & 0x22u) != 0;   // left/right shift
    const bool control = (modifiers & 0x11u) != 0; // left/right control
    for (uint32_t i = 0; i < 6; ++i) {
        const uint8_t usage = report[2 + i];
        if (usage == 0 || usage == 1) { // empty slot / rollover error
            continue;
        }
        bool already_down = false;
        for (uint32_t j = 0; j < 6; ++j) {
            if (device.previous_keys[j] == usage) {
                already_down = true;
            }
        }
        if (already_down) {
            continue;
        }
        if (usage == 0x39) { // caps lock toggles on press
            device.caps_lock = !device.caps_lock;
            continue;
        }
        Key key = Key::None;
        if (control && usage == 0x14) { // q
            key = Key::CtrlQ;
        } else if (control && usage == 0x16) { // s
            key = Key::CtrlS;
        } else if (!control) {
            key = keyForUsage(usage, shift, device.caps_lock);
        }
        if (key != Key::None) {
            InputEvent event {};
            event.type = InputEventType::Key;
            event.key = key;
            inputQueue().push(event);
        }
    }
    for (uint32_t i = 0; i < 6; ++i) {
        device.previous_keys[i] = report[2 + i];
    }
}

void decodeMouseReport(const uint8_t* report, uint32_t length) {
    if (length < 3) {
        return;
    }
    MousePacket packet {};
    packet.left = (report[0] & 0x01u) != 0;
    packet.right = (report[0] & 0x02u) != 0;
    packet.middle = (report[0] & 0x04u) != 0;
    packet.dx = static_cast<int8_t>(report[1]);
    // HID Y grows downwards, matching screen coordinates directly
    // (unlike PS/2, whose Y axis is inverted in Ps2Mouse).
    packet.dy = static_cast<int8_t>(report[2]);
    if (length >= 4) {
        packet.wheel = static_cast<int8_t>(report[3]);
    }
    packet.valid = true;
    InputEvent event {};
    event.type = InputEventType::Mouse;
    event.mouse = packet;
    inputQueue().push(event);
}

} // namespace

bool usbHidClaim(UsbDevice& device) {
    if (device.claim_interface < 0) {
        return false;
    }
    UsbInterface& iface = device.interfaces[device.claim_interface];
    for (uint32_t i = 0; i < iface.endpoint_count; ++i) {
        const UsbEndpoint& endpoint = iface.endpoints[i];
        if ((endpoint.address & 0x80u) != 0 && endpoint.type == 3 &&
            endpoint.max_packet > 0) {
            device.interrupt_ep = endpoint;
            break;
        }
    }
    if (!device.interrupt_ep.present) {
        usbLogDevice(device, "HID device without interrupt-IN endpoint\n");
        return false;
    }
    // Boot protocol and report-on-change idle; a stall here is not
    // fatal because the report format is then the device's default.
    if (!usbControl(device, 0x21, 0x0B, 0, iface.number, nullptr, 0,
                    nullptr)) {
        usbLogDevice(device, "SET_PROTOCOL(boot) not accepted\n");
    }
    if (!usbControl(device, 0x21, 0x0A, 0, iface.number, nullptr, 0,
                    nullptr)) {
        usbLogDevice(device, "SET_IDLE not accepted\n");
    }
    UsbController* controller = usbControllerAt(device.controller);
    if (controller == nullptr ||
        !controller->ops->asyncInStart(*controller, device)) {
        usbLogDevice(device, "could not queue interrupt transfer\n");
        return false;
    }
    device.async_armed = true;
    usbLogDevice(device, device.claim == UsbClaim::HidKeyboard
                             ? "boot keyboard claimed\n"
                             : "boot mouse claimed\n");
    return true;
}

void usbHidDecode(UsbDevice& device, const uint8_t* report, uint32_t length) {
    if (device.claim == UsbClaim::HidKeyboard) {
        decodeKeyboardReport(device, report, length);
    } else if (device.claim == UsbClaim::HidMouse) {
        decodeMouseReport(report, length);
    }
}

} // namespace sagami::kernel
