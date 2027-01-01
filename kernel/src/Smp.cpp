#include "sagami/kernel/Smp.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

#include <stddef.h>

// Trampoline blob and stubs from kernel/arch/x86_64/ap_trampoline.S.
extern "C" uint8_t ap_trampoline_start[];
extern "C" uint8_t ap_trampoline_end[];
extern "C" uint8_t ap_trampoline_address[]; // absolute symbol: its
                                            // "address" is the value
extern "C" void apExceptionStub();
extern "C" void apSpuriousStub();

namespace sagami::kernel {
namespace {

constexpr uint32_t kApStackFrames = 4; // 16 KiB per AP
constexpr uint32_t kInitDelayUs = 10000;    // 10 ms after INIT
constexpr uint32_t kStartupRetryUs = 1000;  // wait before 2nd SIPI
constexpr uint32_t kOnlineTimeoutUs = 500000;

// Must match the data-block layout documented in ap_trampoline.S.
struct DescriptorTablePointer {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

struct ApTrampolineData {
    uint64_t cr3;
    uint64_t cr4;
    uint64_t stack_top;
    uint64_t entry;
    uint32_t ap_index;
    volatile uint32_t started;
    uint64_t reserved;
    DescriptorTablePointer gdt_ptr;
    uint8_t gdt_pad[6];
    DescriptorTablePointer idt_ptr;
    uint8_t idt_pad[6];
} __attribute__((packed));

static_assert(offsetof(ApTrampolineData, cr3) == 0x00);
static_assert(offsetof(ApTrampolineData, cr4) == 0x08);
static_assert(offsetof(ApTrampolineData, stack_top) == 0x10);
static_assert(offsetof(ApTrampolineData, entry) == 0x18);
static_assert(offsetof(ApTrampolineData, ap_index) == 0x20);
static_assert(offsetof(ApTrampolineData, started) == 0x24);
static_assert(offsetof(ApTrampolineData, gdt_ptr) == 0x30);
static_assert(offsetof(ApTrampolineData, idt_ptr) == 0x40);
static_assert(sizeof(ApTrampolineData) == 0x50);
constexpr uintptr_t kTrampolineDataOffset = 0x400;

// Minimal IDT for parked APs: every gate stops the CPU (cli/hlt) except
// the spurious vector, which returns. The kernel IDT is installed later
// and only loaded on the BSP, so APs cannot rely on it; this table at
// least keeps an AP exception/NMI from triple-faulting the machine.
struct IdtEntry {
    uint16_t base_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t flags;
    uint16_t base_middle;
    uint32_t base_high;
    uint32_t reserved;
} __attribute__((packed));

alignas(16) IdtEntry g_ap_idt[256] {};

void buildApIdt() {
    for (uint32_t i = 0; i < 256; ++i) {
        const uintptr_t base = reinterpret_cast<uintptr_t>(
            i == 0xFF ? &apSpuriousStub : &apExceptionStub);
        g_ap_idt[i] = {
            .base_low = static_cast<uint16_t>(base & 0xFFFF),
            .selector = 0x08, // kernel code, as in Idt.cpp
            .ist = 0,         // no per-CPU TSS yet, so no IST stacks
            .flags = 0x8E,    // present, DPL 0, interrupt gate
            .base_middle = static_cast<uint16_t>((base >> 16) & 0xFFFF),
            .base_high = static_cast<uint32_t>(base >> 32),
            .reserved = 0,
        };
    }
}

struct ApSlot {
    volatile uint32_t online = 0;
    volatile uint8_t lapic_id = 0xFF;
    uintptr_t stack_base = 0;
};

ApSlot g_ap_slots[AcpiMadtInfo::kMaxCpus] {};
uint32_t g_started_aps = 0;
bool g_start_attempted = false;

void delayUs(uint32_t microseconds) {
    if (delayMicroseconds(microseconds)) {
        return;
    }
    // No HPET: approximate spin. The exact rate is unknown, so this is
    // only a fallback for firmware without an HPET; the ack polling in
    // startOneAp still bounds the total wait by iterations. QEMU and
    // typical ACPI firmware provide an HPET.
    for (uint32_t i = 0; i < microseconds * 100; ++i) {
        asm volatile("pause");
    }
}

uintptr_t readCr3() {
    uintptr_t value;
    asm volatile("mov %%cr3, %0" : "=r"(value));
    return value;
}

uintptr_t readCr4() {
    uintptr_t value;
    asm volatile("mov %%cr4, %0" : "=r"(value));
    return value;
}

DescriptorTablePointer readGdtPointer() {
    DescriptorTablePointer pointer {};
    asm volatile("sgdt %0" : "=m"(pointer));
    return pointer;
}

} // namespace

// C++ entry for a freshly started AP, called from the trampoline with
// interrupts off, the kernel GDT loaded, the AP IDT loaded, and the
// AP's own stack. Records this CPU and parks; never returns.
extern "C" [[noreturn]] void apEntry(uint32_t ap_index) {
    asm volatile("cli");

    // Match the BSP's PAT setup (Paging.cpp initializePat) so memory
    // types agree once this CPU does real work. Skipped when the
    // CPU has no PAT MSR (CPUID leaf 1 EDX bit 16).
    uint32_t eax, ebx, ecx, edx;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
                 : "a"(1));
    if ((edx & (1u << 16)) != 0) {
        uint32_t pat_low, pat_high;
        asm volatile("rdmsr" : "=a"(pat_low), "=d"(pat_high) : "c"(0x277));
        pat_low = (pat_low & 0xFFFF00FFu) | 0x0100u;
        asm volatile("wrmsr" : : "a"(pat_low), "d"(pat_high), "c"(0x277));
    }

    enableLocalApicOnCurrentCpu();

    if (ap_index < AcpiMadtInfo::kMaxCpus) {
        g_ap_slots[ap_index].lapic_id = currentLapicId();
        // Release-store: the BSP must see lapic_id before online.
        __atomic_store_n(&g_ap_slots[ap_index].online, 1u, __ATOMIC_RELEASE);
    }

    // Parked until scheduler integration exists. Interrupts stay off
    // and every LVT is masked, so this wakes only for NMI/SMI/INIT;
    // the AP IDT turns those into a stop on this CPU.
    for (;;) {
        asm volatile("cli; hlt");
    }
}

uint32_t startedApCount() {
    return g_started_aps;
}

uint32_t onlineCpuCount() {
    return 1 + g_started_aps;
}

uint32_t startApplicationProcessors() {
    if (g_start_attempted) {
        return g_started_aps;
    }
    g_start_attempted = true;

    if (!apicActive()) {
        serialWrite("smp: local APIC inactive, APs not started\n");
        return 0;
    }
    const AcpiMadtInfo& madt = acpiMadtInfo();
    if (!madt.present || madt.lapic_id_count == 0) {
        serialWrite("smp: no MADT processor list, APs not started\n");
        return 0;
    }
    const uint8_t bsp_id = currentLapicId();

    const uintptr_t trampoline_address =
        reinterpret_cast<uintptr_t>(ap_trampoline_address);
    const uintptr_t blob_size = static_cast<uintptr_t>(
        ap_trampoline_end - ap_trampoline_start);
    // The SIPI vector addresses a 4 KiB page below 1 MiB; the blob and
    // its temporary stack must fit inside that page.
    if (trampoline_address == 0 || trampoline_address >= 0x100000 ||
        (trampoline_address & 0xFFF) != 0 || blob_size > 0x1000) {
        serialWrite("smp: trampoline does not fit a low page, APs not started\n");
        return 0;
    }

    // The trampoline loads CR3 and the GDT base from 32-bit fields, so
    // both must be below 4 GiB (true for the identity-mapped kernel).
    const uintptr_t cr3 = readCr3();
    const DescriptorTablePointer gdt = readGdtPointer();
    if (cr3 > 0xFFFFFFFFull || gdt.base > 0xFFFFFFFFull) {
        serialWrite("smp: CR3/GDT above 4 GiB, APs not started\n");
        return 0;
    }

    buildApIdt();

    // Copy the trampoline into low memory. PhysicalMemory reserves the
    // whole first MiB, so nothing else allocates this page; whatever
    // firmware/bootloader data was there is overwritten.
    auto* destination = reinterpret_cast<uint8_t*>(trampoline_address);
    for (uintptr_t i = 0; i < blob_size; ++i) {
        destination[i] = ap_trampoline_start[i];
    }
    auto* data = reinterpret_cast<ApTrampolineData*>(
        trampoline_address + kTrampolineDataOffset);
    data->cr3 = cr3;
    data->cr4 = readCr4();
    data->entry = reinterpret_cast<uintptr_t>(&apEntry);
    data->reserved = 0;
    data->gdt_ptr = gdt;
    data->idt_ptr = {
        .limit = static_cast<uint16_t>(sizeof(g_ap_idt) - 1),
        .base = reinterpret_cast<uintptr_t>(&g_ap_idt[0]),
    };

    const uint8_t startup_vector =
        static_cast<uint8_t>(trampoline_address >> 12);
    uint32_t candidates = 0;

    // APs are started one at a time: the single trampoline data block
    // (stack, index) is reused, and the BSP waits for each AP to record
    // itself online before touching the block again.
    for (uint32_t i = 0; i < madt.lapic_id_count; ++i) {
        const uint8_t lapic_id = madt.lapic_ids[i];
        if (lapic_id == bsp_id) {
            continue;
        }
        ++candidates;
        const uint32_t slot_index = candidates - 1;

        const uintptr_t stack_base = allocateFrames(kApStackFrames);
        if (stack_base == 0) {
            serialWrite("smp: no memory for AP stack, lapic id=");
            serialWriteHex(lapic_id);
            serialWrite("\n");
            continue;
        }
        g_ap_slots[slot_index].stack_base = stack_base;
        g_ap_slots[slot_index].online = 0;
        g_ap_slots[slot_index].lapic_id = 0xFF;

        data->stack_top = stack_base + kApStackFrames * 4096;
        data->ap_index = slot_index;
        data->started = 0;
        asm volatile("mfence" ::: "memory");

        bool sent = sendInitIpi(lapic_id);
        if (sent) {
            delayUs(kInitDelayUs);
            sent = sendStartupIpi(lapic_id, startup_vector);
        }
        if (!sent) {
            serialWrite("smp: IPI send failed, lapic id=");
            serialWriteHex(lapic_id);
            serialWrite("\n");
            continue; // stack intentionally not freed (see below)
        }

        // Intel startup algorithm: if the AP has not started shortly
        // after the first SIPI, send a second one. The trampoline sets
        // `started` as its first action, so a running AP is not
        // restarted by the retry.
        delayUs(kStartupRetryUs);
        if (data->started == 0) {
            sendStartupIpi(lapic_id, startup_vector);
        }

        bool online = false;
        for (uint32_t waited = 0; waited < kOnlineTimeoutUs; waited += 100) {
            if (__atomic_load_n(&g_ap_slots[slot_index].online,
                                __ATOMIC_ACQUIRE) != 0) {
                online = true;
                break;
            }
            delayUs(100);
        }
        if (!online) {
            // Do not free the stack: a late AP could still come up on
            // it. The frames stay allocated for the life of the boot.
            serialWrite("smp: AP did not come online, lapic id=");
            serialWriteHex(lapic_id);
            serialWrite("\n");
            continue;
        }

        ++g_started_aps;
        serialWrite("smp: AP online lapic id=");
        serialWriteHex(g_ap_slots[slot_index].lapic_id);
        serialWrite(" (parked)\n");
    }

    serialWrite("smp: started ");
    serialWriteHex(g_started_aps);
    serialWrite(" of ");
    serialWriteHex(candidates);
    serialWrite(" APs, online CPUs=");
    serialWriteHex(onlineCpuCount());
    serialWrite(" (APs parked, not in scheduler)\n");
    return g_started_aps;
}

} // namespace sagami::kernel
