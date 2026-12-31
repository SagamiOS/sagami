#include "sagami/kernel/WindowManager.hpp"

namespace sagami::kernel::wm {

uint32_t raiseInsertionIndex(const bool* topmost, uint32_t count,
                             uint32_t index) {
    if (count == 0 || index >= count) {
        return 0;
    }
    if (topmost[index]) {
        return count - 1;
    }
    // Top of the normal band: just below the first topmost window
    // that is not the raised one.
    uint32_t insert = count - 1;
    for (uint32_t i = 0; i < count; ++i) {
        if (i == index || !topmost[i]) {
            continue;
        }
        insert = i > index ? i - 1 : i;
        break;
    }
    return insert;
}

int32_t modalBlocker(const bool* modal, const bool* visible,
                     uint32_t count, uint32_t index) {
    for (uint32_t i = 0; i < count; ++i) {
        if (i != index && modal[i] && visible[i]) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

Rect clampFrameToWorkArea(Rect frame, uint32_t screen_width,
                          uint32_t screen_height, int32_t top_bar,
                          int32_t taskbar) {
    const int32_t work_w = static_cast<int32_t>(screen_width);
    const int32_t work_h =
        static_cast<int32_t>(screen_height) - top_bar - taskbar;
    if (frame.width > work_w) {
        frame.width = work_w;
    }
    if (frame.height > work_h) {
        frame.height = work_h;
    }
    if (frame.x + frame.width > work_w) {
        frame.x = work_w - frame.width;
    }
    if (frame.x < 0) {
        frame.x = 0;
    }
    if (frame.y + frame.height > top_bar + work_h) {
        frame.y = top_bar + work_h - frame.height;
    }
    if (frame.y < top_bar) {
        frame.y = top_bar;
    }
    return frame;
}

bool frameDue(uint32_t tick, uint32_t last_present_tick,
              uint32_t interval_ticks) {
    return interval_ticks == 0 ||
           tick - last_present_tick >= interval_ticks;
}

uint32_t shadowLayers(bool focused, uint8_t window_alpha,
                      ShadowLayer* out, uint32_t capacity) {
    // Focused windows cast a deeper shadow, as on Windows.
    static const ShadowLayer kFocused[] = {
        {2, 6, 14, 18}, {3, 5, 9, 26}, {4, 4, 5, 36}, {5, 3, 2, 44},
    };
    static const ShadowLayer kUnfocused[] = {
        {2, 4, 8, 12}, {3, 3, 4, 20}, {4, 2, 1, 28},
    };
    const ShadowLayer* layers = focused ? kFocused : kUnfocused;
    const uint32_t count = focused ? 4 : 3;
    uint32_t written = 0;
    for (uint32_t i = 0; i < count && written < capacity; ++i) {
        out[written] = layers[i];
        out[written].alpha = static_cast<uint8_t>(
            layers[i].alpha * window_alpha / 255);
        ++written;
    }
    return written;
}

} // namespace sagami::kernel::wm
