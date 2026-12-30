#pragma once

#include "sagami/kernel/Multiboot.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct AcpiInterruptOverride {
    uint8_t source_irq = 0;
    uint32_t gsi = 0;
    uint16_t flags = 0;
    bool present = false;
};

struct AcpiMadtInfo {
    bool present = false;
    uintptr_t lapic_address = 0;
    uintptr_t ioapic_address = 0;
    uint32_t ioapic_gsi_base = 0;
    uint32_t cpu_count = 0;
    AcpiInterruptOverride overrides[16] {};
};

// Parses the ACPI tables reachable from the Multiboot2 RSDP tags:
// FADT (power), MADT (APIC topology) and HPET.
void initializeAcpiPower(const Multiboot2Info* multiboot_info);
[[nodiscard]] bool acpiPowerReady();
bool acpiPowerOff();
const AcpiMadtInfo& acpiMadtInfo();
uintptr_t acpiHpetAddress();

} // namespace sagami::kernel
