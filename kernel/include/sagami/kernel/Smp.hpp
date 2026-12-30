#pragma once

#include <stdint.h>

namespace sagami::kernel {

// SMP application-processor startup.
//
// Call once on the BSP after initializeInterruptController() (the local
// APIC must be active and the MADT parsed) and before the desktop /
// scheduler start. For every enabled processor in the MADT other than
// the BSP, this copies the AP trampoline to low memory, allocates a
// kernel stack, and runs the INIT-SIPI-SIPI sequence. Each AP that
// comes up enables its local APIC (LVTs masked), records its APIC ID,
// and parks in a cli/hlt loop.
//
// APs do NOT join the scheduler yet: they take no interrupts, have no
// per-CPU GS/TSS, and keep the CR3/CR4/GDT snapshot from startup time.
// Bringing them into scheduling is future work and must refresh those
// (notably CR3/CR4 after initializePaging(), plus a per-CPU TSS before
// any ring transition on an AP).
//
// Returns the number of APs started (0 on a uniprocessor, when the APIC
// is unavailable, or when every AP failed to come up). Progress and the
// final count are written to the serial log. Safe to call again: later
// calls return the count from the first call without restarting APs.
uint32_t startApplicationProcessors();

// APs successfully started by startApplicationProcessors().
uint32_t startedApCount();

// BSP plus started APs. 1 before startApplicationProcessors() runs.
uint32_t onlineCpuCount();

} // namespace sagami::kernel
