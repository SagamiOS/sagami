#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

// Google Material Icons, drawn by the SvgPath parser. The glyph
// path data is Material Icons (Google LLC, Apache License 2.0;
// see NOTICE), shared with SagamiLinux's wm/icons.c.
namespace sagami::kernel {

enum class MaterialIcon : uint32_t {
    Close,
    Minimize,
    Maximize,
    Restore,
    Terminal,
    Folder,
    Settings,
    Info,
    Monitor,
    Brush,
    Apps,
    Schedule,
    SportsEsports,
    Count,
};

// Draw `icon` as a solid colour in a size*size box at (x, y),
// anti-aliased through the rasterised alpha mask. `alpha` scales
// the whole icon (window open/close animations).
void drawMaterialIcon(Framebuffer& framebuffer, MaterialIcon icon,
                      int32_t x, int32_t y, int32_t size, Rgba color,
                      uint8_t alpha = 255);

} // namespace sagami::kernel
