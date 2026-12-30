#include "UsbInternal.hpp"

#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Pit.hpp"

// USB serial drivers behind one API: CDC-ACM (SET_LINE_CODING
// 115200 8N1, SET_CONTROL_LINE_STATE DTR+RTS) and FTDI FT232-family
// vendor protocol (reset, baud divisor, data characteristics, modem
// control; bulk-IN packets carry a 2-byte status header that is
// stripped). Transmit is bulk OUT; receive is polled bulk IN into a
// ring buffer drained by usbSerialRead(). The CDC notification
// interrupt endpoint is recorded but not used, so device line-state
// changes are not reported. Other CDC subclasses (ECM/NCM
// networking, etc.) have no driver.

namespace sagami::kernel {
namespace {

UsbDevice* serialDeviceAt(uint32_t index) {
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device == nullptr || device->claim != UsbClaim::Serial) {
            continue;
        }
        if (index == 0) {
            return device;
        }
        --index;
    }
    return nullptr;
}

bool writeRaw(UsbDevice& device, const uint8_t* buffer, uint32_t length) {
    uint32_t actual = 0;
    return usbBulk(device, device.bulk_out,
                   const_cast<uint8_t*>(buffer), length, &actual, 0) &&
           actual == length;
}

} // namespace

bool usbSerialClaim(UsbDevice& device) {
    if (device.claim_interface < 0) {
        return false;
    }
    const uint8_t comm_interface =
        device.interfaces[device.claim_interface].number;
    // Bulk endpoints live on the data interface (class 10); some
    // devices put everything on the communication interface.
    for (uint32_t i = 0; i < device.interface_count; ++i) {
        UsbInterface& iface = device.interfaces[i];
        for (uint32_t e = 0; e < iface.endpoint_count; ++e) {
            const UsbEndpoint& endpoint = iface.endpoints[e];
            if (endpoint.type == 2 && endpoint.max_packet > 0) {
                if ((endpoint.address & 0x80u) != 0) {
                    device.bulk_in = endpoint;
                } else {
                    device.bulk_out = endpoint;
                }
            } else if (endpoint.type == 3 &&
                       (endpoint.address & 0x80u) != 0 &&
                       static_cast<int32_t>(i) == device.claim_interface) {
                device.interrupt_ep = endpoint;
            }
        }
    }
    if (!device.bulk_in.present || !device.bulk_out.present) {
        usbLogDevice(device, "USB serial without bulk IN/OUT endpoints\n");
        return false;
    }
    device.serial_ftdi = device.vendor_id == 0x0403 &&
                         device.interfaces[device.claim_interface]
                                 .class_code == 0xFF;
    if (device.serial_ftdi) {
        // FTDI vendor requests (bmRequestType 0x40), index = interface.
        usbControl(device, 0x40, 0, 0, comm_interface, nullptr, 0,
                   nullptr); // reset
        // Baud divisor for 115200 from the 3 MHz base clock.
        usbControl(device, 0x40, 3, 26, comm_interface, nullptr, 0,
                   nullptr);
        // 8 data bits, no parity, 1 stop bit.
        usbControl(device, 0x40, 4, 0x0008, comm_interface, nullptr, 0,
                   nullptr);
        // DTR + RTS asserted (value = enable mask << 8 | bits).
        usbControl(device, 0x40, 1, 0x0303, comm_interface, nullptr, 0,
                   nullptr);
        usbLogDevice(device, "FTDI serial claimed, baud=115200 data-bits=8\n");
        static constexpr char kBanner[] = "SagamiOS USB serial ready\r\n";
        if (!writeRaw(device, reinterpret_cast<const uint8_t*>(kBanner),
                      sizeof(kBanner) - 1)) {
            usbLogDevice(device, "FTDI banner write failed\n");
        }
        return true;
    }

    uint8_t line_coding[7] = {};
    line_coding[0] = static_cast<uint8_t>(115200 & 0xFFu);
    line_coding[1] = static_cast<uint8_t>((115200 >> 8) & 0xFFu);
    line_coding[2] = static_cast<uint8_t>((115200 >> 16) & 0xFFu);
    line_coding[3] = static_cast<uint8_t>((115200 >> 24) & 0xFFu);
    line_coding[4] = 0; // 1 stop bit
    line_coding[5] = 0; // no parity
    line_coding[6] = 8; // 8 data bits
    if (!usbControl(device, 0x21, 0x20, 0, comm_interface, line_coding,
                    sizeof(line_coding), nullptr)) {
        usbLogDevice(device, "CDC SET_LINE_CODING not accepted\n");
    }
    uint8_t readback[7] = {};
    uint32_t actual = 0;
    if (usbControl(device, 0xA1, 0x21, 0, comm_interface, readback,
                   sizeof(readback), &actual) &&
        actual == sizeof(readback)) {
        usbLogDevice(device, "CDC-ACM claimed, baud=");
        usbLogDec(usbReadLe32(readback));
        usbLog(" data-bits=");
        usbLogDec(readback[6]);
        usbLog("\n");
    } else {
        usbLogDevice(device, "CDC-ACM claimed (line coding readback failed)\n");
    }
    if (!usbControl(device, 0x21, 0x22, 0x03, comm_interface, nullptr, 0,
                    nullptr)) {
        usbLogDevice(device, "CDC SET_CONTROL_LINE_STATE not accepted\n");
    }

    static constexpr char kBanner[] = "SagamiOS USB serial ready\r\n";
    if (!writeRaw(device, reinterpret_cast<const uint8_t*>(kBanner),
                  sizeof(kBanner) - 1)) {
        usbLogDevice(device, "CDC banner write failed\n");
    }
    return true;
}

void usbSerialPoll(UsbDevice& device) {
    // About 60 Hz at the 120 Hz timer tick; each attempt is a 1 ms
    // bulk-IN poll so a NAKing device does not stall the desktop loop.
    const uint32_t now = static_cast<uint32_t>(timerTicks());
    ++device.cdc_poll_calls;
    if (now - device.cdc_last_poll_tick < 2 &&
        device.cdc_poll_calls < 20000) {
        return;
    }
    device.cdc_last_poll_tick = now;
    device.cdc_poll_calls = 0;

    uint8_t buffer[64] = {};
    uint32_t actual = 0;
    if (!usbBulk(device, device.bulk_in, buffer, sizeof(buffer), &actual,
                 1) ||
        actual == 0) {
        return;
    }
    uint32_t offset = 0;
    if (device.serial_ftdi) {
        // Each bulk-IN packet starts with modem/line status bytes.
        if (actual <= 2) {
            return;
        }
        offset = 2;
        actual -= 2;
    }
    for (uint32_t i = 0; i < actual; ++i) {
        const uint32_t next = (device.cdc_rx_head + 1) % kUsbCdcRxCapacity;
        if (next == device.cdc_rx_tail) {
            break; // ring full; drop the rest rather than overwrite
        }
        device.cdc_rx[device.cdc_rx_head] = buffer[offset + i];
        device.cdc_rx_head = next;
    }
    usbLogDevice(device, "serial rx ");
    usbLogDec(actual);
    usbLog(" bytes: \"");
    for (uint32_t i = 0; i < actual; ++i) {
        char ch[2] = {buffer[offset + i] >= 0x20 && buffer[offset + i] < 0x7F
                          ? static_cast<char>(buffer[offset + i])
                          : '.',
                      '\0'};
        usbLog(ch);
    }
    usbLog("\"\n");
}

uint32_t usbSerialCount() {
    uint32_t count = 0;
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device != nullptr && device->claim == UsbClaim::Serial) {
            ++count;
        }
    }
    return count;
}

uint32_t usbSerialAvailable(uint32_t index) {
    UsbDevice* device = serialDeviceAt(index);
    if (device == nullptr) {
        return 0;
    }
    return (device->cdc_rx_head + kUsbCdcRxCapacity - device->cdc_rx_tail) %
           kUsbCdcRxCapacity;
}

uint32_t usbSerialRead(uint32_t index, uint8_t* buffer, uint32_t length) {
    UsbDevice* device = serialDeviceAt(index);
    if (device == nullptr || buffer == nullptr) {
        return 0;
    }
    uint32_t read = 0;
    while (read < length && device->cdc_rx_tail != device->cdc_rx_head) {
        buffer[read++] = device->cdc_rx[device->cdc_rx_tail];
        device->cdc_rx_tail =
            (device->cdc_rx_tail + 1) % kUsbCdcRxCapacity;
    }
    return read;
}

bool usbSerialWrite(uint32_t index, const uint8_t* buffer, uint32_t length) {
    UsbDevice* device = serialDeviceAt(index);
    if (device == nullptr || buffer == nullptr) {
        return false;
    }
    return writeRaw(*device, buffer, length);
}

} // namespace sagami::kernel
