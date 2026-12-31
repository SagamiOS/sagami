#include "sagami/kernel/DirtyRegion.hpp"

namespace sagami::kernel {
namespace {

int32_t minInt(int32_t a, int32_t b) {
    return a < b ? a : b;
}

int32_t maxInt(int32_t a, int32_t b) {
    return a > b ? a : b;
}

} // namespace

Rect unionRect(Rect a, Rect b) {
    if (a.width <= 0 || a.height <= 0) {
        return b;
    }
    if (b.width <= 0 || b.height <= 0) {
        return a;
    }
    const int32_t x0 = minInt(a.x, b.x);
    const int32_t y0 = minInt(a.y, b.y);
    const int32_t x1 = maxInt(a.x + a.width, b.x + b.width);
    const int32_t y1 = maxInt(a.y + a.height, b.y + b.height);
    return {x0, y0, x1 - x0, y1 - y0};
}

Rect clampRectToScreen(Rect rect, uint32_t width, uint32_t height) {
    const int32_t screen_width = static_cast<int32_t>(width);
    const int32_t screen_height = static_cast<int32_t>(height);
    int32_t x0 = rect.x;
    int32_t y0 = rect.y;
    int32_t x1 = rect.x + rect.width;
    int32_t y1 = rect.y + rect.height;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > screen_width) x1 = screen_width;
    if (y1 > screen_height) y1 = screen_height;
    if (x1 <= x0 || y1 <= y0) {
        return {0, 0, 0, 0};
    }
    return {x0, y0, x1 - x0, y1 - y0};
}

void DirtyRegion::reset(uint32_t width, uint32_t height) {
    screen_width = width;
    screen_height = height;
    clear();
}

void DirtyRegion::clear() {
    count = 0;
}

void DirtyRegion::add(Rect rect) {
    rect = clampRectToScreen(rect, screen_width, screen_height);
    if (rect.width <= 0 || rect.height <= 0) {
        return;
    }
    // Coalesce with any overlapping or touching rect instead of
    // repainting the same pixels twice.
    for (uint32_t i = 0; i < count; ++i) {
        const Rect other = rects[i];
        const bool touches =
            rect.x <= other.x + other.width &&
            other.x <= rect.x + rect.width &&
            rect.y <= other.y + other.height &&
            other.y <= rect.y + rect.height;
        if (touches) {
            rects[i] = unionRect(other, rect);
            return;
        }
    }
    if (count < max_rects) {
        rects[count++] = rect;
        return;
    }
    Rect merged_rect = rects[0];
    for (uint32_t i = 1; i < count; ++i) {
        merged_rect = unionRect(merged_rect, rects[i]);
    }
    rects[0] = unionRect(merged_rect, rect);
    count = 1;
}

void DirtyRegion::addFullScreen() {
    rects[0] = {0, 0, static_cast<int32_t>(screen_width),
                static_cast<int32_t>(screen_height)};
    count = 1;
}

bool DirtyRegion::empty() const {
    return count == 0;
}

Rect DirtyRegion::merged() const {
    if (count == 0) {
        return {0, 0, 0, 0};
    }
    Rect result = rects[0];
    for (uint32_t i = 1; i < count; ++i) {
        result = unionRect(result, rects[i]);
    }
    return result;
}

} // namespace sagami::kernel
