#pragma once

#include <stdint.h>

namespace sagami::kernel {

// USB host stack: UHCI / EHCI / OHCI / xHCI controllers (whichever PCI
// provides), hub expansion, boot-protocol HID keyboard/mouse, USB mass
// storage (Bulk-Only Transport + SCSI) and CDC-ACM serial devices.
//
// Everything is polled; no IRQ handler is installed for any controller.
// initializeUsb() must be called after initializePhysicalMemory() (DMA
// buffers come from allocateFrames()). usbPoll() must be called from
// normal kernel context, not from an interrupt handler: a newly attached
// device is enumerated synchronously inside it, which blocks for the
// port-reset and descriptor transfers. The legacy initializeUhci() /
// uhciPoll() entry points forward here, so existing callers drive the
// whole stack.

enum class UsbSpeed : uint8_t {
    Low,
    Full,
    High,
    Super,
};

enum class UsbControllerKind : uint8_t {
    Uhci,
    Ehci,
    Ohci,
    Xhci,
};

struct UsbDeviceInfo {
    bool present = false;
    UsbControllerKind controller = UsbControllerKind::Uhci;
    int32_t parent = -1; // index of the parent hub, -1 on a root port
    uint8_t port = 0;    // root-hub or hub port (0-based)
    uint8_t address = 0; // assigned USB address on its controller
    UsbSpeed speed = UsbSpeed::Full;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    uint8_t device_class = 0;
    bool hid_keyboard = false;
    bool hid_mouse = false;
    bool hub = false;
    bool mass_storage = false;
    bool cdc_acm = false; // CDC-ACM serial (FTDI sets serial only)
    bool serial = false;  // any claimed USB serial device
    bool printer = false;
    uint32_t storage_block_size = 0;  // mass storage only
    uint64_t storage_block_count = 0; // mass storage only
};

// Brings up every supported USB host controller found on PCI and
// enumerates attached devices. Returns true when at least one controller
// was left running, even if no device is attached.
bool initializeUsb();
[[nodiscard]] bool usbAvailable();
[[nodiscard]] bool usbControllerRunning(UsbControllerKind kind);
// Enumerated devices across all controllers, hubs included.
[[nodiscard]] uint32_t usbDeviceCount();
[[nodiscard]] bool usbDeviceAt(uint32_t index, UsbDeviceInfo& out);
// Process HID reports, CDC-ACM input and connect/disconnect changes on
// root and hub ports. Returns the number of HID reports decoded.
uint32_t usbPoll();

// Mass storage, addressed by storage index (0 = first claimed device).
[[nodiscard]] uint32_t usbStorageCount();
[[nodiscard]] bool usbStorageInfo(uint32_t index, uint32_t& block_size,
                                  uint64_t& block_count);
bool usbStorageReadSectors(uint32_t index, uint64_t lba, uint32_t count,
                           uint8_t* buffer);
bool usbStorageWriteSectors(uint32_t index, uint64_t lba, uint32_t count,
                            const uint8_t* buffer);
// SYNCHRONIZE CACHE: flush the device write cache.
bool usbStorageFlush(uint32_t index);

// USB printer, addressed by printer index. Status byte follows the
// printer class spec (bit 5 = paper empty, bit 4 = selected,
// bit 3 = not error).
[[nodiscard]] uint32_t usbPrinterCount();
bool usbPrinterWrite(uint32_t index, const uint8_t* buffer, uint32_t length);
bool usbPrinterStatus(uint32_t index, uint8_t& status);

// CDC-ACM serial, addressed by serial index (0 = first claimed device).
// Received bytes are buffered by usbPoll(); reads drain that buffer.
[[nodiscard]] uint32_t usbSerialCount();
[[nodiscard]] uint32_t usbSerialAvailable(uint32_t index);
uint32_t usbSerialRead(uint32_t index, uint8_t* buffer, uint32_t length);
bool usbSerialWrite(uint32_t index, const uint8_t* buffer, uint32_t length);

} // namespace sagami::kernel
