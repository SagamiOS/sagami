#include "sagami/kernel/Apic.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pic.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kLapicId = 0x20;
constexpr uint32_t kLapicEoi = 0xB0;
constexpr uint32_t kLapicSpurious = 0xF0;
constexpr uint32_t kLapicIcrLow = 0x300;
constexpr uint32_t kLapicIcrHigh = 0x310;
constexpr uint32_t kLapicTimerLvt = 0x320;
constexpr uint32_t kLapicTimerInitial = 0x380;
constexpr uint32_t kLapicTimerCurrent = 0x390;
constexpr uint32_t kLapicTimerDivide = 0x3E0;
constexpr uint8_t kSpuriousVector = 0xFF;
constexpr uint8_t kTimerVector = 32;

uintptr_t g_lapic = 0;
uintptr_t g_ioapic = 0;
uint32_t g_ioapic_gsi_base = 0;
uint32_t g_ioapic_entries = 0;
uintptr_t g_hpet = 0;
uint64_t g_hpet_period_fs = 0;
bool g_hpet_counter64 = false;
bool g_apic_active = false;

volatile uint32_t& lapicReg(uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t*>(g_lapic + offset);
}

uint32_t ioapicRead(uint32_t reg) {
    *reinterpret_cast<volatile uint32_t*>(g_ioapic) = reg;
    return *reinterpret_cast<volatile uint32_t*>(g_ioapic + 0x10);
}

void ioapicWrite(uint32_t reg, uint32_t value) {
    *reinterpret_cast<volatile uint32_t*>(g_ioapic) = reg;
    *reinterpret_cast<volatile uint32_t*>(g_ioapic + 0x10) = value;
}

uint64_t readMsr(uint32_t msr) {
    uint32_t low, high;
    asm volatile("rdmsr" : "=a"(low), "=d"(high) : "c"(msr));
    return (static_cast<uint64_t>(high) << 32) | low;
}

void writeMsr(uint32_t msr, uint64_t value) {
    asm volatile("wrmsr" : : "c"(msr), "a"(static_cast<uint32_t>(value)),
                 "d"(static_cast<uint32_t>(value >> 32)));
}

bool cpuHasApic() {
    uint32_t eax, ebx, ecx, edx;
    asm volatile("cpuid" : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx) : "a"(1));
    return (edx & (1u << 9)) != 0;
}

void maskAllPicIrqs() {
    out8(0x21, 0xFF);
    out8(0xA1, 0xFF);
}

bool initializeHpet() {
    g_hpet = acpiHpetAddress();
    if (g_hpet == 0 || g_hpet >= (64ull << 30)) {
        g_hpet = 0;
        return false;
    }
    addDeviceIdentityMapping(g_hpet, 1024);
    const uint64_t capabilities = *reinterpret_cast<volatile uint64_t*>(g_hpet);
    g_hpet_period_fs = capabilities >> 32;
    // Period is in femtoseconds; real HPETs tick at roughly
    // 10-100 MHz. Anything outside that is a misread table, and
    // trusting it would make every calibrated delay wrong.
    if (g_hpet_period_fs < 1000000ull ||
        g_hpet_period_fs > 1000000000ull) {
        g_hpet = 0;
        g_hpet_period_fs = 0;
        return false;
    }
    g_hpet_counter64 = (capabilities & (1ull << 13)) != 0;
    auto& config = *reinterpret_cast<volatile uint64_t*>(g_hpet + 0x10);
    config |= 1; // enable main counter
    return true;
}

// Elapsed HPET ticks since start, correct across a 32-bit counter
// wrap on HPETs without a 64-bit main counter.
uint64_t hpetElapsed(uint64_t start) {
    const uint64_t now = hpetCounter();
    if (g_hpet_counter64) {
        return now - start;
    }
    return static_cast<uint32_t>(now) - static_cast<uint32_t>(start);
}

uint64_t readTsc() {
    uint32_t low, high;
    asm volatile("rdtsc" : "=a"(low), "=d"(high));
    return (static_cast<uint64_t>(high) << 32) | low;
}

// Puts the local APIC into xAPIC (MMIO) mode. UEFI firmware on
// modern Intel platforms often leaves x2APIC mode enabled, in which
// the MMIO register interface this driver uses is unavailable.
// The architected transition is x2APIC -> disabled -> xAPIC.
void enableXapicMode() {
    uint64_t apic_base = readMsr(0x1B);
    if ((apic_base & (1ull << 10)) != 0) {
        writeMsr(0x1B, apic_base & ~((1ull << 11) | (1ull << 10)));
        apic_base = readMsr(0x1B);
        serialWrite("apic: switched x2APIC to xAPIC mode\n");
    }
    writeMsr(0x1B, (apic_base & ~0xFFFFF000ull) |
                       (g_lapic & 0xFFFFF000ull) | (1ull << 11));
}

} // namespace

bool initializeInterruptController() {
    remapPic();
    const AcpiMadtInfo& madt = acpiMadtInfo();
    initializeHpet();

    if (!madt.present || madt.lapic_address == 0 ||
        madt.ioapic_address == 0 ||
        madt.lapic_address >= (64ull << 30) ||
        madt.ioapic_address >= (64ull << 30) || !cpuHasApic()) {
        serialWrite("apic: unavailable, using PIC\n");
        return false;
    }

    g_lapic = madt.lapic_address;
    g_ioapic = madt.ioapic_address;
    g_ioapic_gsi_base = madt.ioapic_gsi_base;
    addDeviceIdentityMapping(g_lapic, 4096);
    addDeviceIdentityMapping(g_ioapic, 4096);

    enableXapicMode();

    lapicReg(kLapicSpurious) = 0x100 | kSpuriousVector;
    lapicReg(0x80) = 0; // task priority: accept all
    lapicReg(kLapicTimerLvt) = 0x10000; // masked until calibrated

    const uint32_t version = ioapicRead(1);
    g_ioapic_entries = ((version >> 16) & 0xFF) + 1;
    if (version == 0 || version == 0xFFFFFFFFu ||
        g_ioapic_entries > 64) {
        // No usable I/O APIC at the MADT address; keep the PIC path
        // (it has not been masked yet) instead of programming a
        // phantom controller and losing every legacy IRQ.
        serialWrite("apic: I/O APIC not responding, using PIC\n");
        return false;
    }
    for (uint32_t i = 0; i < g_ioapic_entries; ++i) {
        ioapicWrite(0x10 + i * 2, 0x10000); // masked
        ioapicWrite(0x10 + i * 2 + 1, 0);
    }

    maskAllPicIrqs();
    g_apic_active = true;
    serialWrite("apic: local APIC id=");
    serialWriteHex(lapicReg(kLapicId) >> 24);
    serialWrite(" ioapic entries=");
    serialWriteHex(g_ioapic_entries);
    serialWrite(" cpus=");
    serialWriteHex(madt.cpu_count);
    serialWrite("\n");
    return true;
}

bool apicActive() {
    return g_apic_active;
}

void enableIrq(uint8_t irq) {
    if (!g_apic_active) {
        if (irq >= 8) {
            setIrqMask(2, false); // cascade
        }
        setIrqMask(irq, false);
        return;
    }

    const AcpiMadtInfo& madt = acpiMadtInfo();
    uint32_t gsi = irq;
    uint16_t flags = 0;
    if (irq < 16 && madt.overrides[irq].present) {
        gsi = madt.overrides[irq].gsi;
        flags = madt.overrides[irq].flags;
    }
    if (gsi < g_ioapic_gsi_base || gsi - g_ioapic_gsi_base >= g_ioapic_entries) {
        serialWrite("apic: irq outside IOAPIC range\n");
        return;
    }
    const uint32_t index = gsi - g_ioapic_gsi_base;
    uint32_t low = 32u + irq; // vector
    if ((flags & 0x3) == 0x3) {
        low |= 1u << 13; // active low
    }
    if (((flags >> 2) & 0x3) == 0x3) {
        low |= 1u << 15; // level triggered
    }
    const uint32_t destination = (lapicReg(kLapicId) >> 24) << 24;
    ioapicWrite(0x10 + index * 2 + 1, destination);
    ioapicWrite(0x10 + index * 2, low);
}

void endOfInterrupt(uint8_t irq) {
    if (g_apic_active) {
        lapicReg(kLapicEoi) = 0;
        return;
    }
    if (irq >= 8) {
        out8(0xA0, 0x20);
    }
    out8(0x20, 0x20);
}

uint64_t hpetCounter() {
    if (g_hpet == 0) {
        return 0;
    }
    const uint64_t value =
        *reinterpret_cast<volatile uint64_t*>(g_hpet + 0xF0);
    return g_hpet_counter64 ? value : (value & 0xFFFFFFFFull);
}

bool startLapicTimer(uint32_t frequency_hz) {
    if (!g_apic_active || g_hpet == 0 || g_hpet_period_fs == 0 || frequency_hz == 0) {
        return false;
    }

    lapicReg(kLapicTimerDivide) = 0x3; // divide by 16
    lapicReg(kLapicTimerLvt) = 0x10000 | kTimerVector; // masked, one-shot
    lapicReg(kLapicTimerInitial) = 0xFFFFFFFFu;

    // Calibrate over 10 ms of HPET time.
    const uint64_t ticks_10ms = 10000000000000ull / g_hpet_period_fs;
    const uint64_t start = hpetCounter();
    const uint64_t tsc_start = readTsc();
    while (hpetElapsed(start) < ticks_10ms) {
        // TSC bound: a stuck HPET counter must not spin here for
        // minutes. 200M cycles is far beyond 10 ms on any CPU that
        // can run this kernel.
        if (readTsc() - tsc_start > 200000000ull) {
            serialWrite("apic: HPET calibration timed out\n");
            return false;
        }
        asm volatile("pause");
    }
    const uint32_t elapsed = 0xFFFFFFFFu - lapicReg(kLapicTimerCurrent);
    if (elapsed == 0) {
        return false;
    }
    const uint32_t counts_per_tick =
        static_cast<uint32_t>((static_cast<uint64_t>(elapsed) * 100) / frequency_hz);
    if (counts_per_tick == 0) {
        return false;
    }

    lapicReg(kLapicTimerLvt) = 0x20000 | kTimerVector; // periodic, unmasked
    lapicReg(kLapicTimerInitial) = counts_per_tick;
    serialWrite("apic: LAPIC timer counts/tick=");
    serialWriteHex(counts_per_tick);
    serialWrite("\n");
    return true;
}

uint8_t currentLapicId() {
    if (!g_apic_active) {
        return 0xFF;
    }
    return static_cast<uint8_t>(lapicReg(kLapicId) >> 24);
}

namespace {

// Waits for the ICR delivery-status bit (12) to clear. The spin cap is
// a liveness guard only; a healthy local APIC clears it promptly.
bool waitIcrIdle() {
    for (uint32_t spins = 0; spins < 1000000; ++spins) {
        if ((lapicReg(kLapicIcrLow) & (1u << 12)) == 0) {
            return true;
        }
        asm volatile("pause");
    }
    return false;
}

bool sendIpi(uint8_t lapic_id, uint32_t icr_low) {
    if (!g_apic_active || !waitIcrIdle()) {
        return false;
    }
    lapicReg(kLapicIcrHigh) = static_cast<uint32_t>(lapic_id) << 24;
    lapicReg(kLapicIcrLow) = icr_low;
    return waitIcrIdle();
}

} // namespace

bool sendInitIpi(uint8_t lapic_id) {
    // INIT delivery mode (101 << 8), level-triggered (bit 15), assert
    // (bit 14), then the matching deassert. This is the INIT-assert /
    // INIT-deassert sequence from the Intel SDM AP startup algorithm.
    if (!sendIpi(lapic_id, (5u << 8) | (1u << 15) | (1u << 14))) {
        return false;
    }
    return sendIpi(lapic_id, (5u << 8) | (1u << 15));
}

bool sendStartupIpi(uint8_t lapic_id, uint8_t vector) {
    // STARTUP delivery mode (110 << 8); vector selects the real-mode
    // entry page (vector << 12).
    return sendIpi(lapic_id, (6u << 8) | vector);
}

void enableLocalApicOnCurrentCpu() {
    if (!g_apic_active) {
        return;
    }
    enableXapicMode();

    lapicReg(kLapicSpurious) = 0x100 | kSpuriousVector;
    lapicReg(0x80) = 0; // task priority: accept all
    // Mask every LVT entry (timer, thermal, performance, LINT0, LINT1,
    // error) so a parked AP is not woken by local sources. A future
    // per-CPU timer setup unmasks the timer entry explicitly.
    for (uint32_t offset = 0x320; offset <= 0x370; offset += 0x10) {
        lapicReg(offset) = 0x10000;
    }
}

bool delayMicroseconds(uint32_t microseconds) {
    if (g_hpet == 0 || g_hpet_period_fs == 0) {
        return false;
    }
    const uint64_t ticks =
        (static_cast<uint64_t>(microseconds) * 1000000000ull) / g_hpet_period_fs;
    const uint64_t start = hpetCounter();
    const uint64_t tsc_start = readTsc();
    // TSC liveness bound (about 20 GHz worth of cycles): if the
    // HPET counter is stuck, return instead of hanging the boot.
    const uint64_t tsc_bound =
        static_cast<uint64_t>(microseconds) * 20000ull + 1000000ull;
    while (hpetElapsed(start) < ticks) {
        if (readTsc() - tsc_start > tsc_bound) {
            return true;
        }
        asm volatile("pause");
    }
    return true;
}

uint64_t monotonicMicroseconds() {
    if (g_hpet == 0 || g_hpet_period_fs == 0) {
        return 0;
    }
    const uint64_t ticks = hpetCounter();
    // ticks * period_fs / 1e9, split to avoid 64-bit overflow.
    const uint64_t whole = ticks / 1000000000ull;
    const uint64_t rest = ticks % 1000000000ull;
    return whole * g_hpet_period_fs +
           rest * g_hpet_period_fs / 1000000000ull;
}

} // namespace sagami::kernel
