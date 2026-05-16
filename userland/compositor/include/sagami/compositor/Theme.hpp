#pragma once

#include <array>
#include <cstdint>

namespace sagami::compositor {

struct Color {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 255;
};

struct Theme {
    int32_t titlebar_height = 30;
    int32_t border_width = 4;
    int32_t button_size = 22;
    int32_t taskbar_height = 36;
    int32_t shadow_radius = 18;
    float inactive_opacity = 0.88f;
    float active_opacity = 0.96f;
    float glass_blur_radius = 18.0f;

    Color desktop_top {28, 36, 48, 255};
    Color desktop_bottom {58, 72, 84, 255};
    Color active_titlebar {52, 120, 190, 225};
    Color inactive_titlebar {74, 82, 92, 210};
    Color border {18, 24, 32, 255};
    Color title_text {242, 246, 250, 255};
    Color client_background {238, 242, 246, 245};
    Color shadow {0, 0, 0, 90};
    Color close_button {224, 74, 82, 255};
    Color maximize_button {74, 168, 92, 255};
    Color minimize_button {224, 176, 70, 255};
};

} // namespace sagami::compositor
