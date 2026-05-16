#include <ft2build.h>
#include FT_FREETYPE_H

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {

constexpr int kFirstGlyph = 32;
constexpr int kLastGlyph = 126;
constexpr int kGlyphCount = kLastGlyph - kFirstGlyph + 1;
constexpr int kPixelSize = 14;
constexpr int kCellWidth = 11;
constexpr int kLineHeight = 17;
constexpr int kBaseline = 13;

void fail(const char* message) {
    std::fprintf(stderr, "fontgen: %s\n", message);
    std::exit(1);
}

void emitHeader(const char* path) {
    FILE* out = std::fopen(path, "wb");
    if (out == nullptr) {
        fail("failed to open output header");
    }

    std::fprintf(out,
        "#pragma once\n"
        "\n"
        "#include <stdint.h>\n"
        "\n"
        "namespace sagami::kernel {\n"
        "\n"
        "constexpr uint32_t kFontFirstGlyph = %d;\n"
        "constexpr uint32_t kFontLastGlyph = %d;\n"
        "constexpr uint32_t kFontGlyphCount = %d;\n"
        "constexpr int32_t kFontAdvance = %d;\n"
        "constexpr int32_t kFontLineHeight = %d;\n"
        "constexpr int32_t kFontCellWidth = %d;\n"
        "extern const uint8_t kFontGlyphs[kFontGlyphCount][kFontLineHeight][kFontCellWidth];\n"
        "\n"
        "} // namespace sagami::kernel\n",
        kFirstGlyph,
        kLastGlyph,
        kGlyphCount,
        kCellWidth,
        kLineHeight,
        kCellWidth);

    std::fclose(out);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s FONT.ttf FontData.hpp FontData.cpp\n", argv[0]);
        return 1;
    }

    FT_Library library;
    if (FT_Init_FreeType(&library) != 0) {
        fail("FT_Init_FreeType failed");
    }

    FT_Face face;
    if (FT_New_Face(library, argv[1], 0, &face) != 0) {
        fail("FT_New_Face failed");
    }

    if (FT_Set_Pixel_Sizes(face, 0, kPixelSize) != 0) {
        fail("FT_Set_Pixel_Sizes failed");
    }

    emitHeader(argv[2]);

    FILE* out = std::fopen(argv[3], "wb");
    if (out == nullptr) {
        fail("failed to open output source");
    }

    std::fprintf(out,
        "#include \"sagami/kernel/generated/FontData.hpp\"\n"
        "\n"
        "namespace sagami::kernel {\n"
        "\n"
        "const uint8_t kFontGlyphs[kFontGlyphCount][kFontLineHeight][kFontCellWidth] = {\n");

    for (int codepoint = kFirstGlyph; codepoint <= kLastGlyph; ++codepoint) {
        uint8_t cell[kLineHeight][kCellWidth] {};

        if (FT_Load_Char(face, static_cast<FT_ULong>(codepoint), FT_LOAD_RENDER) == 0) {
            const FT_GlyphSlot glyph = face->glyph;
            const FT_Bitmap& bitmap = glyph->bitmap;
            const int pen_x = 0;
            const int pen_y = kBaseline;
            const int origin_x = pen_x + glyph->bitmap_left;
            const int origin_y = pen_y - glyph->bitmap_top;

            for (int y = 0; y < static_cast<int>(bitmap.rows); ++y) {
                for (int x = 0; x < static_cast<int>(bitmap.width); ++x) {
                    const int target_x = origin_x + x;
                    const int target_y = origin_y + y;
                    if (target_x < 0 || target_x >= kCellWidth || target_y < 0 || target_y >= kLineHeight) {
                        continue;
                    }
                    const uint8_t alpha = bitmap.buffer[y * bitmap.pitch + x];
                    cell[target_y][target_x] = alpha;
                }
            }
        }

        std::fprintf(out, "    { // 0x%02X '%c'\n", codepoint, codepoint == '\\' ? ' ' : codepoint);
        for (int y = 0; y < kLineHeight; ++y) {
            std::fprintf(out, "        {");
            for (int x = 0; x < kCellWidth; ++x) {
                std::fprintf(out, "%3u%s", cell[y][x], x == kCellWidth - 1 ? "" : ", ");
            }
            std::fprintf(out, "}%s\n", y == kLineHeight - 1 ? "" : ",");
        }
        std::fprintf(out, "    }%s\n", codepoint == kLastGlyph ? "" : ",");
    }

    std::fprintf(out,
        "};\n"
        "\n"
        "} // namespace sagami::kernel\n");

    std::fclose(out);
    FT_Done_Face(face);
    FT_Done_FreeType(library);
    return 0;
}
