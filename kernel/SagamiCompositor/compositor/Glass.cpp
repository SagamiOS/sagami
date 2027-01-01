#include "SagamiCompositor/compositor/Glass.hpp"
#include "SagamiCompositor/blur/Blur.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// glass
// ----------------------------------------------------------------

Status compositeGlassPanel(Surface& destination,
                           const Surface& backdrop, Rect rect,
                           const GlassParams& params,
                           Surface& scratch) {
    if (!destination.valid() || !backdrop.valid() ||
        params.blur_iterations < 1 ||
        params.blur_iterations > max_blur_iterations) {
        return Status::InvalidArgument;
    }
    Rect region = intersectRect(rect, destination.bounds());
    region = intersectRect(region, backdrop.bounds());
    if (rectEmpty(region)) {
        return Status::Ok;
    }
    if (!scratch.valid() || scratch.pixels == destination.pixels ||
        scratch.width < static_cast<uint32_t>(region.width) ||
        scratch.height < static_cast<uint32_t>(region.height)) {
        return Status::InvalidArgument;
    }
    if (backdrop.pixels != destination.pixels) {
        const Status status =
            convertSurfaceRegion(destination, backdrop, region);
        if (status != Status::Ok) {
            return status;
        }
    }
    if (params.blur_radius > 0) {
        const Status status = blurGaussianRegion(
            destination, region, params.blur_radius,
            params.blur_iterations, scratch);
        if (status != Status::Ok) {
            return status;
        }
    }
    if (params.saturation_percent != 100) {
        for (int32_t y = region.y; y < region.y + region.height; ++y) {
            for (int32_t x = region.x; x < region.x + region.width;
                 ++x) {
                uint32_t* addr = pixelAddress(destination, x, y);
                PremultipliedPixel px =
                    unpackPixel(*addr, destination.format);
                if (px.a == 0) {
                    continue;
                }
                const int32_t luma =
                    (px.r * 54 + px.g * 182 + px.b * 19) / 255;
                const int32_t sat =
                    static_cast<int32_t>(params.saturation_percent);
                auto lift = [&](int32_t v) {
                    int32_t out = luma + (v - luma) * sat / 100;
                    if (out < 0) out = 0;
                    if (out > px.a) out = px.a;
                    return static_cast<uint8_t>(out);
                };
                px.r = lift(px.r);
                px.g = lift(px.g);
                px.b = lift(px.b);
                *addr = packForSurface(px, destination.format);
            }
        }
    }
    blendSurfaceRect(destination, region,
                     {params.tint.r, params.tint.g, params.tint.b,
                      params.tint_alpha});
    if (params.sheen_alpha > 0) {
        for (int32_t row = 0; row < region.height; ++row) {
            const uint32_t alpha =
                region.height <= 1
                    ? params.sheen_alpha
                    : static_cast<uint32_t>(params.sheen_alpha) *
                          static_cast<uint32_t>(region.height - 1 - row) /
                          static_cast<uint32_t>(region.height - 1);
            if (alpha == 0) {
                continue;
            }
            blendSurfaceRect(
                destination,
                {region.x, region.y + row, region.width, 1},
                {255, 255, 255, static_cast<uint8_t>(alpha)});
        }
    }
    // Diagonal specular reflection across the panel, with a
    // smooth (quadratic) falloff so there is no hard band edge.
    if (params.sheen_alpha > 0 && region.width > 8) {
        const int32_t band = region.width / 3;
        for (int32_t row = 0; row < region.height; ++row) {
            for (int32_t col = 0; col < region.width; ++col) {
                const int32_t d = col - row * 2 - region.width / 4;
                if (d <= -band || d >= band) {
                    continue;
                }
                const int32_t t = band - (d < 0 ? -d : d);
                const uint32_t alpha =
                    static_cast<uint32_t>(params.sheen_alpha) *
                    static_cast<uint32_t>(t * t) /
                    static_cast<uint32_t>(band * band);
                if (alpha == 0) {
                    continue;
                }
                blendSurfaceRect(
                    destination,
                    {region.x + col, region.y + row, 1, 1},
                    {255, 255, 255, static_cast<uint8_t>(alpha)});
            }
        }
    }
    return Status::Ok;
}

Status compositeTitleBarGlass(Surface& destination,
                              const Surface& backdrop, Rect rect,
                              const TitleBarGlassParams& params,
                              Surface& scratch) {
    const Status status = compositeGlassPanel(
        destination, backdrop, rect, params.glass, scratch);
    if (status != Status::Ok) {
        return status;
    }
    Rect region = intersectRect(rect, destination.bounds());
    region = intersectRect(region, backdrop.bounds());
    if (rectEmpty(region)) {
        return Status::Ok;
    }
    if (params.highlight_alpha > 0) {
        blendSurfaceRect(destination,
                         {region.x, region.y, region.width, 1},
                         {255, 255, 255, params.highlight_alpha});
    }
    if (params.border_alpha > 0) {
        blendSurfaceRect(
            destination,
            {region.x, region.y + region.height - 1, region.width, 1},
            {params.border.r, params.border.g, params.border.b,
             params.border_alpha});
    }
    return Status::Ok;
}

} // namespace sagami::kernel::compositor
