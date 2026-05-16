#include "sagami/kernel/Font.hpp"

#include "sagami/kernel/generated/FontData.hpp"

namespace sagami::kernel {

namespace {

uint8_t glyphIndex(char c) {
    const uint8_t code = static_cast<uint8_t>(c);
    if (code < kFontFirstGlyph || code > kFontLastGlyph) {
        return static_cast<uint8_t>('?' - kFontFirstGlyph);
    }
    return static_cast<uint8_t>(code - kFontFirstGlyph);
}

} // namespace

void BitmapFont::drawText(Framebuffer& framebuffer, int32_t x, int32_t y, const char* text, Rgba color) {
    int32_t cursor_x = x;
    for (uint32_t i = 0; text[i] != '\0'; ++i) {
        drawGlyph(framebuffer, cursor_x, y, text[i], color);
        cursor_x += advance;
    }
}

void BitmapFont::drawGlyph(Framebuffer& framebuffer, int32_t x, int32_t y, char c, Rgba color) {
    const uint8_t index = glyphIndex(c);
    for (int32_t gy = 0; gy < kFontLineHeight; ++gy) {
        for (int32_t gx = 0; gx < kFontCellWidth; ++gx) {
            framebuffer.blendPixel(x + gx, y + gy, color, kFontGlyphs[index][gy][gx]);
        }
    }
}

} // namespace sagami::kernel
