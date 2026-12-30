#include "sagami/kernel/UsbHci.hpp"

#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {
namespace {

// USB host controllers are detected and reported, but there is no
// enumeration or transfer driver yet. Nothing here pretends otherwise:
// usbHciAvailable() stays false until a real driver exists.
uint32_t g_controller_count = 0;

const char* controllerName(uint8_t prog_if) {
    switch (prog_if) {
    case 0x00:
        return "UHCI";
    case 0x10:
        return "OHCI";
    case 0x20:
        return "EHCI";
    case 0x30:
        return "xHCI";
    default:
        return "unknown";
    }
}

void scanUsbController(const PciDevice& device, void*) {
    if (device.class_code != 0x0C || device.subclass != 0x03) {
        return;
    }
    ++g_controller_count;
    serialWrite("usb: ");
    serialWrite(controllerName(device.prog_if));
    serialWrite(" controller detected vendor=");
    serialWriteHex(device.vendor_id);
    serialWrite(" device=");
    serialWriteHex(device.device_id);
    serialWrite(" (no driver yet)\n");
}

} // namespace

void initializeUsbHci() {
    g_controller_count = 0;
    pciScan(scanUsbController, nullptr);
    if (g_controller_count == 0) {
        serialWrite("usb: no host controller found\n");
    }
}

bool usbHciAvailable() {
    return false;
}

uint32_t usbControllerCount() {
    return g_controller_count;
}

} // namespace sagami::kernel
