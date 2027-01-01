#include "SagamiCompositor/blending/Blending.hpp"
#include "SagamiCompositor/surface/SurfaceInternal.hpp"

namespace sagami::kernel::compositor {

using namespace detail;

// ----------------------------------------------------------------
// blending: Z-order Source Over
// ----------------------------------------------------------------

namespace {

// Effective source pixel for one layer pixel, or skip=true for
// colour-keyed / fully transparent pixels.
struct EffectivePixel {
    PremultipliedPixel pixel {};
    bool skip = false;
};

EffectivePixel effectivePixel(const Layer& layer, uint32_t value,
                              PixelFormat format) {
    PremultipliedPixel pixel = unpackPixel(value, format);
    if (layer.color_key_enabled) {
        const Rgba straight = unpremultiply(pixel);
        if (straight.r == layer.color_key.r &&
            straight.g == layer.color_key.g &&
            straight.b == layer.color_key.b) {
            return {{}, true};
        }
    }
    if (!layer.use_pixel_alpha) {
        const Rgba straight = unpremultiply(pixel);
        pixel = {straight.r, straight.g, straight.b, 255};
    }
    pixel = scalePixel(pixel, layer.constant_alpha);
    if (pixel.a == 0) {
        return {{}, true};
    }
    return {pixel, false};
}

} // namespace

Status compositeLayers(Surface& destination, const Layer* layers,
                       uint32_t layer_count, Rect clip,
                       CompositeStats* stats) {
    if (!destination.valid() || layer_count > max_layers ||
        (layer_count > 0 && layers == nullptr)) {
        return Status::InvalidArgument;
    }
    // Pre-validate so a bad layer cannot leave a half-drawn stack.
    for (uint32_t i = 0; i < layer_count; ++i) {
        if (layers[i].visible &&
            (layers[i].surface == nullptr ||
             !layers[i].surface->valid())) {
            return Status::InvalidArgument;
        }
    }
    const Rect clip_rect = intersectRect(clip, destination.bounds());
    CompositeStats local {};

    // Stable insertion sort of indices by z_order; the caller's
    // array keeps its order, ties keep array order (later on top).
    uint32_t order[max_layers] {};
    for (uint32_t i = 0; i < layer_count; ++i) {
        order[i] = i;
    }
    for (uint32_t i = 1; i < layer_count; ++i) {
        const uint32_t key = order[i];
        uint32_t j = i;
        while (j > 0 &&
               layers[order[j - 1]].z_order > layers[key].z_order) {
            order[j] = order[j - 1];
            --j;
        }
        order[j] = key;
    }

    // Structurally opaque cover rects, in Z order. A layer's
    // pixels under any opaque layer above it never reach the
    // screen, so they are culled instead of blended.
    auto opaque_cover = [&](uint32_t above) {
        const Layer& top = layers[order[above]];
        if (!top.visible || top.constant_alpha != 255 ||
            top.color_key_enabled || top.surface == nullptr) {
            return Rect {};
        }
        if (formatHasAlpha(top.surface->format) &&
            top.use_pixel_alpha) {
            return Rect {};
        }
        Rect rect = intersectRect(
            {top.x, top.y,
             static_cast<int32_t>(top.surface->width),
             static_cast<int32_t>(top.surface->height)},
            clip_rect);
        if (top.has_clip) {
            rect = intersectRect(rect, top.clip);
        }
        return rect;
    };

    for (uint32_t n = 0; n < layer_count; ++n) {
        const Layer& layer = layers[order[n]];
        if (!layer.visible || layer.constant_alpha == 0 ||
            rectEmpty(clip_rect)) {
            ++local.layers_skipped;
            continue;
        }
        const Surface& source = *layer.surface;
        Rect dest_rect = intersectRect(
            {layer.x, layer.y, static_cast<int32_t>(source.width),
             static_cast<int32_t>(source.height)},
            clip_rect);
        if (layer.has_clip) {
            dest_rect = intersectRect(dest_rect, layer.clip);
        }
        if (rectEmpty(dest_rect)) {
            ++local.layers_skipped;
            continue;
        }
        // Cover rects from opaque layers above this one.
        Rect covers[max_layers] {};
        uint32_t cover_count = 0;
        for (uint32_t m = n + 1; m < layer_count; ++m) {
            const Rect cover = opaque_cover(m);
            if (!rectEmpty(cover)) {
                covers[cover_count++] = cover;
            }
        }
        auto covered = [&](int32_t dx, int32_t dy) {
            for (uint32_t i = 0; i < cover_count; ++i) {
                if (dx >= covers[i].x &&
                    dx < covers[i].x + covers[i].width &&
                    dy >= covers[i].y &&
                    dy < covers[i].y + covers[i].height) {
                    return true;
                }
            }
            return false;
        };
        ++local.layers_drawn;
        const int32_t src_x0 = dest_rect.x - layer.x;
        const int32_t src_y0 = dest_rect.y - layer.y;

        // Opaque row-copy fast path: same format, source alpha
        // is structurally 255 (X format), no modulation at all.
        const bool row_copy =
            cover_count == 0 &&
            source.format == destination.format &&
            !formatHasAlpha(source.format) &&
            layer.constant_alpha == 255 && !layer.color_key_enabled;
        if (row_copy) {
            const size_t row_bytes =
                static_cast<size_t>(dest_rect.width) * 4u;
            for (int32_t row = 0; row < dest_rect.height; ++row) {
                __builtin_memcpy(
                    pixelAddress(destination, dest_rect.x,
                                 dest_rect.y + row),
                    pixelAddress(source, src_x0, src_y0 + row),
                    row_bytes);
            }
            local.pixels_copied_opaque +=
                static_cast<uint64_t>(dest_rect.width) *
                static_cast<uint64_t>(dest_rect.height);
            continue;
        }

        for (int32_t row = 0; row < dest_rect.height; ++row) {
            const int32_t dy = dest_rect.y + row;
            const int32_t sy = src_y0 + row;
            for (int32_t col = 0; col < dest_rect.width; ++col) {
                const int32_t dx = dest_rect.x + col;
                if (covered(dx, dy)) {
                    ++local.pixels_occluded;
                    continue;
                }
                const uint32_t value =
                    *pixelAddress(source, src_x0 + col, sy);
                // Unmodulated opaque pixel in the destination
                // format: raw copy, no unpack/scale/pack.
                if (layer.constant_alpha == 255 &&
                    !layer.color_key_enabled &&
                    layer.use_pixel_alpha &&
                    source.format == destination.format &&
                    unpackPixel(value, source.format).a == 255) {
                    *pixelAddress(destination, dx, dy) = value;
                    ++local.pixels_copied_opaque;
                    continue;
                }
                const EffectivePixel effective =
                    effectivePixel(layer, value, source.format);
                if (effective.skip) {
                    ++local.pixels_skipped;
                    continue;
                }
                uint32_t* dst = pixelAddress(destination, dx, dy);
                if (effective.pixel.a == 255) {
                    // Opaque optimisation: direct store, no blend.
                    *dst = packForSurface(effective.pixel,
                                          destination.format);
                    ++local.pixels_copied_opaque;
                } else {
                    *dst = packForSurface(
                        sourceOver(effective.pixel,
                                   unpackPixel(*dst,
                                               destination.format)),
                        destination.format);
                    ++local.pixels_blended;
                }
            }
        }
    }

    if (stats != nullptr) {
        stats->layers_drawn += local.layers_drawn;
        stats->layers_skipped += local.layers_skipped;
        stats->pixels_blended += local.pixels_blended;
        stats->pixels_copied_opaque += local.pixels_copied_opaque;
        stats->pixels_skipped += local.pixels_skipped;
        stats->pixels_occluded += local.pixels_occluded;
    }
    return Status::Ok;
}

Status compositeLayersDirty(Surface& destination,
                            const Layer* layers,
                            uint32_t layer_count,
                            const DirtyRegion& damage,
                            CompositeStats* stats) {
    if (!destination.valid() || layer_count > max_layers ||
        (layer_count > 0 && layers == nullptr)) {
        return Status::InvalidArgument;
    }
    for (uint32_t i = 0; i < damage.count; ++i) {
        const Status status = compositeLayers(
            destination, layers, layer_count, damage.rects[i], stats);
        if (status != Status::Ok) {
            return status;
        }
    }
    return Status::Ok;
}

} // namespace sagami::kernel::compositor
