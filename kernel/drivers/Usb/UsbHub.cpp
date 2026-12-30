#include "UsbInternal.hpp"

#include "sagami/kernel/Pit.hpp"

// USB hub class driver: hub descriptor, port power, downstream reset
// and recursive enumeration, plus connect/disconnect handling. The
// hub's status-change interrupt endpoint is armed when present and
// triggers an immediate port scan; GET_PORT_STATUS polling throttled
// to about 10 Hz runs regardless as a fallback.
//
// Speed translation: a full/low-speed device behind a high-speed hub
// on EHCI needs split transactions through the hub's transaction
// translator. That is not implemented, so such children are logged
// and left unenumerated on EHCI. UHCI/OHCI hubs and xHCI (which
// handles TT scheduling in hardware) enumerate mixed speeds normally.

namespace sagami::kernel {
namespace {

// Hub class requests and feature selectors (USB 2.0 spec, ch. 11).
constexpr uint8_t kReqGetStatus = 0;
constexpr uint8_t kReqClearFeature = 1;
constexpr uint8_t kReqSetFeature = 3;
constexpr uint8_t kReqGetDescriptor = 6;
constexpr uint16_t kFeaturePortEnable = 1;
constexpr uint16_t kFeaturePortReset = 4;
constexpr uint16_t kFeaturePortPower = 8;
constexpr uint16_t kFeatureCPortConnection = 16;
constexpr uint16_t kFeatureCPortEnable = 17;
constexpr uint16_t kFeatureCPortOverCurrent = 19;
constexpr uint16_t kFeatureCPortReset = 20;

// wPortStatus bits.
constexpr uint16_t kPortConnection = 1u << 0;
constexpr uint16_t kPortEnable = 1u << 1;
constexpr uint16_t kPortOverCurrent = 1u << 3;
constexpr uint16_t kPortReset = 1u << 4;
constexpr uint16_t kPortPower = 1u << 8;
constexpr uint16_t kPortLowSpeed = 1u << 9;
constexpr uint16_t kPortHighSpeed = 1u << 10;
// wPortChange bits.
constexpr uint16_t kChangeConnection = 1u << 0;
constexpr uint16_t kChangeEnable = 1u << 1;
constexpr uint16_t kChangeOverCurrent = 1u << 3;
constexpr uint16_t kChangeReset = 1u << 4;

bool getPortStatus(UsbDevice& hub, uint32_t port, uint16_t& status,
                   uint16_t& change) {
    uint8_t buffer[4] = {};
    uint32_t actual = 0;
    if (!usbControl(hub, 0xA3, kReqGetStatus, 0,
                    static_cast<uint16_t>(port + 1), buffer, 4, &actual) ||
        actual < 4) {
        return false;
    }
    status = usbReadLe16(buffer);
    change = usbReadLe16(buffer + 2);
    return true;
}

bool setPortFeature(UsbDevice& hub, uint32_t port, uint16_t feature) {
    return usbControl(hub, 0x23, kReqSetFeature, feature,
                      static_cast<uint16_t>(port + 1), nullptr, 0, nullptr);
}

bool clearPortFeature(UsbDevice& hub, uint32_t port, uint16_t feature) {
    return usbControl(hub, 0x23, kReqClearFeature, feature,
                      static_cast<uint16_t>(port + 1), nullptr, 0, nullptr);
}

void clearPortChanges(UsbDevice& hub, uint32_t port, uint16_t change) {
    if ((change & kChangeConnection) != 0) {
        clearPortFeature(hub, port, kFeatureCPortConnection);
    }
    if ((change & kChangeEnable) != 0) {
        clearPortFeature(hub, port, kFeatureCPortEnable);
    }
    if ((change & kChangeOverCurrent) != 0) {
        clearPortFeature(hub, port, kFeatureCPortOverCurrent);
    }
    if ((change & kChangeReset) != 0) {
        clearPortFeature(hub, port, kFeatureCPortReset);
    }
}

UsbSpeed childSpeed(const UsbDevice& hub, uint16_t status) {
    if ((status & kPortLowSpeed) != 0) {
        return UsbSpeed::Low;
    }
    if ((status & kPortHighSpeed) != 0) {
        return UsbSpeed::High;
    }
    // A super-speed hub reports neither bit for SS children; the port
    // status of a USB3 hub uses different speed bits, which the xHCI
    // root-port path handles. Behind a hub we only get here on
    // UHCI/OHCI/EHCI, where no bit means full speed.
    (void)hub;
    return UsbSpeed::Full;
}

// Resets one downstream port and enumerates whatever is attached.
void enumerateHubPort(UsbDevice& hub, uint32_t port) {
    uint16_t status = 0;
    uint16_t change = 0;
    if (!getPortStatus(hub, port, status, change)) {
        return;
    }
    if ((status & kPortConnection) == 0) {
        clearPortChanges(hub, port, change);
        hub.hub_port_blocked[port] = false;
        return;
    }
    if ((status & kPortOverCurrent) != 0) {
        usbLogDevice(hub, "hub port over-current, port left disabled\n");
        clearPortChanges(hub, port, change);
        return;
    }
    if (!setPortFeature(hub, port, kFeaturePortReset)) {
        usbLogDevice(hub, "hub port reset request failed\n");
        return;
    }
    bool reset_done = false;
    for (uint32_t i = 0; i < 50; ++i) {
        usbDelayMs(10);
        if (!getPortStatus(hub, port, status, change)) {
            break;
        }
        if ((status & kPortReset) == 0) {
            reset_done = true;
            break;
        }
    }
    clearPortChanges(hub, port, change);
    if (!reset_done || (status & kPortConnection) == 0 ||
        (status & kPortEnable) == 0) {
        usbLogDevice(hub, "hub port did not enable after reset\n");
        return;
    }
    const UsbSpeed speed = childSpeed(hub, status);
    UsbController* controller = usbControllerAt(hub.controller);
    if (controller != nullptr &&
        controller->kind == UsbControllerKind::Ehci &&
        hub.speed == UsbSpeed::High && speed != UsbSpeed::High) {
        usbLogDevice(hub,
                     "full/low-speed device behind high-speed hub needs "
                     "EHCI split transactions (not implemented), skipped\n");
        hub.hub_port_blocked[port] = true;
        return;
    }
    usbEnumerate(hub.controller, hub.index, static_cast<uint8_t>(port),
                 speed);
}

} // namespace

bool usbHubClaim(UsbDevice& device) {
    if (device.claim_interface >= 0) {
        UsbInterface& iface = device.interfaces[device.claim_interface];
        for (uint32_t i = 0; i < iface.endpoint_count; ++i) {
            const UsbEndpoint& endpoint = iface.endpoints[i];
            if ((endpoint.address & 0x80u) != 0 && endpoint.type == 3) {
                device.interrupt_ep = endpoint; // status-change pipe
            }
        }
    }

    // Hub descriptor, two steps for the exact length.
    uint8_t descriptor[32] = {};
    uint32_t actual = 0;
    if (!usbControl(device, 0xA0, kReqGetDescriptor, 0x2900, 0, descriptor, 2,
                    &actual) ||
        actual < 2 || descriptor[0] < 7) {
        usbLogDevice(device, "GET_DESCRIPTOR(hub) failed\n");
        return false;
    }
    uint32_t length = descriptor[0];
    if (length > sizeof(descriptor)) {
        length = sizeof(descriptor);
    }
    if (!usbControl(device, 0xA0, kReqGetDescriptor, 0x2900, 0, descriptor,
                    length, &actual) ||
        actual < 7) {
        usbLogDevice(device, "GET_DESCRIPTOR(hub) failed\n");
        return false;
    }
    uint32_t ports = descriptor[2];
    if (ports > kUsbMaxHubPorts) {
        usbLogDevice(device, "hub has more ports than supported, extra "
                              "ports ignored\n");
        ports = kUsbMaxHubPorts;
    }
    device.hub_ports = static_cast<uint8_t>(ports);
    device.hub_power_delay_ms = static_cast<uint32_t>(descriptor[5]) * 2;

    usbLogDevice(device, "hub claimed, ports=");
    usbLogDec(ports);
    usbLog("\n");

    for (uint32_t port = 0; port < ports; ++port) {
        setPortFeature(device, port, kFeaturePortPower);
    }
    usbDelayMs(device.hub_power_delay_ms + 20);
    for (uint32_t port = 0; port < ports; ++port) {
        uint16_t status = 0;
        uint16_t change = 0;
        if (getPortStatus(device, port, status, change) &&
            (status & kPortConnection) != 0) {
            enumerateHubPort(device, port);
        } else {
            clearPortChanges(device, port, change);
        }
    }
    if (device.interrupt_ep.present) {
        UsbController* controller = usbControllerAt(device.controller);
        if (controller != nullptr &&
            controller->ops->asyncInStart(*controller, device)) {
            device.async_armed = true;
        } else {
            usbLogDevice(device,
                         "hub status endpoint could not be queued; "
                         "polling only\n");
        }
    }
    return true;
}

namespace {

void pollHubPorts(UsbDevice& device) {

    for (uint32_t port = 0; port < device.hub_ports; ++port) {
        uint16_t status = 0;
        uint16_t change = 0;
        if (!getPortStatus(device, port, status, change)) {
            continue;
        }
        const bool connected = (status & kPortConnection) != 0;
        const int32_t child = usbChildOf(device.index,
                                         static_cast<uint8_t>(port));
        if (child >= 0 && !connected) {
            usbDisconnectDevice(child);
            device.hub_port_blocked[port] = false;
            clearPortChanges(device, port, change);
            continue;
        }
        if (child < 0 && connected && !device.hub_port_blocked[port] &&
            (change & kChangeConnection) != 0) {
            if ((status & kPortPower) == 0) {
                setPortFeature(device, port, kFeaturePortPower);
                usbDelayMs(device.hub_power_delay_ms + 20);
            }
            enumerateHubPort(device, port); // blocks; see Usb.hpp
            continue;
        }
        if (!connected) {
            device.hub_port_blocked[port] = false;
        }
        if (change != 0) {
            clearPortChanges(device, port, change);
        }
    }
}

} // namespace

void usbHubPoll(UsbDevice& device) {
    bool force = false;
    if (device.async_armed) {
        UsbController* controller = usbControllerAt(device.controller);
        if (controller != nullptr) {
            uint8_t report[64] = {};
            uint32_t length = 0;
            const int result = controller->ops->asyncInPoll(
                *controller, device, report, sizeof(report), &length);
            if (result != 0) {
                device.async_armed = false;
                force = true; // status change (or error): scan now
                if (result < 0) {
                    usbClearHalt(device, device.interrupt_ep);
                }
                if (device.present &&
                    controller->ops->asyncInStart(*controller, device)) {
                    device.async_armed = true;
                }
            }
        }
    }
    // About 10 Hz at the 120 Hz timer tick, with a call-count fallback
    // for contexts where the timer is not running yet.
    const uint32_t now = static_cast<uint32_t>(timerTicks());
    ++device.hub_poll_calls;
    if (!force && now - device.hub_last_poll_tick < 12 &&
        device.hub_poll_calls < 50000) {
        return;
    }
    device.hub_last_poll_tick = now;
    device.hub_poll_calls = 0;
    pollHubPorts(device);
}

} // namespace sagami::kernel
