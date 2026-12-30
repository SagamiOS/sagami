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

} // namespace sagami::kernel
