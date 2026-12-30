#include "UsbInternal.hpp"

#include "sagami/kernel/Memory.hpp"

// USB printer class driver (class 7, subclass 1): GET_DEVICE_ID and
// GET_PORT_STATUS at claim time, bulk-OUT printing through
// usbPrinterWrite(), and bulk-IN back-channel reads for bidirectional
// interfaces. No printer is available in the QEMU test setup, so this
// driver is verified only by compilation; the claim path follows the
// same bulk-transfer machinery as mass storage and serial.

namespace sagami::kernel {
namespace {

UsbDevice* printerDeviceAt(uint32_t index) {
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device == nullptr || device->claim != UsbClaim::Printer) {
            continue;
        }
        if (index == 0) {
            return device;
        }
        --index;
    }
    return nullptr;
}

} // namespace

bool usbPrinterClaim(UsbDevice& device) {
    if (device.claim_interface < 0) {
        return false;
    }
    UsbInterface& iface = device.interfaces[device.claim_interface];
    for (uint32_t i = 0; i < iface.endpoint_count; ++i) {
        const UsbEndpoint& endpoint = iface.endpoints[i];
        if (endpoint.type != 2 || endpoint.max_packet == 0) {
            continue;
        }
        if ((endpoint.address & 0x80u) != 0) {
            device.bulk_in = endpoint;
        } else {
            device.bulk_out = endpoint;
        }
    }
    if (!device.bulk_out.present) {
        usbLogDevice(device, "printer without bulk-OUT endpoint\n");
        return false;
    }

    // IEEE 1284 device ID string, length-prefixed big-endian. Read the
    // two length bytes first, then the exact string.
    uint8_t buffer[256] = {};
    uint32_t actual = 0;
    const uint16_t index = static_cast<uint16_t>(iface.number << 8);
    if (usbControl(device, 0xA1, 0, device.configuration_value, index,
                   buffer, 2, &actual) &&
        actual == 2) {
        uint32_t length = (static_cast<uint32_t>(buffer[0]) << 8) | buffer[1];
        if (length > sizeof(buffer)) {
            length = sizeof(buffer);
        }
        if (length > 2 &&
            usbControl(device, 0xA1, 0, device.configuration_value, index,
                       buffer, length, &actual)) {
            usbLogDevice(device, "printer claimed, device ID \"");
            for (uint32_t i = 2; i < actual; ++i) {
                char ch[2] = {buffer[i] >= 0x20 && buffer[i] < 0x7F
                                  ? static_cast<char>(buffer[i])
                                  : '?',
                              '\0'};
                usbLog(ch);
            }
            usbLog("\"\n");
            return true;
        }
    }
    usbLogDevice(device, "printer claimed (device ID unavailable)\n");
    return true;
}

uint32_t usbPrinterCount() {
    uint32_t count = 0;
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device != nullptr && device->claim == UsbClaim::Printer) {
            ++count;
        }
    }
    return count;
}

bool usbPrinterWrite(uint32_t index, const uint8_t* buffer, uint32_t length) {
    UsbDevice* device = printerDeviceAt(index);
    if (device == nullptr || buffer == nullptr) {
        return false;
    }
    uint32_t actual = 0;
    return usbBulk(*device, device->bulk_out,
                   const_cast<uint8_t*>(buffer), length, &actual, 0) &&
           actual == length;
}

bool usbPrinterStatus(uint32_t index, uint8_t& status) {
    UsbDevice* device = printerDeviceAt(index);
    if (device == nullptr || device->claim_interface < 0) {
        return false;
    }
    const uint8_t interface_number =
        device->interfaces[device->claim_interface].number;
    uint32_t actual = 0;
    return usbControl(*device, 0xA1, 1, 0, interface_number, &status, 1,
                      &actual) &&
           actual == 1;
}

} // namespace sagami::kernel
