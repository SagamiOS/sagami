#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

struct CursorSpec {
    const char* enum_name;
    const char* path;
};

constexpr CursorSpec kCursors[] {
    {"NormalSelect", "cursors/Normal Select.cur"},
    {"Busy", "cursors/Busy.cur"},
    {"WorkingInBackground", "cursors/Working In Background.cur"},
    {"Move", "cursors/Move.cur"},
    {"HorizontalResize", "cursors/Horizontal Resize.cur"},
    {"VerticalResize", "cursors/Vertical Resize.cur"},
    {"DiagonalResize1", "cursors/Diagonal Resize 1.cur"},
    {"DiagonalResize2", "cursors/Diagonal Resize 2.cur"},
};

uint16_t read16(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

uint32_t read32(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint32_t>(data[offset] |
                                 (data[offset + 1] << 8) |
                                 (data[offset + 2] << 16) |
                                 (data[offset + 3] << 24));
}

std::vector<uint8_t> readFile(const char* path) {
    FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        std::fprintf(stderr, "cursorgen: failed to open %s\n", path);
        std::exit(1);
    }
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (std::fread(data.data(), 1, data.size(), file) != data.size()) {
        std::fprintf(stderr, "cursorgen: failed to read %s\n", path);
        std::exit(1);
    }
    std::fclose(file);
    return data;
}

struct ParsedCursor {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t hotspot_x = 0;
    uint32_t hotspot_y = 0;
    std::vector<uint32_t> pixels;
};

ParsedCursor parseCursor(const char* path) {
    const std::vector<uint8_t> data = readFile(path);
    if (data.size() < 22 || read16(data, 0) != 0 || read16(data, 2) != 2 || read16(data, 4) == 0) {
        std::fprintf(stderr, "cursorgen: unsupported cursor header in %s\n", path);
        std::exit(1);
    }

    const size_t entry = 6;
    const uint32_t directory_width = data[entry] == 0 ? 256u : data[entry];
    const uint32_t directory_height = data[entry + 1] == 0 ? 256u : data[entry + 1];
    const uint32_t hotspot_x = read16(data, entry + 4);
    const uint32_t hotspot_y = read16(data, entry + 6);
    const uint32_t image_offset = read32(data, entry + 12);

    if (image_offset + 40 > data.size() || read32(data, image_offset) < 40) {
        std::fprintf(stderr, "cursorgen: unsupported bitmap header in %s\n", path);
        std::exit(1);
    }

    const uint32_t dib_width = read32(data, image_offset + 4);
    const uint32_t dib_height = read32(data, image_offset + 8) / 2u;
    const uint16_t bit_count = read16(data, image_offset + 14);
    const uint32_t compression = read32(data, image_offset + 16);
    const uint32_t width = dib_width == 0 ? directory_width : dib_width;
    const uint32_t height = dib_height == 0 ? directory_height : dib_height;

    if (bit_count != 32 || compression != 0 || width == 0 || height == 0) {
        std::fprintf(stderr, "cursorgen: only uncompressed 32-bit .cur files are supported: %s\n", path);
        std::exit(1);
    }

    const size_t pixel_offset = image_offset + read32(data, image_offset);
    if (pixel_offset + width * height * 4 > data.size()) {
        std::fprintf(stderr, "cursorgen: truncated pixel data in %s\n", path);
        std::exit(1);
    }

    ParsedCursor cursor;
    cursor.width = width;
    cursor.height = height;
    cursor.hotspot_x = hotspot_x;
    cursor.hotspot_y = hotspot_y;
    cursor.pixels.resize(width * height);

    bool has_alpha = false;
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t source_y = height - 1 - y;
        for (uint32_t x = 0; x < width; ++x) {
            const size_t offset = pixel_offset + (static_cast<size_t>(source_y) * width + x) * 4;
            const uint8_t b = data[offset + 0];
            const uint8_t g = data[offset + 1];
            const uint8_t r = data[offset + 2];
            const uint8_t a = data[offset + 3];
            if (a != 0) {
                has_alpha = true;
            }
            cursor.pixels[static_cast<size_t>(y) * width + x] =
                (static_cast<uint32_t>(a) << 24) |
                (static_cast<uint32_t>(r) << 16) |
                (static_cast<uint32_t>(g) << 8) |
                static_cast<uint32_t>(b);
        }
    }

    const size_t mask_offset = pixel_offset + static_cast<size_t>(width) * height * 4;
    const size_t mask_stride = ((width + 31u) / 32u) * 4u;
    if (mask_offset + mask_stride * height <= data.size()) {
        for (uint32_t y = 0; y < height; ++y) {
            const uint32_t source_y = height - 1 - y;
            for (uint32_t x = 0; x < width; ++x) {
                const size_t byte_offset = mask_offset + static_cast<size_t>(source_y) * mask_stride + x / 8u;
                const bool transparent = (data[byte_offset] & (0x80u >> (x % 8u))) != 0;
                uint32_t& pixel = cursor.pixels[static_cast<size_t>(y) * width + x];
                if (transparent) {
                    pixel &= 0x00FFFFFFu;
                } else if (!has_alpha) {
                    pixel |= 0xFF000000u;
                }
            }
        }
    }

    return cursor;
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s CursorData.cpp\n", argv[0]);
        return 1;
    }

    FILE* out = std::fopen(argv[1], "wb");
    if (out == nullptr) {
        std::fprintf(stderr, "cursorgen: failed to open %s\n", argv[1]);
        return 1;
    }

    std::fprintf(out,
        "#include \"sagami/kernel/Cursor.hpp\"\n"
        "\n"
        "namespace sagami::kernel {\n"
        "namespace {\n\n");

    ParsedCursor parsed[sizeof(kCursors) / sizeof(kCursors[0])];
    for (size_t i = 0; i < sizeof(kCursors) / sizeof(kCursors[0]); ++i) {
        parsed[i] = parseCursor(kCursors[i].path);
        std::fprintf(out, "const uint32_t k%sPixels[] = {\n", kCursors[i].enum_name);
        for (size_t pixel = 0; pixel < parsed[i].pixels.size(); ++pixel) {
            std::fprintf(out, "0x%08Xu%s", parsed[i].pixels[pixel], pixel + 1 == parsed[i].pixels.size() ? "" : ",");
            if (pixel % 8 == 7) {
                std::fprintf(out, "\n");
            }
        }
        std::fprintf(out, "\n};\n\n");
    }

    std::fprintf(out, "const CursorBitmap kCursorBitmaps[] = {\n");
    for (size_t i = 0; i < sizeof(kCursors) / sizeof(kCursors[0]); ++i) {
        std::fprintf(out,
            "    {%u, %u, %u, %u, k%sPixels}%s\n",
            parsed[i].width,
            parsed[i].height,
            parsed[i].hotspot_x,
            parsed[i].hotspot_y,
            kCursors[i].enum_name,
            i + 1 == sizeof(kCursors) / sizeof(kCursors[0]) ? "" : ",");
    }
    std::fprintf(out,
        "};\n\n"
        "} // namespace\n\n"
        "const CursorBitmap& cursorBitmap(CursorKind kind) {\n"
        "    return kCursorBitmaps[static_cast<uint32_t>(kind)];\n"
        "}\n\n"
        "} // namespace sagami::kernel\n");

    std::fclose(out);
    return 0;
}
