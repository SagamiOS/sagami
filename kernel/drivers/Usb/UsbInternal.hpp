#pragma once

// Shared internals of the USB stack: the device model, the host
// controller operations table, and the class-driver hooks. Only the
// translation units in this directory include this header.

#include "sagami/kernel/Usb.hpp"

#include <stdint.h>

namespace sagami::kernel {

constexpr uint32_t kUsbMaxDevices = 32;
constexpr uint32_t kUsbMaxControllers = 12;
constexpr uint32_t kUsbMaxInterfaces = 6;
constexpr uint32_t kUsbMaxEndpoints = 4;
constexpr uint32_t kUsbMaxHubPorts = 8;
constexpr uint32_t kUsbMaxControlData = 512;
constexpr uint32_t kUsbCdcRxCapacity = 256;

enum class UsbClaim : uint8_t {
    None,
    HidKeyboard,
    HidMouse,
    Hub,
    MassStorage,
    Serial,
    Printer,
};

struct UsbEndpoint {
    bool present = false;
    uint8_t address = 0; // includes the direction bit (0x80 = IN)
    uint8_t type = 0;    // 0 control, 1 isochronous, 2 bulk, 3 interrupt
    uint16_t max_packet = 0;
    uint8_t interval = 0;
    bool toggle = false; // data toggle for the next packet
};

struct UsbInterface {
    bool present = false;
    uint8_t number = 0;
    uint8_t alternate = 0;
    uint8_t class_code = 0;
    uint8_t subclass = 0;
    uint8_t protocol = 0;
    UsbEndpoint endpoints[kUsbMaxEndpoints] {};
    uint8_t endpoint_count = 0;
    uint16_t hid_report_length = 0; // from the HID descriptor, if any
};

struct UsbController;

struct UsbDevice {
    bool present = false;
    int32_t index = -1;
    int32_t controller = -1; // index into the controller registry
    int32_t parent = -1;     // parent hub device index, -1 on root port
    uint8_t port = 0;
    uint8_t address = 0;
    UsbSpeed speed = UsbSpeed::Full;
    uint8_t ep0_max_packet = 8;
    uint16_t vendor_id = 0;
    uint16_t product_id = 0;
    uint8_t device_class = 0;
    uint8_t device_subclass = 0;
    uint8_t device_protocol = 0;
    uint8_t configuration_value = 0;
    UsbInterface interfaces[kUsbMaxInterfaces] {};
    uint8_t interface_count = 0;

    UsbClaim claim = UsbClaim::None;
    int32_t claim_interface = -1; // index into interfaces[]
    UsbEndpoint interrupt_ep {};  // HID / hub status endpoint
    UsbEndpoint bulk_in {};
    UsbEndpoint bulk_out {};
    bool async_armed = false; // interrupt_ep transfer is queued

    // HID state: boot keyboard keys, plus report-protocol pointer
    // fields parsed from the report descriptor (tablet/mouse).
    uint8_t previous_keys[6] = {};
    bool caps_lock = false;
    bool hid_report_protocol = false;
    bool hid_absolute = false;
    int32_t hid_x_offset = -1;
    uint32_t hid_x_size = 0;
    int32_t hid_x_logical_max = 0;
    int32_t hid_y_offset = -1;
    uint32_t hid_y_size = 0;
    int32_t hid_y_logical_max = 0;
    int32_t hid_button_offset = -1;
    int32_t hid_wheel_offset = -1;
    uint32_t hid_wheel_size = 0;
    int32_t hid_previous_x = 0;
    int32_t hid_previous_y = 0;
    bool hid_previous_valid = false;

    // Hub state.
    uint8_t hub_ports = 0;
    uint32_t hub_power_delay_ms = 0;
    uint32_t hub_last_poll_tick = 0;
    uint32_t hub_poll_calls = 0;
    bool hub_port_blocked[kUsbMaxHubPorts] = {}; // unsupported child speed

    // Mass-storage state.
    uint8_t storage_lun = 0;
    uint32_t storage_tag = 0;
    uint32_t storage_block_size = 0;
    uint64_t storage_block_count = 0;

    // Serial (CDC-ACM / FTDI) state: receive ring filled by usbPoll().
    bool serial_ftdi = false;
    uint8_t cdc_rx[kUsbCdcRxCapacity] = {};
    uint32_t cdc_rx_head = 0;
    uint32_t cdc_rx_tail = 0;
    uint32_t cdc_last_poll_tick = 0;
    uint32_t cdc_poll_calls = 0;

    // Controller-private state (xHCI slot id, OHCI/EHCI queue links...).
    uint32_t ctrl_private[4] = {};
};

// Host controller operations. control/bulk are synchronous and copy
// through controller-owned DMA bounce buffers, so caller buffers only
// need to be ordinary kernel memory. bulk timeout_ms == 0 means the
// controller's long default; a short timeout is used to poll CDC-ACM
// input without blocking on NAKs, and a timed-out bulk IN leaves the
// endpoint toggle untouched. asyncIn* queues one interrupt-IN report
// transfer on device.interrupt_ep; asyncInPoll returns 1 when a report
// completed (the endpoint is then stopped and must be re-armed), 0 when
// still pending, and -1 on error.
struct UsbHostOps {
    bool (*control)(UsbController& controller, UsbDevice& device,
                    const uint8_t setup[8], uint8_t* data, uint32_t length,
                    uint32_t* actual_length) = nullptr;
    bool (*bulk)(UsbController& controller, UsbDevice& device,
                 UsbEndpoint& endpoint, uint8_t* data, uint32_t length,
                 uint32_t* actual_length, uint32_t timeout_ms) = nullptr;
    bool (*asyncInStart)(UsbController& controller, UsbDevice& device) = nullptr;
    int (*asyncInPoll)(UsbController& controller, UsbDevice& device,
                       uint8_t* buffer, uint32_t capacity,
                       uint32_t* length) = nullptr;
    void (*asyncInStop)(UsbController& controller, UsbDevice& device) = nullptr;
    void (*pollRoot)(UsbController& controller) = nullptr;
    // Optional hooks for controllers whose addressing model differs
    // from plain SET_ADDRESS (xHCI). prepareDevice runs before the
    // first descriptor read, setAddress replaces the standard request,
    // configureEndpoints runs after SET_CONFIGURATION and claim
    // selection, clearHalt replaces CLEAR_FEATURE(ENDPOINT_HALT), and
    // releaseDevice runs when the device goes away.
    bool (*prepareDevice)(UsbController& controller, UsbDevice& device) = nullptr;
    bool (*setAddress)(UsbController& controller, UsbDevice& device,
                       uint8_t address) = nullptr;
    bool (*configureEndpoints)(UsbController& controller, UsbDevice& device) = nullptr;
    bool (*clearHalt)(UsbController& controller, UsbDevice& device,
                      UsbEndpoint& endpoint) = nullptr;
    void (*releaseDevice)(UsbController& controller, UsbDevice& device) = nullptr;
};

struct UsbController {
    bool present = false;
    bool running = false;
    UsbControllerKind kind = UsbControllerKind::Uhci;
    const char* name = "usb";
    const UsbHostOps* ops = nullptr;
    void* priv = nullptr; // controller-driver instance state
    uint8_t root_ports = 0;
    uint8_t next_address = 1;
    // Root-port child device index per port, -1 when empty. Sized for
    // the widest root hub we drive (xHCI); unused entries stay -1.
    int32_t root_child[32] = {}; // xHCI root hubs can exceed 15 ports
};

// --- Core (UsbCore.cpp) -------------------------------------------------

int32_t usbRegisterController(UsbControllerKind kind, const char* name,
                              const UsbHostOps* ops, void* priv,
                              uint8_t root_ports);
UsbController* usbControllerAt(int32_t index);
UsbDevice* usbDeviceSlot(int32_t index);
// Enumerates a device that has just been reset on a root port
// (parent == -1) or a hub port. Returns the device index or -1.
int32_t usbEnumerate(int32_t controller, int32_t parent, uint8_t port,
                     UsbSpeed speed);
// Tears down a device and its whole subtree (hub children first).
void usbDisconnectDevice(int32_t index);
int32_t usbChildOf(int32_t parent, uint8_t port);

bool usbControl(UsbDevice& device, uint8_t request_type, uint8_t request,
                uint16_t value, uint16_t index, uint8_t* data,
                uint32_t length, uint32_t* actual_length);
bool usbBulk(UsbDevice& device, UsbEndpoint& endpoint, uint8_t* data,
             uint32_t length, uint32_t* actual_length, uint32_t timeout_ms);
bool usbClearHalt(UsbDevice& device, UsbEndpoint& endpoint);

void usbLog(const char* text);
void usbLogDevice(const UsbDevice& device, const char* text);
void usbLogHex(uint32_t value, uint32_t digits);
void usbLogDec(uint32_t value);
void usbDelayUs(uint32_t microseconds);
void usbDelayMs(uint32_t milliseconds);
uint16_t usbReadLe16(const uint8_t* bytes);
uint32_t usbReadLe32(const uint8_t* bytes);

// --- Class drivers --------------------------------------------------------

// UsbHid.cpp: claim check during enumeration + report decoding.
bool usbHidClaim(UsbDevice& device);
void usbHidDecode(UsbDevice& device, const uint8_t* report, uint32_t length);

// UsbHub.cpp
bool usbHubClaim(UsbDevice& device);
void usbHubPoll(UsbDevice& device);

// UsbStorage.cpp
bool usbStorageClaim(UsbDevice& device);

// UsbPrinter.cpp
bool usbPrinterClaim(UsbDevice& device);

// UsbSerial.cpp
bool usbSerialClaim(UsbDevice& device);
void usbSerialPoll(UsbDevice& device);

// --- Host controllers -----------------------------------------------------
// Each scans PCI for its own prog-if, registers every instance found,
// enumerates root ports, and returns how many controllers are running.
// initializeUsb() calls them in xHCI, EHCI, OHCI, UHCI order so that
// EHCI companion-port routing is settled before UHCI enumerates.
uint32_t usbInitXhci();
uint32_t usbInitEhci();
uint32_t usbInitOhci();
uint32_t usbInitUhci();

} // namespace sagami::kernel
