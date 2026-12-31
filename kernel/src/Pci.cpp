#include "sagami/kernel/Pci.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Serial.hpp"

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

namespace {

// Bump allocators for firmware-unassigned BARs. The memory window
// stays below the local/IO APIC and HPET addresses; candidates are
// checked against every BAR firmware did assign.
uintptr_t g_mmio_next = 0xD0000000u;
constexpr uintptr_t kMmioWindowEnd = 0xFEC00000u;
uint32_t g_io_next = 0xC000u;
constexpr uint32_t kIoWindowEnd = 0xF000u;

uint64_t barSize(uint32_t mask, bool io) {
    const uint32_t address_mask = io ? (mask & ~0x3u) : (mask & ~0xFu);
    if (address_mask == 0) {
        return 0;
    }
    return static_cast<uint64_t>(~address_mask) + 1u;
}

// True when [base, base+size) overlaps any assigned BAR of any
// device other than the one being assigned.
bool rangeOverlapsAssignedBar(const PciDevice& self, bool io,
                              uint64_t base, uint64_t size) {
    struct Context {
        const PciDevice* self;
        bool io;
        uint64_t base;
        uint64_t size;
        bool overlap;
    } context {&self, io, base, size, false};
    pciScan([](const PciDevice& device, void* raw) {
        auto* ctx = static_cast<Context*>(raw);
        if (ctx->overlap ||
            (device.bus == ctx->self->bus &&
             device.slot == ctx->self->slot &&
             device.function == ctx->self->function)) {
            return;
        }
        if ((device.header_type & 0x7Fu) != 0) {
            return; // bridge BARs are windows, not device registers
        }
        for (uint8_t i = 0; i < 6; ++i) {
            const uint32_t bar = pciReadBar(device, i);
            const bool bar_io = (bar & 0x1u) != 0;
            if (bar_io != ctx->io) {
                if (!bar_io && ((bar >> 1) & 0x3u) == 0x2u) {
                    ++i; // skip 64-bit high half
                }
                continue;
            }
            uint64_t other_base = bar & (bar_io ? ~0x3u : ~0xFu);
            if (!bar_io && ((bar >> 1) & 0x3u) == 0x2u) {
                other_base |= static_cast<uint64_t>(pciReadBar(device, i + 1)) << 32;
                ++i;
            }
            if (other_base == 0) {
                continue;
            }
            // Assume at most 256 MiB per BAR for overlap purposes;
            // probing every size would need decode toggling.
            constexpr uint64_t kAssumedBarSize = 0x10000000ull;
            if (ctx->base < other_base + kAssumedBarSize &&
                other_base < ctx->base + ctx->size) {
                ctx->overlap = true;
                return;
            }
        }
    }, &context);
    return context.overlap;
}

uint32_t probeBarMask(const PciDevice& device, uint8_t bar_index,
                      uint32_t original) {
    // Disable I/O + memory decode while sizing so the all-ones
    // value is never decoded as an address.
    const uint32_t command =
        pciReadConfig32(device.bus, device.slot, device.function, 0x04);
    pciWriteConfig32(device.bus, device.slot, device.function, 0x04,
                     command & ~0x3u);
    const uint8_t offset = static_cast<uint8_t>(0x10 + bar_index * 4);
    pciWriteConfig32(device.bus, device.slot, device.function, offset,
                     0xFFFFFFFFu);
    const uint32_t mask =
        pciReadConfig32(device.bus, device.slot, device.function, offset);
    pciWriteConfig32(device.bus, device.slot, device.function, offset,
                     original);
    pciWriteConfig32(device.bus, device.slot, device.function, 0x04,
                     command);
    return mask;
}

} // namespace

bool pciProbeBar(const PciDevice& device, uint8_t bar_index, PciBarInfo& out) {
    out = {};
    if (bar_index >= 6 || (device.header_type & 0x7Fu) != 0) {
        return false;
    }
    const uint8_t offset = static_cast<uint8_t>(0x10 + bar_index * 4);
    const uint32_t original =
        pciReadConfig32(device.bus, device.slot, device.function, offset);
    const bool io = (original & 0x1u) != 0;
    const bool is64 = !io && ((original >> 1) & 0x3u) == 0x2u;
    if (is64 && bar_index + 1 >= 6) {
        return false;
    }
    const uint32_t original_high = is64
        ? pciReadConfig32(device.bus, device.slot, device.function,
                          static_cast<uint8_t>(offset + 4))
        : 0;

    // Size with decode disabled so the all-ones probe value is
    // never decoded as an address, then restore everything.
    const uint32_t command =
        pciReadConfig32(device.bus, device.slot, device.function, 0x04);
    pciWriteConfig32(device.bus, device.slot, device.function, 0x04,
                     command & ~0x3u);
    pciWriteConfig32(device.bus, device.slot, device.function, offset,
                     0xFFFFFFFFu);
    if (is64) {
        pciWriteConfig32(device.bus, device.slot, device.function,
                         static_cast<uint8_t>(offset + 4), 0xFFFFFFFFu);
    }
    const uint32_t mask =
        pciReadConfig32(device.bus, device.slot, device.function, offset);
    const uint32_t mask_high = is64
        ? pciReadConfig32(device.bus, device.slot, device.function,
                          static_cast<uint8_t>(offset + 4))
        : 0;
    if (is64) {
        pciWriteConfig32(device.bus, device.slot, device.function,
                         static_cast<uint8_t>(offset + 4), original_high);
    }
    pciWriteConfig32(device.bus, device.slot, device.function, offset,
                     original);
    pciWriteConfig32(device.bus, device.slot, device.function, 0x04,
                     command);

    if (pciReadConfig32(device.bus, device.slot, device.function, offset) !=
            original ||
        (is64 && pciReadConfig32(device.bus, device.slot, device.function,
                                 static_cast<uint8_t>(offset + 4)) !=
                     original_high)) {
        serialWrite("pci: BAR probe restore mismatch\n");
    }

    const uint64_t address_mask = io
        ? static_cast<uint64_t>(mask & ~0x3u)
        : ((static_cast<uint64_t>(mask_high) << 32) | (mask & ~0xFu));
    if (address_mask == 0) {
        return false; // BAR not implemented
    }
    out.io = io;
    out.is64 = is64;
    out.prefetchable = !io && (original & 0x8u) != 0;
    out.base = io ? static_cast<uint64_t>(original & ~0x3u)
                  : ((static_cast<uint64_t>(original_high) << 32) |
                     (original & ~0xFu));
    // 32-bit BARs size in 32-bit arithmetic; only a 64-bit BAR's
    // mask spans the full 64 bits.
    out.size = is64 ? (~address_mask + 1u)
                    : static_cast<uint64_t>(
                          static_cast<uint32_t>(~address_mask) + 1u);
    out.size_known = out.size != 0;
    return true;
}

uintptr_t pciEnsureMemoryBar(const PciDevice& device, uint8_t bar_index) {
    if (bar_index >= 6) {
        return 0;
    }
    const uint32_t bar = pciReadBar(device, bar_index);
    if ((bar & 0x1u) != 0) {
        return 0; // I/O BAR
    }
    const bool is64 = ((bar >> 1) & 0x3u) == 0x2u;
    uintptr_t base = bar & ~0xFu;
    if (is64 && bar_index + 1 < 6) {
        base |= static_cast<uintptr_t>(pciReadBar(device, bar_index + 1)) << 32;
    }
    // The kernel identity map covers the first 64 GiB. UEFI
    // firmware with Above-4G decoding often places 64-bit BARs far
    // above that (OVMF puts xHCI at 0xC000000000); touching such a
    // BAR would fault, so relocate it into the low window instead.
    if (base != 0 && base < 0x1000000000ull) {
        return base;
    }
    if (device.bus != 0) {
        return 0; // behind a bridge: window coverage unknown
    }
    const uint64_t size = barSize(probeBarMask(device, bar_index, bar), false);
    if (size == 0 || size > 0x10000000ull) {
        return 0;
    }
    uintptr_t candidate = g_mmio_next;
    const uintptr_t alignment = static_cast<uintptr_t>(size);
    candidate = (candidate + alignment - 1) & ~(alignment - 1);
    while (candidate + size <= kMmioWindowEnd &&
           rangeOverlapsAssignedBar(device, false, candidate, size)) {
        candidate += 0x10000000u;
        candidate = (candidate + alignment - 1) & ~(alignment - 1);
    }
    if (candidate + size > kMmioWindowEnd) {
        return 0;
    }
    const uint8_t offset = static_cast<uint8_t>(0x10 + bar_index * 4);
    pciWriteConfig32(device.bus, device.slot, device.function, offset,
                     static_cast<uint32_t>(candidate) | (bar & 0xFu));
    if (is64 && bar_index + 1 < 6) {
        pciWriteConfig32(device.bus, device.slot, device.function,
                         static_cast<uint8_t>(offset + 4), 0);
    }
    g_mmio_next = candidate + static_cast<uintptr_t>(size);
    serialWrite("pci: assigned memory BAR at ");
    serialWriteHex(candidate);
    serialWrite("\n");
    return candidate;
}

uint16_t pciEnsureIoBar(const PciDevice& device, uint8_t bar_index) {
    if (bar_index >= 6) {
        return 0;
    }
    const uint32_t bar = pciReadBar(device, bar_index);
    if ((bar & 0x1u) == 0) {
        return 0; // memory BAR
    }
    const uint32_t base = bar & ~0x3u;
    if (base != 0) {
        return static_cast<uint16_t>(base);
    }
    if (device.bus != 0) {
        return 0;
    }
    const uint64_t size = barSize(probeBarMask(device, bar_index, bar), true);
    if (size == 0 || size > 0x1000u) {
        return 0;
    }
    uint32_t candidate = g_io_next;
    const uint32_t alignment = static_cast<uint32_t>(size);
    candidate = (candidate + alignment - 1) & ~(alignment - 1);
    while (candidate + size <= kIoWindowEnd &&
           rangeOverlapsAssignedBar(device, true, candidate, size)) {
        candidate += 0x1000u;
        candidate = (candidate + alignment - 1) & ~(alignment - 1);
    }
    if (candidate + size > kIoWindowEnd) {
        return 0;
    }
    pciWriteConfig32(device.bus, device.slot, device.function,
                     static_cast<uint8_t>(0x10 + bar_index * 4),
                     candidate | 0x1u);
    g_io_next = candidate + static_cast<uint32_t>(size);
    serialWrite("pci: assigned I/O BAR at ");
    serialWriteHex(candidate);
    serialWrite("\n");
    return static_cast<uint16_t>(candidate);
}

} // namespace sagami::kernel
