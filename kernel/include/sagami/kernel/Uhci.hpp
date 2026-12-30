#pragma once

#include "sagami/kernel/Usb.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Legacy UHCI entry points. The implementation now lives in the shared
// USB stack (see Usb.hpp): initializeUhci() brings up every supported
// host controller (UHCI/EHCI/OHCI/xHCI) and uhciPoll() polls all of
// them, so existing callers need no changes. The device list below is
// filtered to devices attached through a UHCI controller; use
// usbDeviceAt() for the full list including hub children.

struct UhciDeviceInfo {
    bool present = false;
    uint8_t port = 0;          // root-hub or hub port, 0-based
    int32_t parent = -1;       // parent hub device index, -1 on root port
    uint8_t address = 0;       // assigned USB address
    bool low_speed = false;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    uint8_t device_class = 0;
    bool hid_keyboard = false; // boot keyboard claimed, reports decoded
    bool hid_mouse = false;    // boot mouse claimed, reports decoded
    bool hub = false;          // hub claimed, downstream ports expanded
    bool mass_storage = false; // BOT/SCSI storage claimed
    bool cdc_acm = false;      // CDC-ACM serial claimed
};

// Returns true when at least one USB host controller was found and left
// running, even if no device is attached.
bool initializeUhci();
[[nodiscard]] bool uhciAvailable();
// Enumerated devices on UHCI controllers, hub children included.
[[nodiscard]] uint32_t uhciDeviceCount();
[[nodiscard]] bool uhciDeviceAt(uint32_t index, UhciDeviceInfo& out);
// Process completed HID interrupt reports and connect/disconnect
// changes. Returns the number of HID reports decoded by this call.
uint32_t uhciPoll();

} // namespace sagami::kernel
