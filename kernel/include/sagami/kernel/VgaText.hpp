#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

class VgaText {
public:
    void clear();
    void write(const char* text);
    void writeLine(const char* text);

private:
    void put(char c);
    void newline();

    volatile uint16_t* buffer_ = reinterpret_cast<volatile uint16_t*>(0xB8000);
    size_t row_ = 0;
    size_t column_ = 0;
    uint8_t color_ = 0x0F;
};

} // namespace sagami::kernel
