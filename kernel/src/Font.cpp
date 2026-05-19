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
    const Rect clip = framebuffer.clip();
    if (y + line_height <= clip.y || y >= clip.y + clip.height) {
        return;
    }

    int32_t cursor_x = x;
    for (uint32_t i = 0; text[i] != '\0'; ++i) {
        if (cursor_x + advance > clip.x && cursor_x < clip.x + clip.width) {
            drawGlyph(framebuffer, cursor_x, y, text[i], color);
        }
        cursor_x += advance;
        if (cursor_x >= clip.x + clip.width) {
            break;
        }
    }
}

void BitmapFont::drawGlyph(Framebuffer& framebuffer, int32_t x, int32_t y, char c, Rgba color) {
    const uint8_t index = glyphIndex(c);
    framebuffer.drawGlyph(x, y, kFontGlyphs[index], color);
}

} // namespace sagami::kernel
