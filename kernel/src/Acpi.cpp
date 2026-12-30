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
    return header != nullptr &&
        header->length >= sizeof(SdtHeader) &&
        signatureEquals(header->signature, signature, 4) &&
        checksumOk(reinterpret_cast<const uint8_t*>(header), header->length);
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
    if (!validSdt(&fadt->header, "FACP") || fadt->pm1a_cnt_blk == 0 || fadt->dsdt == 0) {
        return false;
    }

    uint16_t sleep_type_a = 0;
    uint16_t sleep_type_b = 0;
    parseS5Package(reinterpret_cast<const SdtHeader*>(static_cast<uintptr_t>(fadt->dsdt)), sleep_type_a, sleep_type_b);

    g_pm1a_control_block = static_cast<uint16_t>(fadt->pm1a_cnt_blk);
    g_pm1b_control_block = static_cast<uint16_t>(fadt->pm1b_cnt_blk);
    g_sleep_type_a = sleep_type_a;
    g_sleep_type_b = sleep_type_b;
    g_power_ready = true;
    serialWrite("acpi: power control ready\n");
    return true;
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

    if (rsdp->revision >= 2 && rsdp->xsdt_address != 0) {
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
    g_madt = {};
    g_hpet_address = 0;
    if (multiboot_info == nullptr) {
        return;
    }

    const uintptr_t start = reinterpret_cast<uintptr_t>(multiboot_info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(multiboot_info) + multiboot_info->total_size;
    for (uintptr_t scan = start; scan < end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd) {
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

bool acpiPowerOff() {
    if (!g_power_ready || g_pm1a_control_block == 0) {
        return false;
    }

    out16(g_pm1a_control_block, g_sleep_type_a | kAcpiSleepEnable);
    if (g_pm1b_control_block != 0) {
        out16(g_pm1b_control_block, g_sleep_type_b | kAcpiSleepEnable);
    }
    return true;
}

} // namespace sagami::kernel
