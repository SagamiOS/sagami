#include "sagami/kernel/Pit.hpp"

#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

volatile uint64_t g_ticks = 0;

}

void initializePit(uint32_t frequency_hz) {
    const uint32_t divisor = 1193182u / frequency_hz;
    out8(0x43, 0x36);
    out8(0x40, static_cast<uint8_t>(divisor & 0xFF));
    out8(0x40, static_cast<uint8_t>((divisor >> 8) & 0xFF));
}

uint64_t timerTicks() {
    return g_ticks;
}

void timerIrqHandler() {
    g_ticks = g_ticks + 1;
    displayDeviceOnVBlank();
}

} // namespace sagami::kernel
