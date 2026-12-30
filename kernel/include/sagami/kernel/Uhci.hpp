#pragma once

#include <stdint.h>

namespace sagami::kernel {

// UHCI (USB 1.1, PCI class 0x0C subclass 0x03 prog-if 0x00) host driver.
//
// Scope, honestly: the first UHCI controller found is driven by polling
// (no IRQ handler is installed). Its two root-hub ports are reset and
// enumerated (device/configuration descriptors, SET_ADDRESS,
// SET_CONFIGURATION). Boot-protocol HID keyboards and mice get an
// interrupt-IN endpoint polled by uhciPoll(); decoded reports are pushed
// into inputQueue() as Key/MousePacket events. Hubs, mass storage and
// every other device class are enumerated and logged but have no driver,
// and OHCI/EHCI/xHCI controllers are not touched by this driver at all.
//
// initializeUhci() must be called after initializePhysicalMemory() (DMA
// buffers come from allocateFrames()). uhciPoll() must be called from
// normal kernel context, not from an interrupt handler: a newly attached
// device is enumerated synchronously inside it, which blocks for the
// port-reset and descriptor transfers.

struct UhciDeviceInfo {
    bool present = false;
    uint8_t port = 0;          // root-hub port, 0 or 1
    uint8_t address = 0;       // assigned USB address
    bool low_speed = false;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    uint8_t device_class = 0;
    bool hid_keyboard = false; // boot keyboard claimed, reports decoded
    bool hid_mouse = false;    // boot mouse claimed, reports decoded
};

// Returns true when a UHCI controller was found and left running,
// even if no device is attached.
bool initializeUhci();
[[nodiscard]] bool uhciAvailable();
// Enumerated root-port devices (at most two; hubs are not expanded).
[[nodiscard]] uint32_t uhciDeviceCount();
[[nodiscard]] bool uhciDeviceAt(uint32_t index, UhciDeviceInfo& out);
// Process completed HID interrupt reports and root-port connect/disconnect
// changes. Returns the number of HID reports decoded by this call.
uint32_t uhciPoll();

} // namespace sagami::kernel
