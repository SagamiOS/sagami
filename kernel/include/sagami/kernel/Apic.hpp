#pragma once

#include <stdint.h>

namespace sagami::kernel {

// Interrupt controller: local APIC + I/O APIC when the ACPI MADT
// describes them, with the legacy PIC as fallback. The timer uses the
// local APIC timer calibrated against the HPET when both are present,
// otherwise the PIT through whichever controller is active.
bool initializeInterruptController();
[[nodiscard]] bool apicActive();
void enableIrq(uint8_t irq);
void endOfInterrupt(uint8_t irq);
bool startLapicTimer(uint32_t frequency_hz);
uint64_t hpetCounter();

// --- SMP support (used by Smp.cpp) ---
// APIC ID of the calling CPU, or 0xFF when the local APIC is not active
// (0xFF is the xAPIC broadcast ID, never a real CPU).
uint8_t currentLapicId();
// INIT IPI (assert then deassert) to one CPU. The caller waits the
// architecturally required 10 ms before sending a STARTUP IPI.
// Returns false when the APIC is inactive or the ICR stayed busy.
bool sendInitIpi(uint8_t lapic_id);
// STARTUP IPI: the target begins executing at vector << 12 in real mode.
bool sendStartupIpi(uint8_t lapic_id, uint8_t vector);
// Enables the local APIC on the calling CPU (for an AP that just came
// up): APIC base MSR, spurious vector, task priority, and all LVT
// entries masked so a parked AP takes no timer/LINT interrupts.
// No-op when the interrupt controller fell back to the PIC.
void enableLocalApicOnCurrentCpu();
// Busy-wait using the HPET main counter. Returns false (without
// waiting) when no HPET is available; the caller then falls back to an
// approximate spin.
bool delayMicroseconds(uint32_t microseconds);
// HPET-based monotonic microseconds since the counter was enabled,
// or 0 when no HPET is available. For calibrated driver delays and
// timeouts instead of port-0x80 iteration counts, whose duration
// varies widely between chipsets.
[[nodiscard]] uint64_t monotonicMicroseconds();

} // namespace sagami::kernel
