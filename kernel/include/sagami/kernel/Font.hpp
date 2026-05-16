#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel {

class BitmapFont {
public:
    static constexpr int32_t advance = 9;
    static constexpr int32_t line_height = 17;

    void drawText(Framebuffer& framebuffer, int32_t x, int32_t y, const char* text, Rgba color);

private:
    void drawGlyph(Framebuffer& framebuffer, int32_t x, int32_t y, char c, Rgba color);
};

} // namespace sagami::kernel
