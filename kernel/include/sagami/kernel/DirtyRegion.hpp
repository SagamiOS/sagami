#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel {

Rect unionRect(Rect a, Rect b);
Rect clampRectToScreen(Rect rect, uint32_t width, uint32_t height);

// Set of damaged screen rectangles waiting to be redrawn. When the
// set fills up it collapses into a single bounding rectangle.
struct DirtyRegion {
    static constexpr uint32_t max_rects = 24;
    Rect rects[max_rects] {};
    uint32_t count = 0;
    uint32_t screen_width = 0;
    uint32_t screen_height = 0;

    void reset(uint32_t width, uint32_t height);
    void clear();
    void add(Rect rect);
    void addFullScreen();
    [[nodiscard]] bool empty() const;
    [[nodiscard]] Rect merged() const;
};

} // namespace sagami::kernel
