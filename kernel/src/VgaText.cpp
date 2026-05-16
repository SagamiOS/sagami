#include "sagami/kernel/VgaText.hpp"

namespace sagami::kernel {

namespace {
constexpr size_t kWidth = 80;
constexpr size_t kHeight = 25;
}

void VgaText::clear() {
    for (size_t y = 0; y < kHeight; ++y) {
        for (size_t x = 0; x < kWidth; ++x) {
            buffer_[y * kWidth + x] = static_cast<uint16_t>(' ') | static_cast<uint16_t>(color_) << 8;
        }
    }

    row_ = 0;
    column_ = 0;
}

void VgaText::write(const char* text) {
    for (size_t i = 0; text[i] != '\0'; ++i) {
        put(text[i]);
    }
}

void VgaText::writeLine(const char* text) {
    write(text);
    newline();
}

void VgaText::put(char c) {
    if (c == '\n') {
        newline();
        return;
    }

    buffer_[row_ * kWidth + column_] = static_cast<uint16_t>(c) | static_cast<uint16_t>(color_) << 8;
    ++column_;

    if (column_ >= kWidth) {
        newline();
    }
}

void VgaText::newline() {
    column_ = 0;
    if (row_ + 1 < kHeight) {
        ++row_;
    }
}

} // namespace sagami::kernel
