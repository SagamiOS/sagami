#include "UsbInternal.hpp"

#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Uhci.hpp"

// USB core: controller/device registries, enumeration (descriptors,
// SET_ADDRESS, SET_CONFIGURATION), interface parsing, class-driver
// claim dispatch, and the polled hot-plug/HID/CDC pump. Host-specific
// transfer mechanics live behind UsbHostOps in the controller drivers;
// class behaviour lives in UsbHid/UsbHub/UsbStorage/UsbCdc.

namespace sagami::kernel {
namespace {

UsbController g_controllers[kUsbMaxControllers] {};
UsbDevice g_devices[kUsbMaxDevices] {};
bool g_initialized = false;
bool g_any_running = false;

const char* speedName(UsbSpeed speed) {
    switch (speed) {
    case UsbSpeed::Low: return "low-speed";
    case UsbSpeed::Full: return "full-speed";
    case UsbSpeed::High: return "high-speed";
    case UsbSpeed::Super: return "super-speed";
    }
    return "unknown-speed";
}

uint8_t defaultEp0MaxPacket(UsbSpeed speed) {
    switch (speed) {
    case UsbSpeed::Low: return 8;
    case UsbSpeed::Full: return 8;
    case UsbSpeed::High: return 64;
    case UsbSpeed::Super: return 64; // bMaxPacketSize0 is 9 (2^9) there
    }
    return 8;
}

int32_t allocDeviceSlot() {
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        if (!g_devices[i].present) {
            g_devices[i] = {};
            g_devices[i].index = static_cast<int32_t>(i);
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

uint8_t allocAddress(UsbController& controller) {
    for (uint32_t tries = 0; tries < 127; ++tries) {
        const uint8_t candidate = controller.next_address;
        controller.next_address = static_cast<uint8_t>(
            controller.next_address >= 127 ? 1 : controller.next_address + 1);
        bool in_use = false;
        for (const UsbDevice& device : g_devices) {
            if (device.present &&
                device.controller == static_cast<int32_t>(&controller - g_controllers) &&
                device.address == candidate) {
                in_use = true;
            }
        }
        if (!in_use) {
            return candidate;
        }
    }
    return 0;
}

void fillInfo(const UsbDevice& device, UsbDeviceInfo& out) {
    out = {};
    out.present = device.present;
    const UsbController* controller = usbControllerAt(device.controller);
    out.controller = controller != nullptr ? controller->kind
                                           : UsbControllerKind::Uhci;
    out.parent = device.parent;
    out.port = device.port;
    out.address = device.address;
    out.speed = device.speed;
    out.vendor_id = device.vendor_id;
    out.product_id = device.product_id;
    out.device_class = device.device_class;
    out.hid_keyboard = device.claim == UsbClaim::HidKeyboard;
    out.hid_mouse = device.claim == UsbClaim::HidMouse;
    out.hub = device.claim == UsbClaim::Hub;
    out.mass_storage = device.claim == UsbClaim::MassStorage;
    out.serial = device.claim == UsbClaim::Serial;
    out.cdc_acm = out.serial && !device.serial_ftdi;
    out.printer = device.claim == UsbClaim::Printer;
    out.storage_block_size = device.storage_block_size;
    out.storage_block_count = device.storage_block_count;
}

// Reads a string descriptor and logs it as printable ASCII. Best
// effort: many devices stall or return empty strings, and that is not
// an enumeration failure.
void logStringDescriptor(UsbDevice& device, uint8_t string_index,
                         uint16_t language, const char* label) {
    if (string_index == 0) {
        return;
    }
    uint8_t buffer[128] = {};
    uint32_t actual = 0;
    // Two steps: header first for bLength, then the exact body, so no
    // controller has to handle a short control data stage.
    if (!usbControl(device, 0x80, 6,
                    static_cast<uint16_t>(0x0300u | string_index), language,
                    buffer, 2, &actual) ||
        actual < 2 || buffer[1] != 3 || buffer[0] < 2) {
        return;
    }
    uint32_t want = buffer[0];
    if (want > sizeof(buffer)) {
        want = sizeof(buffer);
    }
    if (want > 2 &&
        !usbControl(device, 0x80, 6,
                    static_cast<uint16_t>(0x0300u | string_index), language,
                    buffer, want, &actual)) {
        return;
    }
    uint32_t length = buffer[0] < actual ? buffer[0] : actual;
    usbLog("usb:   ");
    usbLog(label);
    usbLog(" \"");
    for (uint32_t i = 2; i + 1 < length; i += 2) {
        const uint16_t unit = usbReadLe16(buffer + i);
        char text[2] = {unit >= 0x20 && unit < 0x7F
                            ? static_cast<char>(unit)
                            : '?',
                        '\0'};
        serialWrite(text);
    }
    usbLog("\"\n");
}

void parseConfiguration(UsbDevice& device, const uint8_t* descriptor,
                        uint32_t total_length) {
    device.interface_count = 0;
    int32_t current = -1;
    uint32_t offset = 0;
    while (offset + 2 <= total_length) {
        const uint8_t length = descriptor[offset];
        const uint8_t type = descriptor[offset + 1];
        if (length < 2 || offset + length > total_length) {
            break;
        }
        if (type == 4 && length >= 9) { // interface
            // Only alternate setting 0 is considered; other settings
            // (e.g. audio streaming) are logged as unclaimed later.
            if (descriptor[offset + 3] != 0 ||
                device.interface_count >= kUsbMaxInterfaces) {
                current = -1;
            } else {
                current = device.interface_count++;
                UsbInterface& iface = device.interfaces[current];
                iface = {};
                iface.present = true;
                iface.number = descriptor[offset + 2];
                iface.alternate = descriptor[offset + 3];
                iface.class_code = descriptor[offset + 5];
                iface.subclass = descriptor[offset + 6];
                iface.protocol = descriptor[offset + 7];
            }
        } else if (type == 0x21 && length >= 9 && current >= 0) { // HID
            if (descriptor[offset + 6] == 0x22) { // report descriptor
                device.interfaces[current].hid_report_length =
                    usbReadLe16(descriptor + offset + 7);
            }
        } else if (type == 5 && length >= 7 && current >= 0) { // endpoint
            UsbInterface& iface = device.interfaces[current];
            if (iface.endpoint_count < kUsbMaxEndpoints) {
                UsbEndpoint& endpoint =
                    iface.endpoints[iface.endpoint_count++];
                endpoint = {};
                endpoint.present = true;
                endpoint.address = descriptor[offset + 2];
                endpoint.type = static_cast<uint8_t>(descriptor[offset + 3] & 0x03u);
                endpoint.max_packet =
                    static_cast<uint16_t>(usbReadLe16(descriptor + offset + 4) & 0x07FFu);
                endpoint.interval = descriptor[offset + 6];
            }
        }
        offset += length;
    }
}

// Picks the first claimable interface. Hub/storage/CDC/HID drivers
// refine this in their own claim functions; here we only classify.
UsbClaim classify(UsbDevice& device, int32_t& interface_index) {
    interface_index = -1;
    if (device.device_class == 9) {
        for (uint32_t i = 0; i < device.interface_count; ++i) {
            if (device.interfaces[i].class_code == 9) {
                interface_index = static_cast<int32_t>(i);
                break;
            }
        }
        return UsbClaim::Hub;
    }
    for (uint32_t i = 0; i < device.interface_count; ++i) {
        const UsbInterface& iface = device.interfaces[i];
        if (iface.class_code == 9) {
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::Hub;
        }
        if (iface.class_code == 8 && iface.subclass == 6 &&
            iface.protocol == 0x50) { // SCSI transparent, BOT
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::MassStorage;
        }
        if (iface.class_code == 2 && iface.subclass == 2 &&
            iface.protocol != 0xFF) { // CDC ACM (not RNDIS vendor)
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::Serial;
        }
        if (device.vendor_id == 0x0403 && iface.class_code == 0xFF &&
            (device.product_id == 0x6001 || device.product_id == 0x6010 ||
             device.product_id == 0x6011 || device.product_id == 0x6014 ||
             device.product_id == 0x6015)) { // FTDI FT232/FT2232/FT4232/FT-X
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::Serial;
        }
        if (iface.class_code == 7 && iface.subclass == 1) { // printer
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::Printer;
        }
        if (iface.class_code == 3 && iface.protocol == 1) {
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::HidKeyboard;
        }
        if (iface.class_code == 3 && iface.protocol == 2) {
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::HidMouse;
        }
        if (iface.class_code == 3 && iface.protocol == 0) {
            // Report-protocol pointer (tablet/mouse); the HID claim
            // verifies X/Y usages in the report descriptor.
            interface_index = static_cast<int32_t>(i);
            return UsbClaim::HidMouse;
        }
    }
    return UsbClaim::None;
}

void logUnclaimedInterfaces(const UsbDevice& device) {
    for (uint32_t i = 0; i < device.interface_count; ++i) {
        if (static_cast<int32_t>(i) == device.claim_interface) {
            continue;
        }
        const UsbInterface& iface = device.interfaces[i];
        // CDC data interfaces and hub companions are part of a claim.
        if (device.claim == UsbClaim::Serial && iface.class_code == 10) {
            continue;
        }
        usbLog("usb:   interface ");
        usbLogDec(iface.number);
        usbLog(" class=");
        usbLogHex(iface.class_code, 2);
        usbLog(" subclass=");
        usbLogHex(iface.subclass, 2);
        usbLog(" protocol=");
        usbLogHex(iface.protocol, 2);
        usbLog(" has no driver\n");
    }
}

} // namespace

void usbLog(const char* text) {
    serialWrite(text);
}

void usbLogHex(uint32_t value, uint32_t digits) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    char text[9] = {};
    for (uint32_t i = 0; i < digits && i < 8; ++i) {
        text[i] = kDigits[(value >> ((digits - 1 - i) * 4)) & 0xFu];
    }
    serialWrite(text);
}

void usbLogDec(uint32_t value) {
    char text[11] = {};
    uint32_t pos = 10;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && pos > 0) {
        text[--pos] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    serialWrite(text + pos);
}

void usbLogDevice(const UsbDevice& device, const char* text) {
    const UsbController* controller = usbControllerAt(device.controller);
    usbLog("usb[");
    usbLog(controller != nullptr ? controller->name : "?");
    usbLog("] ");
    usbLogHex(device.vendor_id, 4);
    usbLog(":");
    usbLogHex(device.product_id, 4);
    usbLog(" ");
    usbLog(text);
}

void usbDelayUs(uint32_t microseconds) {
    // HPET-calibrated when available (interrupt-controller init runs
    // before USB init). Port-0x80 writes are only roughly a
    // microsecond and can be several times faster on modern PCHs,
    // which would shorten reset-recovery delays below what real
    // devices need; they remain the fallback without an HPET.
    if (delayMicroseconds(microseconds)) {
        return;
    }
    for (uint32_t i = 0; i < microseconds; ++i) {
        ioWait();
    }
}

void usbDelayMs(uint32_t milliseconds) {
    usbDelayUs(milliseconds * 1000);
}

uint16_t usbReadLe16(const uint8_t* bytes) {
    return static_cast<uint16_t>(bytes[0] | (bytes[1] << 8));
}

uint32_t usbReadLe32(const uint8_t* bytes) {
    return static_cast<uint32_t>(bytes[0]) |
           (static_cast<uint32_t>(bytes[1]) << 8) |
           (static_cast<uint32_t>(bytes[2]) << 16) |
           (static_cast<uint32_t>(bytes[3]) << 24);
}

int32_t usbRegisterController(UsbControllerKind kind, const char* name,
                              const UsbHostOps* ops, void* priv,
                              uint8_t root_ports) {
    for (uint32_t i = 0; i < kUsbMaxControllers; ++i) {
        if (g_controllers[i].present) {
            continue;
        }
        UsbController& controller = g_controllers[i];
        controller = {};
        controller.present = true;
        controller.kind = kind;
        controller.name = name;
        controller.ops = ops;
        controller.priv = priv;
        controller.root_ports = root_ports;
        for (int32_t& child : controller.root_child) {
            child = -1;
        }
        return static_cast<int32_t>(i);
    }
    usbLog("usb: controller registry full, controller ignored\n");
    return -1;
}

UsbController* usbControllerAt(int32_t index) {
    if (index < 0 || index >= static_cast<int32_t>(kUsbMaxControllers) ||
        !g_controllers[index].present) {
        return nullptr;
    }
    return &g_controllers[index];
}

UsbDevice* usbDeviceSlot(int32_t index) {
    if (index < 0 || index >= static_cast<int32_t>(kUsbMaxDevices) ||
        !g_devices[index].present) {
        return nullptr;
    }
    return &g_devices[index];
}

int32_t usbChildOf(int32_t parent, uint8_t port) {
    for (const UsbDevice& device : g_devices) {
        if (device.present && device.parent == parent &&
            device.port == port) {
            return device.index;
        }
    }
    return -1;
}

bool usbControl(UsbDevice& device, uint8_t request_type, uint8_t request,
                uint16_t value, uint16_t index, uint8_t* data,
                uint32_t length, uint32_t* actual_length) {
    UsbController* controller = usbControllerAt(device.controller);
    if (controller == nullptr || controller->ops == nullptr ||
        controller->ops->control == nullptr || length > kUsbMaxControlData) {
        return false;
    }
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
    return controller->ops->control(*controller, device, setup, data, length,
                                    actual_length);
}

bool usbBulk(UsbDevice& device, UsbEndpoint& endpoint, uint8_t* data,
             uint32_t length, uint32_t* actual_length, uint32_t timeout_ms) {
    UsbController* controller = usbControllerAt(device.controller);
    if (controller == nullptr || controller->ops == nullptr ||
        controller->ops->bulk == nullptr || !endpoint.present ||
        endpoint.max_packet == 0) {
        return false;
    }
    return controller->ops->bulk(*controller, device, endpoint, data, length,
                                 actual_length, timeout_ms);
}

bool usbClearHalt(UsbDevice& device, UsbEndpoint& endpoint) {
    UsbController* controller = usbControllerAt(device.controller);
    if (controller != nullptr && controller->ops != nullptr &&
        controller->ops->clearHalt != nullptr) {
        return controller->ops->clearHalt(*controller, device, endpoint);
    }
    const bool ok = usbControl(device, 0x02, 1, 0, endpoint.address, nullptr,
                               0, nullptr);
    if (ok) {
        endpoint.toggle = false;
    }
    return ok;
}

int32_t usbEnumerate(int32_t controller_index, int32_t parent, uint8_t port,
                     UsbSpeed speed) {
    UsbController* controller = usbControllerAt(controller_index);
    if (controller == nullptr || !controller->running) {
        return -1;
    }
    // Hub tier limit: root device plus at most five hub levels.
    uint32_t depth = 0;
    for (int32_t p = parent; p >= 0;) {
        const UsbDevice* ancestor = usbDeviceSlot(p);
        if (ancestor == nullptr) {
            break;
        }
        ++depth;
        p = ancestor->parent;
    }
    if (depth > 5) {
        usbLog("usb: hub depth limit reached, device ignored\n");
        return -1;
    }

    const int32_t slot = allocDeviceSlot();
    if (slot < 0) {
        usbLog("usb: device table full, device ignored\n");
        return -1;
    }
    UsbDevice& device = g_devices[slot];
    device.present = true;
    device.controller = controller_index;
    device.parent = parent;
    device.port = port;
    device.speed = speed;
    device.ep0_max_packet = defaultEp0MaxPacket(speed);

    auto fail = [&](const char* what) -> int32_t {
        usbLog("usb[");
        usbLog(controller->name);
        usbLog("] enumeration failed: ");
        usbLog(what);
        usbLog("\n");
        if (controller->ops->releaseDevice != nullptr) {
            controller->ops->releaseDevice(*controller, device);
        }
        device = {};
        device.index = slot;
        return -1;
    };

    if (controller->ops->prepareDevice != nullptr &&
        !controller->ops->prepareDevice(*controller, device)) {
        return fail("prepareDevice");
    }

    // First descriptor read at the default address, only to learn
    // bMaxPacketSize0.
    uint8_t descriptor[kUsbMaxControlData] = {};
    uint32_t actual = 0;
    if (!usbControl(device, 0x80, 6, 0x0100, 0, descriptor, 8, &actual) ||
        actual < 8) {
        return fail("GET_DESCRIPTOR(device, 8)");
    }
    uint8_t max_packet = descriptor[7];
    if (speed == UsbSpeed::Super) {
        max_packet = 64; // encoded as 2^9 = 512 on the wire for SS
    } else if (max_packet != 8 && max_packet != 16 && max_packet != 32 &&
               max_packet != 64) {
        max_packet = 8;
    }
    device.ep0_max_packet = max_packet;

    const uint8_t address = allocAddress(*controller);
    if (address == 0) {
        return fail("no free USB address");
    }
    bool addressed = false;
    if (controller->ops->setAddress != nullptr) {
        addressed = controller->ops->setAddress(*controller, device, address);
    } else {
        addressed = usbControl(device, 0x00, 5, address, 0, nullptr, 0,
                               nullptr);
    }
    if (!addressed) {
        return fail("SET_ADDRESS");
    }
    // xHCI assigns the address itself and reports it through the
    // device slot; other controllers use the requested address.
    if (device.address == 0) {
        device.address = address;
    }
    usbDelayMs(2); // address recovery time

    if (!usbControl(device, 0x80, 6, 0x0100, 0, descriptor, 18, &actual) ||
        actual < 18) {
        return fail("GET_DESCRIPTOR(device)");
    }
    device.device_class = descriptor[4];
    device.device_subclass = descriptor[5];
    device.device_protocol = descriptor[6];
    device.vendor_id = usbReadLe16(descriptor + 8);
    device.product_id = usbReadLe16(descriptor + 10);
    const uint8_t manufacturer = descriptor[14];
    const uint8_t product = descriptor[15];
    const uint8_t configuration_count = descriptor[17];

    usbLog("usb[");
    usbLog(controller->name);
    usbLog("] ");
    usbLog(parent < 0 ? "root port " : "hub port ");
    usbLogDec(port);
    usbLog(" ");
    usbLog(speedName(speed));
    usbLog(" device ");
    usbLogHex(device.vendor_id, 4);
    usbLog(":");
    usbLogHex(device.product_id, 4);
    usbLog(" class=");
    usbLogHex(device.device_class, 2);
    usbLog(" address=");
    usbLogDec(address);
    usbLog("\n");

    // Language ID for string descriptors (first entry, usually en-US).
    uint16_t language = 0x0409;
    if (usbControl(device, 0x80, 6, 0x0300, 0, descriptor, 4, &actual) &&
        actual >= 4) {
        language = usbReadLe16(descriptor + 2);
    }
    logStringDescriptor(device, manufacturer, language, "manufacturer");
    logStringDescriptor(device, product, language, "product");

    if (configuration_count == 0) {
        usbLog("usb: device has no configuration, no driver\n");
        return slot;
    }

    if (!usbControl(device, 0x80, 6, 0x0200, 0, descriptor, 9, &actual) ||
        actual < 9) {
        return fail("GET_DESCRIPTOR(config, 9)");
    }
    uint32_t total_length = usbReadLe16(descriptor + 2);
    device.configuration_value = descriptor[5];
    if (total_length > kUsbMaxControlData) {
        usbLog("usb: configuration descriptor truncated to 512 bytes\n");
        total_length = kUsbMaxControlData;
    }
    if (total_length > 9 &&
        !usbControl(device, 0x80, 6, 0x0200, 0, descriptor, total_length,
                    &actual)) {
        return fail("GET_DESCRIPTOR(config)");
    }
    if (actual < total_length) {
        total_length = actual;
    }
    parseConfiguration(device, descriptor, total_length);

    int32_t claim_interface = -1;
    const UsbClaim claim = classify(device, claim_interface);
    device.claim = claim;
    device.claim_interface = claim_interface;

    if (claim == UsbClaim::None) {
        usbLogDevice(device, "no driver for this device class\n");
        logUnclaimedInterfaces(device);
        return slot;
    }

    if (!usbControl(device, 0x00, 9, device.configuration_value, 0, nullptr,
                    0, nullptr)) {
        usbLogDevice(device, "SET_CONFIGURATION failed\n");
        device.claim = UsbClaim::None;
        return slot;
    }
    if (controller->ops->configureEndpoints != nullptr &&
        !controller->ops->configureEndpoints(*controller, device)) {
        usbLogDevice(device, "endpoint configuration failed\n");
        device.claim = UsbClaim::None;
        return slot;
    }

    bool claimed = false;
    switch (claim) {
    case UsbClaim::HidKeyboard:
    case UsbClaim::HidMouse:
        claimed = usbHidClaim(device);
        break;
    case UsbClaim::Hub:
        claimed = usbHubClaim(device);
        break;
    case UsbClaim::MassStorage:
        claimed = usbStorageClaim(device);
        break;
    case UsbClaim::Serial:
        claimed = usbSerialClaim(device);
        break;
    case UsbClaim::Printer:
        claimed = usbPrinterClaim(device);
        break;
    case UsbClaim::None:
        break;
    }
    if (!claimed) {
        device.claim = UsbClaim::None;
    }
    logUnclaimedInterfaces(device);
    return slot;
}

void usbDisconnectDevice(int32_t index) {
    UsbDevice* device = usbDeviceSlot(index);
    if (device == nullptr) {
        return;
    }
    // Children first so a hub going away takes its subtree with it.
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        if (g_devices[i].present && g_devices[i].parent == index) {
            usbDisconnectDevice(static_cast<int32_t>(i));
        }
    }
    UsbController* controller = usbControllerAt(device->controller);
    if (device->async_armed && controller != nullptr &&
        controller->ops->asyncInStop != nullptr) {
        controller->ops->asyncInStop(*controller, *device);
    }
    device->async_armed = false;
    usbLogDevice(*device, "disconnected\n");
    if (controller != nullptr) {
        for (int32_t& child : controller->root_child) {
            if (child == index) {
                child = -1;
            }
        }
        if (controller->ops->releaseDevice != nullptr) {
            controller->ops->releaseDevice(*controller, *device);
        }
    }
    *device = {};
    device->index = index;
}

bool initializeUsb() {
    if (g_initialized) {
        return g_any_running;
    }
    g_initialized = true;
    uint32_t running = 0;
    running += usbInitXhci();
    running += usbInitEhci();
    running += usbInitOhci();
    running += usbInitUhci();
    g_any_running = running > 0;
    if (!g_any_running) {
        usbLog("usb: no supported USB host controller found\n");
    }
    return g_any_running;
}

bool usbAvailable() {
    return g_any_running;
}

bool usbControllerRunning(UsbControllerKind kind) {
    for (const UsbController& controller : g_controllers) {
        if (controller.present && controller.running &&
            controller.kind == kind) {
            return true;
        }
    }
    return false;
}

uint32_t usbDeviceCount() {
    uint32_t count = 0;
    for (const UsbDevice& device : g_devices) {
        if (device.present) {
            ++count;
        }
    }
    return count;
}

bool usbDeviceAt(uint32_t index, UsbDeviceInfo& out) {
    for (const UsbDevice& device : g_devices) {
        if (!device.present) {
            continue;
        }
        if (index == 0) {
            fillInfo(device, out);
            return true;
        }
        --index;
    }
    return false;
}

uint32_t usbPoll() {
    if (!g_any_running) {
        return 0;
    }
    for (UsbController& controller : g_controllers) {
        if (controller.present && controller.running &&
            controller.ops->pollRoot != nullptr) {
            controller.ops->pollRoot(controller);
        }
    }

    uint32_t reports = 0;
    for (UsbDevice& device : g_devices) {
        if (!device.present) {
            continue;
        }
        if (device.claim == UsbClaim::Hub) {
            usbHubPoll(device);
            continue;
        }
        if (device.claim == UsbClaim::Serial) {
            usbSerialPoll(device);
            continue;
        }
        if (device.claim == UsbClaim::HidKeyboard ||
            device.claim == UsbClaim::HidMouse) {
            UsbController* controller = usbControllerAt(device.controller);
            if (controller == nullptr || !device.async_armed) {
                continue;
            }
            uint8_t report[64] = {};
            uint32_t length = 0;
            const int result = controller->ops->asyncInPoll(
                *controller, device, report, sizeof(report), &length);
            if (result == 0) {
                continue;
            }
            device.async_armed = false;
            if (result > 0 && length > 0) {
                usbHidDecode(device, report, length);
                ++reports;
            } else if (result < 0) {
                // A hub child that was unplugged errors here before
                // the throttled hub scan notices; scan the hub first
                // so the disconnect is handled cleanly.
                if (device.parent >= 0) {
                    UsbDevice* hub = usbDeviceSlot(device.parent);
                    if (hub != nullptr && hub->claim == UsbClaim::Hub) {
                        hub->hub_last_poll_tick = 0;
                        hub->hub_poll_calls = 50000;
                        usbHubPoll(*hub);
                    }
                    if (!device.present) {
                        continue;
                    }
                }
                usbLogDevice(device, "interrupt transfer error, clearing halt\n");
                usbClearHalt(device, device.interrupt_ep);
            }
            if (device.present &&
                controller->ops->asyncInStart(*controller, device)) {
                device.async_armed = true;
            }
        }
    }
    return reports;
}

// --- Legacy UHCI entry points ---------------------------------------------

bool initializeUhci() {
    return initializeUsb();
}

bool uhciAvailable() {
    return usbControllerRunning(UsbControllerKind::Uhci);
}

uint32_t uhciDeviceCount() {
    uint32_t count = 0;
    for (const UsbDevice& device : g_devices) {
        const UsbController* controller = usbControllerAt(device.controller);
        if (device.present && controller != nullptr &&
            controller->kind == UsbControllerKind::Uhci) {
            ++count;
        }
    }
    return count;
}

bool uhciDeviceAt(uint32_t index, UhciDeviceInfo& out) {
    for (const UsbDevice& device : g_devices) {
        const UsbController* controller = usbControllerAt(device.controller);
        if (!device.present || controller == nullptr ||
            controller->kind != UsbControllerKind::Uhci) {
            continue;
        }
        if (index == 0) {
            out = {};
            out.present = true;
            out.port = device.port;
            out.parent = device.parent;
            out.address = device.address;
            out.low_speed = device.speed == UsbSpeed::Low;
            out.vendor_id = device.vendor_id;
            out.product_id = device.product_id;
            out.device_class = device.device_class;
            out.hid_keyboard = device.claim == UsbClaim::HidKeyboard;
            out.hid_mouse = device.claim == UsbClaim::HidMouse;
            out.hub = device.claim == UsbClaim::Hub;
            out.mass_storage = device.claim == UsbClaim::MassStorage;
            out.cdc_acm = device.claim == UsbClaim::Serial &&
                          !device.serial_ftdi;
            return true;
        }
        --index;
    }
    return false;
}

uint32_t uhciPoll() {
    return usbPoll();
}

} // namespace sagami::kernel
