#include "sagami/kernel/GpuInfo.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {
namespace {

uint16_t read16(const uint8_t* config, uint32_t offset) {
    return static_cast<uint16_t>(config[offset] |
                                 (config[offset + 1] << 8));
}
uint32_t read32(const uint8_t* config, uint32_t offset) {
    return static_cast<uint32_t>(read16(config, offset)) |
           (static_cast<uint32_t>(read16(config, offset + 2)) << 16);
}

void decodePm(const uint8_t* config, uint8_t offset,
              PciCapabilityInfo& info) {
    if (offset + 6 > 256) {
        info.malformed = true;
        return;
    }
    const uint16_t pmc = read16(config, offset + 2);
    const uint16_t pmcsr = read16(config, offset + 4);
    info.pm_present = true;
    info.pm_version = static_cast<uint8_t>(pmc & 0x7u);
    info.pm_pme_supported = (pmc & 0xF800u) != 0;
    info.pm_power_state = static_cast<uint8_t>(pmcsr & 0x3u);
}

void decodeMsi(const uint8_t* config, uint8_t offset,
               PciCapabilityInfo& info) {
    if (offset + 4 > 256) {
        info.malformed = true;
        return;
    }
    const uint16_t control = read16(config, offset + 2);
    info.msi_present = true;
    info.msi_enabled = (control & 0x0001u) != 0;
    info.msi_multiple_message_capable =
        static_cast<uint8_t>((control >> 1) & 0x7u);
    info.msi_multiple_message_enable =
        static_cast<uint8_t>((control >> 4) & 0x7u);
    info.msi_64bit = (control & 0x0080u) != 0;
}

void decodeMsix(const uint8_t* config, uint8_t offset,
                PciCapabilityInfo& info) {
    if (offset + 4 > 256) {
        info.malformed = true;
        return;
    }
    const uint16_t control = read16(config, offset + 2);
    info.msix_present = true;
    info.msix_table_size =
        static_cast<uint16_t>((control & 0x07FFu) + 1u);
    info.msix_function_masked = (control & 0x4000u) != 0;
    info.msix_enabled = (control & 0x8000u) != 0;
}

void decodePcie(const uint8_t* config, uint8_t offset,
                PciCapabilityInfo& info) {
    // Link capability/status sit at +0x0C/+0x12 within the PCIe
    // capability. A capability truncated by the end of config
    // space is malformed, not partially trusted.
    if (offset + 0x14 > 256) {
        info.malformed = true;
        return;
    }
    const uint16_t caps = read16(config, offset + 2);
    info.pcie_present = true;
    info.pcie_version = static_cast<uint8_t>(caps & 0xFu);
    info.pcie_device_type = static_cast<uint8_t>((caps >> 4) & 0xFu);
    const uint32_t link_cap = read32(config, offset + 0x0C);
    const uint16_t link_status = read16(config, offset + 0x12);
    info.link_max_speed = static_cast<uint8_t>(link_cap & 0xFu);
    info.link_max_width =
        static_cast<uint8_t>((link_cap >> 4) & 0x3Fu);
    info.link_current_speed =
        static_cast<uint8_t>(link_status & 0xFu);
    info.link_current_width =
        static_cast<uint8_t>((link_status >> 4) & 0x3Fu);
    info.link_training = (link_status & 0x0800u) != 0;
    info.link_dll_active = (link_status & 0x2000u) != 0;
    // Integrated endpoints may report zeroed link registers;
    // that is "unknown", not a negotiated 0-width link.
    info.link_known = info.link_max_speed != 0 &&
                      info.link_max_width != 0 &&
                      info.link_current_speed != 0 &&
                      info.link_current_width != 0;
}

#ifndef SAGAMI_HOST_TEST
void writeDecimal(uint64_t value) {
    char buffer[20] {};
    uint32_t index = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && index < sizeof(buffer)) {
        buffer[index++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (index > 0) {
        char text[2] {buffer[--index], '\0'};
        serialWrite(text);
    }
}
#endif

} // namespace

PciCapabilityInfo parsePciCapabilities(const uint8_t config[256]) {
    PciCapabilityInfo info {};
    if (config == nullptr) {
        info.malformed = true;
        return info;
    }
    const uint16_t status = read16(config, 0x06);
    if ((status & 0x0010u) == 0) {
        return info; // no capability list advertised
    }
    info.list_present = true;
    uint32_t offset = config[0x34] & 0xFCu;
    bool visited[64] {}; // one bit per dword offset in 0x40..0xFC
    for (uint32_t step = 0; step < 48; ++step) {
        if (offset == 0) {
            return info; // normal termination
        }
        if (offset < 0x40 || offset > 0xFC) {
            info.malformed = true;
            return info;
        }
        const uint32_t slot = (offset - 0x40) / 4;
        if (visited[slot]) {
            info.malformed = true; // loop in the chain
            return info;
        }
        visited[slot] = true;
        const uint8_t id = config[offset];
        const uint8_t next = config[offset + 1] & 0xFCu;
        if (info.count < 16) {
            info.ids[info.count] = id;
            info.offsets[info.count] = static_cast<uint8_t>(offset);
            ++info.count;
        }
        switch (id) {
        case 0x01:
            decodePm(config, static_cast<uint8_t>(offset), info);
            break;
        case 0x05:
            decodeMsi(config, static_cast<uint8_t>(offset), info);
            break;
        case 0x10:
            decodePcie(config, static_cast<uint8_t>(offset), info);
            break;
        case 0x11:
            decodeMsix(config, static_cast<uint8_t>(offset), info);
            break;
        default:
            break; // recorded by ID, not decoded
        }
        offset = next;
    }
    info.malformed = true; // chain longer than any real device
    return info;
}

PciCapabilityInfo probePciCapabilities(const PciDevice& device) {
    uint8_t config[256] {};
    for (uint32_t offset = 0; offset < 256; offset += 4) {
        const uint32_t value = pciReadConfig32(
            device.bus, device.slot, device.function,
            static_cast<uint8_t>(offset));
        config[offset] = static_cast<uint8_t>(value);
        config[offset + 1] = static_cast<uint8_t>(value >> 8);
        config[offset + 2] = static_cast<uint8_t>(value >> 16);
        config[offset + 3] = static_cast<uint8_t>(value >> 24);
    }
    return parsePciCapabilities(config);
}

const char* pciLinkSpeedName(uint8_t raw_speed) {
    switch (raw_speed) {
    case 1: return "2.5GT/s";
    case 2: return "5GT/s";
    case 3: return "8GT/s";
    case 4: return "16GT/s";
    case 5: return "32GT/s";
    case 6: return "64GT/s";
    default: return "unknown";
    }
}

void logPciCapabilities(const char* prefix,
                        const PciCapabilityInfo& caps) {
#ifdef SAGAMI_HOST_TEST
    (void)prefix;
    (void)caps;
#else
    serialWrite(prefix);
    serialWrite("caps=");
    if (!caps.list_present) {
        serialWrite("none");
    } else {
        bool first = true;
        auto separator = [&]() {
            if (!first) {
                serialWrite(" ");
            }
            first = false;
        };
        if (caps.pm_present) {
            separator();
            serialWrite("PM(D");
            writeDecimal(caps.pm_power_state);
            serialWrite(")");
        }
        if (caps.msi_present) {
            separator();
            serialWrite(caps.msi_enabled ? "MSI(on)" : "MSI(off)");
        }
        if (caps.msix_present) {
            separator();
            serialWrite("MSI-X(");
            writeDecimal(caps.msix_table_size);
            serialWrite(caps.msix_enabled ? ",on)" : ",off)");
        }
        if (caps.pcie_present) {
            separator();
            serialWrite("PCIe");
            writeDecimal(caps.pcie_version);
        }
        if (first) {
            serialWrite("other");
        }
        if (caps.malformed) {
            serialWrite(" malformed-chain");
        }
    }
    if (caps.pcie_present) {
        serialWrite(" link=");
        if (caps.link_known) {
            serialWrite(pciLinkSpeedName(caps.link_current_speed));
            serialWrite(" x");
            writeDecimal(caps.link_current_width);
            serialWrite(" (max ");
            serialWrite(pciLinkSpeedName(caps.link_max_speed));
            serialWrite(" x");
            writeDecimal(caps.link_max_width);
            serialWrite(")");
        } else {
            serialWrite("unknown");
        }
    }
    // Extended capabilities need ECAM, which is not implemented;
    // say unknown rather than implying the features are absent.
    serialWrite(" ext-caps=unknown(no ECAM) rebar=unknown\n");
#endif
}

} // namespace sagami::kernel
