// Generate the kernel bitmap fonts from TrueType sources with FreeType.
//
// Two faces are baked at build time:
//   UI      - M PLUS 1 Medium (proportional), for desktop chrome and apps
//   Console - Cascadia Mono (monospace, 9 px advance), for the terminal.
//             Cascadia Mono is the open font closest to the Consolas face
//             Windows cmd uses; Consolas itself cannot be redistributed.
//
// Usage: fontgen UI.ttf CONSOLE.ttf FontData.hpp FontData.cpp
//        fontgen --userland UI.ttf sagami_font_data.h

#include <ft2build.h>
#include FT_FREETYPE_H

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

constexpr int kFirstGlyph = 32;
constexpr int kLastGlyph = 126;
constexpr int kGlyphCount = kLastGlyph - kFirstGlyph + 1;
constexpr int kLineHeight = 17;
constexpr int kBaseline = 13;

struct FaceSpec {
    const char* name;      // "Ui" / "Console"
    int pixel_size;
    int cell_width;
    int fixed_advance;     // 0 = proportional
};

constexpr FaceSpec kUiSpec {"Ui", 14, 16, 0};
constexpr FaceSpec kConsoleSpec {"Console", 15, 12, 9};

[[noreturn]] void fail(const char* message) {
    std::fprintf(stderr, "fontgen: %s\n", message);
    std::exit(1);
}

struct BakedFace {
    int advance[kGlyphCount] {};
    uint8_t alpha[kGlyphCount][kLineHeight][16] {};
};

BakedFace bake(FT_Library library, const char* path, const FaceSpec& spec) {
    FT_Face face;
    if (FT_New_Face(library, path, 0, &face) != 0) {
        std::fprintf(stderr, "fontgen: cannot open %s\n", path);
        std::exit(1);
    }
    if (FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(spec.pixel_size)) != 0) {
        fail("FT_Set_Pixel_Sizes failed");
    }
    BakedFace baked;
    for (int codepoint = kFirstGlyph; codepoint <= kLastGlyph; ++codepoint) {
        const int index = codepoint - kFirstGlyph;
        if (FT_Load_Char(face, static_cast<FT_ULong>(codepoint), FT_LOAD_RENDER) != 0) {
            fail("FT_Load_Char failed");
        }
        const FT_GlyphSlot glyph = face->glyph;
        int advance = static_cast<int>((glyph->advance.x + 32) >> 6);
        if (spec.fixed_advance != 0) {
            advance = spec.fixed_advance;
        }
        if (advance < 3) {
            advance = 3;
        }
        baked.advance[index] = advance;
        const FT_Bitmap& bitmap = glyph->bitmap;
        const int origin_x = glyph->bitmap_left;
        const int origin_y = kBaseline - glyph->bitmap_top;
        for (int y = 0; y < static_cast<int>(bitmap.rows); ++y) {
            for (int x = 0; x < static_cast<int>(bitmap.width); ++x) {
                const int target_x = origin_x + x;
                const int target_y = origin_y + y;
                if (target_x < 0 || target_x >= spec.cell_width ||
                    target_y < 0 || target_y >= kLineHeight) {
                    continue;
                }
                baked.alpha[index][target_y][target_x] =
                    bitmap.buffer[y * bitmap.pitch + x];
            }
        }
    }
    FT_Done_Face(face);
    return baked;
}

void emitFace(FILE* out, const FaceSpec& spec, const BakedFace& baked) {
    std::fprintf(out, "const int32_t k%sFontAdvances[kFontGlyphCount] = {", spec.name);
    for (int i = 0; i < kGlyphCount; ++i) {
        std::fprintf(out, "%s%d", i == 0 ? "" : ", ", baked.advance[i]);
    }
    std::fprintf(out, "};\n\n");
    std::fprintf(out, "const uint8_t k%sFontGlyphs[kFontGlyphCount][kFontLineHeight][k%sFontCellWidth] = {\n",
                 spec.name, spec.name);
    for (int i = 0; i < kGlyphCount; ++i) {
        std::fprintf(out, "    { // 0x%02X\n", kFirstGlyph + i);
        for (int y = 0; y < kLineHeight; ++y) {
            std::fprintf(out, "        {");
            for (int x = 0; x < spec.cell_width; ++x) {
                std::fprintf(out, "%3u%s", baked.alpha[i][y][x],
                             x == spec.cell_width - 1 ? "" : ", ");
            }
            std::fprintf(out, "}%s\n", y == kLineHeight - 1 ? "" : ",");
        }
        std::fprintf(out, "    }%s\n", i == kGlyphCount - 1 ? "" : ",");
    }
    std::fprintf(out, "};\n\n");
}

void emitKernel(const char* ui_path, const char* console_path,
                const char* header_path, const char* source_path) {
    FT_Library library;
    if (FT_Init_FreeType(&library) != 0) {
        fail("FT_Init_FreeType failed");
    }
    const BakedFace ui = bake(library, ui_path, kUiSpec);
    const BakedFace console = bake(library, console_path, kConsoleSpec);
    FT_Done_FreeType(library);

    FILE* header = std::fopen(header_path, "wb");
    if (header == nullptr) {
        fail("failed to open output header");
    }
    std::fprintf(header,
        "#pragma once\n\n"
        "#include <stdint.h>\n\n"
        "namespace sagami::kernel {\n\n"
        "constexpr uint32_t kFontFirstGlyph = %d;\n"
        "constexpr uint32_t kFontLastGlyph = %d;\n"
        "constexpr uint32_t kFontGlyphCount = %d;\n"
        "constexpr int32_t kFontLineHeight = %d;\n"
        "constexpr int32_t kUiFontCellWidth = %d;\n"
        "constexpr int32_t kConsoleFontCellWidth = %d;\n"
        "constexpr int32_t kConsoleFontAdvance = %d;\n"
        "extern const int32_t kUiFontAdvances[kFontGlyphCount];\n"
        "extern const int32_t kConsoleFontAdvances[kFontGlyphCount];\n"
        "extern const uint8_t kUiFontGlyphs[kFontGlyphCount][kFontLineHeight][kUiFontCellWidth];\n"
        "extern const uint8_t kConsoleFontGlyphs[kFontGlyphCount][kFontLineHeight][kConsoleFontCellWidth];\n\n"
        "} // namespace sagami::kernel\n",
        kFirstGlyph, kLastGlyph, kGlyphCount, kLineHeight,
        kUiSpec.cell_width, kConsoleSpec.cell_width, kConsoleSpec.fixed_advance);
    std::fclose(header);

    FILE* source = std::fopen(source_path, "wb");
    if (source == nullptr) {
        fail("failed to open output source");
    }
    std::fprintf(source,
        "#include \"sagami/kernel/generated/FontData.hpp\"\n\n"
        "namespace sagami::kernel {\n\n");
    emitFace(source, kUiSpec, ui);
    emitFace(source, kConsoleSpec, console);
    std::fprintf(source, "} // namespace sagami::kernel\n");
    std::fclose(source);
}

// Emit the checked-in userland GUI font header (alpha glyphs + advances).
void emitUserland(const char* ui_path, const char* header_path) {
    FT_Library library;
    if (FT_Init_FreeType(&library) != 0) {
        fail("FT_Init_FreeType failed");
    }
    const BakedFace ui = bake(library, ui_path, kUiSpec);
    FT_Done_FreeType(library);

    FILE* out = std::fopen(header_path, "wb");
    if (out == nullptr) {
        fail("failed to open output header");
    }
    std::fprintf(out,
        "// Generated by tools/fontgen.cpp --userland from M PLUS 1 Medium\n"
        "// (fonts/MPLUS1-OFL.txt). Do not edit by hand; regenerate with:\n"
        "//   base64 -d fonts/MPLUS1-Medium-subset.ttf.b64 > /tmp/ui.ttf\n"
        "//   build/fontgen --userland /tmp/ui.ttf userland/lib/sagami_font_data.h\n"
        "#pragma once\n\n"
        "static const unsigned char sagami_font_advances[%d] = {",
        kGlyphCount);
    for (int i = 0; i < kGlyphCount; ++i) {
        std::fprintf(out, "%s%d", i == 0 ? "" : ", ", ui.advance[i]);
    }
    // Alpha is packed two 4-bit levels per byte to keep the header small.
    std::fprintf(out, "};\n\nstatic const unsigned char sagami_font_alpha_packed[%d] = {\n",
                 kGlyphCount * kLineHeight * kUiSpec.cell_width / 2);
    int emitted = 0;
    for (int i = 0; i < kGlyphCount; ++i) {
        for (int y = 0; y < kLineHeight; ++y) {
            for (int x = 0; x < kUiSpec.cell_width; x += 2) {
                const int hi = (ui.alpha[i][y][x] + 8) / 17;
                const int lo = (ui.alpha[i][y][x + 1] + 8) / 17;
                std::fprintf(out, "%s0x%02x", emitted % 16 == 0 ? "    " : " ",
                             (hi << 4) | lo);
                ++emitted;
                if (emitted % 16 == 0) {
                    std::fprintf(out, ",\n");
                } else {
                    std::fprintf(out, ",");
                }
            }
        }
    }
    std::fprintf(out, "};\n");
    std::fclose(out);
}

// Japanese kana / punctuation / fullwidth glyphs for userland,
// baked from Noto Sans CJK JP (fonts/NotoSansCJK-OFL.txt). Ranges:
// U+3000..U+30FF (punctuation, hiragana, katakana) and
// U+FF01..U+FF9F (fullwidth forms, halfwidth kana). Kanji are not
// baked; they still render as '?'.
void emitUserlandJp(const char* jp_path, const char* header_path) {
    FT_Library library;
    if (FT_Init_FreeType(&library) != 0) fail("FT_Init_FreeType failed");
    FT_Face face;
    if (FT_New_Face(library, jp_path, 0, &face) != 0) {
        std::fprintf(stderr, "fontgen: cannot open %s\n", jp_path);
        std::exit(1);
    }
    if (FT_Set_Pixel_Sizes(face, 0, 14) != 0) {
        fail("FT_Set_Pixel_Sizes failed");
    }
    struct Range { int first; int count; };
    constexpr Range kRanges[] = {{0x3000, 0x100}, {0xFF01, 0x9F}};
    int total = 0;
    for (const Range& range : kRanges) total += range.count;
    FILE* out = std::fopen(header_path, "wb");
    if (out == nullptr) fail("failed to open output header");
    std::fprintf(out,
        "// Generated by tools/fontgen.cpp --userland-jp from\n"
        "// Noto Sans CJK JP (fonts/NotoSansCJK-OFL.txt).\n"
        "// Do not edit by hand; regenerate with:\n"
        "//   base64 -d fonts/NotoSansCJKJP-subset.ttf.b64 > /tmp/jp.ttf\n"
        "//   build/fontgen --userland-jp /tmp/jp.ttf \\\n"
        "//       userland/lib/sagami_font_jp_data.h\n"
        "#pragma once\n\n"
        "#define SAGAMI_FONT_JP_COUNT %d\n"
        "static const unsigned char sagami_font_jp_advances[%d] = {",
        total, total);
    // Two passes over the same bake: advances, then packed alpha.
    for (int pass = 0; pass < 2; ++pass) {
        int emitted = 0;
        for (const Range& range : kRanges) {
            for (int i = 0; i < range.count; ++i) {
                const int codepoint = range.first + i;
                uint8_t alpha[kLineHeight][16] = {};
                int advance = 14;
                if (FT_Load_Char(face, static_cast<FT_ULong>(codepoint),
                                 FT_LOAD_RENDER) == 0) {
                    const FT_GlyphSlot glyph = face->glyph;
                    advance = static_cast<int>((glyph->advance.x + 32) >> 6);
                    if (advance < 3) advance = 3;
                    if (advance > 16) advance = 16;
                    const FT_Bitmap& bitmap = glyph->bitmap;
                    const int origin_x = glyph->bitmap_left;
                    const int origin_y = kBaseline - glyph->bitmap_top;
                    for (int y = 0; y < static_cast<int>(bitmap.rows); ++y) {
                        for (int x = 0; x < static_cast<int>(bitmap.width);
                             ++x) {
                            const int tx = origin_x + x;
                            const int ty = origin_y + y;
                            if (tx < 0 || tx >= 16 || ty < 0 ||
                                ty >= kLineHeight) {
                                continue;
                            }
                            alpha[ty][tx] = bitmap.buffer[y * bitmap.pitch + x];
                        }
                    }
                }
                if (pass == 0) {
                    std::fprintf(out, "%s%d", emitted == 0 ? "" : ", ",
                                 advance);
                    ++emitted;
                } else {
                    for (int y = 0; y < kLineHeight; ++y) {
                        for (int x = 0; x < 16; x += 2) {
                            const int hi = (alpha[y][x] + 8) / 17;
                            const int lo = (alpha[y][x + 1] + 8) / 17;
                            std::fprintf(out, "%s0x%02x",
                                         emitted % 16 == 0 ? "    " : " ",
                                         (hi << 4) | lo);
                            ++emitted;
                            std::fprintf(out, emitted % 16 == 0 ? ",\n" : ",");
                        }
                    }
                }
            }
        }
        if (pass == 0) {
            std::fprintf(out,
                         "};\n\nstatic const unsigned char "
                         "sagami_font_jp_alpha_packed[%d] = {\n",
                         total * kLineHeight * 16 / 2);
        }
    }
    std::fprintf(out, "};\n");
    std::fclose(out);
    FT_Done_Face(face);
    FT_Done_FreeType(library);
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::strcmp(argv[1], "--userland") == 0) {
        emitUserland(argv[2], argv[3]);
        return 0;
    }
    if (argc == 4 && std::strcmp(argv[1], "--userland-jp") == 0) {
        emitUserlandJp(argv[2], argv[3]);
        return 0;
    }
    if (argc != 5) {
        std::fprintf(stderr,
                     "usage: %s UI.ttf CONSOLE.ttf FontData.hpp FontData.cpp\n"
                     "       %s --userland UI.ttf sagami_font_data.h\n",
                     argv[0], argv[0]);
        return 1;
    }
    emitKernel(argv[1], argv[2], argv[3], argv[4]);
    return 0;
}
