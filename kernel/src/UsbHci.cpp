#include "sagami/kernel/UsbHci.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

// USB constants
constexpr uint16_t kUsbClass = 0x0C;
constexpr uint16_t kUsbSubClass = 0x03; // HID
constexpr uint16_t kUsbProtocolKeyboard = 0x01;
constexpr uint16_t kUsbProtocolMouse = 0x02;

// UHCI constants
constexpr uint16_t kUhciVendorId = 0x8086;
constexpr uint16_t kUhciDeviceId = 0x24CD; // Example: Intel 82801AA (ICH)

// USB request types
constexpr uint8_t USB_REQUEST_GET_DESCRIPTOR = 0x06;
constexpr uint8_t USB_REQUEST_SET_ADDRESS = 0x05;
constexpr uint8_t USB_REQUEST_SET_CONFIGURATION = 0x09;
constexpr uint8_t USB_REQUEST_GET_CONFIGURATION = 0x08;
constexpr uint8_t USB_REQUEST_GET_INTERFACE = 0x0A;
constexpr uint8_t USB_REQUEST_SET_INTERFACE = 0x0B;

// Descriptor types
constexpr uint8_t USB_DESCRIPTOR_DEVICE = 0x01;
constexpr uint8_t USB_DESCRIPTOR_CONFIGURATION = 0x02;
constexpr uint8_t USB_DESCRIPTOR_STRING = 0x03;
constexpr uint8_t USB_DESCRIPTOR_INTERFACE = 0x04;
constexpr uint8_t USB_DESCRIPTOR_ENDPOINT = 0x05;
constexpr uint8_t USB_DESCRIPTOR_HID = 0x21;
constexpr uint8_t USB_DESCRIPTOR_REPORT = 0x22;

// Simple UHCI host controller implementation (stub for now)
class UhciController {
public:
    UhciController() : io_base_(0) {}
    void setIoBase(uint16_t io_base) { io_base_ = io_base; }
    void run() {}
    void stop() {}
private:
    uint16_t io_base_;
};

// Global controller instance (we'll assume one controller for simplicity)
UhciController g_uhci_controller_instance;
UhciController* g_uhci_controller = nullptr;

// PCI device scan callback
void scanUsbController(const PciDevice& device, void* context) {
    // Check if it's a USB controller (class 0x0C)
    if (device.class_code == kUsbClass) {
        serialWrite("usb: Found USB controller, vendor=");
        serialWriteHex(device.vendor_id);
        serialWrite(", device=");
        serialWriteHex(device.device_id);
        serialWrite("\n");

        // For simplicity, we'll only handle UHCI for now
        if (device.vendor_id == kUhciVendorId && device.device_id == kUhciDeviceId) {
            // Get the IO base address from BAR4 (for UHCI)
            uint32_t bar4 = pciReadBar(device, 4);
            if (bar4 & 0x1) { // IO space
                uint16_t io_base = bar4 & 0xFFFFFFFC;
                serialWrite("usb: UHCI controller at IO base 0x");
                serialWriteHex(io_base);
                serialWrite("\n");
                g_uhci_controller_instance.setIoBase(io_base);
                g_uhci_controller = &g_uhci_controller_instance;
                g_uhci_controller->run();
            }
        }
    }
}

} // namespace

void initializeUsbHci() {
    serialWrite("usb: Initializing USB HCI\n");
    pciScan(scanUsbController, nullptr);
    if (g_uhci_controller) {
        serialWrite("usb: UHCI controller initialized\n");
    } else {
        serialWrite("usb: No UHCI controller found\n");
    }
}

bool usbHciAvailable() {
    return g_uhci_controller != nullptr;
}

// Placeholder functions
void enumerateUsbDevices() {}
void pollUsbInterrupt() {}
void simulateKeyboardEvent() {}
void simulateMouseEvent() {}

} // namespace sagami::kernel