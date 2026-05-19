#include "sagami/kernel/Serial.hpp"

#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kCom1 = 0x3F8;

bool transmitEmpty() {
    return (in8(kCom1 + 5) & 0x20) != 0;
}

void put(char c) {
    for (uint32_t i = 0; i < 100000; ++i) {
        if (transmitEmpty()) {
            break;
        }
    }
    out8(kCom1, static_cast<uint8_t>(c));
}

}

void initializeSerial() {
    out8(kCom1 + 1, 0x00);
    out8(kCom1 + 3, 0x80);
    out8(kCom1 + 0, 0x03);
    out8(kCom1 + 1, 0x00);
    out8(kCom1 + 3, 0x03);
    out8(kCom1 + 2, 0xC7);
    out8(kCom1 + 4, 0x0B);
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
