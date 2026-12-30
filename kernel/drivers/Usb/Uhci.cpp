#include "sagami/kernel/Uhci.hpp"

#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

// UHCI host controller driver (Intel UHCI Design Guide, USB 1.1).
//
// The schedule is deliberately simple: every frame-list entry points at
// one control queue head, which chains to one interrupt queue head per
// claimed HID device. All transfers are polled; the controller's
// interrupt enables stay off. DMA structures live in frames from
// allocateFrames(), which are identity mapped, so a frame's physical
// address is also its kernel virtual address.

namespace sagami::kernel {
namespace {

// I/O register offsets.
constexpr uint16_t kRegCmd = 0x00;
constexpr uint16_t kRegSts = 0x02;
constexpr uint16_t kRegIntr = 0x04;
constexpr uint16_t kRegFrnum = 0x06;
constexpr uint16_t kRegFlbaseadd = 0x08;
constexpr uint16_t kRegSofmod = 0x0C;
constexpr uint16_t kRegPortscBase = 0x10;

// USBCMD bits.
constexpr uint16_t kCmdRun = 1u << 0;
constexpr uint16_t kCmdHostReset = 1u << 1;
constexpr uint16_t kCmdGlobalReset = 1u << 2;
constexpr uint16_t kCmdConfigureFlag = 1u << 6;
constexpr uint16_t kCmdMaxPacket = 1u << 7; // 64-byte bulk packets

// USBSTS bits (all read/write-clear).
constexpr uint16_t kStsUsbInterrupt = 1u << 0;
constexpr uint16_t kStsUsbError = 1u << 1;
constexpr uint16_t kStsResumeDetect = 1u << 2;
constexpr uint16_t kStsHostSystemError = 1u << 3;
constexpr uint16_t kStsHostControllerProcessError = 1u << 4;
constexpr uint16_t kStsHalted = 1u << 5;
constexpr uint16_t kStsAll = 0x003F;

// PORTSC bits. Connect-status-change and port-enable-change are
// read/write-clear: they must be written as 0 unless clearing them.
constexpr uint16_t kPortConnectStatus = 1u << 0;
constexpr uint16_t kPortConnectChange = 1u << 1;
constexpr uint16_t kPortEnable = 1u << 2;
constexpr uint16_t kPortEnableChange = 1u << 3;
constexpr uint16_t kPortLowSpeed = 1u << 8;
constexpr uint16_t kPortReset = 1u << 9;

// Frame-list / queue-head / transfer-descriptor link pointer bits.
constexpr uint32_t kLinkTerminate = 1u << 0;
constexpr uint32_t kLinkQueueHead = 1u << 1;
constexpr uint32_t kLinkDepthFirst = 1u << 2;

// TD control/status dword.
constexpr uint32_t kTdActualLengthMask = 0x7FFu;
constexpr uint32_t kTdBitstuffError = 1u << 17;
constexpr uint32_t kTdCrcTimeoutError = 1u << 18;
constexpr uint32_t kTdNak = 1u << 19;
constexpr uint32_t kTdBabbleError = 1u << 20;
constexpr uint32_t kTdDataBufferError = 1u << 21;
constexpr uint32_t kTdStalled = 1u << 22;
constexpr uint32_t kTdActive = 1u << 23;
constexpr uint32_t kTdLowSpeed = 1u << 26;
constexpr uint32_t kTdErrorCountShift = 27; // 2 bits, 3 = retry limit
constexpr uint32_t kTdErrorMask = kTdBitstuffError | kTdCrcTimeoutError |
                                  kTdBabbleError | kTdDataBufferError |
                                  kTdStalled;

// TD token dword PIDs.
constexpr uint32_t kPidIn = 0x69;
constexpr uint32_t kPidOut = 0xE1;
constexpr uint32_t kPidSetup = 0x2D;

constexpr uint32_t kPortCount = 2; // UHCI root hub ports
constexpr uint32_t kMaxControlData = 512;
constexpr uint32_t kMaxControlTds = 72; // setup + 512/8 data + status
constexpr uint32_t kReportBufferSize = 64;

// DMA layout inside the allocated frames.
constexpr uint32_t kPoolControlQh = 0x000;
constexpr uint32_t kPoolInterruptQh = 0x010; // one 16-byte slot per port
constexpr uint32_t kPoolControlTds = 0x040;
constexpr uint32_t kPoolInterruptTds = kPoolControlTds + kMaxControlTds * 16;
constexpr uint32_t kBufferSetup = 0x000;
constexpr uint32_t kBufferData = 0x010;
constexpr uint32_t kBufferReports = kBufferData + kMaxControlData;

struct Device {
    UhciDeviceInfo info {};
    uint8_t endpoint0_max_packet = 8;
    uint8_t interface_number = 0;
    uint8_t interrupt_endpoint = 0;
    uint16_t interrupt_max_packet = 0;
    bool interrupt_claimed = false;
    bool interrupt_toggle = false;
    uint8_t previous_keys[6] = {};
    bool caps_lock = false;
};

bool g_initialized = false;
bool g_running = false;
uint16_t g_io_base = 0;
uintptr_t g_frame_list = 0; // physical == virtual (identity map)
uintptr_t g_pool = 0;
uintptr_t g_buffers = 0;
Device g_devices[kPortCount] {};
uint8_t g_next_address = 1;
uint32_t g_other_controllers = 0;

void logHex(uint32_t value, uint32_t digits) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    char text[9] = {};
    for (uint32_t i = 0; i < digits && i < 8; ++i) {
        text[i] = kDigits[(value >> ((digits - 1 - i) * 4)) & 0xFu];
    }
    serialWrite(text);
}

// Approximate delays: one port-0x80 write is about a microsecond on real
// hardware. There is no calibrated timer available this early (the PIT
// IRQ is not running yet), so timeouts below are iteration counts.
void delayUs(uint32_t microseconds) {
    for (uint32_t i = 0; i < microseconds; ++i) {
        ioWait();
    }
}

void delayMs(uint32_t milliseconds) {
    delayUs(milliseconds * 1000);
}

void barrier() {
    asm volatile("" ::: "memory");
}

uint16_t readReg16(uint16_t offset) {
    return in16(static_cast<uint16_t>(g_io_base + offset));
}

void writeReg16(uint16_t offset, uint16_t value) {
    out16(static_cast<uint16_t>(g_io_base + offset), value);
}

uint16_t readPort(uint32_t port) {
    return readReg16(static_cast<uint16_t>(kRegPortscBase + port * 2));
}

// Writes PORTSC without accidentally clearing the change bits.
void writePort(uint32_t port, uint16_t value) {
    value = static_cast<uint16_t>(value & ~(kPortConnectChange | kPortEnableChange));
    writeReg16(static_cast<uint16_t>(kRegPortscBase + port * 2), value);
}

void clearPortChanges(uint32_t port) {
    const uint16_t status = readPort(port);
    writeReg16(static_cast<uint16_t>(kRegPortscBase + port * 2),
               static_cast<uint16_t>(status | kPortConnectChange | kPortEnableChange));
}

volatile uint32_t* controlQh() {
    return reinterpret_cast<volatile uint32_t*>(g_pool + kPoolControlQh);
}

volatile uint32_t* interruptQh(uint32_t port) {
    return reinterpret_cast<volatile uint32_t*>(g_pool + kPoolInterruptQh + port * 16);
}

volatile uint32_t* controlTd(uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(g_pool + kPoolControlTds + index * 16);
}

volatile uint32_t* interruptTd(uint32_t port) {
    return reinterpret_cast<volatile uint32_t*>(g_pool + kPoolInterruptTds + port * 16);
}

uint32_t physicalOf(const volatile uint32_t* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

void buildTd(volatile uint32_t* td, uint32_t link, uint8_t address, uint8_t endpoint,
             bool low_speed, uint32_t pid, bool toggle, uint32_t length,
             uintptr_t buffer) {
    // MaxLen is length-1; 0x7FF encodes a zero-length packet.
    const uint32_t max_length = length == 0 ? 0x7FFu : length - 1;
    td[0] = link;
    td[3] = static_cast<uint32_t>(buffer);
    td[2] = pid | (static_cast<uint32_t>(address & 0x7Fu) << 8) |
            (static_cast<uint32_t>(endpoint & 0xFu) << 15) |
            (toggle ? (1u << 19) : 0u) | (max_length << 21);
    barrier();
    td[1] = kTdActive | (low_speed ? kTdLowSpeed : 0u) |
            (3u << kTdErrorCountShift) | kTdActualLengthMask;
}

// Rebuilds control QH -> interrupt QHs -> terminate. Interrupt QHs of
// ports without a claimed HID device are left out of the schedule.
void rebuildSchedule() {
    volatile uint32_t* previous = controlQh();
    for (uint32_t port = 0; port < kPortCount; ++port) {
        if (!g_devices[port].interrupt_claimed) {
            continue;
        }
        previous[0] = physicalOf(interruptQh(port)) | kLinkQueueHead;
        previous = interruptQh(port);
    }
    previous[0] = kLinkTerminate;
    barrier();
}

// One synchronous control transfer on endpoint 0. Requests must ask for
// exactly the number of bytes the device will return: without the
// short-packet-detect bit a short data stage would leave IN TDs queued
// against a device that already expects the status stage.
bool controlTransfer(uint8_t address, bool low_speed, uint8_t max_packet,
                     const uint8_t setup[8], uint8_t* data, uint32_t length,
                     bool data_in, uint32_t* actual_length) {
    if (length > kMaxControlData || max_packet == 0) {
        return false;
    }
    uint8_t* setup_buffer = reinterpret_cast<uint8_t*>(g_buffers + kBufferSetup);
    uint8_t* data_buffer = reinterpret_cast<uint8_t*>(g_buffers + kBufferData);
    memcpy(setup_buffer, setup, 8);
    if (!data_in && data != nullptr && length > 0) {
        memcpy(data_buffer, data, length);
    }

    uint32_t td_count = 0;
    buildTd(controlTd(td_count), 0, address, 0, low_speed, kPidSetup, false, 8,
            reinterpret_cast<uintptr_t>(setup_buffer));
    ++td_count;
    bool toggle = true;
    uint32_t offset = 0;
    while (offset < length) {
        uint32_t chunk = length - offset;
        if (chunk > max_packet) {
            chunk = max_packet;
        }
        buildTd(controlTd(td_count), 0, address, 0, low_speed,
                data_in ? kPidIn : kPidOut, toggle, chunk,
                reinterpret_cast<uintptr_t>(data_buffer + offset));
        ++td_count;
        toggle = !toggle;
        offset += chunk;
    }
    // Status stage runs opposite to the data stage (IN when there is no
    // data stage or the data stage was OUT), always with DATA1 toggle.
    buildTd(controlTd(td_count), 0, address, 0, low_speed,
            data_in && length > 0 ? kPidOut : kPidIn, true, 0, 0);
    ++td_count;

    for (uint32_t i = 0; i < td_count; ++i) {
        controlTd(i)[0] = i + 1 < td_count
                              ? physicalOf(controlTd(i + 1)) | kLinkDepthFirst
                              : kLinkTerminate;
    }
    barrier();
    controlQh()[1] = physicalOf(controlTd(0));

    bool completed = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((controlTd(td_count - 1)[1] & kTdActive) == 0) {
            completed = true;
            break;
        }
        ioWait();
    }

    // Detach before touching the TDs again, and give the controller a
    // frame to drop any reference it still holds after a timeout.
    controlQh()[1] = kLinkTerminate;
    barrier();
    if (!completed) {
        delayMs(2);
        serialWrite("uhci: control transfer timed out\n");
        return false;
    }

    uint32_t transferred = 0;
    for (uint32_t i = 0; i < td_count; ++i) {
        const uint32_t status = controlTd(i)[1];
        if ((status & kTdActive) != 0 || (status & kTdErrorMask) != 0) {
            serialWrite("uhci: control transfer failed status=");
            logHex(status, 8);
            serialWrite("\n");
            return false;
        }
        if (i > 0 && i + 1 < td_count) {
            const uint32_t actual = status & kTdActualLengthMask;
            transferred += actual == kTdActualLengthMask ? 0 : actual + 1;
        }
    }
    if (data_in && data != nullptr && transferred > 0) {
        memcpy(data, data_buffer, transferred <= length ? transferred : length);
    }
    if (actual_length != nullptr) {
        *actual_length = transferred;
    }
    return true;
}

bool standardRequest(uint8_t address, bool low_speed, uint8_t max_packet,
                     uint8_t request_type, uint8_t request, uint16_t value,
                     uint16_t index, uint8_t* data, uint32_t length,
                     uint32_t* actual_length) {
    const uint8_t setup[8] = {
        request_type,
        request,
        static_cast<uint8_t>(value & 0xFFu),
        static_cast<uint8_t>(value >> 8),
        static_cast<uint8_t>(index & 0xFFu),
        static_cast<uint8_t>(index >> 8),
        static_cast<uint8_t>(length & 0xFFu),
        static_cast<uint8_t>(length >> 8),
    };
    const bool data_in = (request_type & 0x80u) != 0;
    return controlTransfer(address, low_speed, max_packet, setup, data, length,
                           data_in, actual_length);
}

uint16_t readLe16(const uint8_t* bytes) {
    return static_cast<uint16_t>(bytes[0] | (bytes[1] << 8));
}

void armInterruptTd(uint32_t port) {
    Device& device = g_devices[port];
    uint32_t length = device.interrupt_max_packet;
    if (length > kReportBufferSize) {
        length = kReportBufferSize;
    }
    buildTd(interruptTd(port), kLinkTerminate, device.info.address,
            device.interrupt_endpoint, device.info.low_speed, kPidIn,
            device.interrupt_toggle, length,
            g_buffers + kBufferReports + port * kReportBufferSize);
    barrier();
    interruptQh(port)[1] = physicalOf(interruptTd(port));
}

void disconnectDevice(uint32_t port) {
    Device& device = g_devices[port];
    if (device.interrupt_claimed) {
        interruptQh(port)[1] = kLinkTerminate;
        device.interrupt_claimed = false;
        rebuildSchedule();
        delayMs(2); // let the controller drop the unlinked QH/TD
    }
    serialWrite("uhci: device on port ");
    logHex(port, 1);
    serialWrite(" disconnected\n");
    device = {};
    device.info.port = static_cast<uint8_t>(port);
}

bool enumeratePort(uint32_t port) {
    Device& device = g_devices[port];
    device = {};
    device.info.port = static_cast<uint8_t>(port);

    uint16_t status = readPort(port);
    if ((status & kPortConnectStatus) == 0) {
        return false;
    }

    // Port reset: hold PR for at least 10 ms (50 ms here), then enable.
    writePort(port, static_cast<uint16_t>((status & ~kPortEnable) | kPortReset));
    delayMs(50);
    status = readPort(port);
    writePort(port, static_cast<uint16_t>(status & ~kPortReset));
    delayMs(10);
    status = readPort(port);
    if ((status & kPortConnectStatus) == 0) {
        serialWrite("uhci: device vanished during port reset\n");
        clearPortChanges(port);
        return false;
    }
    writePort(port, static_cast<uint16_t>(status | kPortEnable));
    delayMs(1);
    status = readPort(port);
    clearPortChanges(port);
    if ((status & kPortConnectStatus) == 0 || (status & kPortEnable) == 0) {
        serialWrite("uhci: port did not enable after reset\n");
        return false;
    }
    const bool low_speed = (status & kPortLowSpeed) != 0;
    device.info.low_speed = low_speed;

    // First descriptor read at the default address with an 8-byte packet
    // size, only to learn bMaxPacketSize0.
    uint8_t descriptor[kMaxControlData] = {};
    uint32_t actual = 0;
    if (!standardRequest(0, low_speed, 8, 0x80, 6, 0x0100, 0, descriptor, 8,
                         &actual) ||
        actual < 8) {
        serialWrite("uhci: GET_DESCRIPTOR(device, 8) failed\n");
        return false;
    }
    uint8_t max_packet = descriptor[7];
    if (max_packet != 8 && max_packet != 16 && max_packet != 32 &&
        max_packet != 64) {
        max_packet = 8;
    }
    device.endpoint0_max_packet = max_packet;

    uint8_t address = g_next_address;
    g_next_address = static_cast<uint8_t>(g_next_address >= 127 ? 1 : g_next_address + 1);
    if (!standardRequest(0, low_speed, max_packet, 0x00, 5, address, 0,
                         nullptr, 0, nullptr)) {
        serialWrite("uhci: SET_ADDRESS failed\n");
        return false;
    }
    delayMs(2); // address recovery time
    device.info.address = address;

    if (!standardRequest(address, low_speed, max_packet, 0x80, 6, 0x0100, 0,
                         descriptor, 18, &actual) ||
        actual < 18) {
        serialWrite("uhci: GET_DESCRIPTOR(device) failed\n");
        return false;
    }
    device.info.vendor_id = readLe16(descriptor + 8);
    device.info.product_id = readLe16(descriptor + 10);
    device.info.device_class = descriptor[4];
    const uint8_t configuration_count = descriptor[17];

    serialWrite("uhci: port ");
    logHex(port, 1);
    serialWrite(low_speed ? " low-speed" : " full-speed");
    serialWrite(" device ");
    logHex(device.info.vendor_id, 4);
    serialWrite(":");
    logHex(device.info.product_id, 4);
    serialWrite(" class=");
    logHex(device.info.device_class, 2);
    serialWrite(" address=");
    logHex(address, 2);
    serialWrite("\n");

    if (configuration_count == 0) {
        serialWrite("uhci: device has no configuration\n");
        device.info.present = true;
        return true;
    }

    // Configuration descriptor: 9-byte header first for wTotalLength,
    // then the whole thing (capped; HID descriptors are far smaller).
    if (!standardRequest(address, low_speed, max_packet, 0x80, 6, 0x0200, 0,
                         descriptor, 9, &actual) ||
        actual < 9) {
        serialWrite("uhci: GET_DESCRIPTOR(config, 9) failed\n");
        return false;
    }
    uint32_t total_length = readLe16(descriptor + 2);
    const uint8_t configuration_value = descriptor[5];
    if (total_length > kMaxControlData) {
        serialWrite("uhci: configuration descriptor truncated to 512 bytes\n");
        total_length = kMaxControlData;
    }
    if (total_length > 9 &&
        !standardRequest(address, low_speed, max_packet, 0x80, 6, 0x0200, 0,
                         descriptor, total_length, &actual)) {
        serialWrite("uhci: GET_DESCRIPTOR(config) failed\n");
        return false;
    }

    // Walk interface/endpoint descriptors looking for a boot HID
    // keyboard (protocol 1) or mouse (protocol 2) with an interrupt-IN
    // endpoint. Only the first such interface is claimed.
    bool in_hid_interface = false;
    uint32_t offset = 0;
    while (offset + 2 <= total_length) {
        const uint8_t length = descriptor[offset];
        const uint8_t type = descriptor[offset + 1];
        if (length < 2 || offset + length > total_length) {
            break;
        }
        if (type == 4 && length >= 9) { // interface
            const uint8_t interface_class = descriptor[offset + 5];
            const uint8_t protocol = descriptor[offset + 7];
            in_hid_interface = interface_class == 3 &&
                               (protocol == 1 || protocol == 2) &&
                               !device.info.hid_keyboard &&
                               !device.info.hid_mouse;
            if (in_hid_interface) {
                device.interface_number = descriptor[offset + 2];
                device.info.hid_keyboard = protocol == 1;
                device.info.hid_mouse = protocol == 2;
            }
        } else if (type == 5 && length >= 7 && in_hid_interface) { // endpoint
            const uint8_t endpoint_address = descriptor[offset + 2];
            const uint8_t attributes = descriptor[offset + 3];
            if ((endpoint_address & 0x80u) != 0 && (attributes & 0x03u) == 3) {
                device.interrupt_endpoint =
                    static_cast<uint8_t>(endpoint_address & 0x0Fu);
                device.interrupt_max_packet = readLe16(descriptor + offset + 4);
                in_hid_interface = false;
            }
        }
        offset += length;
    }

    device.info.present = true;

    if (!device.info.hid_keyboard && !device.info.hid_mouse) {
        if (device.info.device_class == 9) {
            serialWrite("uhci: hub enumerated; hub support is not implemented\n");
        } else {
            serialWrite("uhci: no driver for this device class\n");
        }
        return true;
    }
    if (device.interrupt_max_packet == 0) {
        serialWrite("uhci: HID device without interrupt-IN endpoint\n");
        device.info.hid_keyboard = false;
        device.info.hid_mouse = false;
        return true;
    }

    if (!standardRequest(address, low_speed, max_packet, 0x00, 9,
                         configuration_value, 0, nullptr, 0, nullptr)) {
        serialWrite("uhci: SET_CONFIGURATION failed\n");
        device.info.hid_keyboard = false;
        device.info.hid_mouse = false;
        return true;
    }
    // Boot protocol and report-on-change idle; a stall here is not fatal
    // because the report format is then the device's default.
    if (!standardRequest(address, low_speed, max_packet, 0x21, 0x0B, 0,
                         device.interface_number, nullptr, 0, nullptr)) {
        serialWrite("uhci: SET_PROTOCOL(boot) not accepted\n");
    }
    if (!standardRequest(address, low_speed, max_packet, 0x21, 0x0A, 0,
                         device.interface_number, nullptr, 0, nullptr)) {
        serialWrite("uhci: SET_IDLE not accepted\n");
    }

    device.interrupt_toggle = false;
    device.interrupt_claimed = true;
    interruptQh(port)[1] = kLinkTerminate;
    rebuildSchedule();
    armInterruptTd(port);
    serialWrite(device.info.hid_keyboard ? "uhci: boot keyboard claimed\n"
                                         : "uhci: boot mouse claimed\n");
    return true;
}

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

void decodeKeyboardReport(Device& device, const uint8_t* report, uint32_t length) {
    if (length < 8) {
        return;
    }
    const uint8_t modifiers = report[0];
    const bool shift = (modifiers & 0x22u) != 0; // left/right shift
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

struct ScanResult {
    bool found = false;
    PciDevice device {};
};

void scanCallback(const PciDevice& device, void* context) {
    if (device.class_code != 0x0C || device.subclass != 0x03) {
        return;
    }
    auto* result = static_cast<ScanResult*>(context);
    if (device.prog_if != 0x00) {
        ++g_other_controllers;
        const char* name = device.prog_if == 0x10   ? "OHCI"
                           : device.prog_if == 0x20 ? "EHCI"
                           : device.prog_if == 0x30 ? "xHCI"
                                                    : "unknown USB";
        serialWrite("uhci: ");
        serialWrite(name);
        serialWrite(" controller detected (no driver)\n");
        return;
    }
    if (!result->found) {
        result->found = true;
        result->device = device;
    } else {
        ++g_other_controllers;
        serialWrite("uhci: additional UHCI controller detected (not driven)\n");
    }
}

} // namespace

bool initializeUhci() {
    if (g_initialized) {
        return g_running;
    }
    g_initialized = true;

    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (!scan.found) {
        serialWrite("uhci: no UHCI controller found\n");
        return false;
    }

    const uint32_t bar4 = pciReadBar(scan.device, 4);
    if ((bar4 & 0x1u) == 0 || (bar4 & ~0x3u) == 0) {
        serialWrite("uhci: BAR4 is not a valid I/O BAR\n");
        return false;
    }
    g_io_base = static_cast<uint16_t>(bar4 & ~0x3u);

    g_frame_list = allocateFrames(1);
    g_pool = allocateFrames(1);
    g_buffers = allocateFrames(1);
    if (g_frame_list == 0 || g_pool == 0 || g_buffers == 0) {
        serialWrite("uhci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(g_frame_list), 0, 4096);
    memset(reinterpret_cast<void*>(g_pool), 0, 4096);
    memset(reinterpret_cast<void*>(g_buffers), 0, 4096);

    // I/O space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(scan.device.bus, scan.device.slot,
                                       scan.device.function, 0x04);
    command |= (1u << 0) | (1u << 2) | (1u << 10);
    pciWriteConfig32(scan.device.bus, scan.device.slot, scan.device.function,
                     0x04, command);

    // Global reset, then host-controller reset (self-clearing).
    writeReg16(kRegCmd, kCmdGlobalReset);
    delayMs(10);
    writeReg16(kRegCmd, 0);
    delayMs(10);
    writeReg16(kRegCmd, kCmdHostReset);
    bool reset_done = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg16(kRegCmd) & kCmdHostReset) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        serialWrite("uhci: host controller reset did not complete\n");
        return false;
    }

    controlQh()[0] = kLinkTerminate;
    controlQh()[1] = kLinkTerminate;
    auto* frame_list = reinterpret_cast<volatile uint32_t*>(g_frame_list);
    for (uint32_t i = 0; i < 1024; ++i) {
        frame_list[i] = physicalOf(controlQh()) | kLinkQueueHead;
    }
    barrier();

    writeReg16(kRegIntr, 0);
    writeReg16(kRegFrnum, 0);
    out32(static_cast<uint16_t>(g_io_base + kRegFlbaseadd),
          static_cast<uint32_t>(g_frame_list));
    out8(static_cast<uint16_t>(g_io_base + kRegSofmod), 0x40);
    writeReg16(kRegSts, kStsAll);
    writeReg16(kRegCmd, kCmdRun | kCmdConfigureFlag | kCmdMaxPacket);

    // Confirm the frame counter actually advances before trusting the
    // schedule; a controller that never runs would otherwise look like
    // "no devices attached".
    const uint16_t first_frame = readReg16(kRegFrnum);
    bool advancing = false;
    for (uint32_t spin = 0; spin < 200000; ++spin) {
        if (readReg16(kRegFrnum) != first_frame) {
            advancing = true;
            break;
        }
        ioWait();
    }
    if (!advancing) {
        serialWrite("uhci: frame counter is not advancing\n");
        return false;
    }
    g_running = true;
    serialWrite("uhci: controller running at I/O ");
    logHex(g_io_base, 4);
    serialWrite("\n");

    delayMs(100); // let attached devices settle after reset
    for (uint32_t port = 0; port < kPortCount; ++port) {
        enumeratePort(port);
    }
    return true;
}

bool uhciAvailable() {
    return g_running;
}

uint32_t uhciDeviceCount() {
    uint32_t count = 0;
    for (uint32_t port = 0; port < kPortCount; ++port) {
        if (g_devices[port].info.present) {
            ++count;
        }
    }
    return count;
}

bool uhciDeviceAt(uint32_t index, UhciDeviceInfo& out) {
    for (uint32_t port = 0; port < kPortCount; ++port) {
        if (!g_devices[port].info.present) {
            continue;
        }
        if (index == 0) {
            out = g_devices[port].info;
            return true;
        }
        --index;
    }
    return false;
}

uint32_t uhciPoll() {
    if (!g_running) {
        return 0;
    }

    const uint16_t status = readReg16(kRegSts);
    if (status != 0) {
        writeReg16(kRegSts, static_cast<uint16_t>(status & kStsAll));
        if ((status & (kStsHostSystemError | kStsHostControllerProcessError)) != 0) {
            serialWrite("uhci: host error status=");
            logHex(status, 4);
            serialWrite("\n");
        }
        if ((status & kStsHalted) != 0) {
            serialWrite("uhci: controller halted, restarting\n");
            writeReg16(kRegCmd, kCmdRun | kCmdConfigureFlag | kCmdMaxPacket);
        }
    }

    uint32_t reports = 0;
    for (uint32_t port = 0; port < kPortCount; ++port) {
        Device& device = g_devices[port];
        const uint16_t port_status = readPort(port);
        const bool connected = (port_status & kPortConnectStatus) != 0;

        if (device.info.present && !connected) {
            disconnectDevice(port);
            clearPortChanges(port);
            continue;
        }
        if (!device.info.present && connected &&
            (port_status & kPortConnectChange) != 0) {
            enumeratePort(port); // blocks; see header note
            continue;
        }
        if ((port_status & (kPortConnectChange | kPortEnableChange)) != 0) {
            clearPortChanges(port);
        }
        if (!device.interrupt_claimed) {
            continue;
        }

        const uint32_t td_status = interruptTd(port)[1];
        if ((td_status & kTdActive) != 0) {
            continue; // still waiting for the device (NAK retries in HW)
        }
        if ((td_status & kTdErrorMask) != 0) {
            serialWrite("uhci: interrupt transfer error status=");
            logHex(td_status, 8);
            serialWrite("\n");
            if ((td_status & kTdStalled) != 0) {
                // CLEAR_FEATURE(ENDPOINT_HALT), then restart toggle at 0.
                standardRequest(device.info.address, device.info.low_speed,
                                device.endpoint0_max_packet, 0x02, 1, 0,
                                static_cast<uint16_t>(0x80u |
                                                      device.interrupt_endpoint),
                                nullptr, 0, nullptr);
                device.interrupt_toggle = false;
            }
            armInterruptTd(port);
            continue;
        }

        const uint32_t actual = td_status & kTdActualLengthMask;
        const uint32_t length = actual == kTdActualLengthMask ? 0 : actual + 1;
        const uint8_t* report = reinterpret_cast<const uint8_t*>(
            g_buffers + kBufferReports + port * kReportBufferSize);
        if (length > 0) {
            if (device.info.hid_keyboard) {
                decodeKeyboardReport(device, report, length);
            } else if (device.info.hid_mouse) {
                decodeMouseReport(report, length);
            }
            ++reports;
        }
        device.interrupt_toggle = !device.interrupt_toggle;
        armInterruptTd(port);
    }
    return reports;
}

} // namespace sagami::kernel
