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
    // Upper bound on stored APIC IDs; cpu_count still counts every
    // enabled processor in the MADT even past this cap.
    static constexpr uint32_t kMaxCpus = 64;

    bool present = false;
    uintptr_t lapic_address = 0;
    uintptr_t ioapic_address = 0;
    uint32_t ioapic_gsi_base = 0;
    uint32_t cpu_count = 0;
    // APIC IDs of enabled processors (MADT type 0, plus type 9 x2APIC
    // entries whose ID fits in 8 bits), deduplicated, in MADT order.
    // Includes the boot processor; lapic_id_count <= kMaxCpus.
    uint8_t lapic_ids[kMaxCpus] {};
    uint32_t lapic_id_count = 0;
    AcpiInterruptOverride overrides[16] {};
};

// IAPC_BOOT_ARCH flags (FADT offset 109). Firmware uses these to say
// which legacy devices do not exist; probing for them anyway can hang
// or touch unrelated ports on ACPI-reduced machines.
constexpr uint16_t kAcpiBootArch8042 = 1u << 1;
constexpr uint16_t kAcpiBootArchNoVga = 1u << 2;
constexpr uint16_t kAcpiBootArchNoRtc = 1u << 5;

// Parses the ACPI tables reachable from the Multiboot2 RSDP tags:
// FADT (power), MADT (APIC topology) and HPET.
void initializeAcpiPower(const Multiboot2Info* multiboot_info);
// True when a FADT supplied IAPC_BOOT_ARCH; flags are only meaningful
// then (absent ACPI must not be read as "no legacy devices").
[[nodiscard]] bool acpiBootArchKnown();
[[nodiscard]] uint16_t acpiBootArchFlags();
// HW_REDUCED_ACPI: no legacy 8042/RTC/VGA/PIT hardware at all.
// IAPC_BOOT_ARCH alone is not trusted for the 8042 decision: many
// BIOS FADTs (including QEMU/SeaBIOS) leave it zero while a PS/2
// controller is present and working.
[[nodiscard]] bool acpiHwReduced();
[[nodiscard]] bool acpiPowerReady();
bool acpiPowerOff();
// ACPI reset register (FADT RESET_REG), false when not described.
bool acpiReset();
const AcpiMadtInfo& acpiMadtInfo();
uintptr_t acpiHpetAddress();

} // namespace sagami::kernel
