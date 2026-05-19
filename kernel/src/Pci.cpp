#include "sagami/kernel/Pci.hpp"

#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {
namespace {

constexpr uint16_t kPciConfigAddress = 0xCF8;
constexpr uint16_t kPciConfigData = 0xCFC;

uint32_t pciAddress(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset) {
    return 0x80000000u |
        (static_cast<uint32_t>(bus) << 16) |
        (static_cast<uint32_t>(slot) << 11) |
        (static_cast<uint32_t>(function) << 8) |
        (offset & 0xFCu);
}

} // namespace

uint32_t pciReadConfig32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset) {
    out32(kPciConfigAddress, pciAddress(bus, slot, function, offset));
    return in32(kPciConfigData);
}

void pciWriteConfig32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset, uint32_t value) {
    out32(kPciConfigAddress, pciAddress(bus, slot, function, offset));
    out32(kPciConfigData, value);
}

uint16_t pciReadConfig16(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset) {
    const uint32_t value = pciReadConfig32(bus, slot, function, offset);
    return static_cast<uint16_t>((value >> ((offset & 2u) * 8u)) & 0xFFFFu);
}

void pciScan(PciScanCallback callback, void* context) {
    if (callback == nullptr) {
        return;
    }

    for (uint16_t bus = 0; bus < 256; ++bus) {
        for (uint8_t slot = 0; slot < 32; ++slot) {
            for (uint8_t function = 0; function < 8; ++function) {
                const uint16_t vendor = pciReadConfig16(static_cast<uint8_t>(bus), slot, function, 0x00);
                if (vendor == 0xFFFF) {
                    if (function == 0) {
                        break;
                    }
                    continue;
                }

                const uint16_t device_id = pciReadConfig16(static_cast<uint8_t>(bus), slot, function, 0x02);
                const uint32_t class_info = pciReadConfig32(static_cast<uint8_t>(bus), slot, function, 0x08);
                const uint8_t header_type = static_cast<uint8_t>((pciReadConfig32(static_cast<uint8_t>(bus), slot, function, 0x0C) >> 16) & 0xFFu);
                PciDevice device {
                    .bus = static_cast<uint8_t>(bus),
                    .slot = slot,
                    .function = function,
                    .vendor_id = vendor,
                    .device_id = device_id,
                    .class_code = static_cast<uint8_t>((class_info >> 24) & 0xFFu),
                    .subclass = static_cast<uint8_t>((class_info >> 16) & 0xFFu),
                    .prog_if = static_cast<uint8_t>((class_info >> 8) & 0xFFu),
                    .revision_id = static_cast<uint8_t>(class_info & 0xFFu),
                    .header_type = header_type,
                };
                callback(device, context);

                if (function == 0) {
                    if ((header_type & 0x80u) == 0) {
                        break;
                    }
                }
            }
        }
    }
}

uint32_t pciReadBar(const PciDevice& device, uint8_t bar_index) {
    if (bar_index >= 6) {
        return 0;
    }
    return pciReadConfig32(device.bus, device.slot, device.function, static_cast<uint8_t>(0x10 + bar_index * 4));
}

} // namespace sagami::kernel
