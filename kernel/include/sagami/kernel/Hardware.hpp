#pragma once

#include "sagami/kernel/Pci.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class HardwareCategory : uint8_t {
    Unknown = 0,
    Storage,
    Usb,
    Network,
    Audio,
    Display,
    Bridge,
};

struct HardwareDevice {
    HardwareCategory category = HardwareCategory::Unknown;
    PciDevice pci;
    const char* driver = "unknown";
    const char* description = "Unknown PCI device";
    bool supported = false;
};

void initializeHardwareDevices();
[[nodiscard]] uint32_t hardwareDeviceCount();
[[nodiscard]] bool hardwareDeviceAt(uint32_t index, HardwareDevice& out);
uint32_t formatHardwareDeviceList(char* out, uint32_t capacity);
[[nodiscard]] const char* hardwareCategoryName(HardwareCategory category);

} // namespace sagami::kernel
