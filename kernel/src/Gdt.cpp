#include "sagami/kernel/Gdt.hpp"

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
    uint32_t base;
} __attribute__((packed));

struct TssEntry {
    uint32_t prev_tss;
    uint32_t esp0;
    uint32_t ss0;
    uint32_t esp1;
    uint32_t ss1;
    uint32_t esp2;
    uint32_t ss2;
    uint32_t cr3;
    uint32_t eip;
    uint32_t eflags;
    uint32_t eax;
    uint32_t ecx;
    uint32_t edx;
    uint32_t ebx;
    uint32_t esp;
    uint32_t ebp;
    uint32_t esi;
    uint32_t edi;
    uint32_t es;
    uint32_t cs;
    uint32_t ss;
    uint32_t ds;
    uint32_t fs;
    uint32_t gs;
    uint32_t ldt;
    uint16_t trap;
    uint16_t iomap_base;
} __attribute__((packed));

GdtEntry g_gdt[6] {};
TssEntry g_tss {};
alignas(16) uint8_t g_ring0_stack[16384];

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
    g_gdt[0] = makeEntry(0, 0, 0, 0);
    g_gdt[1] = makeEntry(0, 0xFFFFF, 0x9A, 0xCF);
    g_gdt[2] = makeEntry(0, 0xFFFFF, 0x92, 0xCF);
    g_gdt[3] = makeEntry(0, 0xFFFFF, 0xFA, 0xCF);
    g_gdt[4] = makeEntry(0, 0xFFFFF, 0xF2, 0xCF);
    g_gdt[5] = makeEntry(reinterpret_cast<uint32_t>(&g_tss), sizeof(TssEntry) - 1, 0x89, 0x00);

    g_tss = {};
    g_tss.ss0 = 0x10;
    g_tss.esp0 = reinterpret_cast<uint32_t>(&g_ring0_stack[sizeof(g_ring0_stack)]);
    g_tss.iomap_base = sizeof(TssEntry);

    GdtPointer pointer {
        .limit = static_cast<uint16_t>(sizeof(g_gdt) - 1),
        .base = reinterpret_cast<uint32_t>(&g_gdt[0]),
    };

    gdtLoad(&pointer);
    tssLoad(0x28);
}

} // namespace sagami::kernel
