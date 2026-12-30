#pragma once

// Shared flat UI kit for the bundled desktop apps: one palette per
// theme, one layout computation per app (drawing and hit testing read
// the same rects), and small text/format helpers. Apps must not keep
// their own copies of geometry or colours.

#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/MaterialIcon.hpp"
#include "sagami/kernel/WindowChrome.hpp"

#include <stdint.h>

namespace sagami::kernel::desktop_internal {

inline constexpr int32_t kStatusBarHeight = 22;
inline constexpr int32_t kToolbarHeight = 30;
inline constexpr int32_t kRowHeight = 24;

struct AppPalette {
    Rgba bg;
    Rgba panel;
    Rgba sidebar;
    Rgba header;
    Rgba field;
    Rgba border;
    Rgba text;
    Rgba muted;
    Rgba accent;
    Rgba accent_text;
    Rgba selected;
    Rgba hover;
    Rgba good;
    Rgba warn;
    Rgba bad;
};

// theme: 0 Light, 1 Blue, 2 Graphite (Desktop::AppTheme order).
inline AppPalette paletteFor(uint8_t theme) {
    if (theme == 0) {
        return {{248, 249, 252, 255}, {255, 255, 255, 255}, {237, 240, 245, 255},
                {232, 240, 255, 255}, {255, 255, 255, 255}, {214, 221, 232, 255},
                {30, 38, 52, 255}, {95, 106, 124, 255}, {34, 116, 214, 255},
                {255, 255, 255, 255}, {214, 231, 255, 255}, {238, 243, 251, 255},
                {22, 138, 72, 255}, {176, 116, 0, 255}, {196, 43, 43, 255}};
    }
    if (theme == 1) {
        return {{16, 28, 46, 255}, {22, 38, 60, 255}, {19, 34, 54, 255},
                {30, 58, 94, 255}, {14, 24, 40, 255}, {52, 84, 122, 255},
                {232, 242, 255, 255}, {154, 182, 214, 255}, {38, 118, 214, 255},
                {255, 255, 255, 255}, {34, 74, 122, 255}, {27, 50, 78, 255},
                {96, 220, 150, 255}, {255, 205, 92, 255}, {255, 122, 122, 255}};
    }
    return {{22, 25, 31, 255}, {30, 34, 42, 255}, {27, 31, 38, 255},
            {42, 47, 58, 255}, {18, 20, 25, 255}, {62, 69, 82, 255},
            {236, 239, 244, 255}, {158, 166, 180, 255}, {92, 108, 134, 255},
            {255, 255, 255, 255}, {52, 62, 80, 255}, {38, 43, 52, 255},
            {110, 220, 150, 255}, {255, 205, 92, 255}, {255, 122, 122, 255}};
}

inline Rect contentRect(const WindowModel& window) {
    return {window.frame.x + 1, window.frame.y + chrome::kTitlebarHeight,
            window.frame.width - 2, window.frame.height - chrome::kTitlebarHeight - 1};
}

inline Rect statusRect(Rect content) {
    return {content.x, content.y + content.height - kStatusBarHeight,
            content.width, kStatusBarHeight};
}

inline Rect bodyRect(Rect content) {
    return {content.x, content.y, content.width, content.height - kStatusBarHeight};
}

inline bool pointIn(Rect rect, int32_t x, int32_t y) {
    return x >= rect.x && x < rect.x + rect.width &&
           y >= rect.y && y < rect.y + rect.height;
}

inline int32_t textWidth(const char* text) {
    return BitmapFont(FontKind::Ui).textWidth(text);
}

// Truncating copy into a fixed buffer; returns chars written.
inline int32_t appendText(char* out, int32_t capacity, int32_t index, const char* text) {
    for (int32_t i = 0; text[i] != '\0' && index < capacity - 1; ++i) {
        out[index++] = text[i];
    }
    out[index] = '\0';
    return index;
}

inline int32_t appendNum(char* out, int32_t capacity, int32_t index, uint32_t value) {
    char digits[10];
    int32_t count = 0;
    if (value == 0) digits[count++] = '0';
    while (value > 0 && count < 10) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0 && index < capacity - 1) out[index++] = digits[--count];
    out[index] = '\0';
    return index;
}

inline int32_t appendSigned(char* out, int32_t capacity, int32_t index, int32_t value) {
    if (value < 0) {
        index = appendText(out, capacity, index, "-");
        return appendNum(out, capacity, index, static_cast<uint32_t>(-value));
    }
    return appendNum(out, capacity, index, static_cast<uint32_t>(value));
}

// "512 B", "12.3 KiB", "1.0 MiB", "2.0 GiB"
inline void formatBytes(char* out, int32_t capacity, uint64_t bytes) {
    int32_t index = 0;
    if (bytes < 1024) {
        index = appendNum(out, capacity, index,
                          static_cast<uint32_t>(bytes));
        appendText(out, capacity, index, " B");
        return;
    }
    const char* units[3] = {" KiB", " MiB", " GiB"};
    uint64_t scaled = bytes;
    int32_t unit = -1;
    while (scaled >= 1024 && unit < 2) {
        scaled /= 1024;
        ++unit;
    }
    const uint64_t divisor = 1ull << (10 * (unit + 1));
    const uint64_t whole = bytes / divisor;
    const uint64_t tenth = (bytes % divisor) * 10 / divisor;
    index = appendNum(out, capacity, index,
                      static_cast<uint32_t>(whole));
    index = appendText(out, capacity, index, ".");
    index = appendNum(out, capacity, index,
                      static_cast<uint32_t>(tenth));
    appendText(out, capacity, index, units[unit]);
}

inline void formatUptime(char* out, int32_t capacity, uint32_t seconds) {
    int32_t index = 0;
    const uint32_t hours = seconds / 3600;
    const uint32_t minutes = (seconds % 3600) / 60;
    if (hours > 0) {
        index = appendNum(out, capacity, index, hours);
        index = appendText(out, capacity, index, "h ");
    }
    if (minutes > 0 || hours > 0) {
        index = appendNum(out, capacity, index, minutes);
        index = appendText(out, capacity, index, "m ");
    }
    index = appendNum(out, capacity, index, seconds % 60);
    appendText(out, capacity, index, "s");
}

inline void drawStatusBar(Framebuffer& fb, Rect content, const AppPalette& pal,
                          const char* left, const char* right) {
    BitmapFont font;
    const Rect bar = statusRect(content);
    fb.fillRect(bar, pal.sidebar);
    fb.fillRect({bar.x, bar.y, bar.width, 1}, pal.border);
    if (left != nullptr) {
        font.drawText(fb, bar.x + 8, bar.y + 3, left, pal.muted);
    }
    if (right != nullptr && right[0] != '\0') {
        font.drawText(fb, bar.x + bar.width - 8 - textWidth(right), bar.y + 3, right, pal.muted);
    }
}

inline void drawButton(Framebuffer& fb, Rect rect, const char* label,
                       const AppPalette& pal, bool selected, bool hovered,
                       bool enabled = true) {
    BitmapFont font;
    const Rgba bg = !enabled ? pal.sidebar
                    : selected ? pal.accent
                    : hovered ? pal.hover : pal.panel;
    fb.fillRect(rect, bg);
    fb.drawRect(rect, selected && enabled ? pal.accent : pal.border);
    const Rgba color = !enabled ? pal.muted
                       : selected ? pal.accent_text : pal.text;
    const int32_t label_x = rect.x + (rect.width - textWidth(label)) / 2;
    font.drawText(fb, label_x < rect.x + 2 ? rect.x + 2 : label_x,
                  rect.y + (rect.height - BitmapFont::line_height) / 2, label, color);
}

inline void drawIconButton(Framebuffer& fb, Rect rect, MaterialIcon icon,
                           const char* label, const AppPalette& pal,
                           bool selected, bool hovered, bool enabled = true) {
    BitmapFont font;
    const Rgba bg = !enabled ? pal.sidebar
                    : selected ? pal.accent
                    : hovered ? pal.hover : pal.panel;
    fb.fillRect(rect, bg);
    fb.drawRect(rect, selected && enabled ? pal.accent : pal.border);
    const Rgba color = !enabled ? pal.muted
                       : selected ? pal.accent_text : pal.text;
    drawMaterialIcon(fb, icon, rect.x + 5, rect.y + (rect.height - 16) / 2, 16, color);
    font.drawText(fb, rect.x + 25,
                  rect.y + (rect.height - BitmapFont::line_height) / 2, label, color);
}

// Label on the left, value right-aligned on the same row.
inline void drawLabelValue(Framebuffer& fb, int32_t x, int32_t y, int32_t width,
                           const char* label, const char* value,
                           const AppPalette& pal) {
    BitmapFont font;
    font.drawText(fb, x, y, label, pal.muted);
    font.drawText(fb, x + width - textWidth(value), y, value, pal.text);
}

inline void drawMeter(Framebuffer& fb, Rect rect, uint32_t percent,
                      const AppPalette& pal) {
    if (percent > 100) percent = 100;
    fb.fillRect(rect, pal.field);
    fb.drawRect(rect, pal.border);
    const int32_t inner_w = rect.width - 2;
    const int32_t filled = inner_w * static_cast<int32_t>(percent) / 100;
    if (filled > 0) {
        const Rgba color = percent >= 90 ? pal.bad : percent >= 70 ? pal.warn : pal.accent;
        fb.fillRect({rect.x + 1, rect.y + 1, filled, rect.height - 2}, color);
    }
}

// ---- Per-app layouts: single source for draw + hit testing ----

struct FilesLayout {
    Rect content;
    Rect sidebar;
    Rect back;
    Rect path_box;
    Rect up;          // parent button (same slot as back history)
    int32_t main_x;
    int32_t main_w;
    int32_t header_y;
    int32_t rows_y;
    int32_t rows_bottom;
    Rect actions;
    Rect details;
};

inline FilesLayout filesLayout(const WindowModel& window) {
    FilesLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    const int32_t sidebar_w = body.width < 420 ? 104 : 136;
    layout.sidebar = {body.x, body.y, sidebar_w, body.height};
    layout.main_x = body.x + sidebar_w + 10;
    layout.main_w = body.width - sidebar_w - 20;
    layout.back = {layout.main_x, body.y + 8, 28, 26};
    layout.up = {layout.main_x + 32, body.y + 8, 28, 26};
    layout.path_box = {layout.main_x + 64, body.y + 8, layout.main_w - 64, 26};
    layout.actions = {layout.main_x, body.y + 40, layout.main_w, 26};
    layout.header_y = body.y + 72;
    layout.rows_y = layout.header_y + 22;
    const int32_t details_h = body.height > 320 ? 84 : 0;
    layout.details = {layout.main_x, body.y + body.height - details_h,
                      layout.main_w, details_h};
    layout.rows_bottom = body.y + body.height - (details_h > 0 ? details_h + 6 : 0);
    return layout;
}

inline Rect filesPlaceRect(const FilesLayout& layout, int32_t index) {
    return {layout.sidebar.x + 6, layout.sidebar.y + 34 + index * 28,
            layout.sidebar.width - 12, 26};
}

struct SettingsLayout {
    Rect content;
    Rect sidebar;
    int32_t main_x;
    int32_t main_w;
    int32_t body_y;
    int32_t body_bottom;
};

inline SettingsLayout settingsLayout(const WindowModel& window) {
    SettingsLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    const int32_t sidebar_w = body.width < 440 ? 104 : 132;
    layout.sidebar = {body.x, body.y, sidebar_w, body.height};
    layout.main_x = body.x + sidebar_w + 16;
    layout.main_w = body.width - sidebar_w - 32;
    layout.body_y = body.y;
    layout.body_bottom = body.y + body.height;
    return layout;
}

inline Rect settingsNavRect(const SettingsLayout& layout, int32_t index) {
    return {layout.sidebar.x + 8, layout.sidebar.y + 44 + index * 34,
            layout.sidebar.width - 16, 30};
}

struct PaintLayout {
    Rect content;
    Rect toolbar;
    Rect canvas;
    Rect side;
    int32_t cell;
};

inline PaintLayout paintLayout(const WindowModel& window, int32_t cols, int32_t rows) {
    PaintLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    layout.toolbar = {body.x, body.y, body.width, kToolbarHeight};
    const int32_t side_w = body.width < 480 ? 108 : 132;
    const int32_t avail_w = body.width - side_w - 24;
    const int32_t avail_h = body.height - kToolbarHeight - 16;
    int32_t cell = avail_w / cols;
    if (avail_h / rows < cell) cell = avail_h / rows;
    if (cell < 1) cell = 1;
    layout.cell = cell;
    layout.canvas = {body.x + 10, body.y + kToolbarHeight + 8, cols * cell, rows * cell};
    layout.side = {body.x + body.width - side_w - 8, body.y + kToolbarHeight + 8,
                   side_w, body.height - kToolbarHeight - 16};
    return layout;
}

struct MinesLayout {
    Rect content;
    Rect toolbar;
    Rect board;
    Rect side;
    int32_t cell;
};

inline MinesLayout minesLayout(const WindowModel& window, int32_t cols, int32_t rows) {
    MinesLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    layout.toolbar = {body.x, body.y, body.width, kToolbarHeight};
    const int32_t side_w = body.width < 520 ? 118 : 144;
    const int32_t avail_w = body.width - side_w - 24;
    const int32_t avail_h = body.height - kToolbarHeight - 16;
    int32_t cell = avail_w / cols;
    if (avail_h / rows < cell) cell = avail_h / rows;
    if (cell < 8) cell = 8;
    if (cell > 34) cell = 34;
    layout.cell = cell;
    layout.board = {body.x + 10, body.y + kToolbarHeight + 8, cols * cell, rows * cell};
    layout.side = {body.x + body.width - side_w - 8, body.y + kToolbarHeight + 8,
                   side_w, body.height - kToolbarHeight - 16};
    return layout;
}

struct MonitorLayout {
    Rect content;
    Rect toolbar;
    Rect list;
    Rect graph;
    Rect summary;
};

inline MonitorLayout monitorLayout(const WindowModel& window) {
    MonitorLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    layout.toolbar = {body.x, body.y, body.width, kToolbarHeight};
    const int32_t top = body.y + kToolbarHeight + 8;
    const int32_t summary_h = 92;
    layout.summary = {body.x + 10, top, body.width - 20, summary_h};
    const int32_t list_y = top + summary_h + 8;
    const int32_t graph_w = body.width < 560 ? 0 : 210;
    layout.list = {body.x + 10, list_y, body.width - 20 - (graph_w > 0 ? graph_w + 8 : 0),
                   body.y + body.height - list_y - 8};
    layout.graph = {body.x + body.width - 10 - graph_w, list_y, graph_w,
                    body.y + body.height - list_y - 8};
    return layout;
}

struct AboutLayout {
    Rect content;
    Rect tabs;
    Rect body;
};

inline AboutLayout aboutLayout(const WindowModel& window) {
    AboutLayout layout {};
    layout.content = contentRect(window);
    const Rect body = bodyRect(layout.content);
    layout.tabs = {body.x, body.y, body.width, kToolbarHeight};
    layout.body = {body.x + 14, body.y + kToolbarHeight + 10,
                   body.width - 28, body.height - kToolbarHeight - 20};
    return layout;
}

inline Rect terminalTabRect(const WindowModel& window) {
    const Rect content = contentRect(window);
    return {content.x, content.y, content.width, 28};
}

inline Rect terminalTextRect(const WindowModel& window) {
    const Rect content = contentRect(window);
    const Rect body = bodyRect(content);
    return {body.x + 10, body.y + 34,
            body.width - 20 - 12, body.height - 34 - 8};
}


} // namespace sagami::kernel::desktop_internal
