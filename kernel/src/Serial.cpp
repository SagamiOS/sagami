#include "sagami/kernel/Serial.hpp"

#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kCom1 = 0x3F8;

// Most real PCs have no COM1. Probing with the UART loopback test
// lets serialWrite become a no-op there instead of spinning on a
// floating status port for every log character.
bool g_uart_present = false;

bool transmitEmpty() {
    return (in8(kCom1 + 5) & 0x20) != 0;
}

void put(char c) {
    if (!g_uart_present) {
        return;
    }
    for (uint32_t i = 0; i < 100000; ++i) {
        if (transmitEmpty()) {
            break;
        }
    }
    out8(kCom1, static_cast<uint8_t>(c));
}

} // namespace

void initializeSerial() {
    out8(kCom1 + 1, 0x00); // interrupts off
    out8(kCom1 + 3, 0x80); // DLAB
    out8(kCom1 + 0, 0x03); // divisor low: 38400 baud
    out8(kCom1 + 1, 0x00); // divisor high
    out8(kCom1 + 3, 0x03); // 8N1, DLAB clear
    out8(kCom1 + 2, 0xC7); // FIFO on, clear, 14-byte threshold
    out8(kCom1 + 4, 0x1B); // loopback + DTR/RTS/OUT2 for the probe
    out8(kCom1 + 0, 0xAE);
    g_uart_present = in8(kCom1 + 0) == 0xAE;
    out8(kCom1 + 4, 0x0B); // loopback off, DTR/RTS/OUT2 on
}

void serialWrite(const char* text) {
    for (uint32_t i = 0; text[i] != '\0'; ++i) {
        put(text[i]);
    }
}

void serialWriteHex(uintptr_t value) {
    constexpr char digits[] = "0123456789ABCDEF";
    serialWrite("0x");
    for (int shift = static_cast<int>(sizeof(uintptr_t) * 8) - 4; shift >= 0; shift -= 4) {
        put(digits[(value >> shift) & 0xF]);
    }
}

} // namespace sagami::kernel
