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

namespace {

// Binomial weights C(2r, r+k) for k=-r..r, built by Pascal's
// rule in 64-bit (C(32,16) fits easily). Sum is 4^r.
struct GaussianKernel {
    uint64_t weights[33] {};
    uint64_t sum = 1;
    int32_t radius = 0;
};
GaussianKernel makeGaussianKernel(uint32_t radius) {
    GaussianKernel kernel {};
    kernel.radius = static_cast<int32_t>(radius);
    uint64_t row[33] {};
    row[0] = 1;
    for (uint32_t n = 1; n <= radius * 2; ++n) {
        for (uint32_t k = n; k >= 1; --k) {
            row[k] += row[k - 1];
        }
    }
    kernel.sum = 0;
    for (uint32_t k = 0; k <= radius * 2; ++k) {
        kernel.weights[k] = row[k];
        kernel.sum += row[k];
    }
    return kernel;
}
PremultipliedPixel weightedAverage(const uint64_t sums[4],
                                   uint64_t total) {
    const uint64_t half = total / 2;
    return {static_cast<uint8_t>((sums[0] + half) / total),
            static_cast<uint8_t>((sums[1] + half) / total),
            static_cast<uint8_t>((sums[2] + half) / total),
            static_cast<uint8_t>((sums[3] + half) / total)};
}
void gaussianHorizontal(const Surface& source, Rect region,
                        Surface& scratch,
                        const GaussianKernel& kernel) {
    const int32_t r = kernel.radius;
    for (int32_t row = 0; row < region.height; ++row) {
        const int32_t sy = region.y + row;
        for (int32_t col = 0; col < region.width; ++col) {
            uint64_t sums[4] = {0, 0, 0, 0};
            for (int32_t k = -r; k <= r; ++k) {
                const PremultipliedPixel px = unpackPixel(
                    *pixelAddress(source,
                                  region.x + clampIndex(col + k,
                                                        region.width),
                                  sy),
                    source.format);
                const uint64_t w =
                    kernel.weights[static_cast<uint32_t>(k + r)];
                sums[0] += w * px.r;
                sums[1] += w * px.g;
                sums[2] += w * px.b;
                sums[3] += w * px.a;
            }
            *pixelAddress(scratch, col, row) = packForSurface(
                weightedAverage(sums, kernel.sum), scratch.format);
        }
    }
}
void gaussianVertical(const Surface& scratch, Surface& destination,
                      Rect region, const GaussianKernel& kernel) {
    const int32_t r = kernel.radius;
    for (int32_t col = 0; col < region.width; ++col) {
        for (int32_t row = 0; row < region.height; ++row) {
            uint64_t sums[4] = {0, 0, 0, 0};
            for (int32_t k = -r; k <= r; ++k) {
                const PremultipliedPixel px = unpackPixel(
                    *pixelAddress(scratch, col,
                                  clampIndex(row + k, region.height)),
                    scratch.format);
                const uint64_t w =
                    kernel.weights[static_cast<uint32_t>(k + r)];
                sums[0] += w * px.r;
                sums[1] += w * px.g;
                sums[2] += w * px.b;
                sums[3] += w * px.a;
            }
            *pixelAddress(destination, region.x + col,
                          region.y + row) =
                packForSurface(weightedAverage(sums, kernel.sum),
                               destination.format);
        }
    }
}
} // namespace

Status blurGaussianRegion(Surface& surface, Rect rect,
                          uint32_t radius, uint32_t iterations,
                          Surface& scratch) {
    if (!surface.valid() || iterations < 1 ||
        iterations > max_blur_iterations) {
        return Status::InvalidArgument;
    }
    const Rect region = intersectRect(rect, surface.bounds());
    if (rectEmpty(region) || radius == 0) {
        return Status::Ok;
    }
    if (radius > 16) {
        radius = 16;
    }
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
    const GaussianKernel kernel = makeGaussianKernel(radius);
    for (uint32_t i = 0; i < iterations; ++i) {
        gaussianHorizontal(surface, region, scratch_view, kernel);
        gaussianVertical(scratch_view, surface, region, kernel);
    }
    return Status::Ok;
}

} // namespace sagami::kernel::compositor
