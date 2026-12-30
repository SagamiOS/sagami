#include "sagami/kernel/Gdt.hpp"
#include "sagami/kernel/Serial.hpp"

#include <stdint.h>

namespace sagami::kernel {

namespace {

struct GdtEntry {
    uint16_t limit_low;
    uint16_t base_low;
    uint8_t base_middle;
    uint8_t access;
    uint8_t granularity;
    uint8_t base_high;
} __attribute__((packed));

struct GdtPointer {
    uint16_t limit;
    uintptr_t base;
} __attribute__((packed));

struct TssEntry {
    uint32_t reserved0;
    uint64_t rsp0;
    uint64_t rsp1;
    uint64_t rsp2;
    uint64_t reserved1;
    uint64_t ist1;
    uint64_t ist2;
    uint64_t ist3;
    uint64_t ist4;
    uint64_t ist5;
    uint64_t ist6;
    uint64_t ist7;
    uint64_t reserved2;
    uint16_t reserved3;
    uint16_t iomap_base;
} __attribute__((packed));

GdtEntry g_gdt[7] {};
TssEntry g_tss {};
alignas(16) uint8_t g_ring0_stack[65536];
alignas(16) uint8_t g_ist1_stack[16384];

GdtEntry makeEntry(uint32_t base, uint32_t limit, uint8_t access, uint8_t granularity) {
    return {
        .limit_low = static_cast<uint16_t>(limit & 0xFFFF),
        .base_low = static_cast<uint16_t>(base & 0xFFFF),
        .base_middle = static_cast<uint8_t>((base >> 16) & 0xFF),
        .access = access,
        .granularity = static_cast<uint8_t>(((limit >> 16) & 0x0F) | (granularity & 0xF0)),
        .base_high = static_cast<uint8_t>((base >> 24) & 0xFF),
    };
}

extern "C" void gdtLoad(GdtPointer* pointer);
extern "C" void tssLoad(uint16_t selector);

} // namespace

void initializeGdt() {
    serialWrite("gdt: setup entries\n");
    g_gdt[0] = makeEntry(0, 0, 0, 0);
    g_gdt[1] = makeEntry(0, 0xFFFFF, 0x9A, 0xAF); // 64-bit kernel code: L=1
    g_gdt[2] = makeEntry(0, 0xFFFFF, 0x92, 0xCF); // 64-bit kernel data
    // User data before user code: SYSCALL/SYSRET derive the user
    // selectors from one base (SS = base + 8, CS = base + 16).
    g_gdt[3] = makeEntry(0, 0xFFFFF, 0xF2, 0xCF); // 64-bit user data: DPL=3 (0x18)
    g_gdt[4] = makeEntry(0, 0xFFFFF, 0xFA, 0xAF); // 64-bit user code: L=1, DPL=3 (0x20)

    const uintptr_t tss_base = reinterpret_cast<uintptr_t>(&g_tss);
    g_gdt[5] = makeEntry(static_cast<uint32_t>(tss_base & 0xFFFFFFFFu), sizeof(TssEntry) - 1, 0x89, 0x00);
    g_gdt[6] = makeEntry(0, 0, 0, 0);
    *reinterpret_cast<uint32_t*>(&g_gdt[6]) = static_cast<uint32_t>(tss_base >> 32);

    g_tss = {};
    g_tss.rsp0 = reinterpret_cast<uintptr_t>(&g_ring0_stack[sizeof(g_ring0_stack)]);
    g_tss.ist1 = reinterpret_cast<uintptr_t>(&g_ist1_stack[sizeof(g_ist1_stack)]);
    g_tss.iomap_base = sizeof(TssEntry);

    GdtPointer pointer {
        .limit = static_cast<uint16_t>(sizeof(g_gdt) - 1),
        .base = reinterpret_cast<uintptr_t>(&g_gdt[0]),
    };

    serialWrite("gdt: calling gdtLoad\n");
    gdtLoad(&pointer);
    serialWrite("gdt: loaded, calling tssLoad\n");
    tssLoad(0x28); // Index 5 in GDT: 5 * 8 = 40 = 0x28
    serialWrite("gdt: init complete\n");
}

uintptr_t kernelStackTop() {
    return reinterpret_cast<uintptr_t>(&g_ring0_stack[sizeof(g_ring0_stack)]);
}

} // namespace sagami::kernel
