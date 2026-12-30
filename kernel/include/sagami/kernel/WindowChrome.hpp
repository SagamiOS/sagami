#pragma once

#include <stdint.h>

// Shared window-chrome layout: drawing and hit testing must agree,
// so both sides read these constants instead of keeping local copies.
namespace sagami::kernel::chrome {

inline constexpr int32_t kTitlebarHeight = 34;
inline constexpr int32_t kButtonSize = 22;
inline constexpr int32_t kButtonGap = 6;
inline constexpr int32_t kButtonRightMargin = 8;
inline constexpr int32_t kButtonTop = (kTitlebarHeight - kButtonSize) / 2;
inline constexpr int32_t kButtonIconSize = 16;
inline constexpr int32_t kTitleIconSize = 18;
inline constexpr int32_t kTitleIconX = 10;
inline constexpr int32_t kTitleTextX = kTitleIconX + kTitleIconSize + 8;

// Button rects, right to left: close, maximize/restore, minimize.
inline constexpr int32_t buttonX(int32_t frame_width, int32_t index_from_right) {
    return frame_width - kButtonRightMargin - kButtonSize -
           index_from_right * (kButtonSize + kButtonGap);
}
inline constexpr int32_t kButtonsWidth =
    kButtonRightMargin + 3 * kButtonSize + 2 * kButtonGap;

inline constexpr int32_t kTopbarHeight = 28;
inline constexpr int32_t kTopbarIconSize = 16;
// Topbar menu items: icon + label, x is the item's left edge.
struct TopbarItem {
    int32_t x;
    int32_t width;
};
inline constexpr TopbarItem kTopbarApplications {6, 128};
inline constexpr TopbarItem kTopbarTerminal {142, 104};
inline constexpr TopbarItem kTopbarFiles {254, 82};
inline constexpr TopbarItem kTopbarSettings {344, 110};
inline constexpr TopbarItem kTopbarAbout {462, 82};

inline constexpr int32_t kTaskbarHeight = 34;
inline constexpr int32_t kTaskbarButtonWidth = 118;
inline constexpr int32_t kTaskbarButtonHeight = 26;
inline constexpr int32_t kTaskbarButtonGap = 6;
inline constexpr int32_t kTaskbarFirstButtonX = 100;
inline constexpr int32_t kTaskbarIconSize = 18;

} // namespace sagami::kernel::chrome
