#pragma once

// Glass: Aero-style tinted, blurred backdrop panels and
// title bars, built on the blur module. Text and caption
// buttons are drawn by the caller afterwards.

#include "SagamiCompositor/surface/Surface.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// glass: Aero-style tinted backdrop panels
// ----------------------------------------------------------------

struct GlassParams {
    Rgba tint {120, 170, 220, 255}; // Aero blue-ish default
    uint8_t tint_alpha = 90;        // tint strength over backdrop
    uint32_t blur_radius = 10;
    uint32_t blur_iterations = 2;
    // Vertical light falloff: extra white blended at the top
    // edge, fading to zero at the bottom (the Aero sheen).
    uint8_t sheen_alpha = 36;
    // Backdrop saturation lift in percent (100 = unchanged).
    // Aero glass colours are richer than the raw backdrop.
    uint32_t saturation_percent = 118;
};

struct TitleBarGlassParams {
    GlassParams glass {};
    uint8_t highlight_alpha = 110; // 1px top highlight line
    Rgba border {40, 60, 80, 255};
    uint8_t border_alpha = 160;    // 1px bottom border line
};

// Copy the backdrop region into destination, blur it, then
// blend the tint (and sheen) over it. backdrop and destination
// share coordinates; passing the same surface for both blurs
// in place. scratch must cover the clipped rect. This is the
// visual core of Aero Glass; text and buttons are drawn by
// the caller afterwards.
[[nodiscard]] Status compositeGlassPanel(Surface& destination,
                                         const Surface& backdrop,
                                         Rect rect,
                                         const GlassParams& params,
                                         Surface& scratch);

// Glass panel plus the title-bar finishing lines: a light
// highlight along the top edge and a darker border along the
// bottom edge.
[[nodiscard]] Status compositeTitleBarGlass(
    Surface& destination, const Surface& backdrop, Rect rect,
    const TitleBarGlassParams& params, Surface& scratch);

} // namespace sagami::kernel::compositor
