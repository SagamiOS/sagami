#include "sagami/kernel/Gpu2d.hpp"

namespace sagami::kernel {
namespace {

int64_t max64(int64_t a, int64_t b) { return a > b ? a : b; }
int64_t min64(int64_t a, int64_t b) { return a < b ? a : b; }

uint32_t scaleToMask(uint8_t value, uint8_t mask_bits) {
    if (mask_bits == 8) {
        return value;
    }
    const uint32_t max_value = (1u << mask_bits) - 1u;
    return (static_cast<uint32_t>(value) * max_value + 127u) / 255u;
}

uint8_t scaleFromMask(uint32_t value, uint8_t mask_bits) {
    if (mask_bits == 8) {
        return static_cast<uint8_t>(value);
    }
    const uint32_t max_value = (1u << mask_bits) - 1u;
    if (max_value == 0) {
        return 0;
    }
    return static_cast<uint8_t>((value * 255u + max_value / 2u) /
                                max_value);
}

void copyRowBytes(uint8_t* destination, const uint8_t* source,
                  size_t bytes) {
    if (destination == source || bytes == 0) {
        return;
    }
    // Word-wise copy in the direction that is safe for overlap.
    if (destination < source) {
        size_t i = 0;
        for (; i + 8 <= bytes; i += 8) {
            uint64_t value = 0;
            __builtin_memcpy(&value, source + i, 8);
            __builtin_memcpy(destination + i, &value, 8);
        }
        for (; i < bytes; ++i) {
            destination[i] = source[i];
        }
    } else {
        size_t i = bytes;
        while (i >= 8) {
            i -= 8;
            uint64_t value = 0;
            __builtin_memcpy(&value, source + i, 8);
            __builtin_memcpy(destination + i, &value, 8);
        }
        while (i > 0) {
            --i;
            destination[i] = source[i];
        }
    }
}

} // namespace

Rect clipRectToSurface(Rect rect, uint32_t width, uint32_t height,
                       Rect clip) {
    const int64_t x0 = max64(max64(rect.x, clip.x), 0);
    const int64_t y0 = max64(max64(rect.y, clip.y), 0);
    const int64_t x1 = min64(
        min64(static_cast<int64_t>(rect.x) + rect.width,
              static_cast<int64_t>(clip.x) + clip.width),
        static_cast<int64_t>(width));
    const int64_t y1 = min64(
        min64(static_cast<int64_t>(rect.y) + rect.height,
              static_cast<int64_t>(clip.y) + clip.height),
        static_cast<int64_t>(height));
    if (x1 <= x0 || y1 <= y0) {
        return {0, 0, 0, 0};
    }
    return {static_cast<int32_t>(x0), static_cast<int32_t>(y0),
            static_cast<int32_t>(x1 - x0),
            static_cast<int32_t>(y1 - y0)};
}

void fillPixels32(uint32_t* destination, uint32_t pixel,
                  size_t count) {
    size_t i = 0;
    if (count > 0 &&
        (reinterpret_cast<uintptr_t>(destination) & 0x7u) != 0) {
        destination[i++] = pixel;
    }
    const uint64_t pair =
        (static_cast<uint64_t>(pixel) << 32) | pixel;
    auto* pairs = reinterpret_cast<uint64_t*>(destination + i);
    const size_t pair_count = (count - i) / 2;
    for (size_t p = 0; p < pair_count; ++p) {
        pairs[p] = pair;
    }
    i += pair_count * 2;
    if (i < count) {
        destination[i] = pixel;
    }
}

void copyRect32(uint8_t* destination, uint32_t destination_pitch,
                const uint8_t* source, uint32_t source_pitch,
                uint32_t width, uint32_t height, Rect rect,
                Rect clip) {
    if (destination == nullptr || source == nullptr) {
        return;
    }
    const Rect clipped = clipRectToSurface(rect, width, height, clip);
    if (clipped.width <= 0 || clipped.height <= 0) {
        return;
    }
    const size_t row_bytes = static_cast<size_t>(clipped.width) * 4u;
    const size_t x_offset = static_cast<size_t>(clipped.x) * 4u;
    // If the destination rows sit below the source rows in the
    // same buffer, copying top-down would overwrite unread
    // source rows; go bottom-up instead.
    const bool bottom_up =
        destination > source &&
        destination < source + static_cast<size_t>(height) *
                                  source_pitch;
    for (int32_t row = 0; row < clipped.height; ++row) {
        const int32_t y = bottom_up
                              ? clipped.y + clipped.height - 1 - row
                              : clipped.y + row;
        uint8_t* dst = destination +
                       static_cast<size_t>(y) * destination_pitch +
                       x_offset;
        const uint8_t* src = source +
                             static_cast<size_t>(y) * source_pitch +
                             x_offset;
        copyRowBytes(dst, src, row_bytes);
    }
}

uint32_t packPixel32(Rgba color, const PixelLayout& layout) {
    return (scaleToMask(color.r, layout.red_mask)
            << layout.red_pos) |
           (scaleToMask(color.g, layout.green_mask)
            << layout.green_pos) |
           (scaleToMask(color.b, layout.blue_mask)
            << layout.blue_pos);
}

Rgba unpackPixel32(uint32_t pixel, const PixelLayout& layout) {
    auto channel = [pixel](uint8_t pos, uint8_t mask_bits) {
        const uint32_t mask =
            mask_bits >= 32 ? 0xFFFFFFFFu : ((1u << mask_bits) - 1u);
        return scaleFromMask((pixel >> pos) & mask, mask_bits);
    };
    return {channel(layout.red_pos, layout.red_mask),
            channel(layout.green_pos, layout.green_mask),
            channel(layout.blue_pos, layout.blue_mask), 255};
}

uint32_t blendPixel32(uint32_t destination, Rgba color,
                      uint8_t alpha, const PixelLayout& layout) {
    if (alpha == 0) {
        return destination;
    }
    if (alpha == 255) {
        return packPixel32(color, layout);
    }
    const Rgba dst = unpackPixel32(destination, layout);
    const uint32_t inv_alpha = 255u - alpha;
    const Rgba blended {
        static_cast<uint8_t>(divideBy255(
            static_cast<uint32_t>(color.r) * alpha +
            static_cast<uint32_t>(dst.r) * inv_alpha)),
        static_cast<uint8_t>(divideBy255(
            static_cast<uint32_t>(color.g) * alpha +
            static_cast<uint32_t>(dst.g) * inv_alpha)),
        static_cast<uint8_t>(divideBy255(
            static_cast<uint32_t>(color.b) * alpha +
            static_cast<uint32_t>(dst.b) * inv_alpha)),
        255,
    };
    return packPixel32(blended, layout);
}

} // namespace sagami::kernel
