#include "SagamiCompositor/shadow/Shadow.hpp"
#include "SagamiCompositor/blending/Blending.hpp"
#include "SagamiCompositor/blur/Blur.hpp"
#include "SagamiCompositor/blur/BlurInternal.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// shadow
// ----------------------------------------------------------------

bool shadowSurfaceSize(uint32_t window_width, uint32_t window_height,
                       const ShadowParams& params,
                       uint32_t& out_width, uint32_t& out_height) {
    if (window_width < 1 || window_height < 1 ||
        window_width > kMaxDimension ||
        window_height > kMaxDimension) {
        return false;
    }
    const uint32_t radius = clampRadius(params.radius);
    out_width = window_width + radius * 2;
    out_height = window_height + radius * 2;
    return out_width <= kMaxDimension && out_height <= kMaxDimension;
}

namespace {

bool insideRoundedRect(int32_t x, int32_t y, Rect rect,
                       uint32_t corner_radius) {
    if (x < rect.x || y < rect.y || x >= rect.x + rect.width ||
        y >= rect.y + rect.height) {
        return false;
    }
    const int32_t r = static_cast<int32_t>(corner_radius);
    if (r <= 0) {
        return true;
    }
    // Distance to the nearest corner centre, when in a corner.
    int32_t cx = x;
    int32_t cy = y;
    if (x < rect.x + r) {
        cx = rect.x + r;
    } else if (x >= rect.x + rect.width - r) {
        cx = rect.x + rect.width - r - 1;
    } else {
        return true;
    }
    if (y < rect.y + r) {
        cy = rect.y + r;
    } else if (y >= rect.y + rect.height - r) {
        cy = rect.y + rect.height - r - 1;
    } else {
        return true;
    }
    const int32_t dx = x - cx;
    const int32_t dy = y - cy;
    return dx * dx + dy * dy <= r * r;
}

} // namespace

Status generateShadowSurface(Surface& shadow_surface,
                             uint32_t window_width,
                             uint32_t window_height,
                             const ShadowParams& params,
                             Surface& scratch) {
    uint32_t needed_width = 0;
    uint32_t needed_height = 0;
    if (!shadow_surface.valid() ||
        !formatHasAlpha(shadow_surface.format) ||
        !shadowSurfaceSize(window_width, window_height, params,
                           needed_width, needed_height) ||
        shadow_surface.width < needed_width ||
        shadow_surface.height < needed_height) {
        return Status::InvalidArgument;
    }
    Surface shadow {};
    Status status = makeSurface(shadow_surface.pixels, needed_width,
                                needed_height,
                                shadow_surface.stride_pixels,
                                shadow_surface.format, shadow);
    if (status != Status::Ok) {
        return status;
    }
    clearSurface(shadow, {0, 0, 0, 0});

    const uint32_t radius = clampRadius(params.radius);
    uint32_t corner = params.corner_radius;
    const uint32_t max_corner =
        (window_width < window_height ? window_width : window_height) /
        2;
    if (corner > max_corner) {
        corner = max_corner;
    }
    const Rect silhouette {static_cast<int32_t>(radius),
                           static_cast<int32_t>(radius),
                           static_cast<int32_t>(window_width),
                           static_cast<int32_t>(window_height)};
    const PremultipliedPixel fill = premultiply(
        {params.color.r, params.color.g, params.color.b,
         params.alpha});
    const uint32_t packed = packForSurface(fill, shadow.format);
    for (int32_t y = silhouette.y;
         y < silhouette.y + silhouette.height; ++y) {
        for (int32_t x = silhouette.x;
             x < silhouette.x + silhouette.width; ++x) {
            if (insideRoundedRect(x, y, silhouette, corner)) {
                *pixelAddress(shadow, x, y) = packed;
            }
        }
    }
    if (radius == 0) {
        return Status::Ok;
    }
    // Two box iterations approximate a Gaussian falloff.
    return blurBoxRegion(shadow, shadow.bounds(), radius, 2, scratch);
}

Status compositeDropShadow(Surface& destination, Rect window_rect,
                           const ShadowParams& params,
                           Surface& shadow_surface, Surface& scratch,
                           Rect clip) {
    if (!destination.valid() || rectEmpty(window_rect)) {
        return Status::InvalidArgument;
    }
    Status status = generateShadowSurface(
        shadow_surface, static_cast<uint32_t>(window_rect.width),
        static_cast<uint32_t>(window_rect.height), params, scratch);
    if (status != Status::Ok) {
        return status;
    }
    uint32_t shadow_width = 0;
    uint32_t shadow_height = 0;
    if (!shadowSurfaceSize(static_cast<uint32_t>(window_rect.width),
                           static_cast<uint32_t>(window_rect.height),
                           params, shadow_width, shadow_height)) {
        return Status::InvalidArgument;
    }
    Surface shadow_view {};
    status = makeSurface(shadow_surface.pixels, shadow_width,
                         shadow_height, shadow_surface.stride_pixels,
                         shadow_surface.format, shadow_view);
    if (status != Status::Ok) {
        return status;
    }
    const int32_t radius = static_cast<int32_t>(clampRadius(params.radius));
    Layer layer {};
    layer.surface = &shadow_view;
    layer.x = window_rect.x + params.offset_x - radius;
    layer.y = window_rect.y + params.offset_y - radius;
    return compositeLayers(destination, &layer, 1, clip, nullptr);
}

} // namespace sagami::kernel::compositor
