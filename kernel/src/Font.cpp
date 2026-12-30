#include "sagami/kernel/Font.hpp"

#include "sagami/kernel/generated/FontData.hpp"

namespace sagami::kernel {

namespace {

uint32_t glyphIndex(char c) {
    const uint8_t code = static_cast<uint8_t>(c);
    if (code < kFontFirstGlyph || code > kFontLastGlyph) {
        return '?' - kFontFirstGlyph;
    }
    return code - kFontFirstGlyph;
}

} // namespace

int32_t BitmapFont::charAdvance(char c) const {
    const uint32_t index = glyphIndex(c);
    return kind_ == FontKind::Console ? kConsoleFontAdvances[index]
                                      : kUiFontAdvances[index];
}

int32_t BitmapFont::textWidth(const char* text) const {
    int32_t width = 0;
    for (uint32_t i = 0; text[i] != '\0'; ++i) {
        width += charAdvance(text[i]);
    }
    return width;
}

int32_t BitmapFont::textWidth(const char* text, uint32_t length) const {
    int32_t width = 0;
    for (uint32_t i = 0; i < length && text[i] != '\0'; ++i) {
        width += charAdvance(text[i]);
    }
    return width;
}

void BitmapFont::drawText(Framebuffer& framebuffer, int32_t x, int32_t y,
                          const char* text, Rgba color) {
    uint32_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    drawText(framebuffer, x, y, text, length, color);
}

void BitmapFont::drawText(Framebuffer& framebuffer, int32_t x, int32_t y,
                          const char* text, uint32_t length, Rgba color) {
    const Rect clip = framebuffer.clip();
    if (y + line_height <= clip.y || y >= clip.y + clip.height) {
        return;
    }
    int32_t cursor_x = x;
    for (uint32_t i = 0; i < length; ++i) {
        const uint32_t index = glyphIndex(text[i]);
        if (kind_ == FontKind::Console) {
            framebuffer.drawGlyph(cursor_x, y, &kConsoleFontGlyphs[index][0][0],
                                  kConsoleFontCellWidth, kFontLineHeight,
                                  kConsoleFontCellWidth, color);
        } else {
            framebuffer.drawGlyph(cursor_x, y, &kUiFontGlyphs[index][0][0],
                                  kUiFontCellWidth, kFontLineHeight,
                                  kUiFontCellWidth, color);
        }
        cursor_x += charAdvance(text[i]);
        if (cursor_x >= clip.x + clip.width) {
            break;
        }
    }
}

} // namespace sagami::kernel
