#pragma once

// Shadow: blurred-silhouette drop shadows for windows.

#include "SagamiCompositor/surface/Surface.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// shadow: blurred silhouette drop shadow
// ----------------------------------------------------------------

struct ShadowParams {
    int32_t offset_x = 6;
    int32_t offset_y = 8;
    uint32_t radius = 12;     // blur radius of the silhouette
    uint32_t corner_radius = 8;
    uint8_t alpha = 140;      // peak shadow alpha
    Rgba color {0, 0, 0, 255}; // shadow colour (alpha ignored)
};

// Size of the surface generateShadowSurface() needs for a
// window of the given size: window + 2*radius in each axis.
[[nodiscard]] bool shadowSurfaceSize(uint32_t window_width,
                                     uint32_t window_height,
                                     const ShadowParams& params,
                                     uint32_t& out_width,
                                     uint32_t& out_height);

// Render the shadow of a window_width x window_height rounded
// rect into shadow_surface (sized by shadowSurfaceSize): a
// premultiplied silhouette blurred by params.radius. The
// window's own rect inside the shadow surface starts at
// (radius, radius). scratch must be at least as large as
// shadow_surface. Peak alpha is params.alpha; the blur only
// spreads it, so a window much larger than the radius keeps a
// flat interior at params.alpha.
[[nodiscard]] Status generateShadowSurface(Surface& shadow_surface,
                                           uint32_t window_width,
                                           uint32_t window_height,
                                           const ShadowParams& params,
                                           Surface& scratch);

// Generate and composite a drop shadow for window_rect onto
// destination in one call. shadow_surface and scratch are
// caller-owned work areas sized by shadowSurfaceSize().
// The shadow is drawn under where the window will go; draw
// the window itself afterwards.
[[nodiscard]] Status compositeDropShadow(Surface& destination,
                                         Rect window_rect,
                                         const ShadowParams& params,
                                         Surface& shadow_surface,
                                         Surface& scratch,
                                         Rect clip);

} // namespace sagami::kernel::compositor
