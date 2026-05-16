#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

uint16_t read16(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint16_t>(data[offset] | (data[offset + 1] << 8));
}

uint32_t read32(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<uint32_t>(data[offset] |
                                 (data[offset + 1] << 8) |
                                 (data[offset + 2] << 16) |
                                 (data[offset + 3] << 24));
}

int32_t readSigned32(const std::vector<uint8_t>& data, size_t offset) {
    return static_cast<int32_t>(read32(data, offset));
}

std::vector<uint8_t> readFile(const char* path) {
    FILE* file = std::fopen(path, "rb");
    if (file == nullptr) {
        std::fprintf(stderr, "wallpapergen: failed to open %s\n", path);
        std::exit(1);
    }
    std::fseek(file, 0, SEEK_END);
    const long size = std::ftell(file);
    std::fseek(file, 0, SEEK_SET);
    std::vector<uint8_t> data(static_cast<size_t>(size));
    if (std::fread(data.data(), 1, data.size(), file) != data.size()) {
        std::fprintf(stderr, "wallpapergen: failed to read %s\n", path);
        std::exit(1);
    }
    std::fclose(file);
    return data;
}

void writeHeader(const char* path, uint32_t width, uint32_t height) {
    FILE* file = std::fopen(path, "w");
    if (file == nullptr) {
        std::fprintf(stderr, "wallpapergen: failed to write %s\n", path);
        std::exit(1);
    }

    std::fprintf(file,
        "#pragma once\n"
        "\n"
        "#include <stdint.h>\n"
        "\n"
        "namespace sagami::kernel {\n"
        "\n"
        "struct WallpaperBitmap {\n"
        "    uint32_t width = 0;\n"
        "    uint32_t height = 0;\n"
        "    const uint32_t* pixels = nullptr;\n"
        "};\n"
        "\n"
        "const WallpaperBitmap& wallpaperBitmap();\n"
        "\n"
        "} // namespace sagami::kernel\n");
    std::fclose(file);
    (void)width;
    (void)height;
}

void writeSource(const char* path, const std::vector<uint32_t>& pixels, uint32_t width, uint32_t height) {
    FILE* file = std::fopen(path, "w");
    if (file == nullptr) {
        std::fprintf(stderr, "wallpapergen: failed to write %s\n", path);
        std::exit(1);
    }

    std::fprintf(file,
        "#include \"sagami/kernel/generated/WallpaperData.hpp\"\n"
        "\n"
        "namespace sagami::kernel {\n"
        "namespace {\n"
        "\n"
        "constexpr uint32_t kWallpaperPixels[] {\n");

    for (size_t i = 0; i < pixels.size(); ++i) {
        if (i % 8 == 0) {
            std::fprintf(file, "    ");
        }
        std::fprintf(file, "0x%08Xu", pixels[i]);
        if (i + 1 != pixels.size()) {
            std::fprintf(file, ", ");
        }
        if (i % 8 == 7 || i + 1 == pixels.size()) {
            std::fprintf(file, "\n");
        }
    }

    std::fprintf(file,
        "};\n"
        "\n"
        "const WallpaperBitmap kWallpaper {%uu, %uu, kWallpaperPixels};\n"
        "\n"
        "} // namespace\n"
        "\n"
        "const WallpaperBitmap& wallpaperBitmap() {\n"
        "    return kWallpaper;\n"
        "}\n"
        "\n"
        "} // namespace sagami::kernel\n",
        width,
        height);
    std::fclose(file);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 4) {
        std::fprintf(stderr, "usage: %s wallpaper.bmp WallpaperData.hpp WallpaperData.cpp\n", argv[0]);
        return 1;
    }

    const std::vector<uint8_t> data = readFile(argv[1]);
    if (data.size() < 54 || read16(data, 0) != 0x4D42) {
        std::fprintf(stderr, "wallpapergen: unsupported BMP header\n");
        return 1;
    }

    const uint32_t pixel_offset = read32(data, 10);
    const uint32_t dib_size = read32(data, 14);
    const int32_t width_signed = readSigned32(data, 18);
    const int32_t height_signed = readSigned32(data, 22);
    const uint16_t planes = read16(data, 26);
    const uint16_t bits_per_pixel = read16(data, 28);
    const uint32_t compression = read32(data, 30);

    if (dib_size < 40 || width_signed <= 0 || height_signed == 0 || planes != 1 ||
        (bits_per_pixel != 24 && bits_per_pixel != 32) || compression != 0) {
        std::fprintf(stderr, "wallpapergen: only uncompressed 24/32-bit BMP files are supported\n");
        return 1;
    }

    const uint32_t width = static_cast<uint32_t>(width_signed);
    const uint32_t height = static_cast<uint32_t>(height_signed < 0 ? -height_signed : height_signed);
    const bool top_down = height_signed < 0;
    const uint32_t bytes_per_pixel = bits_per_pixel / 8;
    const uint32_t row_stride = ((width * bytes_per_pixel + 3u) / 4u) * 4u;
    if (pixel_offset + static_cast<size_t>(row_stride) * height > data.size()) {
        std::fprintf(stderr, "wallpapergen: BMP pixel data is truncated\n");
        return 1;
    }

    std::vector<uint32_t> pixels(static_cast<size_t>(width) * height);
    for (uint32_t y = 0; y < height; ++y) {
        const uint32_t source_y = top_down ? y : height - 1u - y;
        const size_t row = pixel_offset + static_cast<size_t>(source_y) * row_stride;
        for (uint32_t x = 0; x < width; ++x) {
            const size_t offset = row + static_cast<size_t>(x) * bytes_per_pixel;
            const uint8_t b = data[offset];
            const uint8_t g = data[offset + 1];
            const uint8_t r = data[offset + 2];
            pixels[static_cast<size_t>(y) * width + x] =
                (static_cast<uint32_t>(r) << 16) |
                (static_cast<uint32_t>(g) << 8) |
                static_cast<uint32_t>(b);
        }
    }

    writeHeader(argv[2], width, height);
    writeSource(argv[3], pixels, width, height);
    return 0;
}
