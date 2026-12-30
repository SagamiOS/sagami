#pragma once

// M PLUS 1 Medium proportional alpha font for userland GUI programs,
// matching the kernel UI font (fonts/MPLUS1-OFL.txt). Glyphs cover
// printable ASCII (32..126) plus Japanese kana / punctuation /
// fullwidth forms from Noto Sans CJK JP (fonts/NotoSansCJK-OFL.txt);
// other codepoints render as '?'.

#include "sagami_font_data.h"
#include "sagami_font_jp_data.h"

#define SAGAMI_FONT_FIRST 32
#define SAGAMI_FONT_LAST 126
#define SAGAMI_FONT_WIDTH 16
#define SAGAMI_FONT_HEIGHT 17
// Average advance, only for rough capacity estimates. Use
// sagami_font_text_width() for real layout.
#define SAGAMI_FONT_ADVANCE 8

static inline int sagami_font_char_advance(unsigned char c) {
    if (c < SAGAMI_FONT_FIRST || c > SAGAMI_FONT_LAST) c = '?';
    return sagami_font_advances[c - SAGAMI_FONT_FIRST];
}

// Index into the Japanese glyph table, or -1 when not covered.
static inline int sagami_font_jp_index(unsigned int codepoint) {
    if (codepoint >= 0x3000 && codepoint <= 0x30FF)
        return (int)(codepoint - 0x3000);
    if (codepoint >= 0xFF01 && codepoint <= 0xFF9F)
        return 0x100 + (int)(codepoint - 0xFF01);
    return -1;
}

static inline int sagami_font_codepoint_advance(unsigned int codepoint) {
    if (codepoint >= SAGAMI_FONT_FIRST && codepoint <= SAGAMI_FONT_LAST)
        return sagami_font_advances[codepoint - SAGAMI_FONT_FIRST];
    int jp = sagami_font_jp_index(codepoint);
    if (jp >= 0) return sagami_font_jp_advances[jp];
    return sagami_font_advances['?' - SAGAMI_FONT_FIRST];
}

static inline int sagami_font_pixel(unsigned char c, int row, int col);
static inline int sagami_font_codepoint_pixel(unsigned int codepoint,
                                              int row, int col) {
    int jp = sagami_font_jp_index(codepoint);
    if (jp < 0)
        return sagami_font_pixel(
            codepoint <= 0xFF ? (unsigned char)codepoint : '?', row, col);
    int index = (jp * SAGAMI_FONT_HEIGHT + row) * SAGAMI_FONT_WIDTH + col;
    unsigned char packed = sagami_font_jp_alpha_packed[index / 2];
    int level = (index % 2 == 0) ? (packed >> 4) : (packed & 0x0F);
    return level * 17;
}

static inline int sagami_font_text_width(const char* text, int length) {
    int width = 0;
    for (int i = 0; i < length; ++i) {
        width += sagami_font_char_advance((unsigned char)text[i]);
    }
    return width;
}

// How many leading characters fit in max_width pixels.
static inline int sagami_font_fit_chars(const char* text, int length,
                                        int max_width) {
    int width = 0;
    int count = 0;
    while (count < length) {
        int adv = sagami_font_char_advance((unsigned char)text[count]);
        if (width + adv > max_width) break;
        width += adv;
        ++count;
    }
    return count;
}

// Alpha (0..255) of one glyph pixel.
static inline int sagami_font_pixel(unsigned char c, int row, int col) {
    if (c < SAGAMI_FONT_FIRST || c > SAGAMI_FONT_LAST) c = '?';
    int index = ((c - SAGAMI_FONT_FIRST) * SAGAMI_FONT_HEIGHT + row) *
                    SAGAMI_FONT_WIDTH +
                col;
    unsigned char packed = sagami_font_alpha_packed[index / 2];
    int level = (index % 2 == 0) ? (packed >> 4) : (packed & 0x0F);
    return level * 17;
}

// Draw one line of text into a tightly packed 0xAARRGGBB buffer,
// alpha-blending over the existing pixels.
static inline void sagami_font_draw_text(unsigned int* pixels, int width,
                                         int height, int x, int y,
                                         const char* text, int length,
                                         unsigned int color) {
    int fr = (int)((color >> 16) & 0xFF);
    int fg = (int)((color >> 8) & 0xFF);
    int fb = (int)(color & 0xFF);
    for (int i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        for (int row = 0; row < SAGAMI_FONT_HEIGHT; ++row) {
            int py = y + row;
            if (py < 0 || py >= height) continue;
            for (int col = 0; col < SAGAMI_FONT_WIDTH; ++col) {
                int px = x + col;
                if (px < 0 || px >= width) continue;
                int alpha = sagami_font_pixel(c, row, col);
                if (alpha == 0) continue;
                unsigned int dst = pixels[py * width + px];
                int inv = 255 - alpha;
                int r = (fr * alpha + (int)((dst >> 16) & 0xFF) * inv) / 255;
                int g = (fg * alpha + (int)((dst >> 8) & 0xFF) * inv) / 255;
                int b = (fb * alpha + (int)(dst & 0xFF) * inv) / 255;
                pixels[py * width + px] =
                    0xFF000000u | ((unsigned int)r << 16) |
                    ((unsigned int)g << 8) | (unsigned int)b;
            }
        }
        x += sagami_font_char_advance(c);
    }
}
