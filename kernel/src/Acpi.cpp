#include "sagami/kernel/Acpi.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMultiboot2TagTypeAcpiOld = 14;
constexpr uint32_t kMultiboot2TagTypeAcpiNew = 15;
constexpr uint16_t kAcpiSleepEnable = 1u << 13;

struct Rsdp {
    char signature[8];
    uint8_t checksum;
    char oem_id[6];
    uint8_t revision;
    uint32_t rsdt_address;
    uint32_t length;
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} __attribute__((packed));

struct SdtHeader {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} __attribute__((packed));

struct Fadt {
    SdtHeader header;
    uint32_t firmware_ctrl;
    uint32_t dsdt;
    uint8_t reserved0;
    uint8_t preferred_pm_profile;
    uint16_t sci_int;
    uint32_t smi_cmd;
    uint8_t acpi_enable;
    uint8_t acpi_disable;
    uint8_t s4bios_req;
    uint8_t pstate_cnt;
    uint32_t pm1a_evt_blk;
    uint32_t pm1b_evt_blk;
    uint32_t pm1a_cnt_blk;
    uint32_t pm1b_cnt_blk;
} __attribute__((packed));

uint16_t g_pm1a_control_block = 0;
uint16_t g_pm1b_control_block = 0;
uint16_t g_sleep_type_a = 0;
uint16_t g_sleep_type_b = 0;
uint8_t g_sleep_type_a_raw = 0;
bool g_sleep_type_valid = false;
uint32_t g_smi_cmd = 0;
uint8_t g_acpi_enable = 0;
bool g_reduced_hardware = false;
uintptr_t g_sleep_control_address = 0;
uintptr_t g_reset_address = 0;
uint8_t g_reset_space = 0xFF;
uint8_t g_reset_value = 0;
uint8_t g_sleep_control_space = 0xFF; // GAS address space: 0 memory, 1 I/O
uint16_t g_boot_arch_flags = 0;
bool g_boot_arch_known = false;
bool g_power_ready = false;
AcpiMadtInfo g_madt;
uintptr_t g_hpet_address = 0;

bool signatureEquals(const char* signature, const char* expected, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        if (signature[i] != expected[i]) {
            return false;
        }
    }
    return true;
}

bool checksumOk(const uint8_t* bytes, uint32_t length) {
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; ++i) {
        sum = static_cast<uint8_t>(sum + bytes[i]);
    }
    return sum == 0;
}

bool validSdt(const SdtHeader* header, const char* signature) {
    // Length and address sanity before the checksum walk: a corrupt
    // or misread table must not send the walk across unmapped/MMIO
    // space. Real tables are far below these bounds.
    if (header == nullptr ||
        reinterpret_cast<uintptr_t>(header) >= (64ull << 30)) {
        return false;
    }
    return header->length >= sizeof(SdtHeader) &&
        header->length <= 16u * 1024u * 1024u &&
        signatureEquals(header->signature, signature, 4) &&
        checksumOk(reinterpret_cast<const uint8_t*>(header), header->length);
}

// Generic Address Structure at a FADT offset: address-space byte,
// then a 64-bit address at +4. Returns 0 when out of range.
uintptr_t gasAddress(const uint8_t* fadt, uint32_t fadt_length,
                     uint32_t offset, uint8_t& space_out) {
    space_out = 0xFF;
    if (offset + 12 > fadt_length) {
        return 0;
    }
    space_out = fadt[offset];
    const uint64_t address =
        *reinterpret_cast<const uint64_t*>(fadt + offset + 4);
    return address < (64ull << 30) ? static_cast<uintptr_t>(address) : 0;
}

uint8_t amlByte(const uint8_t*& cursor, const uint8_t* end) {
    if (cursor >= end) {
        return 0;
    }
    return *cursor++;
}

uint32_t amlPkgLength(const uint8_t*& cursor, const uint8_t* end) {
    if (cursor >= end) {
        return 0;
    }

    const uint8_t lead = amlByte(cursor, end);
    const uint8_t byte_count = lead >> 6;
    uint32_t length = lead & 0x3F;
    if (byte_count == 0) {
        return length;
    }

    length = lead & 0x0F;
    for (uint8_t i = 0; i < byte_count && cursor < end; ++i) {
        length |= static_cast<uint32_t>(amlByte(cursor, end)) << (4 + i * 8);
    }
    return length;
}

bool amlValue(const uint8_t*& cursor, const uint8_t* end, uint8_t& value) {
    if (cursor >= end) {
        return false;
    }

    const uint8_t opcode = amlByte(cursor, end);
    if (opcode == 0x00) {
        value = 0;
        return true;
    }
    if (opcode == 0x01) {
        value = 1;
        return true;
    }
    if (opcode == 0x0A && cursor < end) {
        value = amlByte(cursor, end);
        return true;
    }

    return false;
}

bool parseS5Package(const SdtHeader* dsdt, uint16_t& sleep_type_a, uint16_t& sleep_type_b) {
    if (!validSdt(dsdt, "DSDT")) {
        return false;
    }

    const auto* bytes = reinterpret_cast<const uint8_t*>(dsdt);
    const uint8_t* cursor = bytes + sizeof(SdtHeader);
    const uint8_t* end = bytes + dsdt->length;

    while (cursor + 5 < end) {
        if (cursor[0] != '_' || cursor[1] != 'S' || cursor[2] != '5' || cursor[3] != '_') {
            ++cursor;
            continue;
        }

        cursor += 4;
        if (cursor >= end || *cursor != 0x12) {
            continue;
        }
        ++cursor;
        const uint32_t package_length = amlPkgLength(cursor, end);
        const uint8_t* package_end = cursor + package_length;
        if (package_end > end || cursor >= package_end) {
            return false;
        }

        amlByte(cursor, package_end); // element count
        uint8_t value_a = 0;
        uint8_t value_b = 0;
        if (!amlValue(cursor, package_end, value_a) || !amlValue(cursor, package_end, value_b)) {
            return false;
        }

        sleep_type_a = static_cast<uint16_t>(value_a) << 10;
        sleep_type_b = static_cast<uint16_t>(value_b) << 10;
        return true;
    }

    return false;
}

bool setupFromFadt(const Fadt* fadt) {
    // Fields through PM1b_CNT_BLK end at offset 72.
    if (!validSdt(&fadt->header, "FACP") || fadt->header.length < 72) {
        return false;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(fadt);
    const uint32_t length = fadt->header.length;

    if (length >= 111) {
        g_boot_arch_flags =
            *reinterpret_cast<const uint16_t*>(bytes + 109);
        g_boot_arch_known = true;
    }
    if (length >= 116) {
        const uint32_t flags =
            *reinterpret_cast<const uint32_t*>(bytes + 112);
        g_reduced_hardware = (flags & (1u << 20)) != 0;
    }
    g_smi_cmd = fadt->smi_cmd;
    g_acpi_enable = fadt->acpi_enable;

    // DSDT: 32-bit field, or X_DSDT (offset 140) when that is zero,
    // as on firmware that places the DSDT above 4 GiB.
    uintptr_t dsdt = fadt->dsdt;
    if (dsdt == 0 && length >= 148) {
        const uint64_t x_dsdt =
            *reinterpret_cast<const uint64_t*>(bytes + 140);
        if (x_dsdt < (64ull << 30)) {
            dsdt = static_cast<uintptr_t>(x_dsdt);
        }
    }

    uint16_t sleep_type_a = 0;
    uint16_t sleep_type_b = 0;
    g_sleep_type_valid = dsdt != 0 &&
        parseS5Package(reinterpret_cast<const SdtHeader*>(dsdt),
                       sleep_type_a, sleep_type_b);
    g_sleep_type_a = sleep_type_a;
    g_sleep_type_b = sleep_type_b;
    g_sleep_type_a_raw = static_cast<uint8_t>(sleep_type_a >> 10);

    // PM1 control blocks: 32-bit fields, or the X_ GAS forms
    // (offsets 172/184) when those are zero.
    g_pm1a_control_block = static_cast<uint16_t>(fadt->pm1a_cnt_blk);
    g_pm1b_control_block = static_cast<uint16_t>(fadt->pm1b_cnt_blk);
    if (g_pm1a_control_block == 0) {
        uint8_t space = 0xFF;
        const uintptr_t address = gasAddress(bytes, length, 172, space);
        if (space == 1 && address != 0 && address <= 0xFFFFu) {
            g_pm1a_control_block = static_cast<uint16_t>(address);
        }
    }
    if (g_pm1b_control_block == 0) {
        uint8_t space = 0xFF;
        const uintptr_t address = gasAddress(bytes, length, 184, space);
        if (space == 1 && address != 0 && address <= 0xFFFFu) {
            g_pm1b_control_block = static_cast<uint16_t>(address);
        }
    }

    // Reset register GAS (offset 116) and value (offset 128),
    // valid when the FADT flags RESET_REG_SUP bit (10) is set.
    if (length >= 129 &&
        (*reinterpret_cast<const uint32_t*>(bytes + 112) & (1u << 10)) != 0) {
        g_reset_address = gasAddress(bytes, length, 116, g_reset_space);
        g_reset_value = bytes[128];
    }

    // ACPI-reduced hardware has no PM1 blocks; power-off goes
    // through the Sleep Control register (GAS at offset 244).
    g_sleep_control_address =
        gasAddress(bytes, length, 244, g_sleep_control_space);

    g_power_ready = g_sleep_type_valid &&
        (g_pm1a_control_block != 0 ||
         (g_reduced_hardware && g_sleep_control_address != 0 &&
          g_sleep_control_space <= 1));
    serialWrite(g_power_ready ? "acpi: power control ready\n"
                              : "acpi: power control incomplete\n");
    return g_power_ready;
}

void recordLapicId(uint32_t apic_id) {
    if (apic_id > 0xFF) {
        // x2APIC ID above the xAPIC range: counted in cpu_count but
        // cannot be addressed by the xAPIC ICR used for AP startup.
        serialWrite("acpi: MADT apic id above xAPIC range, not stored: ");
        serialWriteHex(apic_id);
        serialWrite("\n");
        return;
    }
    for (uint32_t i = 0; i < g_madt.lapic_id_count; ++i) {
        if (g_madt.lapic_ids[i] == apic_id) {
            return;
        }
    }
    if (g_madt.lapic_id_count < AcpiMadtInfo::kMaxCpus) {
        g_madt.lapic_ids[g_madt.lapic_id_count++] = static_cast<uint8_t>(apic_id);
    }
}

void parseMadt(const SdtHeader* header) {
    if (!validSdt(header, "APIC") || header->length < sizeof(SdtHeader) + 8) {
        return;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(header);
    g_madt = {};
    g_madt.present = true;
    g_madt.lapic_address = *reinterpret_cast<const uint32_t*>(bytes + sizeof(SdtHeader));

    uint32_t offset = sizeof(SdtHeader) + 8;
    while (offset + 2 <= header->length) {
        const uint8_t type = bytes[offset];
        const uint8_t length = bytes[offset + 1];
        if (length < 2 || offset + length > header->length) {
            break;
        }
        const uint8_t* entry = bytes + offset;
        if (type == 0 && length >= 8) {
            // Processor local APIC: ACPI processor UID, APIC ID, flags.
            // Flags bit 0 = enabled. (Bit 1, online capable, without
            // bit 0 is not started here.)
            if ((*reinterpret_cast<const uint32_t*>(entry + 4) & 1u) != 0) {
                ++g_madt.cpu_count;
                recordLapicId(entry[3]);
            }
        } else if (type == 9 && length >= 16) {
            // Processor local x2APIC: reserved u16, x2APIC ID u32,
            // flags u32, ACPI UID u32. Flags bit 0 = enabled.
            if ((*reinterpret_cast<const uint32_t*>(entry + 8) & 1u) != 0) {
                ++g_madt.cpu_count;
                recordLapicId(*reinterpret_cast<const uint32_t*>(entry + 4));
            }
        } else if (type == 1 && length >= 12 && g_madt.ioapic_address == 0) {
            g_madt.ioapic_address = *reinterpret_cast<const uint32_t*>(entry + 4);
            g_madt.ioapic_gsi_base = *reinterpret_cast<const uint32_t*>(entry + 8);
        } else if (type == 2 && length >= 10) {
            const uint8_t source_irq = entry[3];
            if (source_irq < 16) {
                AcpiInterruptOverride& override = g_madt.overrides[source_irq];
                override.source_irq = source_irq;
                override.gsi = *reinterpret_cast<const uint32_t*>(entry + 4);
                override.flags = *reinterpret_cast<const uint16_t*>(entry + 8);
                override.present = true;
            }
        } else if (type == 5 && length >= 12) {
            g_madt.lapic_address =
                static_cast<uintptr_t>(*reinterpret_cast<const uint64_t*>(entry + 4));
        }
        offset += length;
    }
    serialWrite("acpi: MADT cpus=");
    serialWriteHex(g_madt.cpu_count);
    serialWrite(" lapic=");
    serialWriteHex(g_madt.lapic_address);
    serialWrite(" ioapic=");
    serialWriteHex(g_madt.ioapic_address);
    serialWrite("\n");
}

void parseHpet(const SdtHeader* header) {
    // HPET table: header, event timer block id, generic address
    // structure (12 bytes, address at +4), then numbering fields.
    if (!validSdt(header, "HPET") || header->length < sizeof(SdtHeader) + 4 + 12) {
        return;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(header);
    if (bytes[sizeof(SdtHeader) + 4] != 0) {
        return; // address space must be system memory
    }
    g_hpet_address = static_cast<uintptr_t>(
        *reinterpret_cast<const uint64_t*>(bytes + sizeof(SdtHeader) + 8));
    serialWrite("acpi: HPET at ");
    serialWriteHex(g_hpet_address);
    serialWrite("\n");
}

void visitTable(const SdtHeader* header) {
    if (header == nullptr || header->length < sizeof(SdtHeader)) {
        return;
    }
    if (validSdt(header, "FACP")) {
        setupFromFadt(reinterpret_cast<const Fadt*>(header));
    } else if (validSdt(header, "APIC")) {
        parseMadt(header);
    } else if (validSdt(header, "HPET")) {
        parseHpet(header);
    }
}

bool setupFromRsdt(const SdtHeader* rsdt) {
    if (!validSdt(rsdt, "RSDT")) {
        return false;
    }

    const uint32_t entries = (rsdt->length - sizeof(SdtHeader)) / sizeof(uint32_t);
    const auto* entry = reinterpret_cast<const uint32_t*>(reinterpret_cast<const uint8_t*>(rsdt) + sizeof(SdtHeader));
    for (uint32_t i = 0; i < entries; ++i) {
        visitTable(reinterpret_cast<const SdtHeader*>(static_cast<uintptr_t>(entry[i])));
    }
    return g_power_ready;
}

bool setupFromXsdt(const SdtHeader* xsdt) {
    if (!validSdt(xsdt, "XSDT")) {
        return false;
    }

    const uint32_t entries = (xsdt->length - sizeof(SdtHeader)) / sizeof(uint64_t);
    const auto* entry = reinterpret_cast<const uint64_t*>(reinterpret_cast<const uint8_t*>(xsdt) + sizeof(SdtHeader));
    for (uint32_t i = 0; i < entries; ++i) {
        visitTable(reinterpret_cast<const SdtHeader*>(static_cast<uintptr_t>(entry[i])));
    }
    return g_power_ready;
}

bool setupFromRsdp(const Rsdp* rsdp) {
    if (rsdp == nullptr || !signatureEquals(rsdp->signature, "RSD PTR ", 8) || !checksumOk(reinterpret_cast<const uint8_t*>(rsdp), 20)) {
        return false;
    }

    if (rsdp->revision >= 2 && rsdp->xsdt_address != 0 &&
        rsdp->length >= 36 && rsdp->length <= 4096) {
        if (checksumOk(reinterpret_cast<const uint8_t*>(rsdp), rsdp->length)) {
            if (setupFromXsdt(reinterpret_cast<const SdtHeader*>(static_cast<uintptr_t>(rsdp->xsdt_address)))) {
                return true;
            }
        }
    }

    if (rsdp->rsdt_address != 0) {
        return setupFromRsdt(reinterpret_cast<const SdtHeader*>(static_cast<uintptr_t>(rsdp->rsdt_address)));
    }

    return false;
}

} // namespace

void initializeAcpiPower(const Multiboot2Info* multiboot_info) {
    g_power_ready = false;
    g_sleep_type_valid = false;
    g_boot_arch_known = false;
    g_boot_arch_flags = 0;
    g_reduced_hardware = false;
    g_madt = {};
    g_hpet_address = 0;
    if (multiboot_info == nullptr) {
        return;
    }

    const uintptr_t start = reinterpret_cast<uintptr_t>(multiboot_info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(multiboot_info) + multiboot_info->total_size;
    for (uintptr_t scan = start; scan + sizeof(Multiboot2Tag) <= end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd ||
            tag->size < sizeof(Multiboot2Tag)) {
            break;
        }
        if ((tag->type == kMultiboot2TagTypeAcpiOld || tag->type == kMultiboot2TagTypeAcpiNew) && tag->size > sizeof(Multiboot2Tag)) {
            const auto* rsdp = reinterpret_cast<const Rsdp*>(scan + sizeof(Multiboot2Tag));
            if (setupFromRsdp(rsdp)) {
                return;
            }
        }
        scan += (tag->size + 7u) & ~static_cast<uintptr_t>(7u);
    }

    serialWrite("acpi: power control unavailable\n");
}

const AcpiMadtInfo& acpiMadtInfo() {
    return g_madt;
}

uintptr_t acpiHpetAddress() {
    return g_hpet_address;
}

bool acpiPowerReady() {
    return g_power_ready;
}

bool acpiBootArchKnown() {
    return g_boot_arch_known;
}

uint16_t acpiBootArchFlags() {
    return g_boot_arch_flags;
}

bool acpiHwReduced() {
    return g_reduced_hardware;
}

bool acpiReset() {
    if (g_reset_address == 0) {
        return false;
    }
    if (g_reset_space == 0) {
        *reinterpret_cast<volatile uint8_t*>(g_reset_address) =
            g_reset_value;
        return true;
    }
    if (g_reset_space == 1 && g_reset_address <= 0xFFFFu) {
        out8(static_cast<uint16_t>(g_reset_address), g_reset_value);
        return true;
    }
    return false;
}

bool acpiPowerOff() {
    if (!g_power_ready) {
        return false;
    }

    if (g_reduced_hardware && g_pm1a_control_block == 0) {
        // Sleep Control register: SLP_TYP in bits 4:2, SLP_EN bit 5.
        const uint8_t value = static_cast<uint8_t>(
            ((g_sleep_type_a_raw & 0x7u) << 2) | (1u << 5));
        if (g_sleep_control_space == 0) {
            *reinterpret_cast<volatile uint8_t*>(g_sleep_control_address) =
                value;
            return true;
        }
        if (g_sleep_control_space == 1 &&
            g_sleep_control_address <= 0xFFFFu) {
            out8(static_cast<uint16_t>(g_sleep_control_address), value);
            return true;
        }
        return false;
    }
    if (g_pm1a_control_block == 0) {
        return false;
    }

    // Firmware may leave the machine in legacy mode (SCI_EN clear),
    // in which case SLP_EN is ignored. Ask for ACPI mode through
    // SMI_CMD and wait, bounded, for SCI_EN.
    if ((in16(g_pm1a_control_block) & 1u) == 0 &&
        g_smi_cmd != 0 && g_smi_cmd <= 0xFFFFu && g_acpi_enable != 0) {
        out8(static_cast<uint16_t>(g_smi_cmd), g_acpi_enable);
        for (uint32_t spin = 0; spin < 100000; ++spin) {
            if ((in16(g_pm1a_control_block) & 1u) != 0) {
                break;
            }
            ioWait();
        }
    }

    out16(g_pm1a_control_block, g_sleep_type_a | kAcpiSleepEnable);
    if (g_pm1b_control_block != 0) {
        out16(g_pm1b_control_block, g_sleep_type_b | kAcpiSleepEnable);
    }
    return true;
}

} // namespace sagami::kernel
