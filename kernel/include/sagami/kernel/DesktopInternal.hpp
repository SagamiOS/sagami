#pragma once

#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/MaterialIcon.hpp"
#include "sagami/kernel/WindowChrome.hpp"
#include "sagami/kernel/DesktopUi.hpp"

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

inline constexpr int32_t kScrollbarSize = 12;
inline constexpr int32_t kContextMenuWidth = 230;
inline constexpr int32_t kContextMenuItemHeight = 26;
inline constexpr int32_t kContextMenuItems = 13; // 8 native + 5 Python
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

// Per-app state for the bundled suite. One instance (g_suite) lives
// in Desktop.cpp; windows are singletons so state survives closing.
struct PaintState {
    static constexpr int32_t width = 96;
    static constexpr int32_t height = 64;
    static constexpr int32_t palette_count = 12;
    uint8_t canvas[width * height] {};
    uint8_t selected_color = 1; // palette index; 0 is paper/eraser
    uint8_t tool = 0;           // 0 pen, 1 eraser, 2 fill, 3 line
    uint8_t brush = 1;          // 1..3 cells
    bool dirty = false;
    bool drawing = false;
    int32_t anchor_x = -1;      // line tool start / last pen cell
    int32_t anchor_y = -1;
    int32_t hover_x = -1;
    int32_t hover_y = -1;
    uint8_t undo_canvas[width * height] {};
    bool undo_valid = false;
    uint8_t status = 0;         // 0 ready, 1 saved, 2 failed, 3 cleared, 4 loaded
    uint32_t saved_bytes = 0;
};

struct MinesState {
    static constexpr int32_t max_cols = 24;
    static constexpr int32_t max_rows = 16;
    int32_t cols = 9;
    int32_t rows = 9;
    int32_t mine_count = 10;
    uint8_t difficulty = 0;     // 0 easy, 1 normal, 2 hard
    uint8_t grid[max_rows * max_cols] {};
    bool game_over = false;
    bool won = false;
    bool initialized = false;   // mines placed (first reveal)
    uint32_t started_tick = 0;
    uint32_t finished_tick = 0;
    uint32_t best_seconds[3] {}; // 0 = no win yet
};

struct MonitorState {
    static constexpr int32_t history_len = 48;
    uint8_t history[history_len] {};
    uint32_t last_tick = 0;
    uint32_t selected_pid = 0;
    uint8_t status = 0;         // 0 none, 1 killed, 2 refused
    uint32_t status_pid = 0;
};

struct FilesState {
    int32_t selected = -1;
    int32_t last_click_index = -1;
    uint32_t last_click_tick = 0;
};

struct AboutState {
    uint8_t tab = 0;            // 0 overview, 1 system, 2 storage
};

struct SuiteState {
    PaintState paint {};
    MinesState mines {};
    MonitorState monitor {};
    FilesState files {};
    AboutState about {};
    bool monitor_initialized = false;
};

extern SuiteState g_suite;

inline void revealCell(int x, int y) {
    MinesState& mines = g_suite.mines;
    if (x < 0 || x >= mines.cols || y < 0 || y >= mines.rows) return;
    const int idx = y * mines.cols + x;
    if (mines.grid[idx] & 2) return;
    if (mines.grid[idx] & 4) return;
    mines.grid[idx] |= 2;
    const int adj = (mines.grid[idx] >> 3) & 0x0F;
    if (adj == 0 && !(mines.grid[idx] & 1)) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx != 0 || dy != 0) revealCell(x + dx, y + dy);
            }
        }
    }
}

inline void resetMines() {
    MinesState& mines = g_suite.mines;
    for (int i = 0; i < MinesState::max_rows * MinesState::max_cols; ++i) {
        mines.grid[i] = 0;
    }
    mines.game_over = false;
    mines.won = false;
    mines.initialized = false;
    mines.started_tick = 0;
    mines.finished_tick = 0;
}

inline void setMinesDifficulty(uint8_t difficulty) {
    MinesState& mines = g_suite.mines;
    mines.difficulty = difficulty;
    if (difficulty == 1) {
        mines.cols = 16; mines.rows = 16; mines.mine_count = 40;
    } else if (difficulty == 2) {
        mines.cols = 24; mines.rows = 16; mines.mine_count = 99;
    } else {
        mines.cols = 9; mines.rows = 9; mines.mine_count = 10;
    }
    resetMines();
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

// Where a client frame (DOOM, Python GUI, ...) lands inside its
// window: aspect-fitted into the content area above the status bar.
// Rendering and pointer mapping share this so clicks line up with
// the pixels the client submitted.
inline Rect clientFrameDestination(Rect window_frame, uint32_t frame_width,
                                   uint32_t frame_height,
                                   bool raw_chrome = false) {
    if (raw_chrome) {
        // The frame is the whole window (client-drawn decoration).
        return window_frame;
    }
    const Rect content {
        window_frame.x + 6,
        window_frame.y + kTitlebarHeight,
        window_frame.width - 12,
        window_frame.height - kTitlebarHeight - 6 - kStatusBarHeight,
    };
    if (content.width <= 0 || content.height <= 0 || frame_width == 0 ||
        frame_height == 0) {
        return {content.x, content.y, 0, 0};
    }
    int32_t out_width = content.width;
    int32_t out_height = static_cast<int32_t>(
        static_cast<uint32_t>(content.width) * frame_height / frame_width);
    if (out_height > content.height) {
        out_height = content.height;
        out_width = static_cast<int32_t>(
            static_cast<uint32_t>(content.height) * frame_width / frame_height);
    }
    return {content.x + (content.width - out_width) / 2,
            content.y + (content.height - out_height) / 2,
            out_width, out_height};
}

inline Rect windowDamageRect(Rect frame) {
    // Includes the full soft-shadow extent (spread up to 14 px,
    // offset down-right): a smaller damage rect left shadow
    // ghosts behind when a window moved, resized or closed.
    return {frame.x - 18, frame.y - 16, frame.width + 40,
            frame.height + 44};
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


// Desktop icons and the context menu list every bundled app; drawing
// (DesktopRender) and clicking (Desktop) share this table.
struct AppEntry {
    WindowKind kind;
    const char* label;
    Rgba tile;
};
inline constexpr AppEntry kAppEntries[8] {
    {WindowKind::Terminal, "Terminal", {38, 44, 56, 255}},
    {WindowKind::Files, "Files", {184, 128, 32, 255}},
    {WindowKind::Settings, "Settings", {84, 96, 116, 255}},
    {WindowKind::About, "About", {40, 110, 200, 255}},
    {WindowKind::TaskManager, "Monitor", {51, 80, 110, 255}},
    {WindowKind::Paint, "Paint", {160, 52, 52, 255}},
    {WindowKind::Minesweeper, "Mines", {46, 125, 91, 255}},
    {WindowKind::Doom, "DOOM", {120, 32, 32, 255}},
};
// Bundled tkinter apps (userland/python/apps/). Order must match
// the shell app table generated from the Makefile app list; the
// desktop only queues a launch request for the shell.
struct PythonAppEntry {
    const char* label;
    MaterialIcon icon;
    Rgba tile;
};
inline constexpr PythonAppEntry kPythonAppEntries[5] {
    {"Notepad", MaterialIcon::Brush, {32, 122, 160, 255}},
    {"Calculator", MaterialIcon::Apps, {90, 70, 160, 255}},
    {"Todo", MaterialIcon::Settings, {36, 140, 110, 255}},
    {"Clock", MaterialIcon::Schedule, {170, 110, 30, 255}},
    {"PyFiles", MaterialIcon::Folder, {150, 60, 110, 255}},
};
inline constexpr int32_t kPythonAppCount = 5;
inline constexpr int32_t kDesktopIconCount = 8 + kPythonAppCount;

// Desktop icons (native apps first, then the Python apps) live on a
// shared grid so they can be dragged between cells. Positions are
// grid coordinates owned by Desktop; drawing and hit testing both
// go through iconCellRect so they cannot drift apart.
inline constexpr int32_t kIconGridOriginX = 20;
inline constexpr int32_t kIconGridOriginY = 40;
inline constexpr int32_t kIconGridPitchX = 88;
inline constexpr int32_t kIconGridPitchY = 84;
inline constexpr int32_t kIconCellWidth = 80;
inline constexpr int32_t kIconCellHeight = 76;

inline Rect iconCellRect(int32_t col, int32_t row) {
    return {kIconGridOriginX + col * kIconGridPitchX,
            kIconGridOriginY + row * kIconGridPitchY,
            kIconCellWidth, kIconCellHeight};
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
    return BitmapFont(FontKind::Ui).textWidth(text);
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
