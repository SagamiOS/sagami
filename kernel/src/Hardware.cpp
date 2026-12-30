#include "sagami/kernel/Hardware.hpp"

#include "sagami/kernel/Ahci.hpp"
#include "sagami/kernel/Hda.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Uhci.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMaxHardwareDevices = 64;
HardwareDevice g_devices[kMaxHardwareDevices];
uint32_t g_device_count = 0;

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text != nullptr && text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendHexNibble(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    if (index + 1 >= capacity) {
        return;
    }
    value &= 0x0F;
    out[index++] = static_cast<char>(value < 10 ? '0' + value : 'A' + value - 10);
    out[index] = '\0';
}

void appendHex8(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    appendHexNibble(out, index, capacity, value >> 4);
    appendHexNibble(out, index, capacity, value);
}

void appendHex16(char* out, uint32_t& index, uint32_t capacity, uint16_t value) {
    appendHex8(out, index, capacity, static_cast<uint8_t>(value >> 8));
    appendHex8(out, index, capacity, static_cast<uint8_t>(value));
}

const char* usbControllerName(uint8_t prog_if) {
    switch (prog_if) {
    case 0x00:
        return "USB UHCI controller";
    case 0x10:
        return "USB OHCI controller";
    case 0x20:
        return "USB EHCI controller";
    case 0x30:
        return "USB xHCI controller";
    default:
        return "USB controller";
    }
}

HardwareDevice classifyDevice(const PciDevice& pci) {
    HardwareDevice device {};
    device.pci = pci;

    switch (pci.class_code) {
    case 0x01:
        device.category = HardwareCategory::Storage;
        if (pci.subclass == 0x01) {
            device.driver = "ide";
            device.description = "IDE/PATA storage controller";
            device.supported = true;
        } else if (pci.subclass == 0x06 && pci.prog_if == 0x01) {
            device.driver = "ahci";
            device.description = "AHCI SATA storage controller";
            device.supported = ahciAvailable();
        } else if (pci.subclass == 0x06) {
            device.driver = "sata";
            device.description = "SATA storage controller";
        } else if (pci.subclass == 0x08) {
            device.driver = "nvme";
            device.description = "NVMe storage controller";
        } else {
            device.driver = "storage";
            device.description = "Mass storage controller";
        }
        break;
    case 0x02:
        device.category = HardwareCategory::Network;
        if (pci.vendor_id == 0x8086 && pci.subclass == 0x00) {
            device.driver = "e1000";
            device.description = "Intel e1000 Ethernet controller";
            device.supported = true;
        } else {
            device.driver = pci.subclass == 0x00 ? "ethernet" : "network";
            device.description = pci.subclass == 0x00 ? "Ethernet network controller" : "Network controller";
            device.supported = false;
        }
        break;
    case 0x03:
        device.category = HardwareCategory::Display;
        device.driver = "gpu";
        device.description = pci.subclass == 0x00 ? "VGA compatible display controller" : "Display controller";
        device.supported = true;
        break;
    case 0x04:
        device.category = HardwareCategory::Audio;
        if (pci.subclass == 0x03) {
            device.driver = "hda";
            device.description = "High Definition Audio controller";
            device.supported = hdaAvailable();
        } else if (pci.subclass == 0x01) {
            device.driver = "audio";
            device.description = "Multimedia audio controller";
        } else {
            device.driver = "multimedia";
            device.description = "Multimedia controller";
        }
        break;
    case 0x06:
        device.category = HardwareCategory::Bridge;
        device.driver = "bridge";
        device.description = "PCI bridge device";
        break;
    case 0x0C:
        if (pci.subclass == 0x03) {
            device.category = HardwareCategory::Usb;
            device.driver = pci.prog_if == 0x30 ? "xhci" :
                            pci.prog_if == 0x20 ? "ehci" :
                            pci.prog_if == 0x10 ? "ohci" :
                            pci.prog_if == 0x00 ? "uhci" : "usb";
            device.description = usbControllerName(pci.prog_if);
            device.supported = pci.prog_if == 0x00 && uhciAvailable();
        }
        break;
    default:
        break;
    }

    return device;
}

bool shouldTrack(const HardwareDevice& device) {
    return device.category != HardwareCategory::Unknown;
}

void addDevice(const HardwareDevice& device) {
    if (g_device_count >= kMaxHardwareDevices || !shouldTrack(device)) {
        return;
    }
    g_devices[g_device_count++] = device;
}

void scanCallback(const PciDevice& pci, void*) {
    addDevice(classifyDevice(pci));
}

} // namespace

void initializeHardwareDevices() {
    g_device_count = 0;
    pciScan(scanCallback, nullptr);
    serialWrite("hardware: pci device scan complete\n");
}

uint32_t hardwareDeviceCount() {
    return g_device_count;
}

bool hardwareDeviceAt(uint32_t index, HardwareDevice& out) {
    if (index >= g_device_count) {
        return false;
    }
    out = g_devices[index];
    return true;
}

const char* hardwareCategoryName(HardwareCategory category) {
    switch (category) {
    case HardwareCategory::Storage:
        return "storage";
    case HardwareCategory::Usb:
        return "usb";
    case HardwareCategory::Network:
        return "network";
    case HardwareCategory::Audio:
        return "audio";
    case HardwareCategory::Display:
        return "display";
    case HardwareCategory::Bridge:
        return "bridge";
    default:
        return "unknown";
    }
}

uint32_t formatHardwareDeviceList(char* out, uint32_t capacity) {
    if (capacity == 0) {
        return 0;
    }

    uint32_t index = 0;
    appendText(out, index, capacity, "BUS DEV FN VID:DID CLASS SUB IF CATEGORY DRIVER STATUS DESCRIPTION\n");
    for (uint32_t i = 0; i < g_device_count; ++i) {
        const HardwareDevice& device = g_devices[i];
        appendHex8(out, index, capacity, device.pci.bus);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.slot);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.function);
        appendText(out, index, capacity, " ");
        appendHex16(out, index, capacity, device.pci.vendor_id);
        appendText(out, index, capacity, ":");
        appendHex16(out, index, capacity, device.pci.device_id);
        appendText(out, index, capacity, " ");
        appendHex8(out, index, capacity, device.pci.class_code);
        appendText(out, index, capacity, "    ");
        appendHex8(out, index, capacity, device.pci.subclass);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.prog_if);
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, hardwareCategoryName(device.category));
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.driver);
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.supported ? "driver" : "detected");
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.description);
        appendText(out, index, capacity, "\n");
    }
    return index;
}

} // namespace sagami::kernel
