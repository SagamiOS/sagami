#pragma once

#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/MaterialIcon.hpp"
#include "sagami/kernel/WindowChrome.hpp"

#include <stdint.h>

// Shared constants, state and helpers for the Desktop implementation files.
namespace sagami::kernel::desktop_internal {

inline constexpr int32_t kTitlebarHeight = chrome::kTitlebarHeight;
inline constexpr int32_t kBorderWidth = 6;
inline constexpr int32_t kButtonSize = chrome::kButtonSize;
inline constexpr int32_t kButtonGap = chrome::kButtonGap;
inline constexpr int32_t kMinWindowWidth = 180;
inline constexpr int32_t kMinWindowHeight = 120;
inline constexpr int32_t kTerminalPadding = 10;
inline constexpr int32_t kTerminalTextTop = 40;
inline constexpr int32_t kScrollbarSize = 12;
inline constexpr int32_t kContextMenuWidth = 180;
inline constexpr int32_t kContextMenuItemHeight = 26;
inline constexpr int32_t kContextMenuItems = 4;
inline constexpr int32_t kSettingsSidebarWidth = 116;
inline constexpr int32_t kSnapThreshold = 18;
inline constexpr int32_t kCursorRightLimitPadding = 20;
inline constexpr int32_t kTopbarMenuY = 0;
inline constexpr int32_t kTopbarMenuHeight = chrome::kTopbarHeight;
inline constexpr int32_t kTopbarMenuPaddingX = 8;
inline constexpr int32_t kTaskbarHeight = chrome::kTaskbarHeight;
inline constexpr int32_t kTaskbarButtonWidth = chrome::kTaskbarButtonWidth;
inline constexpr int32_t kTaskbarButtonGap = chrome::kTaskbarButtonGap;

inline constexpr uint32_t kWindowOpenAnimationTicks = 14;

enum class SuiteTab : uint8_t {
    About,
    Monitor,
    Paint,
    Minesweeper
};

struct PaintState {
    static constexpr int32_t width = 32;
    static constexpr int32_t height = 16;
    uint8_t canvas[width * height] {};
    uint8_t selected_color = 1;
};

struct MinesState {
    static constexpr int32_t cols = 8;
    static constexpr int32_t rows = 8;
    static constexpr int32_t mine_count = 10;
    uint8_t grid[rows * cols] {};
    bool game_over = false;
    bool won = false;
    bool initialized = false;
    uint32_t started_tick = 0;
    uint32_t finished_tick = 0;
};

struct MonitorState {
    static constexpr int32_t history_len = 30;
    uint8_t history[history_len] {};
    uint32_t last_tick = 0;
};

struct SuiteState {
    SuiteTab active_tab = SuiteTab::About;
    PaintState paint {};
    MinesState mines {};
    MonitorState monitor {};
    bool initialized = false;
};

extern SuiteState g_suite;

inline void revealCell(int x, int y) {
    if (x < 0 || x >= 8 || y < 0 || y >= 8) return;
    int idx = y * 8 + x;
    if (g_suite.mines.grid[idx] & 2) return;
    if (g_suite.mines.grid[idx] & 4) return;
    g_suite.mines.grid[idx] |= 2;
    int adj = (g_suite.mines.grid[idx] >> 3) & 0x0F;
    if (adj == 0 && !(g_suite.mines.grid[idx] & 1)) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                revealCell(x + dx, y + dy);
            }
        }
    }
}



struct DisplayPreset {
    uint32_t width;
    uint32_t height;
    const char* label;
    const char* compact_label;
};

inline constexpr DisplayPreset kDisplayPresets[] {
    {1024, 768, "1024x768", "1024"},
    {1280, 720, "1280x720", "720p"},
    {1920, 1080, "1920x1080", "1080p"},
    {3840, 2160, "3840x2160", "4K"},
};

inline int32_t clampInt(int32_t value, int32_t min_value, int32_t max_value) {
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

inline int32_t maxInt(int32_t a, int32_t b) {
    return a > b ? a : b;
}

inline uint32_t clampUint(uint32_t value, uint32_t max_value) {
    return value > max_value ? max_value : value;
}

inline Rect windowDamageRect(Rect frame) {
    return {frame.x - 2, frame.y - 2, frame.width + 14, frame.height + 14};
}

inline Rect normalizedRect(Rect rect) {
    if (rect.width < 0) {
        rect.x += rect.width;
        rect.width = -rect.width;
    }
    if (rect.height < 0) {
        rect.y += rect.height;
        rect.height = -rect.height;
    }
    return rect;
}

inline Rect selectionDamageRect(Rect frame) {
    frame = normalizedRect(frame);
    return {frame.x - 2, frame.y - 2, frame.width + 4, frame.height + 4};
}

inline Rect unionRects(Rect a, Rect b) {
    if (a.width <= 0 || a.height <= 0) {
        return b;
    }
    if (b.width <= 0 || b.height <= 0) {
        return a;
    }

    const int32_t x0 = a.x < b.x ? a.x : b.x;
    const int32_t y0 = a.y < b.y ? a.y : b.y;
    const int32_t ax1 = a.x + a.width;
    const int32_t ay1 = a.y + a.height;
    const int32_t bx1 = b.x + b.width;
    const int32_t by1 = b.y + b.height;
    const int32_t x1 = ax1 > bx1 ? ax1 : bx1;
    const int32_t y1 = ay1 > by1 ? ay1 : by1;
    return {x0, y0, x1 - x0, y1 - y0};
}

inline bool containsPoint(Rect rect, int32_t x, int32_t y) {
    return x >= rect.x &&
           x < rect.x + rect.width &&
           y >= rect.y &&
           y < rect.y + rect.height;
}

inline bool rectsIntersect(Rect a, Rect b) {
    return a.x < b.x + b.width &&
           a.x + a.width > b.x &&
           a.y < b.y + b.height &&
           a.y + a.height > b.y;
}

inline bool menuHit(int32_t cursor_x, int32_t cursor_y, chrome::TopbarItem item) {
    return containsPoint({item.x, kTopbarMenuY, item.width, kTopbarMenuHeight},
                         cursor_x, cursor_y);
}

// Material icon for each window kind, shared by the titlebar,
// taskbar, desktop icons and context menu.
inline MaterialIcon iconForWindowKind(WindowKind kind) {
    switch (kind) {
    case WindowKind::Terminal: return MaterialIcon::Terminal;
    case WindowKind::Files: return MaterialIcon::Folder;
    case WindowKind::Settings: return MaterialIcon::Settings;
    case WindowKind::About: return MaterialIcon::Info;
    case WindowKind::TaskManager: return MaterialIcon::Monitor;
    case WindowKind::Minesweeper: return MaterialIcon::Apps;
    case WindowKind::Paint: return MaterialIcon::Brush;
    case WindowKind::Doom: return MaterialIcon::SportsEsports;
    }
    return MaterialIcon::Apps;
}





inline void blendRectBorder(Framebuffer& framebuffer, Rect rect, Rgba color, uint8_t alpha) {
    framebuffer.blendRect({rect.x, rect.y, rect.width, 1}, color, alpha);
    framebuffer.blendRect({rect.x, rect.y + rect.height - 1, rect.width, 1}, color, alpha);
    framebuffer.blendRect({rect.x, rect.y, 1, rect.height}, color, alpha);
    framebuffer.blendRect({rect.x + rect.width - 1, rect.y, 1, rect.height}, color, alpha);
}

inline void appendUint(char* text, int32_t& index, uint32_t value) {
    char digits[10];
    int32_t count = 0;
    if (value == 0) {
        text[index++] = '0';
        return;
    }
    while (value > 0 && count < static_cast<int32_t>(sizeof(digits))) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0) {
        text[index++] = digits[--count];
    }
}

inline void formatResolution(char* text, uint32_t width, uint32_t height) {
    int32_t index = 0;
    appendUint(text, index, width);
    text[index++] = 'x';
    appendUint(text, index, height);
    text[index] = '\0';
}

inline int32_t stringWidth(const char* text) {
    int32_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length * BitmapFont::advance;
}

inline const char* compactVideoBackendName() {
    switch (videoBackend()) {
    case VideoBackend::VirtualBoxBga:
        return "VBox BGA";
    case VideoBackend::QemuBgaMmio:
        return "QEMU BGA";
    case VideoBackend::VmwareSvga:
        return "VMware";
    case VideoBackend::MultibootFramebuffer:
        return "Boot FB";
    default:
        return videoBackendName();
    }
}

inline const char* compactModeStatus() {
    switch (videoBackend()) {
    case VideoBackend::VirtualBoxBga:
    case VideoBackend::Bga:
        return "available";
    case VideoBackend::QemuBgaMmio:
        return "MMIO available";
    case VideoBackend::VmwareSvga:
        return "SVGA available";
    case VideoBackend::Vbe:
        return "boot VBE";
    case VideoBackend::Gop:
        return "boot GOP";
    case VideoBackend::MultibootFramebuffer:
        return "boot FB";
    default:
        return "unavailable";
    }
}


} // namespace sagami::kernel::desktop_internal
