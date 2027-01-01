#pragma once

// Blending: Source Over compositing of Z-ordered layers
// (pixel alpha, constant alpha, colour key) onto a surface,
// optionally restricted to dirty-region damage rects.

#include "SagamiCompositor/surface/Surface.hpp"
#include "sagami/kernel/DirtyRegion.hpp"

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// blending: Source Over layers
// ----------------------------------------------------------------

// One layer in a composite stack. The surface is borrowed; the
// compositor reads it during composite() only.
struct Layer {
    const Surface* surface = nullptr;
    int32_t x = 0; // destination position of the surface origin
    int32_t y = 0;
    int32_t z_order = 0; // ascending; ties keep array order
    uint8_t constant_alpha = 255;
    // Pixel alpha: when false the source is treated as opaque
    // (straight colour recovered by unpremultiplying) and only
    // constant_alpha / colour key modulate it. This matches
    // layered-window semantics without AC_SRC_ALPHA.
    bool use_pixel_alpha = true;
    // Colour key: source pixels whose straight RGB equals the
    // key are fully transparent. Alpha of the key is ignored.
    bool color_key_enabled = false;
    Rgba color_key {};
    bool visible = true;
    // Optional extra clip in destination coordinates.
    bool has_clip = false;
    Rect clip {};
};

struct CompositeStats {
    uint32_t layers_drawn = 0;
    uint32_t layers_skipped = 0; // invisible / fully transparent / off-clip
    uint64_t pixels_blended = 0;
    uint64_t pixels_copied_opaque = 0; // opaque fast path
    uint64_t pixels_skipped = 0;       // transparent / colour-keyed
    uint64_t pixels_occluded = 0;      // under an opaque layer above
};

static constexpr uint32_t max_layers = 64;

// Composite layers onto destination (premultiplied, any
// format) in Z order, restricted to clip (destination
// coordinates, additionally clipped to the destination).
// Opaque pixels take a direct-copy path, fully transparent
// layers/pixels are skipped, and a same-format opaque layer
// copies whole rows. Occlusion culling: pixels under a
// structurally opaque layer above (X format, or pixel alpha
// ignored, at constant alpha 255 with no colour key) are
// skipped, since that layer overwrites them opaquely later in
// the same pass. The caller's layer array is not mutated.
[[nodiscard]] Status compositeLayers(Surface& destination,
                                     const Layer* layers,
                                     uint32_t layer_count, Rect clip,
                                     CompositeStats* stats = nullptr);

// Same, once per dirty rect of a DirtyRegion (the existing
// desktop damage tracker: up to 24 coalesced rects, clamped to
// the screen). The region is not cleared here; the caller
// decides when damage is consumed. Rects are re-clipped to the
// destination, so a region sized for another surface is safe.
[[nodiscard]] Status compositeLayersDirty(Surface& destination,
                                          const Layer* layers,
                                          uint32_t layer_count,
                                          const DirtyRegion& damage,
                                          CompositeStats* stats = nullptr);

} // namespace sagami::kernel::compositor
