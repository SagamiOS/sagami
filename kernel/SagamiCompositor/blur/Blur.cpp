#include "SagamiCompositor/blur/Blur.hpp"
#include "SagamiCompositor/blur/BlurInternal.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// blur: separable two-pass box blur
// ----------------------------------------------------------------

namespace {

struct ChannelSums {
    uint32_t r = 0;
    uint32_t g = 0;
    uint32_t b = 0;
    uint32_t a = 0;
    void add(PremultipliedPixel p) {
        r += p.r; g += p.g; b += p.b; a += p.a;
    }
    void subtract(PremultipliedPixel p) {
        r -= p.r; g -= p.g; b -= p.b; a -= p.a;
    }
    [[nodiscard]] PremultipliedPixel average(uint32_t count) const {
        const uint32_t half = count / 2;
        return {static_cast<uint8_t>((r + half) / count),
                static_cast<uint8_t>((g + half) / count),
                static_cast<uint8_t>((b + half) / count),
                static_cast<uint8_t>((a + half) / count)};
    }
};

int32_t clampIndex(int32_t value, int32_t size) {
    if (value < 0) {
        return 0;
    }
    if (value >= size) {
        return size - 1;
    }
    return value;
}

// One horizontal pass: source region -> scratch (same size).
void blurHorizontal(const Surface& source, Rect region,
                    Surface& scratch, uint32_t radius) {
    const int32_t r = static_cast<int32_t>(radius);
    const uint32_t count = radius * 2 + 1;
    for (int32_t row = 0; row < region.height; ++row) {
        const int32_t sy = region.y + row;
        ChannelSums sums {};
        for (int32_t k = -r; k <= r; ++k) {
            sums.add(unpackPixel(
                *pixelAddress(source,
                              region.x + clampIndex(k, region.width),
                              sy),
                source.format));
        }
        for (int32_t col = 0; col < region.width; ++col) {
            *pixelAddress(scratch, col, row) = packForSurface(
                sums.average(count), scratch.format);
            sums.subtract(unpackPixel(
                *pixelAddress(
                    source,
                    region.x + clampIndex(col - r, region.width), sy),
                source.format));
            sums.add(unpackPixel(
                *pixelAddress(
                    source,
                    region.x + clampIndex(col + r + 1, region.width),
                    sy),
                source.format));
        }
    }
}

// One vertical pass: scratch -> destination region.
void blurVertical(const Surface& scratch, Surface& destination,
                  Rect region, uint32_t radius) {
    const int32_t r = static_cast<int32_t>(radius);
    const uint32_t count = radius * 2 + 1;
    for (int32_t col = 0; col < region.width; ++col) {
        ChannelSums sums {};
        for (int32_t k = -r; k <= r; ++k) {
            sums.add(unpackPixel(
                *pixelAddress(scratch, col,
                              clampIndex(k, region.height)),
                scratch.format));
        }
        for (int32_t row = 0; row < region.height; ++row) {
            *pixelAddress(destination, region.x + col,
                          region.y + row) =
                packForSurface(sums.average(count),
                               destination.format);
            sums.subtract(unpackPixel(
                *pixelAddress(scratch, col,
                              clampIndex(row - r, region.height)),
                scratch.format));
            sums.add(unpackPixel(
                *pixelAddress(
                    scratch, col,
                    clampIndex(row + r + 1, region.height)),
                scratch.format));
        }
    }
}

} // namespace

Status blurBoxRegion(Surface& surface, Rect rect, uint32_t radius,
                     uint32_t iterations, Surface& scratch) {
    if (!surface.valid() || iterations < 1 ||
        iterations > max_blur_iterations) {
        return Status::InvalidArgument;
    }
    const Rect region = intersectRect(rect, surface.bounds());
    if (rectEmpty(region) || radius == 0) {
        return Status::Ok;
    }
    radius = clampRadius(radius);
    if (!scratch.valid() || scratch.pixels == surface.pixels ||
        scratch.width < static_cast<uint32_t>(region.width) ||
        scratch.height < static_cast<uint32_t>(region.height) ||
        (formatHasAlpha(surface.format) &&
         !formatHasAlpha(scratch.format))) {
        return Status::InvalidArgument;
    }
    Surface scratch_view {};
    Status status = makeSurface(
        scratch.pixels, static_cast<uint32_t>(region.width),
        static_cast<uint32_t>(region.height), scratch.stride_pixels,
        scratch.format, scratch_view);
    if (status != Status::Ok) {
        return status;
    }
    for (uint32_t i = 0; i < iterations; ++i) {
        blurHorizontal(surface, region, scratch_view, radius);
        blurVertical(scratch_view, surface, region, radius);
    }
    return Status::Ok;
}

} // namespace sagami::kernel::compositor
