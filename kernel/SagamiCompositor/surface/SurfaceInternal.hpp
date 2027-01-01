#pragma once

// Internal helpers shared by the Sagami Compositor modules
// (surface is the foundation layer, so the common geometry,
// packing and premultiplied-arithmetic helpers live here
// instead of being duplicated per module). Not public API.
//
// All geometry intersection is done in 64-bit arithmetic so
// hostile coordinates (near INT32_MAX) cannot wrap into a
// valid-looking region. No function here allocates.

#include "SagamiCompositor/surface/Surface.hpp"
#include "sagami/kernel/Gpu2d.hpp" // divideBy255

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel::compositor::detail {

constexpr uint32_t kMaxDimension = 16384;
constexpr uint32_t kMaxStride = 65536;

inline int64_t max64(int64_t a, int64_t b) { return a > b ? a : b; }
inline int64_t min64(int64_t a, int64_t b) { return a < b ? a : b; }

// value * alpha / 255, exact for value,alpha <= 255.
inline uint8_t scale255(uint32_t value, uint32_t alpha) {
    return static_cast<uint8_t>(divideBy255(value * alpha));
}

// Intersect rect with bounds (both may be hostile); the result
// always fits in int32 because bounds is a real surface rect.
inline Rect intersectRect(Rect rect, Rect bounds) {
    const int64_t x0 = max64(rect.x, bounds.x);
    const int64_t y0 = max64(rect.y, bounds.y);
    const int64_t x1 = min64(static_cast<int64_t>(rect.x) + rect.width,
                             static_cast<int64_t>(bounds.x) + bounds.width);
    const int64_t y1 = min64(static_cast<int64_t>(rect.y) + rect.height,
                             static_cast<int64_t>(bounds.y) + bounds.height);
    if (x1 <= x0 || y1 <= y0) {
        return {0, 0, 0, 0};
    }
    return {static_cast<int32_t>(x0), static_cast<int32_t>(y0),
            static_cast<int32_t>(x1 - x0), static_cast<int32_t>(y1 - y0)};
}

inline bool rectEmpty(Rect rect) { return rect.width <= 0 || rect.height <= 0; }

// Pack a canonical premultiplied pixel for storage in a surface
// of the given format. X formats store straight colour, so the
// pixel is unpremultiplied first (visible colour preserved).
inline uint32_t packForSurface(PremultipliedPixel pixel, PixelFormat format) {
    if (!formatHasAlpha(format) && pixel.a != 255) {
        const Rgba straight = unpremultiply(pixel);
        pixel = {straight.r, straight.g, straight.b, 255};
    }
    return packPixel(pixel, format);
}

inline uint32_t* pixelAddress(Surface& surface, int32_t x, int32_t y) {
    return surface.pixels +
           static_cast<size_t>(y) * surface.stride_pixels +
           static_cast<size_t>(x);
}
inline const uint32_t* pixelAddress(const Surface& surface, int32_t x,
                             int32_t y) {
    return surface.pixels +
           static_cast<size_t>(y) * surface.stride_pixels +
           static_cast<size_t>(x);
}

// Source Over in premultiplied space: src over dst.
inline PremultipliedPixel sourceOver(PremultipliedPixel src,
                              PremultipliedPixel dst) {
    const uint32_t inv = 255u - src.a;
    return {static_cast<uint8_t>(src.r + scale255(dst.r, inv)),
            static_cast<uint8_t>(src.g + scale255(dst.g, inv)),
            static_cast<uint8_t>(src.b + scale255(dst.b, inv)),
            static_cast<uint8_t>(src.a + scale255(dst.a, inv))};
}

inline PremultipliedPixel scalePixel(PremultipliedPixel pixel, uint8_t alpha) {
    if (alpha == 255) {
        return pixel;
    }
    return {scale255(pixel.r, alpha), scale255(pixel.g, alpha),
            scale255(pixel.b, alpha), scale255(pixel.a, alpha)};
}

} // namespace sagami::kernel::compositor::detail
