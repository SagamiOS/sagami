#include "SagamiCompositor/surface/Surface.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// surface: formats and colour conversion
// ----------------------------------------------------------------

bool formatHasAlpha(PixelFormat format) {
    return format != PixelFormat::Xrgb8888 &&
           format != PixelFormat::Bgrx8888;
}

const char* formatName(PixelFormat format) {
    switch (format) {
    case PixelFormat::Argb8888: return "ARGB8888";
    case PixelFormat::Bgra8888: return "BGRA8888";
    case PixelFormat::Rgba8888: return "RGBA8888";
    case PixelFormat::Abgr8888: return "ABGR8888";
    case PixelFormat::Xrgb8888: return "XRGB8888";
    case PixelFormat::Bgrx8888: return "BGRX8888";
    }
    return "unknown";
}

PremultipliedPixel premultiply(Rgba color) {
    return {scale255(color.r, color.a), scale255(color.g, color.a),
            scale255(color.b, color.a), color.a};
}

Rgba unpremultiply(PremultipliedPixel pixel) {
    if (pixel.a == 0) {
        return {0, 0, 0, 0};
    }
    if (pixel.a == 255) {
        return {pixel.r, pixel.g, pixel.b, 255};
    }
    auto channel = [pixel](uint8_t value) {
        uint32_t straight =
            (static_cast<uint32_t>(value) * 255u + pixel.a / 2u) /
            pixel.a;
        if (straight > 255u) {
            straight = 255u;
        }
        return static_cast<uint8_t>(straight);
    };
    return {channel(pixel.r), channel(pixel.g), channel(pixel.b),
            pixel.a};
}

uint32_t packPixel(PremultipliedPixel pixel, PixelFormat format) {
    const uint32_t r = pixel.r;
    const uint32_t g = pixel.g;
    const uint32_t b = pixel.b;
    const uint32_t a = pixel.a;
    switch (format) {
    case PixelFormat::Argb8888:
        return (a << 24) | (r << 16) | (g << 8) | b;
    case PixelFormat::Bgra8888:
        return (b << 24) | (g << 16) | (r << 8) | a;
    case PixelFormat::Rgba8888:
        return (r << 24) | (g << 16) | (b << 8) | a;
    case PixelFormat::Abgr8888:
        return (a << 24) | (b << 16) | (g << 8) | r;
    case PixelFormat::Xrgb8888:
        return 0xFF000000u | (r << 16) | (g << 8) | b;
    case PixelFormat::Bgrx8888:
        return (b << 24) | (g << 16) | (r << 8) | 0xFFu;
    }
    return 0;
}

PremultipliedPixel unpackPixel(uint32_t value, PixelFormat format) {
    auto byte = [value](uint32_t shift) {
        return static_cast<uint8_t>((value >> shift) & 0xFFu);
    };
    switch (format) {
    case PixelFormat::Argb8888:
        return {byte(16), byte(8), byte(0), byte(24)};
    case PixelFormat::Bgra8888:
        return {byte(8), byte(16), byte(24), byte(0)};
    case PixelFormat::Rgba8888:
        return {byte(24), byte(16), byte(8), byte(0)};
    case PixelFormat::Abgr8888:
        return {byte(0), byte(8), byte(16), byte(24)};
    case PixelFormat::Xrgb8888:
        return {byte(16), byte(8), byte(0), 255};
    case PixelFormat::Bgrx8888:
        return {byte(8), byte(16), byte(24), 255};
    }
    return {};
}

uint32_t convertPixel(uint32_t value, PixelFormat from,
                      PixelFormat to) {
    if (from == to) {
        return value;
    }
    return packForSurface(unpackPixel(value, from), to);
}

bool Surface::valid() const {
    return pixels != nullptr && width >= 1 && height >= 1 &&
           width <= kMaxDimension && height <= kMaxDimension &&
           stride_pixels >= width && stride_pixels <= kMaxStride;
}

size_t Surface::byteSize() const {
    if (width < 1 || height < 1 || width > kMaxDimension ||
        height > kMaxDimension || stride_pixels < width ||
        stride_pixels > kMaxStride) {
        return 0;
    }
    const uint64_t bytes = static_cast<uint64_t>(stride_pixels) *
                           height * 4u;
    if (bytes > static_cast<uint64_t>(~static_cast<size_t>(0))) {
        return 0;
    }
    return static_cast<size_t>(bytes);
}

Status makeSurface(uint32_t* pixels, uint32_t width, uint32_t height,
                   uint32_t stride_pixels, PixelFormat format,
                   Surface& out) {
    Surface surface {pixels, width, height, stride_pixels, format};
    if (!surface.valid() || surface.byteSize() == 0) {
        return Status::InvalidArgument;
    }
    out = surface;
    return Status::Ok;
}

Status makeSurface(uint32_t* pixels, uint32_t width, uint32_t height,
                   PixelFormat format, Surface& out) {
    return makeSurface(pixels, width, height, width, format, out);
}

PremultipliedPixel surfacePixel(const Surface& surface, int32_t x,
                                int32_t y) {
    if (!surface.valid() || x < 0 || y < 0 ||
        x >= static_cast<int32_t>(surface.width) ||
        y >= static_cast<int32_t>(surface.height)) {
        return {};
    }
    return unpackPixel(*pixelAddress(surface, x, y), surface.format);
}

void setSurfacePixel(Surface& surface, int32_t x, int32_t y,
                     PremultipliedPixel pixel) {
    if (!surface.valid() || x < 0 || y < 0 ||
        x >= static_cast<int32_t>(surface.width) ||
        y >= static_cast<int32_t>(surface.height)) {
        return;
    }
    *pixelAddress(surface, x, y) =
        packForSurface(pixel, surface.format);
}

void fillSurfaceRect(Surface& surface, Rect rect, Rgba color) {
    if (!surface.valid()) {
        return;
    }
    const Rect clipped = intersectRect(rect, surface.bounds());
    if (rectEmpty(clipped)) {
        return;
    }
    const uint32_t packed =
        packForSurface(premultiply(color), surface.format);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height; ++y) {
        uint32_t* row = pixelAddress(surface, clipped.x, y);
        for (int32_t x = 0; x < clipped.width; ++x) {
            row[x] = packed;
        }
    }
}

void clearSurface(Surface& surface, Rgba color) {
    fillSurfaceRect(surface, surface.bounds(), color);
}

void blendSurfaceRect(Surface& surface, Rect rect, Rgba color) {
    if (!surface.valid() || color.a == 0) {
        return;
    }
    const Rect clipped = intersectRect(rect, surface.bounds());
    if (rectEmpty(clipped)) {
        return;
    }
    const PremultipliedPixel src = premultiply(color);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height; ++y) {
        for (int32_t x = clipped.x; x < clipped.x + clipped.width;
             ++x) {
            uint32_t* dst = pixelAddress(surface, x, y);
            if (src.a == 255) {
                *dst = packForSurface(src, surface.format);
            } else {
                *dst = packForSurface(
                    sourceOver(src,
                               unpackPixel(*dst, surface.format)),
                    surface.format);
            }
        }
    }
}

Status convertSurfaceRegion(Surface& destination,
                            const Surface& source, Rect rect) {
    if (!destination.valid() || !source.valid()) {
        return Status::InvalidArgument;
    }
    Rect clipped = intersectRect(rect, destination.bounds());
    clipped = intersectRect(clipped, source.bounds());
    if (rectEmpty(clipped)) {
        return Status::Ok;
    }
    for (int32_t y = clipped.y; y < clipped.y + clipped.height; ++y) {
        for (int32_t x = clipped.x; x < clipped.x + clipped.width;
             ++x) {
            const uint32_t value = *pixelAddress(source, x, y);
            *pixelAddress(destination, x, y) =
                convertPixel(value, source.format, destination.format);
        }
    }
    return Status::Ok;
}

} // namespace sagami::kernel::compositor
