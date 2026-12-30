#include "UsbInternal.hpp"

#include "sagami/kernel/InputQueue.hpp"

// HID keyboard/mouse: boot protocol, plus report-protocol pointers
// (tablets and mice without a boot interface) whose report descriptor
// is parsed for button/X/Y/wheel fields. Absolute coordinates are
// converted to relative deltas for the input queue. Report-protocol
// keyboards and gamepads are not claimed.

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
    if (usage >= 0x3A && usage <= 0x45) { // F1..F12
        const uint32_t base = static_cast<uint32_t>(Key::F1);
        return static_cast<Key>(base + (usage - 0x3A));
    }
    switch (usage) {
    case 0x28: return Key::Return;
    case 0x29: return Key::Escape;
    case 0x2A: return Key::Backspace;
    case 0x2B: return Key::Tab;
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
    case 0x49: return Key::Insert;
    case 0x4A: return Key::Home;
    case 0x4B: return Key::PageUp;
    case 0x4C: return Key::Delete;
    case 0x4D: return Key::End;
    case 0x4E: return Key::PageDown;
    case 0x4F: return Key::Right;
    case 0x50: return Key::Left;
    case 0x51: return Key::Down;
    case 0x52: return Key::Up;
    default: return Key::None;
    }
}

// Alt is a modifier bit, not a usage, so its press is reported on
// the 0 -> held transition only. The previous state is kept here,
// indexed by device slot, mirroring previous_keys in UsbDevice.
bool g_alt_down[kUsbMaxDevices] = {};

void decodeKeyboardReport(UsbDevice& device, const uint8_t* report,
                          uint32_t length) {
    if (length < 8) {
        return;
    }
    const uint8_t modifiers = report[0];
    const bool shift = (modifiers & 0x22u) != 0;   // left/right shift
    const bool control = (modifiers & 0x11u) != 0; // left/right control
    const bool alt = (modifiers & 0x44u) != 0;     // left/right alt
    if (device.index >= 0 &&
        device.index < static_cast<int32_t>(kUsbMaxDevices)) {
        if (alt && !g_alt_down[device.index]) {
            InputEvent event {};
            event.type = InputEventType::Key;
            event.key = Key::Alt;
            inputQueue().push(event);
        }
        g_alt_down[device.index] = alt;
    }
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
        } else if (control && usage >= 0x04 && usage <= 0x1D) {
            // a..z except q/s above; CtrlA.. in enum order with
            // q and s omitted (they keep their early ordinals).
            static const Key kCtrlKeys[24] = {
                Key::CtrlA, Key::CtrlB, Key::CtrlC, Key::CtrlD,
                Key::CtrlE, Key::CtrlF, Key::CtrlG, Key::CtrlH,
                Key::CtrlI, Key::CtrlJ, Key::CtrlK, Key::CtrlL,
                Key::CtrlM, Key::CtrlN, Key::CtrlO, Key::CtrlP,
                Key::CtrlR, Key::CtrlT, Key::CtrlU, Key::CtrlV,
                Key::CtrlW, Key::CtrlX, Key::CtrlY, Key::CtrlZ,
            };
            int index = static_cast<int>(usage - 0x04);
            if (index > 16) --index; // skip q
            if (index > 17) --index; // skip s
            key = kCtrlKeys[index];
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

int32_t extractBits(const uint8_t* report, uint32_t length, int32_t offset,
                    uint32_t size, bool sign_extend) {
    if (offset < 0 || size == 0 || size > 32) {
        return 0;
    }
    uint32_t value = 0;
    for (uint32_t i = 0; i < size; ++i) {
        const uint32_t bit = static_cast<uint32_t>(offset) + i;
        if (bit / 8 < length && (report[bit / 8] & (1u << (bit % 8))) != 0) {
            value |= 1u << i;
        }
    }
    if (sign_extend && size < 32 && (value & (1u << (size - 1))) != 0) {
        value |= ~0u << size;
    }
    return static_cast<int32_t>(value);
}

// Minimal HID report-descriptor parser: tracks usage page, report
// size/count and local usages, and records the bit offsets of the
// pointer fields in the first input report. Report IDs are not
// supported (devices using them are rejected by the caller when the
// descriptor declares one before the pointer fields).
bool parseReportDescriptor(UsbDevice& device, const uint8_t* descriptor,
                           uint32_t length) {
    uint32_t usage_page = 0;
    uint32_t report_size = 0;
    uint32_t report_count = 0;
    int32_t logical_max = 0;
    uint32_t usages[16] = {};
    uint32_t usage_count = 0;
    uint32_t bit_offset = 0;
    bool saw_report_id = false;

    uint32_t i = 0;
    while (i < length) {
        const uint8_t prefix = descriptor[i++];
        if (prefix == 0xFE) { // long item
            if (i + 1 >= length) {
                break;
            }
            i += 2 + descriptor[i];
            continue;
        }
        const uint32_t size_code = prefix & 0x03u;
        const uint32_t size = size_code == 3 ? 4 : size_code;
        const uint32_t type = (prefix >> 2) & 0x03u;
        const uint32_t tag = (prefix >> 4) & 0x0Fu;
        if (i + size > length) {
            break;
        }
        uint32_t value = 0;
        for (uint32_t b = 0; b < size; ++b) {
            value |= static_cast<uint32_t>(descriptor[i + b]) << (b * 8);
        }
        int32_t signed_value = static_cast<int32_t>(value);
        if (size == 1 && (value & 0x80u) != 0) {
            signed_value = static_cast<int32_t>(value | 0xFFFFFF00u);
        } else if (size == 2 && (value & 0x8000u) != 0) {
            signed_value = static_cast<int32_t>(value | 0xFFFF0000u);
        }
        i += size;

        if (type == 1) { // global
            switch (tag) {
            case 0: usage_page = value; break;
            case 2: logical_max = signed_value; break;
            case 7: report_size = value; break;
            case 8: saw_report_id = true; break;
            case 9: report_count = value; break;
            default: break;
            }
        } else if (type == 2) { // local
            if (tag == 0 && usage_count < 16) {
                usages[usage_count++] = value;
            } else if (tag == 1) { // usage minimum: expand buttons
                for (uint32_t u = value; u < value + 3 && usage_count < 16;
                     ++u) {
                    usages[usage_count++] = u;
                }
            }
        } else if (type == 0 && tag == 8) { // main: input
            const bool constant = (value & 1u) != 0;
            const bool variable = (value & 2u) != 0;
            const bool absolute = (value & 4u) == 0;
            if (!constant && variable) {
                for (uint32_t field = 0; field < report_count; ++field) {
                    const uint32_t usage =
                        field < usage_count ? usages[field] : 0;
                    const int32_t offset =
                        static_cast<int32_t>(bit_offset + field * report_size);
                    if (usage_page == 1 && usage == 0x30 &&
                        device.hid_x_offset < 0) {
                        device.hid_x_offset = offset;
                        device.hid_x_size = report_size;
                        device.hid_x_logical_max = logical_max;
                        device.hid_absolute = absolute;
                    } else if (usage_page == 1 && usage == 0x31 &&
                               device.hid_y_offset < 0) {
                        device.hid_y_offset = offset;
                        device.hid_y_size = report_size;
                        device.hid_y_logical_max = logical_max;
                    } else if (usage_page == 1 && usage == 0x38 &&
                               device.hid_wheel_offset < 0) {
                        device.hid_wheel_offset = offset;
                        device.hid_wheel_size = report_size;
                    } else if (usage_page == 9 && usage == 1 &&
                               device.hid_button_offset < 0) {
                        device.hid_button_offset = offset;
                    }
                }
            }
            bit_offset += report_size * report_count;
            usage_count = 0;
        } else if (type == 0) { // other main items clear local state
            usage_count = 0;
        }
    }
    return !saw_report_id && device.hid_x_offset >= 0 &&
           device.hid_y_offset >= 0;
}

void decodeReportPointer(UsbDevice& device, const uint8_t* report,
                         uint32_t length) {
    const int32_t x = extractBits(report, length, device.hid_x_offset,
                                  device.hid_x_size, !device.hid_absolute);
    const int32_t y = extractBits(report, length, device.hid_y_offset,
                                  device.hid_y_size, !device.hid_absolute);
    MousePacket packet {};
    if (device.hid_button_offset >= 0) {
        packet.left = extractBits(report, length, device.hid_button_offset,
                                  1, false) != 0;
        packet.right = extractBits(report, length,
                                   device.hid_button_offset + 1, 1,
                                   false) != 0;
        packet.middle = extractBits(report, length,
                                    device.hid_button_offset + 2, 1,
                                    false) != 0;
    }
    if (device.hid_absolute) {
        if (device.hid_previous_valid) {
            // Scale logical units to an approximate 1024x768 screen;
            // the desktop clamps the cursor to the real framebuffer.
            const int32_t range_x =
                device.hid_x_logical_max > 0 ? device.hid_x_logical_max : 32767;
            const int32_t range_y =
                device.hid_y_logical_max > 0 ? device.hid_y_logical_max : 32767;
            packet.dx = static_cast<int16_t>(
                (x - device.hid_previous_x) * 1024 / range_x);
            packet.dy = static_cast<int16_t>(
                (y - device.hid_previous_y) * 768 / range_y);
        }
        device.hid_previous_x = x;
        device.hid_previous_y = y;
        device.hid_previous_valid = true;
    } else {
        packet.dx = static_cast<int16_t>(x);
        packet.dy = static_cast<int16_t>(y);
    }
    if (device.hid_wheel_offset >= 0) {
        packet.wheel = static_cast<int16_t>(extractBits(
            report, length, device.hid_wheel_offset, device.hid_wheel_size,
            true));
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
    if (iface.protocol == 0) {
        // Report-protocol pointer: parse the report descriptor.
        if (iface.hid_report_length == 0 ||
            iface.hid_report_length > kUsbMaxControlData) {
            usbLogDevice(device, "HID report descriptor length unknown\n");
            return false;
        }
        uint8_t descriptor[kUsbMaxControlData] = {};
        uint32_t actual = 0;
        if (!usbControl(device, 0x81, 6, 0x2200, iface.number, descriptor,
                        iface.hid_report_length, &actual) ||
            actual < iface.hid_report_length ||
            !parseReportDescriptor(device, descriptor, actual)) {
            usbLogDevice(device,
                         "HID report descriptor has no pointer fields "
                         "(or uses report IDs), no driver\n");
            return false;
        }
        device.hid_report_protocol = true;
        if (!usbControl(device, 0x21, 0x0B, 1, iface.number, nullptr, 0,
                        nullptr)) {
            usbLogDevice(device, "SET_PROTOCOL(report) not accepted\n");
        }
    } else if (!usbControl(device, 0x21, 0x0B, 0, iface.number, nullptr, 0,
                           nullptr)) {
        // Boot protocol; a stall is not fatal because the report
        // format is then the device's default.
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
                             : device.hid_report_protocol
                                   ? "report-protocol pointer claimed\n"
                                   : "boot mouse claimed\n");
    return true;
}

void usbHidDecode(UsbDevice& device, const uint8_t* report, uint32_t length) {
    if (device.claim == UsbClaim::HidKeyboard) {
        decodeKeyboardReport(device, report, length);
    } else if (device.claim == UsbClaim::HidMouse) {
        if (device.hid_report_protocol) {
            decodeReportPointer(device, report, length);
        } else {
            decodeMouseReport(report, length);
        }
    }
}

} // namespace sagami::kernel
