#pragma once

#include "sagami/kernel/Pci.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Common, vendor-neutral GPU information gathered from PCI
// configuration space only. Nothing here touches MMIO, changes a
// register, or proves the GPU can be driven: it is the detailed
// inventory a future driver initialisation step checks first.
//
// Conventional capabilities (PM, MSI, PCIe, MSI-X) live in the
// first 256 bytes of config space and are readable through the
// legacy CF8/CFC mechanism this kernel uses. PCIe *extended*
// capabilities (Resizable BAR 0x15, AER, SR-IOV, ...) start at
// offset 0x100 and need ECAM/MMCONFIG access, which this kernel
// does not implement yet (no ACPI MCFG parsing). They are
// therefore reported as not accessible / unknown, never as
// absent: "rebar=unknown (no ECAM)" is the honest answer, and a
// large aperture BAR stays a hint, not proof of ReBAR or VRAM.

struct PciCapabilityInfo {
    // The status register advertised a capability list and the
    // walk terminated normally. malformed is set when the chain
    // loops, leaves the 0x40..0xFC window, or runs past the walk
    // limit; fields decoded before that point are still kept.
    bool list_present = false;
    bool malformed = false;
    uint8_t count = 0;
    uint8_t ids[16] {};
    uint8_t offsets[16] {};

    // Power Management (capability 0x01).
    bool pm_present = false;
    uint8_t pm_version = 0;
    uint8_t pm_power_state = 0; // PMCSR bits 1:0, 0 = D0
    bool pm_pme_supported = false;

    // MSI (capability 0x05). Presence does not mean interrupts
    // are configured; enabled reflects the firmware/OS state we
    // found, and this kernel does not program MSI yet.
    bool msi_present = false;
    bool msi_enabled = false;
    bool msi_64bit = false;
    uint8_t msi_multiple_message_capable = 0; // log2 count field
    uint8_t msi_multiple_message_enable = 0;

    // MSI-X (capability 0x11).
    bool msix_present = false;
    bool msix_enabled = false;
    bool msix_function_masked = false;
    uint16_t msix_table_size = 0; // entries, field value + 1

    // PCI Express (capability 0x10). Link fields are only marked
    // known when the link capability register decodes to a
    // non-zero speed and width; integrated endpoints may leave
    // them zero, which is reported as unknown, not as a 0-width
    // link.
    bool pcie_present = false;
    uint8_t pcie_version = 0;
    uint8_t pcie_device_type = 0;
    bool link_known = false;
    uint8_t link_max_speed = 0;     // raw encoding, 1 = 2.5 GT/s
    uint8_t link_max_width = 0;
    uint8_t link_current_speed = 0; // raw encoding
    uint8_t link_current_width = 0;
    bool link_training = false;
    bool link_dll_active = false;

    // Extended capabilities cannot be read without ECAM. These
    // stay false until MCFG parsing exists; do not read them as
    // "feature absent".
    bool extended_caps_accessible = false;
    bool rebar_known = false;
    bool rebar_present = false;
};

// Pure parser over a 256-byte config-space snapshot, so it can be
// unit-tested on the host with synthetic config images. Reads
// only; never writes.
[[nodiscard]] PciCapabilityInfo parsePciCapabilities(
    const uint8_t config[256]);

// Read the device's 256-byte config space through CF8/CFC and
// parse it. Read-only.
[[nodiscard]] PciCapabilityInfo probePciCapabilities(
    const PciDevice& device);

// Human-readable link speed for the raw PCIe encoding, or
// "unknown" for encodings this code does not name.
[[nodiscard]] const char* pciLinkSpeedName(uint8_t raw_speed);

// One-line serial summary, prefixed by the caller, e.g.
// "caps=PM(D0) MSI(off) MSI-X(16,off) PCIe2.0 link=8GT/s x16
//  ext-caps=unknown(no ECAM) rebar=unknown\n".
void logPciCapabilities(const char* prefix,
                        const PciCapabilityInfo& caps);

// Command-register decode shared by the GPU reports: which of
// I/O decode, memory decode, bus mastering and INTx-disable the
// firmware left enabled. Reporting only; nothing is changed.
struct PciCommandState {
    bool io_decode = false;
    bool memory_decode = false;
    bool bus_master = false;
    bool intx_disabled = false;
};
[[nodiscard]] inline PciCommandState decodePciCommand(uint16_t command) {
    return {(command & 0x0001u) != 0, (command & 0x0002u) != 0,
            (command & 0x0004u) != 0, (command & 0x0400u) != 0};
}

} // namespace sagami::kernel
