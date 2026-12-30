#pragma once

#include <stdint.h>

namespace sagami::kernel {

struct PciDevice {
    uint8_t bus = 0;
    uint8_t slot = 0;
    uint8_t function = 0;
    uint16_t vendor_id = 0xFFFF;
    uint16_t device_id = 0xFFFF;
    uint8_t class_code = 0;
    uint8_t subclass = 0;
    uint8_t prog_if = 0;
    uint8_t revision_id = 0;
    uint8_t header_type = 0;
};

using PciScanCallback = void (*)(const PciDevice& device, void* context);

uint32_t pciReadConfig32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset);
void pciWriteConfig32(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset, uint32_t value);
uint16_t pciReadConfig16(uint8_t bus, uint8_t slot, uint8_t function, uint8_t offset);
void pciScan(PciScanCallback callback, void* context);
uint32_t pciReadBar(const PciDevice& device, uint8_t bar_index);
// Returns the base of a memory BAR, assigning an address first when
// firmware left it unassigned. UEFI firmware commonly assigns BARs
// only to devices it uses itself (boot disk, display, keyboard),
// so an xHCI/HDA controller can arrive with BAR0 == 0; BIOS usually
// assigns everything. Assignment is limited to root-bus devices,
// whose decode does not depend on a bridge window. Returns 0 when
// the BAR is not a memory BAR or no window could be found.
uintptr_t pciEnsureMemoryBar(const PciDevice& device, uint8_t bar_index);
// Same for an I/O BAR (UHCI). Returns 0 on failure.
uint16_t pciEnsureIoBar(const PciDevice& device, uint8_t bar_index);

} // namespace sagami::kernel
