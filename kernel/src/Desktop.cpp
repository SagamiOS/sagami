#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"


namespace sagami::kernel {

namespace {

constexpr int32_t kTitlebarHeight = 34;
constexpr int32_t kBorderWidth = 6;
constexpr int32_t kButtonSize = 12;
constexpr int32_t kButtonGap = 14;
constexpr int32_t kMinWindowWidth = 180;
constexpr int32_t kMinWindowHeight = 120;
constexpr int32_t kTerminalPadding = 10;
constexpr int32_t kTerminalTextTop = 40;
constexpr int32_t kScrollbarSize = 12;
constexpr int32_t kContextMenuWidth = 180;
constexpr int32_t kContextMenuItemHeight = 26;
constexpr int32_t kContextMenuItems = 4;
constexpr int32_t kSettingsSidebarWidth = 116;
constexpr int32_t kSnapThreshold = 18;
constexpr int32_t kCursorRightLimitPadding = 20;
constexpr int32_t kTopbarMenuY = 0;
constexpr int32_t kTopbarMenuHeight = 28;
constexpr int32_t kTopbarMenuPaddingX = 8;
constexpr int32_t kTaskbarHeight = 34;
constexpr int32_t kTaskbarButtonWidth = 138;
constexpr int32_t kTaskbarButtonGap = 6;

constexpr uint32_t kWindowOpenAnimationTicks = 14;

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

SuiteState g_suite {};

void revealCell(int x, int y) {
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

constexpr DisplayPreset kDisplayPresets[] {
    {1024, 768, "1024x768", "1024"},
    {1280, 720, "1280x720", "720p"},
    {1920, 1080, "1920x1080", "1080p"},
    {3840, 2160, "3840x2160", "4K"},
};

int32_t clampInt(int32_t value, int32_t min_value, int32_t max_value) {
    if (value < min_value) {
        return min_value;
    }
    if (value > max_value) {
        return max_value;
    }
    return value;
}

int32_t maxInt(int32_t a, int32_t b) {
    return a > b ? a : b;
}

uint32_t clampUint(uint32_t value, uint32_t max_value) {
    return value > max_value ? max_value : value;
}

Rect windowDamageRect(Rect frame) {
    return {frame.x - 2, frame.y - 2, frame.width + 14, frame.height + 14};
}

Rect normalizedRect(Rect rect) {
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

Rect selectionDamageRect(Rect frame) {
    frame = normalizedRect(frame);
    return {frame.x - 2, frame.y - 2, frame.width + 4, frame.height + 4};
}

Rect unionRects(Rect a, Rect b) {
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

bool containsPoint(Rect rect, int32_t x, int32_t y) {
    return x >= rect.x &&
           x < rect.x + rect.width &&
           y >= rect.y &&
           y < rect.y + rect.height;
}

bool rectsIntersect(Rect a, Rect b) {
    return a.x < b.x + b.width &&
           a.x + a.width > b.x &&
           a.y < b.y + b.height &&
           a.y + a.height > b.y;
}

bool menuHit(int32_t cursor_x, int32_t cursor_y, int32_t label_x, int32_t label_chars) {
    const Rect rect {
        label_x - kTopbarMenuPaddingX,
        kTopbarMenuY,
        label_chars * BitmapFont::advance + kTopbarMenuPaddingX * 2,
        kTopbarMenuHeight,
    };
    return containsPoint(rect, cursor_x, cursor_y);
}





void blendRectBorder(Framebuffer& framebuffer, Rect rect, Rgba color, uint8_t alpha) {
    framebuffer.blendRect({rect.x, rect.y, rect.width, 1}, color, alpha);
    framebuffer.blendRect({rect.x, rect.y + rect.height - 1, rect.width, 1}, color, alpha);
    framebuffer.blendRect({rect.x, rect.y, 1, rect.height}, color, alpha);
    framebuffer.blendRect({rect.x + rect.width - 1, rect.y, 1, rect.height}, color, alpha);
}

void appendUint(char* text, int32_t& index, uint32_t value) {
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

void formatResolution(char* text, uint32_t width, uint32_t height) {
    int32_t index = 0;
    appendUint(text, index, width);
    text[index++] = 'x';
    appendUint(text, index, height);
    text[index] = '\0';
}

int32_t stringWidth(const char* text) {
    int32_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length * BitmapFont::advance;
}

const char* compactVideoBackendName() {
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

const char* compactModeStatus() {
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

} // namespace

Desktop::Desktop(uint32_t screen_width, uint32_t screen_height)
    : screen_width_(screen_width),
      screen_height_(screen_height),
      cursor_x_(static_cast<int32_t>(screen_width / 2)),
      cursor_y_(static_cast<int32_t>(screen_height / 2)),
      cursor_target_x_(cursor_x_),
      cursor_target_y_(cursor_y_),
      windows_ {
          WindowModel {{360, 198, 560, 360}, {360, 198, 560, 360}, {}, 0, "Files", WindowKind::Files, false, false, false, false},
          WindowModel {{340, 130, 600, 430}, {340, 130, 600, 430}, {}, 0, "Settings", WindowKind::Settings, false, false, false, true},
          WindowModel {{320, 170, 420, 210}, {320, 170, 420, 210}, {}, 0, "About SagamiOS", WindowKind::About, false, false, false, true},
          WindowModel {{2, 12, 700, 420}, {2, 12, 700, 420}, {}, 0, "Terminal", WindowKind::Terminal, true, false, false, true},

          WindowModel {{200, 120, 420, 270}, {200, 120, 420, 270}, {}, 0, "System Monitor", WindowKind::TaskManager, false, false, false, false},
          WindowModel {{250, 150, 320, 280}, {250, 150, 320, 280}, {}, 0, "Minesweeper", WindowKind::Minesweeper, false, false, false, false},
          WindowModel {{180, 100, 480, 280}, {180, 100, 480, 280}, {}, 0, "Paint", WindowKind::Paint, false, false, false, false},
      } {
    clearTerminal();
}

void Desktop::resize(uint32_t screen_width, uint32_t screen_height) {
    screen_width_ = screen_width;
    screen_height_ = screen_height;
    cursor_x_ = clampInt(cursor_x_, 0, static_cast<int32_t>(screen_width_) - 20);
    cursor_y_ = clampInt(cursor_y_, 0, static_cast<int32_t>(screen_height_) - 22);
    cursor_target_x_ = clampInt(cursor_target_x_, 0, static_cast<int32_t>(screen_width_) - 20);
    cursor_target_y_ = clampInt(cursor_target_y_, 0, static_cast<int32_t>(screen_height_) - 22);

    for (uint32_t i = 0; i < window_count; ++i) {
        if (windows_[i].maximized) {
            windows_[i].frame = {0, 28, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_) - 28};
            continue;
        }
        if (windows_[i].frame.x + windows_[i].frame.width > static_cast<int32_t>(screen_width_)) {
            windows_[i].frame.x = maxInt(0, static_cast<int32_t>(screen_width_) - windows_[i].frame.width);
        }
        if (windows_[i].frame.y + windows_[i].frame.height > static_cast<int32_t>(screen_height_)) {
            windows_[i].frame.y = maxInt(28, static_cast<int32_t>(screen_height_) - windows_[i].frame.height);
        }
    }

    context_menu_open_ = false;
    dragging_ = false;
    selecting_ = false;
    render_requested_ = true;
}

void Desktop::moveCursor(int32_t dx, int32_t dy) {
    const int32_t old_x = cursor_x_;
    const int32_t old_y = cursor_y_;
    cursor_target_x_ = clampInt(cursor_target_x_ + dx, 0, static_cast<int32_t>(screen_width_) - 20);
    cursor_target_y_ = clampInt(cursor_target_y_ + dy, 0, static_cast<int32_t>(screen_height_) - 22);
    if (!cursor_smoothing_enabled_) {
        cursor_x_ = cursor_target_x_;
        cursor_y_ = cursor_target_y_;
        cursor_moved_since_last_frame_ = cursor_moved_since_last_frame_ || old_x != cursor_x_ || old_y != cursor_y_;
    }
}

bool Desktop::handleMouse(int32_t dx, int32_t dy, int32_t wheel, bool left_button, bool right_button) {
    moveCursor(dx, dy);

    const bool pressed = left_button && !left_button_;
    const bool released = !left_button && left_button_;
    const bool right_pressed = right_button && !right_button_;
    left_button_ = left_button;
    right_button_ = right_button;
    bool dirtyTerminalScroll = false;
    bool scene_dirty = false;

    if (right_pressed) {
        context_menu_open_ = true;
        context_menu_frame_ = {
            clampInt(cursor_x_, 0, static_cast<int32_t>(screen_width_) - kContextMenuWidth - 1),
            clampInt(cursor_y_, 28, static_cast<int32_t>(screen_height_) - kContextMenuItemHeight * kContextMenuItems - 1),
            kContextMenuWidth,
            kContextMenuItemHeight * kContextMenuItems,
        };
        return true;
    }

    if (wheel != 0 && terminal_history_enabled_) {
        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (!windows_[i].visible || windows_[i].closing || windows_[i].kind != WindowKind::Terminal || !rectContains(windows_[i].frame)) {
                continue;
            }

            const uint32_t step = static_cast<uint32_t>(wheel > 0 ? wheel : -wheel) * 3u;
            if (wheel > 0) {
                terminal_row_offset_ = clampUint(terminal_row_offset_ + step, terminal_rows - 1);
            } else {
                terminal_row_offset_ = terminal_row_offset_ > step ? terminal_row_offset_ - step : 0;
            }
            dirtyTerminalScroll = true;
            scene_dirty = true;
            break;
        }
    }

    if (released) {
        const bool was_title_drag = dragging_ && drag_target_ == HitTarget::Titlebar && drag_index_ < window_count;
        if (was_title_drag) {
            scene_dirty = applyWindowSnap(windows_[drag_index_]) || scene_dirty;
        }
        snap_preview_visible_ = false;
        previous_snap_preview_visible_ = false;
        dragging_ = false;
        drag_target_ = HitTarget::None;
        terminal_block_dragging_ = false;
        if (selecting_) {
            selecting_ = false;
            selection_damage_pending_ = true;
        }
        drag_commit_requested_ = true;
        scene_dirty = true;
    }

    if (pressed) {
        if (context_menu_open_) {
            const bool activated = activateContextMenuItem();
            context_menu_open_ = false;
            return activated || true;
        }

        if (cursor_y_ >= static_cast<int32_t>(screen_height_) - kTaskbarHeight) {
            return activateTaskbarItem();
        }

        bool hit_window = false;
        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (!windows_[i].visible || windows_[i].closing) {
                continue;
            }

            const HitTarget target = hitTest(windows_[i]);
            if (target != HitTarget::None) {
                hit_window = true;
                focusWindow(static_cast<uint32_t>(i));
                scene_dirty = true;

                if (target == HitTarget::ButtonClose) {
                    beginCloseAnimation(windows_[window_count - 1]);
                } else if (target == HitTarget::ButtonMinimize) {
                    minimizeWindow(windows_[window_count - 1]);
                } else if (target == HitTarget::ButtonMaximize) {
                    toggleMaximized(windows_[window_count - 1]);
                } else if (target == HitTarget::Titlebar || target == HitTarget::BorderLeft ||
                           target == HitTarget::BorderRight || target == HitTarget::BorderTop ||
                           target == HitTarget::BorderBottom || target == HitTarget::CornerTopLeft ||
                           target == HitTarget::CornerTopRight || target == HitTarget::CornerBottomLeft ||
                           target == HitTarget::CornerBottomRight) {
                    beginDrag(window_count - 1, target);
                } else if (windows_[window_count - 1].kind == WindowKind::Files && target == HitTarget::Client) {
                    scene_dirty = activateFilesControl(windows_[window_count - 1]) || scene_dirty;
                } else if (windows_[window_count - 1].kind == WindowKind::Settings && target == HitTarget::Client) {
                    scene_dirty = activateSettingsControl(windows_[window_count - 1]) || scene_dirty;

                } else if (windows_[window_count - 1].kind == WindowKind::About && target == HitTarget::Client) {
                    scene_dirty = activateAboutControl(windows_[window_count - 1]) || scene_dirty;
                } else if (windows_[window_count - 1].kind == WindowKind::TaskManager && target == HitTarget::Client) {
                    scene_dirty = activateTaskManagerControl(windows_[window_count - 1]) || scene_dirty;
                } else if (windows_[window_count - 1].kind == WindowKind::Minesweeper && target == HitTarget::Client) {
                    scene_dirty = activateMinesweeperControl(windows_[window_count - 1]) || scene_dirty;
                } else if (windows_[window_count - 1].kind == WindowKind::Paint && target == HitTarget::Client) {
                    scene_dirty = activatePaintControl(windows_[window_count - 1]) || scene_dirty;
                } else if (windows_[window_count - 1].kind == WindowKind::Terminal && target == HitTarget::Client) {
                    if (updateTerminalScrollFromCursor(windows_[window_count - 1])) {
                        dirtyTerminalScroll = true;
                    } else {
                        terminal_block_active_ = false;
                        terminal_block_dragging_ = false;
                        scene_dirty = updateTerminalBlockFromCursor(windows_[window_count - 1]) || scene_dirty;
                    }
                }
                break;
            }
        }

        if (!hit_window) {
            if (cursor_y_ < kTopbarMenuHeight) {
                if (menuHit(cursor_x_, cursor_y_, 128, 8)) {
                    focusWindowByKind(WindowKind::Terminal);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, 234, 5)) {
                    focusWindowByKind(WindowKind::Files);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, 316, 8)) {
                    focusWindowByKind(WindowKind::Settings);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, 444, 5)) {
                    focusWindowByKind(WindowKind::About);
                    return true;
                }
                return false;
            } else {
                bool clicked_icon = false;
                if (containsPoint({40, 60, 80, 70}, cursor_x_, cursor_y_)) {
                    focusWindowByKind(WindowKind::TaskManager);
                    clicked_icon = true;
                } else if (containsPoint({40, 160, 80, 70}, cursor_x_, cursor_y_)) {
                    focusWindowByKind(WindowKind::Paint);
                    clicked_icon = true;
                } else if (containsPoint({40, 260, 80, 70}, cursor_x_, cursor_y_)) {
                    focusWindowByKind(WindowKind::Minesweeper);
                    clicked_icon = true;

                }

                if (clicked_icon) {
                    scene_dirty = true;
                } else {
                    beginSelection();
                    scene_dirty = true;
                }
            }
        }
    }

    if (dragging_) {
        if (drag_target_ == HitTarget::Titlebar) {
            scene_dirty = false;
        } else {
            updateDrag();
            scene_dirty = true;
        }
    }

    if (left_button && !dragging_ && !selecting_) {

        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (windows_[i].visible && !windows_[i].closing && windows_[i].kind == WindowKind::Terminal && rectContains(windows_[i].frame)) {
                if (terminal_block_dragging_) {
                    scene_dirty = updateTerminalBlockFromCursor(windows_[i]) || scene_dirty;
                } else if (terminal_history_enabled_) {
                    dirtyTerminalScroll = updateTerminalScrollFromCursor(windows_[i]) || dirtyTerminalScroll;
                }
                break;
            }
            if (windows_[i].visible && !windows_[i].closing && windows_[i].kind == WindowKind::About && rectContains(windows_[i].frame)) {
                scene_dirty = updateAboutDrag(windows_[i]) || scene_dirty;
                break;
            }
            if (windows_[i].visible && !windows_[i].closing && windows_[i].kind == WindowKind::Paint && rectContains(windows_[i].frame)) {
                scene_dirty = updatePaintDrag(windows_[i]) || scene_dirty;
                break;
            }
        }
    }

    if (dirtyTerminalScroll) {
        requestRender(terminalWindowDamageRect());
    }
    return scene_dirty || dirtyTerminalScroll;
}

void Desktop::writeTerminal(const char* text, uint32_t length) {
    terminal_ansi_output_ = false;
    for (uint32_t i = 0; i < length; ++i) {
        putTerminalChar(text[i]);
    }
    if (!terminal_ansi_output_ && !terminal_application_mode_) {
        scrollTerminalToCaret();
    }
    caret_visible_ = true;
    requestRender(terminalWindowDamageRect());
}

void Desktop::putTerminalChar(char c) {
    if (handleTerminalEscape(c)) {
        return;
    }

    if (c == '\n') {
        terminal_.cursor_row++;
        terminal_.cursor_col = 0;
    } else if (c == '\b') {
        if (terminal_.cursor_col > 0) {
            terminal_.cursor_col--;
            terminal_.lines[terminal_.cursor_row % terminal_rows][terminal_.cursor_col % terminal_columns] = ' ';
        }
    } else if (c == '\f') {
        clearTerminal();
    } else {
        terminal_.lines[terminal_.cursor_row % terminal_rows][terminal_.cursor_col % terminal_columns] = c;
        terminal_.cursor_col++;
        if (terminal_.cursor_col >= terminal_columns) {
            terminal_.cursor_row++;
            terminal_.cursor_col = 0;
        }
    }

    if (terminal_.cursor_row >= terminal_rows) {
        scrollTerminal();
    }
}

bool Desktop::handleTerminalEscape(char c) {
    if (terminal_escape_state_ == 0) {
        if (c == '\x1B') {
            terminal_ansi_output_ = true;
            terminal_escape_state_ = 1;
            terminal_csi_values_[0] = 0;
            terminal_csi_values_[1] = 0;
            terminal_csi_index_ = 0;
            terminal_csi_private_ = false;
            return true;
        }
        return false;
    }

    if (terminal_escape_state_ == 1) {
        if (c == '[') {
            terminal_escape_state_ = 2;
            return true;
        }
        terminal_escape_state_ = 0;
        return true;
    }

    if (c == '?') {
        terminal_csi_private_ = true;
        return true;
    }
    if (c >= '0' && c <= '9') {
        terminal_csi_values_[terminal_csi_index_] =
            terminal_csi_values_[terminal_csi_index_] * 10u + static_cast<uint32_t>(c - '0');
        return true;
    }
    if (c == ';') {
        if (terminal_csi_index_ < 1) {
            terminal_csi_index_++;
        }
        return true;
    }

    const uint32_t first = terminal_csi_values_[0];
    const uint32_t second = terminal_csi_values_[1];
    if (terminal_csi_private_ && first == 1049 && c == 'h') {
        terminal_application_mode_ = true;
    } else if (terminal_csi_private_ && first == 1049 && c == 'l') {
        terminal_application_mode_ = false;
        scrollTerminalToCaret();
    } else if (c == 'H' || c == 'f') {
        uint32_t row = first == 0 ? 0 : first - 1;
        uint32_t col = second == 0 ? 0 : second - 1;
        if (row >= terminal_rows) {
            row = terminal_rows - 1;
        }
        if (col >= terminal_columns) {
            col = terminal_columns - 1;
        }
        terminal_.cursor_row = row;
        terminal_.cursor_col = col;
    } else if (c == 'J') {
        if (first == 2 || first == 0) {
            clearTerminal();
        }
    } else if (c == 'K') {
        clearTerminalLine(terminal_.cursor_row);
    } else if (c == 'A') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_row = terminal_.cursor_row > amount ? terminal_.cursor_row - amount : 0;
    } else if (c == 'B') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_row = clampUint(terminal_.cursor_row + amount, terminal_rows - 1);
    } else if (c == 'C') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_col = clampUint(terminal_.cursor_col + amount, terminal_columns - 1);
    } else if (c == 'D') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_col = terminal_.cursor_col > amount ? terminal_.cursor_col - amount : 0;
    }

    terminal_escape_state_ = 0;
    terminal_csi_values_[0] = 0;
    terminal_csi_values_[1] = 0;
    terminal_csi_index_ = 0;
    terminal_csi_private_ = false;
    return true;
}

void Desktop::clearTerminal() {
    for (uint32_t i = 0; i < terminal_rows; ++i) {
        clearTerminalLine(i);
    }
    terminal_.cursor_row = 0;
    terminal_.cursor_col = 0;
    terminal_row_offset_ = 0;
    terminal_col_offset_ = 0;
}

void Desktop::clearTerminalLine(uint32_t row) {
    if (row >= terminal_rows) {
        return;
    }
    for (uint32_t j = 0; j < terminal_columns; ++j) {
        terminal_.lines[row][j] = ' ';
    }
}

void Desktop::scrollTerminal() {
    for (uint32_t i = 0; i < terminal_rows - 1; ++i) {
        for (uint32_t j = 0; j < terminal_columns; ++j) {
            terminal_.lines[i][j] = terminal_.lines[i + 1][j];
        }
    }
    for (uint32_t j = 0; j < terminal_columns; ++j) {
        terminal_.lines[terminal_rows - 1][j] = ' ';
    }
    terminal_.cursor_row = terminal_rows - 1;
}

void Desktop::scrollTerminalToCaret() {
    uint32_t visible_columns = terminal_columns;
    uint32_t visible_rows = terminal_rows;

    for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
        if (!windows_[i].visible || windows_[i].kind != WindowKind::Terminal) {
            continue;
        }

        const int32_t text_width = windows_[i].frame.width - kTerminalPadding * 2 - kScrollbarSize;
        const int32_t text_height = windows_[i].frame.height - (kTerminalTextTop - 2) - kTerminalPadding - kScrollbarSize;
        if (text_width > BitmapFont::advance) {
            visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
        }
        if (text_height > BitmapFont::line_height) {
            visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
        }
        break;
    }

    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }
    if (visible_columns == 0) {
        visible_columns = 1;
    }
    if (visible_rows == 0) {
        visible_rows = 1;
    }

    if (terminal_.cursor_row < terminal_row_offset_) {
        terminal_row_offset_ = terminal_.cursor_row;
    } else if (terminal_.cursor_row >= terminal_row_offset_ + visible_rows) {
        terminal_row_offset_ = terminal_.cursor_row - visible_rows + 1;
    }

    if (terminal_.cursor_col < terminal_col_offset_) {
        terminal_col_offset_ = terminal_.cursor_col;
    } else if (terminal_.cursor_col >= terminal_col_offset_ + visible_columns) {
        terminal_col_offset_ = terminal_.cursor_col - visible_columns + 1;
    }

    terminal_row_offset_ = clampUint(terminal_row_offset_, terminal_rows - visible_rows);
    terminal_col_offset_ = clampUint(terminal_col_offset_, terminal_columns - visible_columns);
}

void Desktop::handleKey(Key key) {
    char c = 0;
    if (key >= Key::A && key <= Key::Z) {
        c = 'a' + (static_cast<int>(key) - static_cast<int>(Key::A));
    } else if (key >= Key::UpperA && key <= Key::UpperZ) {
        c = 'A' + (static_cast<int>(key) - static_cast<int>(Key::UpperA));
    } else if (key >= Key::Num0 && key <= Key::Num9) {
        c = '0' + (static_cast<int>(key) - static_cast<int>(Key::Num0));
    } else if (key == Key::Space) {
        c = ' ';
    } else if (key == Key::Return) {
        c = '\n';
    } else if (key == Key::Backspace) {
        c = '\b';
    } else if (key == Key::Dot) {
        c = '.';
    } else if (key == Key::Slash) {
        c = '/';
    } else if (key == Key::Comma) {
        c = ',';
    } else if (key == Key::Minus) {
        c = '-';
    } else if (key == Key::Equals) {
        c = '=';
    } else if (key == Key::LeftBracket) {
        c = '[';
    } else if (key == Key::RightBracket) {
        c = ']';
    } else if (key == Key::Semicolon) {
        c = ';';
    } else if (key == Key::Quote) {
        c = '\'';
    } else if (key == Key::Backslash) {
        c = '\\';
    } else if (key == Key::Grave) {
        c = '`';
    } else if (key == Key::Exclamation) {
        c = '!';
    } else if (key == Key::At) {
        c = '@';
    } else if (key == Key::Hash) {
        c = '#';
    } else if (key == Key::Dollar) {
        c = '$';
    } else if (key == Key::Percent) {
        c = '%';
    } else if (key == Key::Caret) {
        c = '^';
    } else if (key == Key::Ampersand) {
        c = '&';
    } else if (key == Key::Star) {
        c = '*';
    } else if (key == Key::LeftParen) {
        c = '(';
    } else if (key == Key::RightParen) {
        c = ')';
    } else if (key == Key::Underscore) {
        c = '_';
    } else if (key == Key::Plus) {
        c = '+';
    } else if (key == Key::LeftBrace) {
        c = '{';
    } else if (key == Key::RightBrace) {
        c = '}';
    } else if (key == Key::Colon) {
        c = ':';
    } else if (key == Key::DoubleQuote) {
        c = '"';
    } else if (key == Key::Pipe) {
        c = '|';
    } else if (key == Key::LessThan) {
        c = '<';
    } else if (key == Key::GreaterThan) {
        c = '>';
    } else if (key == Key::Question) {
        c = '?';
    } else if (key == Key::Tilde) {
        c = '~';
    } else if (key == Key::CtrlQ) {
        c = '\x11';
    } else if (key == Key::CtrlS) {
        c = '\x13';
    }

    bool terminal_focused = false;
    for (uint32_t i = 0; i < window_count; ++i) {
        if (windows_[i].kind == WindowKind::Terminal && windows_[i].visible && windows_[i].focused) {
            terminal_focused = true;
            break;
        }
    }

    if (!terminal_focused) {
        return;
    }

    if (c != 0) {
        pushStdin(c);
    } else if (key == Key::Up) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('A');
    } else if (key == Key::Down) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('B');
    } else if (key == Key::Right) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('C');
    } else if (key == Key::Left) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('D');
    }
}

bool Desktop::consumeRenderRequest() {
    const bool requested = render_requested_;
    render_requested_ = false;
    render_damage_pending_ = false;
    return requested;
}

bool Desktop::consumeRenderDamage(Rect& damage) {
    if (!render_requested_) {
        return false;
    }

    damage = render_damage_pending_ ? render_damage_ : fullScreenDamageRect();
    render_requested_ = false;
    render_damage_pending_ = false;
    render_damage_ = {};
    return true;
}

void Desktop::requestRender(Rect damage) {
    render_requested_ = true;
    if (damage.width <= 0 || damage.height <= 0) {
        render_damage_pending_ = false;
        render_damage_ = {};
        return;
    }

    render_damage_ = render_damage_pending_ ? unionRects(render_damage_, damage) : damage;
    render_damage_pending_ = true;
}

Rect Desktop::fullScreenDamageRect() const {
    return {0, 0, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_)};
}

Rect Desktop::terminalCaretDamageRect() const {
    const int32_t index = findWindowByKind(WindowKind::Terminal);
    if (index < 0 || !windows_[index].visible || windows_[index].minimized) {
        return {0, 0, 0, 0};
    }

    const WindowModel& window = windows_[index];
    const int32_t text_x = window.frame.x + kTerminalPadding;
    const int32_t text_y = window.frame.y + kTerminalTextTop;
    const int32_t text_width = window.frame.width - kTerminalPadding * 2 - kScrollbarSize;
    const int32_t text_height = window.frame.height - (kTerminalTextTop - 2) - kTerminalPadding - kScrollbarSize;
    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
    }
    if (text_height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) visible_columns = terminal_columns;
    if (visible_rows > terminal_rows) visible_rows = terminal_rows;

    if (terminal_.cursor_row < terminal_row_offset_ ||
        terminal_.cursor_row >= terminal_row_offset_ + visible_rows ||
        terminal_.cursor_col < terminal_col_offset_ ||
        terminal_.cursor_col >= terminal_col_offset_ + visible_columns) {
        return terminalWindowDamageRect();
    }

    const int32_t caret_x = text_x + static_cast<int32_t>(terminal_.cursor_col - terminal_col_offset_) * BitmapFont::advance;
    const int32_t caret_y = text_y + static_cast<int32_t>(terminal_.cursor_row - terminal_row_offset_) * BitmapFont::line_height;
    return {caret_x - 2, caret_y - 2, BitmapFont::advance + 4, BitmapFont::line_height + 4};
}

Rect Desktop::terminalWindowDamageRect() const {
    const int32_t index = findWindowByKind(WindowKind::Terminal);
    if (index < 0 || !windows_[index].visible || windows_[index].minimized) {
        return fullScreenDamageRect();
    }
    return windowDamageRect(windows_[index].frame);
}

void Desktop::setAnimationTick(uint32_t tick) {
    animation_tick_ = tick;
}

void Desktop::toggleCaret() {
    caret_visible_ = !caret_visible_;
    requestRender(terminalCaretDamageRect());
}

bool Desktop::animateCursor() {
    if (!cursor_smoothing_enabled_) {
        const bool moved = cursor_moved_since_last_frame_;
        cursor_moved_since_last_frame_ = false;
        return moved;
    }

    const int32_t old_x = cursor_x_;
    const int32_t old_y = cursor_y_;
    const int32_t dx = cursor_target_x_ - cursor_x_;
    const int32_t dy = cursor_target_y_ - cursor_y_;

    if (dx != 0) {
        if (dx >= -2 && dx <= 2) {
            cursor_x_ = cursor_target_x_;
        } else {
            cursor_x_ += dx / 2;
        }
    }
    if (dy != 0) {
        if (dy >= -2 && dy <= 2) {
            cursor_y_ = cursor_target_y_;
        } else {
            cursor_y_ += dy / 2;
        }
    }

    return old_x != cursor_x_ || old_y != cursor_y_;
}

bool Desktop::animateWindows(uint32_t tick) {
    animation_tick_ = tick;
    bool animated = false;
    for (uint32_t i = 0; i < window_count; ++i) {
        WindowModel& window = windows_[i];
        if (!window.visible || (!window.opening && !window.closing)) {
            continue;
        }

        const Rect previous_frame = windowDamageRect(animatedWindowFrame(window));
        const uint32_t elapsed = tick - window.opening_start_tick;
        if (elapsed >= kWindowOpenAnimationTicks) {
            if (window.opening_progress != 255) {
                animated = true;
            }
            window.opening_progress = 255;
            if (window.closing) {
                window.visible = false;
                window.focused = false;
                window.minimized = false;
            }
            window.opening = false;
            window.closing = false;
            const Rect next_frame = window.visible ? windowDamageRect(animatedWindowFrame(window)) : previous_frame;
            window_animation_damage_ = window_animation_damage_pending_ ? unionRects(window_animation_damage_, unionRects(previous_frame, next_frame)) : unionRects(previous_frame, next_frame);
            window_animation_damage_pending_ = true;
            continue;
        }

        const uint32_t linear = (elapsed * 255u) / kWindowOpenAnimationTicks;
        if (window.closing) {
            const uint32_t smooth = (linear * linear * (765u - 2u * linear)) / 65025u;
            window.opening_progress = static_cast<uint8_t>(smooth);
        } else {
            const int32_t x = static_cast<int32_t>(255u - linear);
            const int32_t fraction = (x * x * (x - 150)) / 26775;
            int32_t progress = 255 - fraction;
            if (progress < 0) progress = 0;
            if (progress > 300) progress = 300;
            window.opening_progress = static_cast<uint8_t>(progress);
        }
        const Rect next_frame = windowDamageRect(animatedWindowFrame(window));
        window_animation_damage_ = window_animation_damage_pending_ ? unionRects(window_animation_damage_, unionRects(previous_frame, next_frame)) : unionRects(previous_frame, next_frame);
        window_animation_damage_pending_ = true;
        animated = true;
    }
    return animated;
}

bool Desktop::consumeWindowAnimationDamage(Rect& damage) {
    if (!window_animation_damage_pending_) {
        return false;
    }
    damage = window_animation_damage_;
    window_animation_damage_ = {};
    window_animation_damage_pending_ = false;
    return true;
}

bool Desktop::cursorAnimating() const {
    return cursor_smoothing_enabled_ && (cursor_x_ != cursor_target_x_ || cursor_y_ != cursor_target_y_);
}

bool Desktop::updateMovingWindowFromCursor() {
    if (!movingWindow() || drag_index_ >= window_count) {
        return false;
    }

    const Rect old_frame = windows_[drag_index_].frame;
    updateDrag();
    const Rect new_frame = windows_[drag_index_].frame;
    return old_frame.x != new_frame.x ||
           old_frame.y != new_frame.y ||
           old_frame.width != new_frame.width ||
           old_frame.height != new_frame.height;
}

bool Desktop::updateSelectionFromCursor() {
    if (!selecting_) {
        return false;
    }

    const Rect old_frame = selection_frame_;
    updateSelection();
    return old_frame.x != selection_frame_.x ||
           old_frame.y != selection_frame_.y ||
           old_frame.width != selection_frame_.width ||
           old_frame.height != selection_frame_.height;
}

void Desktop::render(Framebuffer& framebuffer) {
    render(framebuffer, {0, 0, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_)});
}

void Desktop::render(Framebuffer& framebuffer, Rect clip) {
    const Rect old_clip = framebuffer.clip();
    framebuffer.setClip(clip);
    if (theme_ == AppTheme::Light) {
        framebuffer.drawDesktop(clip, {255, 255, 255, 255}, {23, 30, 42, 255}, {58, 68, 84, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawDesktop(clip, {20, 82, 154, 255}, {255, 255, 255, 255}, {222, 235, 255, 255});
    } else {
        framebuffer.drawDesktop(clip, {32, 35, 42, 255}, {246, 248, 252, 255}, {206, 213, 224, 255});
    }
    drawDesktopIcons(framebuffer);
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }
        if (!rectsIntersect(windowDamageRect(animatedWindowFrame(window)), clip)) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    const Rect taskbar {0, static_cast<int32_t>(screen_height_) - kTaskbarHeight, static_cast<int32_t>(screen_width_), kTaskbarHeight};
    if (rectsIntersect(taskbar, clip)) {
        drawTaskbar(framebuffer);
    }
    if (context_menu_open_) {
        if (rectsIntersect(context_menu_frame_, clip)) {
            drawContextMenu(framebuffer);
        }
    }
    framebuffer.setClip(old_clip);
}

void Desktop::renderWithoutDraggedWindow(Framebuffer& framebuffer) {
    renderWithoutDraggedWindow(framebuffer, {0, 0, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_)});
}

void Desktop::renderWithoutDraggedWindow(Framebuffer& framebuffer, Rect clip) {
    const Rect old_clip = framebuffer.clip();
    framebuffer.setClip(clip);
    if (theme_ == AppTheme::Light) {
        framebuffer.drawDesktop(clip, Rgba {255, 255, 255, 255}, Rgba {23, 30, 42, 255}, Rgba {58, 68, 84, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawDesktop(clip, Rgba {20, 82, 154, 255}, Rgba {255, 255, 255, 255}, Rgba {222, 235, 255, 255});
    } else {
        framebuffer.drawDesktop(clip, Rgba {32, 35, 42, 255}, Rgba {246, 248, 252, 255}, Rgba {206, 213, 224, 255});
    }
    drawDesktopIcons(framebuffer);
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }
        if (dragging_ && drag_target_ == HitTarget::Titlebar && window_index == drag_index_) {
            continue;
        }
        if (!rectsIntersect(windowDamageRect(animatedWindowFrame(window)), clip)) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    const Rect taskbar {0, static_cast<int32_t>(screen_height_) - kTaskbarHeight, static_cast<int32_t>(screen_width_), kTaskbarHeight};
    if (rectsIntersect(taskbar, clip)) {
        drawTaskbar(framebuffer);
    }
    if (context_menu_open_) {
        if (rectsIntersect(context_menu_frame_, clip)) {
            drawContextMenu(framebuffer);
        }
    }
    framebuffer.setClip(old_clip);
}

void Desktop::renderDraggedWindow(Framebuffer& framebuffer) {
    if (!dragging_ || drag_target_ != HitTarget::Titlebar || drag_index_ >= window_count ||
        !windows_[drag_index_].visible || windows_[drag_index_].closing) {
        return;
    }
    drawWindowContent(framebuffer, windows_[drag_index_]);
}

void Desktop::renderSelection(Framebuffer& framebuffer) {
    if (snap_preview_visible_) {
        framebuffer.drawSelectionRect(snap_preview_frame_);
    }
    if (!selecting_) {
        return;
    }
    framebuffer.drawSelectionRect(selection_frame_);
}

void Desktop::renderCursor(Framebuffer& framebuffer) {
    framebuffer.drawCursor(cursor_x_, cursor_y_, cursorKind());
}

Rect Desktop::cursorDamageRect() const {
    return {cursor_x_ - 40, cursor_y_ - 40, 96, 96};
}

bool Desktop::consumeDragUnderlayRequest() {
    const bool requested = drag_underlay_requested_;
    drag_underlay_requested_ = false;
    return requested;
}

bool Desktop::consumeDragCommitRequest() {
    const bool requested = drag_commit_requested_;
    drag_commit_requested_ = false;
    return requested;
}

bool Desktop::consumeDragDamage(Rect& previous, Rect& current) {
    if (!drag_damage_pending_ || !dragging_ || drag_target_ != HitTarget::Titlebar || drag_index_ >= window_count) {
        return false;
    }
    previous = windowDamageRect(previous_drag_frame_);
    current = windowDamageRect(windows_[drag_index_].frame);
    if (previous_snap_preview_visible_) {
        previous = unionRects(previous, selectionDamageRect(previous_snap_preview_frame_));
    }
    if (snap_preview_visible_) {
        current = unionRects(current, selectionDamageRect(snap_preview_frame_));
    }
    drag_damage_pending_ = false;
    return true;
}

bool Desktop::consumeSelectionDamage(Rect& previous, Rect& current) {
    if (!selection_damage_pending_) {
        return false;
    }
    previous = selectionDamageRect(previous_selection_frame_);
    current = selectionDamageRect(selection_frame_);
    selection_damage_pending_ = false;
    return true;
}

bool Desktop::movingWindow() const {
    return dragging_ && drag_target_ == HitTarget::Titlebar;
}

bool Desktop::selectingRegion() const {
    return selecting_;
}

void Desktop::drawWindowContent(Framebuffer& framebuffer, const WindowModel& window) {
    WindowModel rendered_window = window;
    rendered_window.frame = animatedWindowFrame(window);
    if (window.opening || window.closing) {
        drawOpeningWindowPreview(framebuffer, rendered_window);
        return;
    }

    if (theme_ == AppTheme::Light) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {200, 208, 220, 255}, {250, 251, 253, 255}, {255, 255, 255, 255}, {32, 41, 56, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {84, 139, 214, 255}, {34, 92, 170, 255}, {5, 12, 24, 255}, {238, 246, 255, 255});
    } else {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {82, 88, 104, 255}, {44, 48, 58, 255}, {10, 12, 16, 255}, {236, 239, 244, 255});
    }

    if (rendered_window.kind == WindowKind::Terminal) {
        drawTerminal(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Files) {
        drawFiles(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Settings) {
        drawSettings(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::About) {
        drawAbout(framebuffer, rendered_window);

    } else if (rendered_window.kind == WindowKind::TaskManager) {
        drawTaskManager(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Minesweeper) {
        drawMinesweeper(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Paint) {
        drawPaint(framebuffer, rendered_window);
    }
}

void Desktop::drawOpeningWindowPreview(Framebuffer& framebuffer, const WindowModel& window) {
    const uint8_t alpha = animatedWindowAlpha(window);
    const Rgba border = theme_ == AppTheme::Light ? Rgba {185, 194, 208, 255} : Rgba {82, 88, 104, 255};
    const Rgba title = theme_ == AppTheme::Blue ? Rgba {34, 92, 170, 255} : Rgba {44, 48, 58, 255};
    const Rgba body = theme_ == AppTheme::Light ? Rgba {255, 255, 255, 255} : Rgba {16, 18, 24, 255};
    const uint8_t shadow_alpha = static_cast<uint8_t>(alpha / 5);

    framebuffer.blendRect({window.frame.x + 8, window.frame.y + 10, window.frame.width, window.frame.height}, {0, 0, 0, 255}, shadow_alpha);
    framebuffer.blendRect({window.frame.x + 1, window.frame.y + 1, window.frame.width - 2, window.frame.height - 2}, body, alpha);
    framebuffer.blendRect({window.frame.x + 1, window.frame.y + 1, window.frame.width - 2, 30}, title, alpha);
    blendRectBorder(framebuffer, window.frame, border, alpha);
}

void Desktop::drawFiles(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rgba content_bg = light ? Rgba {248, 249, 252, 255} : Rgba {18, 22, 30, 255};
    const Rgba sidebar_bg = light ? Rgba {237, 240, 245, 255} : Rgba {24, 29, 39, 255};
    const Rgba sidebar_border = light ? Rgba {218, 224, 232, 255} : Rgba {47, 55, 70, 255};
    const Rgba selected_bg = light ? Rgba {222, 234, 255, 255} : Rgba {38, 48, 66, 255};
    const Rgba text = light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255};
    const Rgba muted = light ? Rgba {70, 82, 100, 255} : Rgba {155, 166, 186, 255};
    const Rgba item_text = light ? Rgba {55, 65, 80, 255} : Rgba {184, 194, 210, 255};
    const Rgba field_bg = light ? Rgba {255, 255, 255, 255} : Rgba {28, 34, 45, 255};
    const Rgba field_border = light ? Rgba {218, 224, 232, 255} : Rgba {58, 68, 86, 255};
    const Rgba search_bg = light ? Rgba {242, 244, 248, 255} : Rgba {20, 25, 34, 255};
    const Rgba header_bg = light ? Rgba {232, 240, 255, 255} : Rgba {36, 47, 66, 255};
    const Rgba row_even = light ? Rgba {255, 255, 255, 255} : Rgba {24, 29, 39, 255};
    const Rgba row_odd = light ? Rgba {247, 249, 252, 255} : Rgba {28, 34, 45, 255};
    const Rgba row_border = light ? Rgba {232, 236, 243, 255} : Rgba {43, 51, 66, 255};
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    framebuffer.fillRect(content, content_bg);

    const int32_t sidebar_width = content.width < 360 ? 96 : 132;
    const Rect sidebar {content.x, content.y, sidebar_width, content.height};
    framebuffer.fillRect(sidebar, sidebar_bg);
    framebuffer.fillRect({sidebar.x + sidebar.width - 1, sidebar.y, 1, sidebar.height}, sidebar_border);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 18, "Places", muted);
    const int32_t active_sidebar_y = file_browser_location_ == 3 ? 42 :
                                     file_browser_location_ == 2 ? 66 :
                                     file_browser_location_ == 1 ? 90 :
                                     file_browser_location_ == 4 || file_browser_location_ == 5 || file_browser_location_ == 6 ? 114 :
                                     file_browser_location_ == 7 || file_browser_location_ == 8 || file_browser_location_ == 9 ? 138 : 42;
    framebuffer.fillRect({sidebar.x + 8, sidebar.y + active_sidebar_y, sidebar.width - 16, 24}, selected_bg);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 48, "Home", text);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 72, "System", item_text);
    if (content.height > 118) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 96, "Devices", item_text);
    }
    if (content.height > 142) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 120, "ISO Image", item_text);
    }
    if (content.height > 166) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 144, "FAT32 Disk", item_text);
    }

    const int32_t main_x = content.x + sidebar.width + 12;
    const int32_t main_w = content.width - sidebar.width - 24;
    if (main_w < 120 || content.height < 90) {
        return;
    }

    const char* path = file_browser_location_ == 1 ? "/dev" :
                       file_browser_location_ == 2 ? "/proc" :
                       file_browser_location_ == 3 ? "/home" :
                       file_browser_location_ == 4 ? "/iso" :
                       file_browser_location_ == 5 ? "/iso/boot" :
                       file_browser_location_ == 6 ? "/iso/boot/grub" :
                       file_browser_location_ == 7 ? "/disk" :
                       file_browser_location_ == 8 ? "/disk/scripts" :
                       file_browser_location_ == 9 ? "/disk/docs" : "/";

    const Rect back_button {main_x, content.y + 12, 26, 26};
    framebuffer.fillRect(back_button, sidebar_bg);
    framebuffer.drawRect(back_button, field_border);
    font.drawText(framebuffer, back_button.x + 8, back_button.y + 5, "<", file_browser_location_ != 0 ? text : muted);

    const int32_t path_box_x = main_x + 32;
    const int32_t path_box_w = main_w - 32;
    framebuffer.fillRect({path_box_x, content.y + 12, path_box_w, 26}, field_bg);
    framebuffer.drawRect({path_box_x, content.y + 12, path_box_w, 26}, field_border);
    font.drawText(framebuffer, path_box_x + 10, content.y + 18, path, text);

    if (main_w > 260) {
        const Rect search {main_x + main_w - 116, content.y + 16, 104, 18};
        framebuffer.fillRect(search, search_bg);
        framebuffer.drawRect(search, field_border);
        font.drawText(framebuffer, search.x + 8, search.y + 3, "Search", muted);
    }

    int32_t y = content.y + 56;
    framebuffer.fillRect({main_x, y, main_w, 22}, header_bg);
    font.drawText(framebuffer, main_x + 10, y + 4, "Name", muted);
    if (main_w > 230) {
        font.drawText(framebuffer, main_x + main_w - 78, y + 4, "Type", muted);
    }
    y += 24;

    const char* root_names[9] = {"dev", "disk", "etc", "home", "iso", "proc", "motd", "meminfo", "processes"};
    const char* root_types[9] = {"Folder", "Folder", "Folder", "Folder", "Folder", "Folder", "Text", "Proc", "Proc"};
    const char* dev_names[3] = {"console", "display0", "input"};
    const char* dev_types[3] = {"Device", "Device", "Folder"};
    const char* proc_names[5] = {"acpi", "devices", "meminfo", "processes", "version"};
    const char* proc_types[5] = {"Proc", "Proc", "Proc", "Proc", "Proc"};
    const char* home_names[2] = {"local", "guest"};
    const char* home_types[2] = {"Folder", "Folder"};
    const char* iso_names[1] = {"boot"};
    const char* iso_types[1] = {"Folder"};
    const char* iso_boot_names[2] = {"grub", "sagami-os.elf"};
    const char* iso_boot_types[2] = {"Folder", "Text"};
    const char* iso_boot_grub_names[1] = {"grub.cfg"};
    const char* iso_boot_grub_types[1] = {"Text"};
    const char* disk_names[3] = {"hello.txt", "scripts", "docs"};
    const char* disk_types[3] = {"Text", "Folder", "Folder"};
    const char* disk_scripts_names[1] = {"welcome.sh"};
    const char* disk_scripts_types[1] = {"Text"};
    const char* disk_docs_names[1] = {"readme.md"};
    const char* disk_docs_types[1] = {"Text"};

    const char** names = root_names;
    const char** types = root_types;
    uint32_t count = 9;
    if (file_browser_location_ == 1) {
        names = dev_names;
        types = dev_types;
        count = 3;
    } else if (file_browser_location_ == 2) {
        names = proc_names;
        types = proc_types;
        count = 5;
    } else if (file_browser_location_ == 3) {
        names = home_names;
        types = home_types;
        count = 2;
    } else if (file_browser_location_ == 4) {
        names = iso_names;
        types = iso_types;
        count = 1;
    } else if (file_browser_location_ == 5) {
        names = iso_boot_names;
        types = iso_boot_types;
        count = 2;
    } else if (file_browser_location_ == 6) {
        names = iso_boot_grub_names;
        types = iso_boot_grub_types;
        count = 1;
    } else if (file_browser_location_ == 7) {
        names = disk_names;
        types = disk_types;
        count = 3;
    } else if (file_browser_location_ == 8) {
        names = disk_scripts_names;
        types = disk_scripts_types;
        count = 1;
    } else if (file_browser_location_ == 9) {
        names = disk_docs_names;
        types = disk_docs_types;
        count = 1;
    }

    for (uint32_t i = 0; i < count; ++i) {
        if (y + 24 > content.y + content.height - 8) {
            break;
        }
        const Rgba row_bg = (i % 2 == 0) ? row_even : row_odd;
        framebuffer.fillRect({main_x, y, main_w, 24}, row_bg);
        framebuffer.fillRect({main_x, y + 23, main_w, 1}, row_border);

        const bool folder = types[i][0] == 'F';
        const Rgba icon = folder ? Rgba {246, 190, 70, 255} : Rgba {105, 140, 210, 255};
        framebuffer.fillRect({main_x + 10, y + 6, 14, 12}, icon);
        if (folder) {
            framebuffer.fillRect({main_x + 12, y + 4, 8, 4}, {255, 210, 95, 255});
        }
        font.drawText(framebuffer, main_x + 34, y + 5, names[i], text);
        if (main_w > 230) {
            font.drawText(framebuffer, main_x + main_w - 78, y + 5, types[i], muted);
        }
        y += 24;
    }

    if (content.height > 250 && y + 54 < content.y + content.height) {
        const Rect details {main_x, content.y + content.height - 58, main_w, 46};
        framebuffer.fillRect(details, light ? Rgba {244, 247, 252, 255} : Rgba {22, 27, 36, 255});
        framebuffer.drawRect(details, row_border);
        font.drawText(framebuffer, details.x + 10, details.y + 8, "Details", muted);
        const char* description = file_browser_location_ == 1 ? "Device nodes exposed by the kernel VFS." :
                                  file_browser_location_ == 2 ? "Live kernel information files." :
                                  file_browser_location_ == 3 ? "Local user home directories." :
                                  file_browser_location_ == 4 ? "ISO 9660 boot media filesystem contents." :
                                  file_browser_location_ == 5 ? "Bootloader executable and configuration directories." :
                                  file_browser_location_ == 6 ? "GRUB bootloader configuration files." :
                                  file_browser_location_ == 7 ? "FAT32 partition direct from IDE master drive." :
                                  file_browser_location_ == 8 ? "Shell scripts directory." :
                                  file_browser_location_ == 9 ? "System documents directory." :
                                  "Root of the Sagami virtual filesystem.";
        font.drawText(framebuffer, details.x + 10, details.y + 26, description, text);
    }
}

void Desktop::drawSettings(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const Rgba content_bg = light ? Rgba {246, 248, 252, 255} : Rgba {17, 21, 29, 255};
    const Rgba sidebar_bg = light ? Rgba {255, 255, 255, 255} : Rgba {23, 28, 38, 255};
    const Rgba sidebar_border = light ? Rgba {226, 231, 239, 255} : Rgba {48, 57, 73, 255};
    const Rgba nav_bg = light ? Rgba {232, 240, 255, 255} : Rgba {37, 49, 68, 255};
    const Rgba nav_border = light ? Rgba {196, 214, 245, 255} : Rgba {72, 93, 126, 255};
    const Rgba text = light ? Rgba {26, 34, 48, 255} : Rgba {232, 238, 248, 255};
    const Rgba muted = light ? Rgba {95, 106, 124, 255} : Rgba {154, 166, 188, 255};
    const Rgba nav_text = light ? Rgba {24, 88, 170, 255} : Rgba {174, 207, 255, 255};
    const Rgba card = light ? Rgba {255, 255, 255, 255} : Rgba {25, 31, 42, 255};
    const Rgba control_bg = light ? Rgba {246, 248, 252, 255} : Rgba {33, 40, 54, 255};
    const Rgba off_bg = light ? Rgba {215, 222, 232, 255} : Rgba {47, 55, 70, 255};
    const Rgba border = light ? Rgba {219, 225, 235, 255} : Rgba {58, 69, 88, 255};
    const Rgba accent = theme_ == AppTheme::Blue ? Rgba {24, 106, 202, 255} :
                        theme_ == AppTheme::Graphite ? Rgba {103, 116, 140, 255} :
                        Rgba {34, 126, 230, 255};
    framebuffer.fillRect(content, content_bg);

    const Rect sidebar {content.x, content.y, kSettingsSidebarWidth, content.height};
    framebuffer.fillRect(sidebar, sidebar_bg);
    framebuffer.fillRect({sidebar.x + sidebar.width - 1, sidebar.y, 1, sidebar.height}, sidebar_border);
    font.drawText(framebuffer, sidebar.x + 16, sidebar.y + 18, "Sagami", text);
    framebuffer.fillRect({sidebar.x + 10, sidebar.y + 54, sidebar.width - 20, 28}, nav_bg);
    framebuffer.drawRect({sidebar.x + 10, sidebar.y + 54, sidebar.width - 20, 28}, nav_border);
    font.drawText(framebuffer, sidebar.x + 22, sidebar.y + 62, "General", nav_text);
    font.drawText(framebuffer, sidebar.x + 22, sidebar.y + 98, "Display", muted);
    font.drawText(framebuffer, sidebar.x + 22, sidebar.y + 124, "Input", muted);

    const int32_t main_x = content.x + kSettingsSidebarWidth + 22;
    const int32_t main_w = content.width - kSettingsSidebarWidth - 44;
    if (main_w < 260 || content.height < 220) {
        return;
    }

    int32_t y = content.y + 18;
    font.drawText(framebuffer, main_x, y, "General", text);
    if (main_w > 340) {
        font.drawText(framebuffer, main_x + main_w - 128, y, "Saved instantly", muted);
    }
    y += 26;

    const Rect appearance_group {main_x, y, main_w, 86};
    framebuffer.fillRect(appearance_group, card);
    framebuffer.drawRect(appearance_group, border);
    font.drawText(framebuffer, appearance_group.x + 14, appearance_group.y + 12, "Appearance", text);
    framebuffer.fillRect({appearance_group.x + 14, appearance_group.y + 34, appearance_group.width - 28, 1}, border);
    font.drawText(framebuffer, appearance_group.x + 14, appearance_group.y + 52, "Theme", text);

    const char* theme_labels[3] = {"Light", "Blue", "Dark"};
    const char* compact_theme_labels[3] = {"L", "B", "D"};
    const int32_t option_start_x = appearance_group.x + 104;
    const int32_t option_gap = 8;
    const int32_t option_width = (appearance_group.width - 120 - option_gap * 2) / 3;
    for (uint32_t i = 0; i < 3; ++i) {
        const Rect option {option_start_x + static_cast<int32_t>(i) * (option_width + option_gap), appearance_group.y + 44, option_width, 26};
        const bool selected = static_cast<uint8_t>(theme_) == i;
        framebuffer.fillRect(option, selected ? accent : control_bg);
        framebuffer.drawRect(option, selected ? accent : border);
        font.drawText(framebuffer, option.x + 6, option.y + 8, option_width > 60 ? theme_labels[i] : compact_theme_labels[i], selected ? Rgba {255, 255, 255, 255} : text);
    }

    y += 102;
    const Rect system_group {main_x, y, main_w, 178};
    framebuffer.fillRect(system_group, card);
    framebuffer.drawRect(system_group, border);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 12, "System", text);
    framebuffer.fillRect({system_group.x + 14, system_group.y + 34, system_group.width - 28, 1}, border);

    const Rect terminal_row {system_group.x + 14, system_group.y + 42, system_group.width - 28, 30};
    font.drawText(framebuffer, terminal_row.x, terminal_row.y + 1, "Terminal history", text);
    font.drawText(framebuffer, terminal_row.x, terminal_row.y + 17, terminal_history_enabled_ ? "Scrollback enabled" : "Follows caret", muted);

    Rect toggle {terminal_row.x + terminal_row.width - 52, terminal_row.y + 3, 48, 24};
    framebuffer.fillRect(toggle, terminal_history_enabled_ ? accent : off_bg);
    framebuffer.drawRect(toggle, terminal_history_enabled_ ? accent : border);
    framebuffer.fillRect({toggle.x + (terminal_history_enabled_ ? 27 : 3), toggle.y + 3, 18, 18}, {255, 255, 255, 255});

    framebuffer.fillRect({system_group.x + 14, system_group.y + 78, system_group.width - 28, 1}, border);
    char resolution_text[24];
    formatResolution(resolution_text, screen_width_, screen_height_);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 88, "Resolution", text);
    font.drawText(framebuffer, system_group.x + system_group.width - 150, system_group.y + 88, resolution_text, muted);
    const int32_t preset_y = system_group.y + 106;
    const int32_t preset_gap = 6;
    const int32_t preset_width = (system_group.width - 28 - preset_gap * 3) / 4;
    for (uint32_t i = 0; i < sizeof(kDisplayPresets) / sizeof(kDisplayPresets[0]); ++i) {
        const Rect preset {
            system_group.x + 14 + static_cast<int32_t>(i) * (preset_width + preset_gap),
            preset_y,
            preset_width,
            24,
        };
        const bool selected = screen_width_ == kDisplayPresets[i].width && screen_height_ == kDisplayPresets[i].height;
        framebuffer.fillRect(preset, selected ? accent : control_bg);
        framebuffer.drawRect(preset, selected ? accent : border);
        const char* preset_label = stringWidth(kDisplayPresets[i].label) + 10 <= preset_width ? kDisplayPresets[i].label : kDisplayPresets[i].compact_label;
        font.drawText(framebuffer, preset.x + 5, preset.y + 6, preset_label, selected ? Rgba {255, 255, 255, 255} : text);
    }
    framebuffer.fillRect({system_group.x + 14, system_group.y + 136, system_group.width - 28, 1}, border);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 144, "Video", text);
    const int32_t value_x = system_group.x + system_group.width - 150;
    font.drawText(framebuffer, value_x, system_group.y + 144, compactVideoBackendName(), muted);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 160, "Mode set", text);
    font.drawText(framebuffer, value_x, system_group.y + 160, compactModeStatus(), muted);
}

void Desktop::drawAbout(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t logo_x = window.frame.x + 28;
    const int32_t logo_y = window.frame.y + 54;
    const Rgba blue {40, 150, 255, 255};

    font.drawText(framebuffer, logo_x + 20, logo_y, "  _____", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height, " / ___/", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 2, " \\__ \\", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 3, "___/ /", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 4, "/____/", blue);

    const int32_t x = window.frame.x + 170;
    int32_t y = window.frame.y + 54;
    font.drawText(framebuffer, x, y, "Sagami OS 0.1", {245, 245, 245, 255});
    y += BitmapFont::line_height * 2;
    font.drawText(framebuffer, x, y, "Kernel : Sagami-Kernel 0.1", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Shell  : Sagami Shell 0.1", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "WM     : Sagami Desktop", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Arch   : i386", {225, 225, 225, 255});
    y += BitmapFont::line_height * 2;
    font.drawText(framebuffer, window.frame.x + 28, y + 6, "A tiny graphical operating system suite.", {210, 210, 210, 255});
}

void Desktop::drawTaskManager(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    auto formatDec = [](char* dest, uint32_t val) {
        if (val == 0) {
            dest[0] = '0';
            dest[1] = '\0';
            return;
        }
        char tmp[12];
        int i = 0;
        while (val > 0) {
            tmp[i++] = '0' + (val % 10);
            val /= 10;
        }
        int j = 0;
        while (i > 0) {
            dest[j++] = tmp[--i];
        }
        dest[j] = '\0';
    };

    auto formatMemorySize = [&](char* dest, uint32_t kib) {
        if (kib >= 1024) {
            uint32_t mib = kib / 1024;
            uint32_t dec = (kib % 1024) * 10 / 1024;
            formatDec(dest, mib);
            uint32_t len = 0;
            while (dest[len] != '\0') len++;
            dest[len++] = '.';
            dest[len++] = '0' + dec;
            dest[len++] = 'M';
            dest[len++] = 'i';
            dest[len++] = 'B';
            dest[len++] = '\0';
        } else {
            formatDec(dest, kib);
            uint32_t len = 0;
            while (dest[len] != '\0') len++;
            dest[len++] = 'K';
            dest[len++] = 'i';
            dest[len++] = 'B';
            dest[len++] = '\0';
        }
    };

    auto formatUptime = [&](char* dest, uint32_t secs) {
        uint32_t hrs = secs / 3600;
        uint32_t mins = (secs % 3600) / 60;
        uint32_t s = secs % 60;
        
        uint32_t idx = 0;
        auto writeNum = [&](uint32_t val) {
            char tmp[16];
            formatDec(tmp, val);
            uint32_t ti = 0;
            while (tmp[ti] != '\0') {
                dest[idx++] = tmp[ti++];
            }
        };
        
        if (hrs > 0) {
            writeNum(hrs);
            dest[idx++] = 'h';
            dest[idx++] = ' ';
        }
        if (mins > 0 || hrs > 0) {
            writeNum(mins);
            dest[idx++] = 'm';
            dest[idx++] = ' ';
        }
        writeNum(s);
        dest[idx++] = 's';
        dest[idx++] = '\0';
    };

    uint32_t total = physicalMemoryTotalFrames() * 4;
    uint32_t used = physicalMemoryUsedFrames() * 4;
    uint32_t now = timerTicks();
    if (!g_suite.initialized || now - g_suite.monitor.last_tick >= 120) {
        g_suite.monitor.last_tick = now;
        for (int i = 0; i < MonitorState::history_len - 1; ++i) {
            g_suite.monitor.history[i] = g_suite.monitor.history[i + 1];
        }
        uint8_t pct = total > 0 ? static_cast<uint8_t>((used * 100) / total) : 0;
        g_suite.monitor.history[MonitorState::history_len - 1] = pct;
        g_suite.initialized = true;
    }

    int32_t start_y = window.frame.y + 46;
    char buf[48];
    formatMemorySize(buf, used);
    font.drawText(framebuffer, window.frame.x + 24, start_y, "Used Mem : ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y, buf, {100, 255, 120, 255});

    formatMemorySize(buf, total);
    font.drawText(framebuffer, window.frame.x + 24, start_y + 18, "Total Mem: ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 18, buf, {120, 180, 255, 255});

    uint32_t uptime = now / 120;
    char upt_buf[32];
    formatUptime(upt_buf, uptime);
    font.drawText(framebuffer, window.frame.x + 24, start_y + 36, "Uptime   : ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 36, upt_buf, {255, 220, 100, 255});

    const int32_t graph_x = window.frame.x + 240;
    const int32_t graph_y = window.frame.y + 46;
    const int32_t graph_w = 150;
    const int32_t graph_h = 100;
    framebuffer.fillRect({graph_x, graph_y, graph_w, graph_h}, {12, 14, 20, 255});
    framebuffer.drawRect({graph_x, graph_y, graph_w, graph_h}, {58, 64, 76, 255});
    font.drawText(framebuffer, graph_x + 6, graph_y + 6, "Live RAM Usage %", {180, 190, 200, 255});

    for (int j = 1; j < 4; ++j) {
        int32_t gy = graph_y + (j * graph_h) / 4;
        framebuffer.fillRect({graph_x + 1, gy, graph_w - 2, 1}, {34, 38, 48, 255});
    }

    int32_t bar_w = graph_w / MonitorState::history_len;
    for (int i = 0; i < MonitorState::history_len; ++i) {
        uint8_t val = g_suite.monitor.history[i];
        int32_t bar_h = (val * (graph_h - 4)) / 100;
        int32_t bx = graph_x + i * bar_w + 1;
        int32_t by = graph_y + graph_h - bar_h - 1;
        framebuffer.fillRect({bx, by, bar_w - 1, bar_h}, {50, 180, 255, 255});
    }
}

void Desktop::drawPaint(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    framebuffer.drawRect({grid_x - 1, grid_y - 1, 32 * grid_size + 2, 16 * grid_size + 2}, {58, 64, 76, 255});
    
    const Rgba palette_colors[5] = {
        Rgba {20, 24, 32, 255},
        Rgba {40, 150, 255, 255},
        Rgba {100, 255, 120, 255},
        Rgba {255, 100, 100, 255},
        Rgba {255, 220, 100, 255}
    };
    
    for (int y0 = 0; y0 < 16; ++y0) {
        for (int x0 = 0; x0 < 32; ++x0) {
            uint8_t color_idx = g_suite.paint.canvas[y0 * PaintState::width + x0];
            if (color_idx > 4) color_idx = 0;
            framebuffer.fillRect({grid_x + x0 * grid_size, grid_y + y0 * grid_size, grid_size, grid_size}, palette_colors[color_idx]);
        }
    }
    
    const int32_t pal_x = window.frame.x + 224;
    const int32_t pal_y = window.frame.y + 46;
    font.drawText(framebuffer, pal_x, pal_y - 12, "Palette", {200, 210, 220, 255});
    
    const char* col_names[5] = {"Eraser", "Blue", "Green", "Red", "Yellow"};
    for (int i = 0; i < 5; ++i) {
        Rect col_rect {pal_x, pal_y + i * 19, 14, 14};
        bool selected = g_suite.paint.selected_color == i;
        framebuffer.fillRect(col_rect, palette_colors[i]);
        framebuffer.drawRect(col_rect, selected ? Rgba {255, 255, 255, 255} : Rgba {80, 80, 80, 255});
        if (selected) {
            framebuffer.drawRect({col_rect.x - 1, col_rect.y - 1, col_rect.width + 2, col_rect.height + 2}, {255, 255, 255, 255});
        }
        font.drawText(framebuffer, col_rect.x + 20, col_rect.y + 2, col_names[i], selected ? Rgba {255, 255, 255, 255} : Rgba {160, 170, 180, 255});
    }
    
    Rect clear_rect {pal_x, pal_y + 5 * 19 + 6, 68, 20};
    framebuffer.fillRect(clear_rect, {48, 54, 68, 255});
    framebuffer.drawRect(clear_rect, {84, 100, 120, 255});
    font.drawText(framebuffer, clear_rect.x + (68 - stringWidth("Clear")) / 2, clear_rect.y + 4, "Clear", {240, 245, 250, 255});
}

void Desktop::drawMinesweeper(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t grid_x = window.frame.x + 15;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t cell_size = 18;
    
    framebuffer.drawRect({grid_x - 1, grid_y - 1, 8 * cell_size + 2, 8 * cell_size + 2}, {58, 64, 76, 255});
    
    const Rgba cell_unrevealed {50, 56, 70, 255};
    const Rgba cell_revealed {30, 34, 42, 255};
    const Rgba number_colors[9] = {
        Rgba {0, 0, 0, 0},
        Rgba {80, 160, 255, 255},
        Rgba {100, 255, 120, 255},
        Rgba {255, 100, 100, 255},
        Rgba {120, 80, 255, 255},
        Rgba {255, 140, 50, 255},
        Rgba {0, 255, 255, 255},
        Rgba {255, 255, 255, 255},
        Rgba {150, 150, 150, 255}
    };
    
    for (int y0 = 0; y0 < 8; ++y0) {
        for (int x0 = 0; x0 < 8; ++x0) {
            int cell_idx = y0 * 8 + x0;
            uint8_t cell = g_suite.mines.grid[cell_idx];
            
            bool rev = (cell & 2) != 0;
            bool flag = (cell & 4) != 0;
            bool mine = (cell & 1) != 0;
            int adj = (cell >> 3) & 0x0F;
            
            Rect cell_rect {grid_x + x0 * cell_size, grid_y + y0 * cell_size, cell_size, cell_size};
            
            bool hovered = cursor_x_ >= cell_rect.x && cursor_x_ < cell_rect.x + cell_size &&
                           cursor_y_ >= cell_rect.y && cursor_y_ < cell_rect.y + cell_size;
            
            framebuffer.fillRect(cell_rect, rev ? cell_revealed : (hovered ? Rgba {70, 78, 96, 255} : cell_unrevealed));
            framebuffer.drawRect(cell_rect, {40, 44, 52, 255});
            
            if (rev) {
                if (mine) {
                    framebuffer.fillRect(cell_rect, {255, 60, 60, 255});
                    font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, "*", {255, 255, 255, 255});
                } else if (adj > 0) {
                    char num_str[2] = {static_cast<char>('0' + adj), '\0'};
                    font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, num_str, number_colors[adj]);
                }
            } else if (flag) {
                font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, "F", {255, 210, 100, 255});
            }
        }
    }
    
    const int32_t panel_x = window.frame.x + 180;
    const int32_t panel_y = window.frame.y + 46;
    
    Rect reset_rect {panel_x, panel_y, 64, 26};
    framebuffer.fillRect(reset_rect, {48, 54, 68, 255});
    framebuffer.drawRect(reset_rect, {84, 100, 120, 255});
    
    const char* face = " :-) ";
    if (g_suite.mines.game_over) face = " :-( ";
    else if (g_suite.mines.won) face = " B-) ";
    font.drawText(framebuffer, reset_rect.x + 14, reset_rect.y + 7, face, {255, 220, 100, 255});
    
    font.drawText(framebuffer, panel_x, panel_y + 40, "Controls:", {200, 210, 220, 255});
    font.drawText(framebuffer, panel_x, panel_y + 58, "L-Click: Reveal", {170, 180, 190, 255});
    font.drawText(framebuffer, panel_x, panel_y + 76, "R-Click: Flag", {170, 180, 190, 255});
    
    if (g_suite.mines.game_over) {
        font.drawText(framebuffer, panel_x, panel_y + 100, "GAME OVER", {255, 100, 100, 255});
    } else if (g_suite.mines.won) {
        font.drawText(framebuffer, panel_x, panel_y + 100, "YOU WIN!", {100, 255, 120, 255});
    }
}



void Desktop::drawDesktopIcons(Framebuffer& framebuffer) {
    BitmapFont font;
    const Rgba text_color = (theme_ == AppTheme::Light) ? Rgba {30, 38, 52, 255} : Rgba {245, 245, 245, 255};

    // 1. Monitor Icon
    const int32_t ix1 = 40 + (80 - 32) / 2;
    const int32_t iy1 = 60 + 5;
    bool hover1 = containsPoint({40, 60, 80, 70}, cursor_x_, cursor_y_);
    if (hover1) {
        framebuffer.blendRect({40, 60, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 60, 80, 70}, {255, 255, 255, 50});
    }
    // Monitor Frame
    framebuffer.fillRect({ix1, iy1, 32, 22}, {15, 20, 28, 255});
    framebuffer.drawRect({ix1, iy1, 32, 22}, {100, 120, 160, 255});
    // Stand
    framebuffer.fillRect({ix1 + 14, iy1 + 22, 4, 4}, {100, 120, 160, 255});
    framebuffer.fillRect({ix1 + 8, iy1 + 26, 16, 2}, {100, 120, 160, 255});
    // Screen Wave (ECG/CPU wave)
    framebuffer.fillRect({ix1 + 3, iy1 + 10, 6, 1}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 9, iy1 + 4, 1, 12}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 10, iy1 + 16, 1, 4}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 10, iy1 + 4, 3, 1}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 13, iy1 + 4, 1, 10}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 14, iy1 + 14, 14, 1}, {80, 255, 120, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Monitor")) / 2, 60 + 52, "Monitor", text_color);

    // 2. Paint Icon
    const int32_t ix2 = 40 + (80 - 32) / 2;
    const int32_t iy2 = 160 + 5;
    bool hover2 = containsPoint({40, 160, 80, 70}, cursor_x_, cursor_y_);
    if (hover2) {
        framebuffer.blendRect({40, 160, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 160, 80, 70}, {255, 255, 255, 50});
    }
    // Wood palette shape
    framebuffer.fillRect({ix2 + 4, iy2 + 6, 24, 18}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 8, iy2 + 3, 16, 3}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 8, iy2 + 24, 16, 3}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 1, iy2 + 9, 3, 12}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 28, iy2 + 9, 3, 12}, {180, 130, 70, 255});
    // Thumb hole
    framebuffer.fillRect({ix2 + 6, iy2 + 12, 4, 4}, {32, 35, 42, 255});
    // Color blobs
    framebuffer.fillRect({ix2 + 12, iy2 + 7, 4, 4}, {255, 80, 80, 255}); // Red
    framebuffer.fillRect({ix2 + 20, iy2 + 9, 4, 4}, {80, 220, 100, 255}); // Green
    framebuffer.fillRect({ix2 + 20, iy2 + 16, 4, 4}, {255, 210, 80, 255}); // Yellow
    framebuffer.fillRect({ix2 + 12, iy2 + 18, 4, 4}, {80, 150, 255, 255}); // Blue
    // Diagonal brush
    for (int d = 0; d < 12; ++d) {
        framebuffer.fillRect({ix2 + 6 + d, iy2 + 22 - d, 2, 2}, {220, 220, 220, 255});
    }
    framebuffer.fillRect({ix2 + 18, iy2 + 10, 3, 3}, {100, 70, 40, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Paint")) / 2, 160 + 52, "Paint", text_color);

    // 3. Minesweeper Icon
    const int32_t ix3 = 40 + (80 - 32) / 2;
    const int32_t iy3 = 260 + 5;
    bool hover3 = containsPoint({40, 260, 80, 70}, cursor_x_, cursor_y_);
    if (hover3) {
        framebuffer.blendRect({40, 260, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 260, 80, 70}, {255, 255, 255, 50});
    }
    // Spikes
    framebuffer.fillRect({ix3 + 15, iy3 + 2, 2, 28}, {90, 95, 105, 255});
    framebuffer.fillRect({ix3 + 2, iy3 + 15, 28, 2}, {90, 95, 105, 255});
    for (int d = 0; d < 8; ++d) {
        framebuffer.fillRect({ix3 + 6 + d, iy3 + 6 + d, 2, 2}, {90, 95, 105, 255});
        framebuffer.fillRect({ix3 + 24 - d, iy3 + 6 + d, 2, 2}, {90, 95, 105, 255});
    }
    // Mine Body
    framebuffer.fillRect({ix3 + 8, iy3 + 8, 16, 16}, {50, 55, 65, 255});
    framebuffer.fillRect({ix3 + 10, iy3 + 6, 12, 20}, {50, 55, 65, 255});
    framebuffer.fillRect({ix3 + 6, iy3 + 10, 20, 12}, {50, 55, 65, 255});
    // Highlight
    framebuffer.fillRect({ix3 + 10, iy3 + 10, 4, 4}, {120, 125, 135, 255});
    // Blinker
    framebuffer.fillRect({ix3 + 15, iy3 + 15, 2, 2}, {255, 60, 60, 255});
    // Fuse
    framebuffer.fillRect({ix3 + 20, iy3 + 4, 3, 3}, {140, 110, 70, 255});
    framebuffer.fillRect({ix3 + 23, iy3 + 1, 2, 2}, {255, 220, 80, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Mines")) / 2, 260 + 52, "Mines", text_color);


}

void Desktop::drawTaskbar(Framebuffer& framebuffer) {
    BitmapFont font;
    const int32_t y = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    const bool light = theme_ == AppTheme::Light;

    // Enhanced taskbar background with gradient-like appearance
    const Rgba bar_start = light ? Rgba {240, 242, 248, 250} : Rgba {30, 32, 38, 250};
    const Rgba bar_end = light ? Rgba {220, 225, 235, 250} : Rgba {20, 22, 28, 250};
    const Rgba border = light ? Rgba {200, 205, 215, 255} : Rgba {60, 65, 75, 255};

    // Draw taskbar background
    framebuffer.blendRect({0, y, static_cast<int32_t>(screen_width_), kTaskbarHeight}, bar_start, 250);
    framebuffer.fillRect({0, y, static_cast<int32_t>(screen_width_), 1}, border);

    // Draw "Sagami" logo/text on left
    font.drawText(framebuffer, 12, y + 10, "Sagami", light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255});

    int32_t x = 80;
    for (uint32_t i = 0; i < window_count; ++i) {
        const WindowModel& window = windows_[i];
        if ((!window.visible && !window.minimized) || window.closing) {
            continue;
        }

        // Enhanced taskbar button with better proportions and hover-like effects
        const int32_t button_width = 100;
        const int32_t button_height = 28;
        const int32_t button_spacing = 8;
        const Rect rect {x, y + (kTaskbarHeight - button_height) / 2, button_width, button_height};

        // Button background
        Rgba button_bg = window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {36, 101, 190, 255} : Rgba {72, 88, 116, 255}) : // Active
            (theme_ == AppTheme::Light ? Rgba {248, 250, 253, 200} : Rgba {43, 48, 58, 200}); // Inactive

        // Button border
        const Rgba button_border = window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {36, 101, 190, 255} : Rgba {72, 88, 116, 255}) :
            (theme_ == AppTheme::Light ? Rgba {200, 205, 215, 100} : Rgba {60, 65, 75, 100});

        framebuffer.fillRect(rect, button_bg);
        framebuffer.drawRect(rect, button_border);

        // Window icon placeholder (small colored square)
        const int32_t icon_size = 16;
        const Rect icon_rect {rect.x + 8, rect.y + (button_height - icon_size) / 2, icon_size, icon_size};
        framebuffer.fillRect(icon_rect, window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {255, 255, 255, 255} : Rgba {200, 220, 255, 255}) :
            (theme_ == AppTheme::Light ? Rgba {100, 120, 150, 180} : Rgba {180, 190, 210, 180}));

        // Window title text
        const int32_t text_x = icon_rect.x + icon_size + 6;
        const int32_t max_text_width = rect.width - icon_size - 16; // Leave room for icon and padding
        const int32_t text_width = stringWidth(window.title) * BitmapFont::advance;
        const char* display_title = window.title;

        // Truncate title if too long
        if (text_width > max_text_width) {
            // Simple truncation - in a real implementation we'd add "..."
            // For now, we'll just limit drawing
        }

        font.drawText(framebuffer, text_x, rect.y + 8, display_title,
            window.focused ? Rgba {255, 255, 255, 255} :
            (theme_ == AppTheme::Light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255}));

        // Minimized indicator (small dot)
        if (window.minimized) {
            const int32_t dot_size = 4;
            const Rect dot_rect {rect.x + rect.width - dot_size - 4, rect.y + rect.height - dot_size - 4, dot_size, dot_size};
            framebuffer.fillRect(dot_rect, window.focused ?
                (theme_ == AppTheme::Blue ? Rgba {255, 255, 255, 255} : Rgba {200, 220, 255, 255}) :
                (theme_ == AppTheme::Light ? Rgba {100, 120, 150, 180} : Rgba {180, 190, 210, 180}));
        }

        x += button_width + button_spacing;
        if (x + button_width > static_cast<int32_t>(screen_width_) - 12) {
            break;
        }
    }

    // System tray area on right (placeholder for clock, etc.)
    const int32_t tray_width = 100;
    const Rect tray_rect {static_cast<int32_t>(screen_width_) - tray_width - 8, y + 4, tray_width, kTaskbarHeight - 8};
    framebuffer.fillRect(tray_rect, light ? Rgba {240, 242, 248, 100} : Rgba {35, 40, 50, 100});
    framebuffer.drawRect(tray_rect, light ? Rgba {200, 205, 215, 150} : Rgba {50, 55, 65, 150});

    // Clock placeholder
    font.drawText(framebuffer, tray_rect.x + 8, tray_rect.y + 6, "12:00",
        light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255});
}

void Desktop::drawContextMenu(Framebuffer& framebuffer) {
    BitmapFont font;
    framebuffer.fillRect({context_menu_frame_.x + 4, context_menu_frame_.y + 4, context_menu_frame_.width, context_menu_frame_.height}, {0, 0, 0, 120});
    framebuffer.fillRect(context_menu_frame_, {24, 24, 24, 255});
    framebuffer.drawRect(context_menu_frame_, {100, 100, 100, 255});

    const char* labels[kContextMenuItems] = {"Open Terminal", "Open Files", "Open Settings", "About SagamiOS"};
    for (uint32_t i = 0; i < kContextMenuItems; ++i) {
        const int32_t item_y = context_menu_frame_.y + static_cast<int32_t>(i) * kContextMenuItemHeight;
        if (cursor_x_ >= context_menu_frame_.x && cursor_x_ < context_menu_frame_.x + context_menu_frame_.width &&
            cursor_y_ >= item_y && cursor_y_ < item_y + kContextMenuItemHeight) {
            framebuffer.fillRect({context_menu_frame_.x + 1, item_y + 1, context_menu_frame_.width - 2, kContextMenuItemHeight - 2}, {55, 80, 120, 255});
        }
        font.drawText(framebuffer, context_menu_frame_.x + 10, item_y + 6, labels[i], {245, 245, 245, 255});
    }
}

void Desktop::drawTerminal(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {0, 0, 0, 255});

    const int32_t text_x = window.frame.x + kTerminalPadding;
    const int32_t text_y = window.frame.y + kTerminalTextTop;
    const int32_t text_width = window.frame.width - kTerminalPadding * 2 - kScrollbarSize;
    const int32_t text_height = window.frame.height - (kTerminalTextTop - 2) - kTerminalPadding - kScrollbarSize;
    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
    }
    if (text_height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }

    if (terminal_history_enabled_) {
        terminal_col_offset_ = clampUint(terminal_col_offset_, terminal_columns - visible_columns);
        terminal_row_offset_ = clampUint(terminal_row_offset_, terminal_rows - visible_rows);
    } else {
        terminal_row_offset_ = terminal_.cursor_row >= visible_rows ? terminal_.cursor_row - visible_rows + 1 : 0;
        terminal_col_offset_ = terminal_.cursor_col >= visible_columns ? terminal_.cursor_col - visible_columns + 1 : 0;
    }

    for (uint32_t row = 0; row < visible_rows; ++row) {
        char row_str[terminal_columns + 1];
        for (uint32_t column = 0; column < visible_columns; ++column) {
            const uint32_t source_column = terminal_col_offset_ + column;
            row_str[column] = terminal_.lines[terminal_row_offset_ + row][source_column];
            if (row_str[column] == 0) {
                row_str[column] = ' ';
            }
        }
        row_str[visible_columns] = '\0';
        font.drawText(framebuffer, text_x, text_y + static_cast<int32_t>(row) * BitmapFont::line_height, row_str, {245, 245, 245, 255});
    }

    if (terminal_block_active_) {
        uint32_t first_row = terminal_block_start_row_;
        uint32_t first_col = terminal_block_start_col_;
        uint32_t last_row = terminal_block_end_row_;
        uint32_t last_col = terminal_block_end_col_;
        if (last_row < first_row || (last_row == first_row && last_col < first_col)) {
            first_row = terminal_block_end_row_;
            first_col = terminal_block_end_col_;
            last_row = terminal_block_start_row_;
            last_col = terminal_block_start_col_;
        }

        const uint32_t visible_first_row = terminal_row_offset_;
        const uint32_t visible_last_row = terminal_row_offset_ + visible_rows - 1;
        if (last_row >= visible_first_row && first_row <= visible_last_row) {
            if (first_row < visible_first_row) {
                first_row = visible_first_row;
                first_col = 0;
            }
            if (last_row > visible_last_row) {
                last_row = visible_last_row;
                last_col = terminal_columns - 1;
            }

            for (uint32_t row = first_row; row <= last_row && row < terminal_rows; ++row) {
                uint32_t row_first_col = row == first_row ? first_col : 0;
                uint32_t row_last_col = row == last_row ? last_col : terminal_columns - 1;
                if (row_first_col < terminal_col_offset_) {
                    row_first_col = terminal_col_offset_;
                }
                if (row_last_col >= terminal_col_offset_ + visible_columns) {
                    row_last_col = terminal_col_offset_ + visible_columns - 1;
                }
                if (row_first_col > row_last_col) {
                    continue;
                }

                const uint32_t visible_first = row_first_col - terminal_col_offset_;
                const uint32_t selected_columns = row_last_col - row_first_col + 1;
                const int32_t block_x = text_x + static_cast<int32_t>(visible_first) * BitmapFont::advance;
                const int32_t block_y = text_y + static_cast<int32_t>(row - terminal_row_offset_) * BitmapFont::line_height;
                framebuffer.fillRect({block_x, block_y, static_cast<int32_t>(selected_columns) * BitmapFont::advance, BitmapFont::line_height}, {255, 255, 255, 255});

                char selected_text[terminal_columns + 1];
                for (uint32_t column = 0; column < selected_columns; ++column) {
                    char c = terminal_.lines[row][row_first_col + column];
                    selected_text[column] = c == 0 ? ' ' : c;
                }
                selected_text[selected_columns] = '\0';
                font.drawText(framebuffer, block_x, block_y, selected_text, {0, 0, 0, 255});
            }
        }
    }

    if (window.focused && caret_visible_ &&
        terminal_.cursor_row >= terminal_row_offset_ &&
        terminal_.cursor_row < terminal_row_offset_ + visible_rows &&
        terminal_.cursor_col >= terminal_col_offset_ &&
        terminal_.cursor_col < terminal_col_offset_ + visible_columns) {
        const int32_t caret_x = text_x + static_cast<int32_t>(terminal_.cursor_col - terminal_col_offset_) * BitmapFont::advance;
        const int32_t caret_y = text_y + static_cast<int32_t>(terminal_.cursor_row - terminal_row_offset_) * BitmapFont::line_height + 1;
        framebuffer.fillRect({caret_x, caret_y, 2, BitmapFont::line_height - 3}, {245, 245, 245, 255});
    }

    drawTerminalScrollbars(framebuffer, window, visible_columns, visible_rows);
}

void Desktop::drawTerminalScrollbars(Framebuffer& framebuffer, const WindowModel& window, uint32_t visible_columns, uint32_t visible_rows) {
    const Rect vertical_track {
        window.frame.x + window.frame.width - kScrollbarSize - 4,
        window.frame.y + 30,
        kScrollbarSize,
        window.frame.height - 30 - kScrollbarSize - 4,
    };
    const Rect horizontal_track {
        window.frame.x + kTerminalPadding,
        window.frame.y + window.frame.height - kScrollbarSize - 4,
        window.frame.width - kTerminalPadding - kScrollbarSize - 8,
        kScrollbarSize,
    };

    framebuffer.fillRect(vertical_track, terminal_history_enabled_ ? Rgba {22, 22, 22, 255} : Rgba {42, 42, 42, 255});
    framebuffer.fillRect(horizontal_track, terminal_history_enabled_ ? Rgba {22, 22, 22, 255} : Rgba {42, 42, 42, 255});
    framebuffer.drawRect(vertical_track, terminal_history_enabled_ ? Rgba {80, 80, 80, 255} : Rgba {58, 58, 58, 255});
    framebuffer.drawRect(horizontal_track, terminal_history_enabled_ ? Rgba {80, 80, 80, 255} : Rgba {58, 58, 58, 255});

    const int32_t vertical_thumb_height = vertical_track.height <= 0 ? 0 : maxInt(18, (vertical_track.height * static_cast<int32_t>(visible_rows)) / static_cast<int32_t>(terminal_rows));
    const int32_t horizontal_thumb_width = horizontal_track.width <= 0 ? 0 : maxInt(24, (horizontal_track.width * static_cast<int32_t>(visible_columns)) / static_cast<int32_t>(terminal_columns));
    const int32_t vertical_range = maxInt(vertical_track.height - vertical_thumb_height, 1);
    const int32_t horizontal_range = maxInt(horizontal_track.width - horizontal_thumb_width, 1);
    const uint32_t max_row_offset = terminal_rows - visible_rows;
    const uint32_t max_col_offset = terminal_columns - visible_columns;
    const int32_t vertical_thumb_y = vertical_track.y + (max_row_offset == 0 ? 0 : (vertical_range * static_cast<int32_t>(terminal_row_offset_)) / static_cast<int32_t>(max_row_offset));
    const int32_t horizontal_thumb_x = horizontal_track.x + (max_col_offset == 0 ? 0 : (horizontal_range * static_cast<int32_t>(terminal_col_offset_)) / static_cast<int32_t>(max_col_offset));

    const Rgba thumb = terminal_history_enabled_ ? Rgba {150, 150, 150, 255} : Rgba {82, 82, 82, 255};
    framebuffer.fillRect({vertical_track.x + 2, vertical_thumb_y + 2, vertical_track.width - 4, vertical_thumb_height - 4}, thumb);
    framebuffer.fillRect({horizontal_thumb_x + 2, horizontal_track.y + 2, horizontal_thumb_width - 4, horizontal_track.height - 4}, thumb);
}

bool Desktop::updateTerminalScrollFromCursor(const WindowModel& window) {
    if (!terminal_history_enabled_) {
        return false;
    }

    const int32_t text_width = window.frame.width - kTerminalPadding * 2 - kScrollbarSize;
    const int32_t text_height = window.frame.height - (kTerminalTextTop - 2) - kTerminalPadding - kScrollbarSize;
    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
    }
    if (text_height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }

    const Rect vertical_track {
        window.frame.x + window.frame.width - kScrollbarSize - 4,
        window.frame.y + 30,
        kScrollbarSize,
        window.frame.height - 30 - kScrollbarSize - 4,
    };
    const Rect horizontal_track {
        window.frame.x + kTerminalPadding,
        window.frame.y + window.frame.height - kScrollbarSize - 4,
        window.frame.width - kTerminalPadding - kScrollbarSize - 8,
        kScrollbarSize,
    };

    const uint32_t old_col_offset = terminal_col_offset_;
    const uint32_t old_row_offset = terminal_row_offset_;

    if (rectContains(vertical_track)) {
        const uint32_t max_row_offset = terminal_rows - visible_rows;
        if (max_row_offset == 0 || vertical_track.height <= 1) {
            terminal_row_offset_ = 0;
        } else {
            const int32_t relative_y = clampInt(cursor_y_ - vertical_track.y, 0, vertical_track.height - 1);
            terminal_row_offset_ = static_cast<uint32_t>((relative_y * static_cast<int32_t>(max_row_offset)) / maxInt(vertical_track.height - 1, 1));
        }
    }

    if (rectContains(horizontal_track)) {
        const uint32_t max_col_offset = terminal_columns - visible_columns;
        if (max_col_offset == 0 || horizontal_track.width <= 1) {
            terminal_col_offset_ = 0;
        } else {
            const int32_t relative_x = clampInt(cursor_x_ - horizontal_track.x, 0, horizontal_track.width - 1);
            terminal_col_offset_ = static_cast<uint32_t>((relative_x * static_cast<int32_t>(max_col_offset)) / maxInt(horizontal_track.width - 1, 1));
        }
    }

    return old_col_offset != terminal_col_offset_ || old_row_offset != terminal_row_offset_;
}

bool Desktop::updateTerminalBlockFromCursor(const WindowModel& window) {
    const Rect text_area {
        window.frame.x + kTerminalPadding,
        window.frame.y + kTerminalTextTop,
        window.frame.width - kTerminalPadding * 2 - kScrollbarSize,
        window.frame.height - (kTerminalTextTop - 2) - kTerminalPadding - kScrollbarSize,
    };
    if (!containsPoint(text_area, cursor_x_, cursor_y_)) {
        return false;
    }

    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_area.width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_area.width / BitmapFont::advance);
    }
    if (text_area.height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_area.height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }

    const uint32_t column = terminal_col_offset_ + static_cast<uint32_t>((cursor_x_ - text_area.x) / BitmapFont::advance);
    const uint32_t row = terminal_row_offset_ + static_cast<uint32_t>((cursor_y_ - text_area.y) / BitmapFont::line_height);
    const uint32_t clamped_column = column >= terminal_columns ? terminal_columns - 1 : column;
    const uint32_t clamped_row = row >= terminal_rows ? terminal_rows - 1 : row;

    if (!terminal_block_active_) {
        terminal_block_active_ = true;
        terminal_block_dragging_ = true;
        terminal_block_start_row_ = clamped_row;
        terminal_block_end_row_ = clamped_row;
        terminal_block_start_col_ = clamped_column;
        terminal_block_end_col_ = clamped_column;
        return true;
    }

    const uint32_t old_row = terminal_block_end_row_;
    const uint32_t old_end = terminal_block_end_col_;
    terminal_block_dragging_ = true;
    terminal_block_end_row_ = clamped_row;
    terminal_block_end_col_ = clamped_column;
    return old_row != terminal_block_end_row_ || old_end != terminal_block_end_col_ || visible_columns == 0 || visible_rows == 0;
}

bool Desktop::activateSettingsControl(const WindowModel& window) {
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const int32_t main_x = content.x + kSettingsSidebarWidth + 22;
    const int32_t main_w = content.width - kSettingsSidebarWidth - 44;
    if (main_w < 260 || content.height < 220) {
        return false;
    }

    int32_t y = content.y + 44;
    const int32_t option_start_x = main_x + 88;
    const int32_t option_gap = 8;
    const int32_t option_width = (main_w - 120 - option_gap * 2) / 3;
    for (uint32_t i = 0; i < 3; ++i) {
        const Rect option {option_start_x + static_cast<int32_t>(i) * (option_width + option_gap), y + 44, option_width, 26};
        if (containsPoint(option, cursor_x_, cursor_y_)) {
            theme_ = static_cast<AppTheme>(i);
            render_requested_ = true;
            return true;
        }
    }

    y += 102;
    const Rect terminal_toggle {main_x + main_w - 66, y + 45, 48, 24};
    if (containsPoint(terminal_toggle, cursor_x_, cursor_y_)) {
        terminal_history_enabled_ = !terminal_history_enabled_;
        scrollTerminalToCaret();
        render_requested_ = true;
        return true;
    }

    const Rect system_group {main_x, y, main_w, 178};
    const int32_t preset_y = system_group.y + 106;
    const int32_t preset_gap = 6;
    const int32_t preset_width = (system_group.width - 28 - preset_gap * 3) / 4;
    for (uint32_t i = 0; i < sizeof(kDisplayPresets) / sizeof(kDisplayPresets[0]); ++i) {
        const Rect preset {
            system_group.x + 14 + static_cast<int32_t>(i) * (preset_width + preset_gap),
            preset_y,
            preset_width,
            24,
        };
        if (containsPoint(preset, cursor_x_, cursor_y_)) {
            requested_video_width_ = kDisplayPresets[i].width;
            requested_video_height_ = kDisplayPresets[i].height;
            requested_video_bpp_ = 32;
            video_mode_request_pending_ = true;
            render_requested_ = true;
            return true;
        }
    }

    return false;
}

bool Desktop::activateAboutControl(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::updateAboutDrag(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::activateTaskManagerControl(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::activatePaintControl(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    // Canvas pixels
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 32 * grid_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 16 * grid_size) {
        int32_t px = (cursor_x_ - grid_x) / grid_size;
        int32_t py = (cursor_y_ - grid_y) / grid_size;
        g_suite.paint.canvas[py * PaintState::width + px] = g_suite.paint.selected_color;
        render_requested_ = true;
        return true;
    }
    
    // Palette selection
    const int32_t pal_x = window.frame.x + 224;
    const int32_t pal_y = window.frame.y + 46;
    for (int i = 0; i < 5; ++i) {
        Rect col_rect {pal_x, pal_y + i * 19, 14, 14};
        if (containsPoint(col_rect, cursor_x_, cursor_y_)) {
            g_suite.paint.selected_color = i;
            render_requested_ = true;
            return true;
        }
    }
    
    // Clear Button
    Rect clear_rect {pal_x, pal_y + 5 * 19 + 6, 68, 20};
    if (containsPoint(clear_rect, cursor_x_, cursor_y_)) {
        for (int idx = 0; idx < PaintState::width * PaintState::height; ++idx) {
            g_suite.paint.canvas[idx] = 0;
        }
        render_requested_ = true;
        return true;
    }
    return false;
}

bool Desktop::updatePaintDrag(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 32 * grid_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 16 * grid_size) {
        int32_t px = (cursor_x_ - grid_x) / grid_size;
        int32_t py = (cursor_y_ - grid_y) / grid_size;
        g_suite.paint.canvas[py * PaintState::width + px] = g_suite.paint.selected_color;
        render_requested_ = true;
        return true;
    }
    return false;
}

bool Desktop::activateMinesweeperControl(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 15;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t cell_size = 18;
    
    // Check grid clicks
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 8 * cell_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 8 * cell_size) {
        
        if (g_suite.mines.game_over || g_suite.mines.won) {
            return false;
        }
        
        int32_t cx = (cursor_x_ - grid_x) / cell_size;
        int32_t cy = (cursor_y_ - grid_y) / cell_size;
        
        bool flag_mode = right_button_;
        
        if (!g_suite.mines.initialized) {
            uint32_t seed = timerTicks();
            int placed = 0;
            while (placed < MinesState::mine_count) {
                seed = seed * 1103515245 + 12345;
                int rx = (seed / 65536) % 8;
                seed = seed * 1103515245 + 12345;
                int ry = (seed / 65536) % 8;
                
                if (rx == cx && ry == cy) continue;
                int idx = ry * 8 + rx;
                if (!(g_suite.mines.grid[idx] & 1)) {
                    g_suite.mines.grid[idx] |= 1;
                    placed++;
                }
            }
            
            for (int y0 = 0; y0 < 8; ++y0) {
                for (int x0 = 0; x0 < 8; ++x0) {
                    if (g_suite.mines.grid[y0 * 8 + x0] & 1) continue;
                    int count = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            int ny = y0 + dy;
                            int nx = x0 + dx;
                            if (ny >= 0 && ny < 8 && nx >= 0 && nx < 8) {
                                if (g_suite.mines.grid[ny * 8 + nx] & 1) count++;
                            }
                        }
                    }
                    g_suite.mines.grid[y0 * 8 + x0] |= (count << 3);
                }
            }
            g_suite.mines.initialized = true;
        }
        
        int cell_idx = cy * 8 + cx;
        if (flag_mode) {
            g_suite.mines.grid[cell_idx] ^= 4;
        } else {
            if (!(g_suite.mines.grid[cell_idx] & 4) && !(g_suite.mines.grid[cell_idx] & 2)) {
                if (g_suite.mines.grid[cell_idx] & 1) {
                    g_suite.mines.game_over = true;
                } else {
                    revealCell(cx, cy);
                    bool win = true;
                    for (int idx = 0; idx < 64; ++idx) {
                        if (!(g_suite.mines.grid[idx] & 1) && !(g_suite.mines.grid[idx] & 2)) {
                            win = false;
                            break;
                        }
                    }
                    if (win) {
                        g_suite.mines.won = true;
                    }
                }
            }
        }
        render_requested_ = true;
        return true;
    }
    
    // Smiley Face Reset Click
    const int32_t panel_x = window.frame.x + 180;
    const int32_t panel_y = window.frame.y + 46;
    Rect reset_rect {panel_x, panel_y, 64, 26};
    if (containsPoint(reset_rect, cursor_x_, cursor_y_)) {
        for (int idx = 0; idx < 64; ++idx) {
            g_suite.mines.grid[idx] = 0;
        }
        g_suite.mines.game_over = false;
        g_suite.mines.won = false;
        g_suite.mines.initialized = false;
        render_requested_ = true;
        return true;
    }
    return false;
}



bool Desktop::activateFilesControl(const WindowModel& window) {
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const int32_t sidebar_width = content.width < 360 ? 96 : 132;
    const Rect sidebar {content.x, content.y, sidebar_width, content.height};

    if (containsPoint({sidebar.x + 8, sidebar.y + 42, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 3;
        render_requested_ = true;
        return true;
    }
    if (containsPoint({sidebar.x + 8, sidebar.y + 66, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 2;
        render_requested_ = true;
        return true;
    }
    if (containsPoint({sidebar.x + 8, sidebar.y + 90, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 1;
        render_requested_ = true;
        return true;
    }
    if (content.height > 142) {
        if (containsPoint({sidebar.x + 8, sidebar.y + 114, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
            file_browser_location_ = 4;
            render_requested_ = true;
            return true;
        }
    }
    if (content.height > 166) {
        if (containsPoint({sidebar.x + 8, sidebar.y + 138, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
            file_browser_location_ = 7;
            render_requested_ = true;
            return true;
        }
    }

    const int32_t main_x = content.x + sidebar_width + 12;
    const int32_t main_w = content.width - sidebar_width - 24;
    if (main_w < 120 || content.height < 90) {
        return false;
    }

    const Rect back_button {main_x, content.y + 12, 26, 26};
    if (containsPoint(back_button, cursor_x_, cursor_y_)) {
        if (file_browser_location_ != 0) {
            int32_t parent = 0;
            if (file_browser_location_ == 5) {
                parent = 4;
            } else if (file_browser_location_ == 6) {
                parent = 5;
            } else if (file_browser_location_ == 7) {
                parent = 0;
            } else if (file_browser_location_ == 8) {
                parent = 7;
            } else if (file_browser_location_ == 9) {
                parent = 7;
            }
            file_browser_location_ = parent;
            render_requested_ = true;
            return true;
        }
    }

    uint32_t count = 9;
    if (file_browser_location_ == 1) {
        count = 3;
    } else if (file_browser_location_ == 2) {
        count = 5;
    } else if (file_browser_location_ == 3) {
        count = 2;
    } else if (file_browser_location_ == 4) {
        count = 1;
    } else if (file_browser_location_ == 5) {
        count = 2;
    } else if (file_browser_location_ == 6) {
        count = 1;
    } else if (file_browser_location_ == 7) {
        count = 3;
    } else if (file_browser_location_ == 8) {
        count = 1;
    } else if (file_browser_location_ == 9) {
        count = 1;
    }

    int32_t y = content.y + 80;
    for (uint32_t i = 0; i < count; ++i) {
        const Rect row {main_x, y, main_w, 24};
        if (containsPoint(row, cursor_x_, cursor_y_)) {
            if (file_browser_location_ == 0) {
                if (i == 0) file_browser_location_ = 1;
                else if (i == 1) file_browser_location_ = 7;
                else if (i == 3) file_browser_location_ = 3;
                else if (i == 4) file_browser_location_ = 4;
                else if (i == 5) file_browser_location_ = 2;
            } else if (file_browser_location_ == 1 && i == 2) {
                file_browser_location_ = 0;
            } else if (file_browser_location_ == 4 && i == 0) {
                file_browser_location_ = 5;
            } else if (file_browser_location_ == 5 && i == 0) {
                file_browser_location_ = 6;
            } else if (file_browser_location_ == 7) {
                if (i == 1) file_browser_location_ = 8;
                else if (i == 2) file_browser_location_ = 9;
            }
            render_requested_ = true;
            return true;
        }
        y += 24;
    }

    return false;
}



bool Desktop::activateTaskbarItem() {
    const int32_t y = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    if (cursor_y_ < y) {
        return false;
    }

    int32_t x = 84;
    for (uint32_t i = 0; i < window_count; ++i) {
        const WindowModel& window = windows_[i];
        if ((!window.visible && !window.minimized) || window.closing) {
            continue;
        }

        const Rect rect {x, y + 5, kTaskbarButtonWidth, 24};
        if (containsPoint(rect, cursor_x_, cursor_y_)) {
            focusWindow(i);
            return true;
        }

        x += kTaskbarButtonWidth + kTaskbarButtonGap;
        if (x + kTaskbarButtonWidth > static_cast<int32_t>(screen_width_) - 12) {
            break;
        }
    }

    return true;
}



bool Desktop::consumeVideoModeRequest(uint32_t& width, uint32_t& height, uint32_t& bpp) {
    if (!video_mode_request_pending_) {
        return false;
    }
    width = requested_video_width_;
    height = requested_video_height_;
    bpp = requested_video_bpp_;
    video_mode_request_pending_ = false;
    return true;
}

CursorKind Desktop::cursorKind() const {
    if (dragging_) {
        return cursorKindForTarget(drag_target_);
    }

    for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
        if (!windows_[i].visible || windows_[i].closing) {
            continue;
        }
        const HitTarget target = hitTest(windows_[i]);
        if (target != HitTarget::None) {
            return cursorKindForTarget(target);
        }
    }

    return CursorKind::NormalSelect;
}

CursorKind Desktop::cursorKindForTarget(HitTarget target) const {
    switch (target) {
    case HitTarget::Titlebar:
        return CursorKind::Move;
    case HitTarget::BorderLeft:
    case HitTarget::BorderRight:
        return CursorKind::HorizontalResize;
    case HitTarget::BorderTop:
    case HitTarget::BorderBottom:
        return CursorKind::VerticalResize;
    case HitTarget::CornerTopLeft:
    case HitTarget::CornerBottomRight:
        return CursorKind::DiagonalResize1;
    case HitTarget::CornerTopRight:
    case HitTarget::CornerBottomLeft:
        return CursorKind::DiagonalResize2;
    default:
        return CursorKind::NormalSelect;
    }
}

HitTarget Desktop::hitTest(const WindowModel& window) const {
    const Rect frame = window.frame;
    if (!rectContains(frame)) {
        return HitTarget::None;
    }

    const Rect close_button {frame.x + frame.width - 24, frame.y + 10, kButtonSize, kButtonSize};
    const Rect max_button {close_button.x - kButtonGap - kButtonSize, frame.y + 10, kButtonSize, kButtonSize};
    const Rect min_button {max_button.x - kButtonGap - kButtonSize, frame.y + 10, kButtonSize, kButtonSize};

    if (rectContains(close_button)) return HitTarget::ButtonClose;
    if (rectContains(max_button)) return HitTarget::ButtonMaximize;
    if (rectContains(min_button)) return HitTarget::ButtonMinimize;

    const bool left = cursor_x_ < frame.x + kBorderWidth;
    const bool right = cursor_x_ >= frame.x + frame.width - kBorderWidth;
    const bool top = cursor_y_ < frame.y + kBorderWidth;
    const bool bottom = cursor_y_ >= frame.y + frame.height - kBorderWidth;

    if (top && left) return HitTarget::CornerTopLeft;
    if (top && right) return HitTarget::CornerTopRight;
    if (bottom && left) return HitTarget::CornerBottomLeft;
    if (bottom && right) return HitTarget::CornerBottomRight;
    if (left) return HitTarget::BorderLeft;
    if (right) return HitTarget::BorderRight;
    if (top) return HitTarget::BorderTop;
    if (bottom) return HitTarget::BorderBottom;

    if (cursor_y_ < frame.y + kTitlebarHeight) {
        return HitTarget::Titlebar;
    }

    return HitTarget::Client;
}

bool Desktop::rectContains(Rect rect) const {
    return cursor_x_ >= rect.x &&
           cursor_x_ < rect.x + rect.width &&
           cursor_y_ >= rect.y &&
           cursor_y_ < rect.y + rect.height;
}

void Desktop::focusWindow(uint32_t index) {
    if (index >= window_count) {
        return;
    }

    WindowModel selected = windows_[index];
    const bool opening = !selected.visible || selected.minimized || selected.closing;
    if (opening) {
        beginOpenAnimation(selected);
    }
    for (uint32_t i = 0; i < window_count; ++i) {
        windows_[i].focused = false;
    }

    for (uint32_t i = index; i + 1 < window_count; ++i) {
        windows_[i] = windows_[i + 1];
    }
    windows_[window_count - 1] = selected;
    windows_[window_count - 1].visible = true;
    windows_[window_count - 1].minimized = false;
    windows_[window_count - 1].focused = true;
}

void Desktop::beginOpenAnimation(WindowModel& window) {
    const int32_t start_width = maxInt(160, window.frame.width * 2 / 3);
    const int32_t start_height = maxInt(kTitlebarHeight + 32, window.frame.height * 2 / 3);
    window.opening_start_frame = {
        window.frame.x + window.frame.width / 2 - start_width / 2,
        window.frame.y + window.frame.height / 2 - start_height / 2,
        start_width,
        start_height,
    };
    window.opening_start_tick = animation_tick_;
    window.opening = true;
    window.closing = false;
    window.opening_progress = 0;
    render_requested_ = true;
}

void Desktop::beginCloseAnimation(WindowModel& window) {
    const int32_t end_width = maxInt(160, window.frame.width * 2 / 3);
    const int32_t end_height = maxInt(kTitlebarHeight + 32, window.frame.height * 2 / 3);
    window.opening_start_frame = {
        window.frame.x + window.frame.width / 2 - end_width / 2,
        window.frame.y + window.frame.height / 2 - end_height / 2,
        end_width,
        end_height,
    };
    window.opening_start_tick = animation_tick_;
    window.opening = false;
    window.closing = true;
    window.opening_progress = 0;
    dragging_ = false;
    drag_target_ = HitTarget::None;
    render_requested_ = true;
}

Rect Desktop::animatedWindowFrame(const WindowModel& window) const {
    if ((!window.opening && !window.closing) || window.opening_progress >= 255) {
        if (window.closing) {
            return window.opening_start_frame;
        }
        return window.frame;
    }

    const uint32_t eased = window.opening_progress;
    const uint32_t denom = 255;
    const Rect from = window.closing ? window.frame : window.opening_start_frame;
    const Rect to = window.closing ? window.opening_start_frame : window.frame;

    return {
        from.x + static_cast<int32_t>(((to.x - from.x) * static_cast<int32_t>(eased)) / static_cast<int32_t>(denom)),
        from.y + static_cast<int32_t>(((to.y - from.y) * static_cast<int32_t>(eased)) / static_cast<int32_t>(denom)),
        from.width + static_cast<int32_t>(((to.width - from.width) * static_cast<int32_t>(eased)) / static_cast<int32_t>(denom)),
        from.height + static_cast<int32_t>(((to.height - from.height) * static_cast<int32_t>(eased)) / static_cast<int32_t>(denom)),
    };
}

uint8_t Desktop::animatedWindowAlpha(const WindowModel& window) const {
    if ((!window.opening && !window.closing) || window.opening_progress >= 255) {
        if (window.closing) {
            return 0;
        }
        return 255;
    }

    if (window.closing) {
        return static_cast<uint8_t>(255u - (255u * window.opening_progress) / 255u);
    }
    return static_cast<uint8_t>(24u + (231u * window.opening_progress) / 255u);
}

bool Desktop::activateContextMenuItem() {
    if (!rectContains(context_menu_frame_)) {
        return true;
    }

    const int32_t item = (cursor_y_ - context_menu_frame_.y) / kContextMenuItemHeight;
    if (item == 0) {
        focusWindowByKind(WindowKind::Terminal);
    } else if (item == 1) {
        focusWindowByKind(WindowKind::Files);
    } else if (item == 2) {
        focusWindowByKind(WindowKind::Settings);
    } else if (item == 3) {
        focusWindowByKind(WindowKind::About);
    }
    return true;
}

void Desktop::focusWindowByKind(WindowKind kind) {
    const int32_t index = findWindowByKind(kind);
    if (index < 0) {
        return;
    }

    focusWindow(static_cast<uint32_t>(index));
}

int32_t Desktop::findWindowByKind(WindowKind kind) const {
    for (uint32_t i = 0; i < window_count; ++i) {
        if (windows_[i].kind == kind) {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

void Desktop::toggleMaximized(WindowModel& window) {
    if (window.maximized) {
        window.frame = window.restore_frame;
        window.maximized = false;
        window.snapped = false;
        return;
    }

    window.restore_frame = window.frame;
    window.frame = {0, 28, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_) - 28};
    window.maximized = true;
    window.snapped = false;
}

void Desktop::minimizeWindow(WindowModel& window) {
    window.visible = false;
    window.minimized = true;
    window.focused = false;
    window.opening = false;
    window.closing = false;
}

void Desktop::beginDrag(uint32_t index, HitTarget target) {
    dragging_ = true;
    drag_index_ = index;
    drag_target_ = target;

    WindowModel& window = windows_[drag_index_];
    if (target == HitTarget::Titlebar && (window.maximized || window.snapped)) {
        Rect restored = window.restore_frame;
        if (restored.width < kMinWindowWidth) {
            restored.width = kMinWindowWidth;
        }
        if (restored.height < kMinWindowHeight) {
            restored.height = kMinWindowHeight;
        }
        if (restored.width > static_cast<int32_t>(screen_width_)) {
            restored.width = static_cast<int32_t>(screen_width_);
        }
        if (restored.height > static_cast<int32_t>(screen_height_) - 28) {
            restored.height = static_cast<int32_t>(screen_height_) - 28;
        }

        const int32_t current_relative_x = cursor_x_ - window.frame.x;
        const int32_t restored_anchor_x = clampInt(current_relative_x, 40, restored.width - 40);
        restored.x = clampInt(cursor_x_ - restored_anchor_x, 0, maxInt(0, static_cast<int32_t>(screen_width_) - restored.width));
        restored.y = clampInt(cursor_y_ - 14, 28, maxInt(28, static_cast<int32_t>(screen_height_) - restored.height));
        window.frame = restored;
        window.maximized = false;
        window.snapped = false;
    }

    previous_drag_frame_ = windows_[drag_index_].frame;
    if (target == HitTarget::Titlebar) {
        snap_preview_visible_ = false;
        previous_snap_preview_visible_ = false;
        snap_preview_frame_ = {};
        previous_snap_preview_frame_ = {};
        drag_underlay_requested_ = true;
        drag_damage_pending_ = true;
    }
    drag_offset_x_ = cursor_x_ - windows_[drag_index_].frame.x;
    drag_offset_y_ = cursor_y_ - windows_[drag_index_].frame.y;
    drag_start_cursor_x_ = cursor_x_;
    drag_start_cursor_y_ = cursor_y_;
    drag_start_frame_ = windows_[drag_index_].frame;
}

bool Desktop::applyWindowSnap(WindowModel& window) {
    if (window.maximized) {
        return false;
    }

    bool should_snap = false;
    bool maximize = false;
    const Rect snapped_frame = snapFrameForCursor(should_snap, maximize);

    if (!should_snap) {
        return false;
    }

    if (!window.snapped && !window.maximized) {
        window.restore_frame = drag_start_frame_;
    }
    window.frame = snapped_frame;
    window.maximized = maximize;
    window.snapped = !maximize;
    drag_damage_pending_ = true;
    return true;
}

void Desktop::updateSnapPreview() {
    previous_snap_preview_visible_ = snap_preview_visible_;
    previous_snap_preview_frame_ = snap_preview_frame_;

    bool should_snap = false;
    bool maximize = false;
    snap_preview_frame_ = snapFrameForCursor(should_snap, maximize);
    snap_preview_visible_ = should_snap;
}

Rect Desktop::snapFrameForCursor(bool& should_snap, bool& maximize) const {
    should_snap = false;
    maximize = false;

    const int32_t work_top = 28;
    const int32_t work_height = static_cast<int32_t>(screen_height_) - work_top;
    const int32_t screen_width = static_cast<int32_t>(screen_width_);
    if (cursor_y_ <= work_top + kSnapThreshold) {
        should_snap = true;
        maximize = true;
        return {0, work_top, screen_width, work_height};
    }
    if (cursor_x_ <= kSnapThreshold) {
        should_snap = true;
        return {0, work_top, screen_width / 2, work_height};
    }
    if (cursor_x_ >= screen_width - kSnapThreshold - kCursorRightLimitPadding) {
        should_snap = true;
        return {screen_width / 2, work_top, screen_width - screen_width / 2, work_height};
    }
    return {};
}

void Desktop::beginSelection() {
    selecting_ = true;
    selection_start_x_ = cursor_x_;
    selection_start_y_ = cursor_y_;
    selection_frame_ = {cursor_x_, cursor_y_, 1, 1};
    previous_selection_frame_ = selection_frame_;
    selection_damage_pending_ = true;
}

void Desktop::updateDrag() {
    WindowModel& window = windows_[drag_index_];
    if (window.maximized) {
        return;
    }

    if (drag_target_ == HitTarget::Titlebar) {
        previous_drag_frame_ = window.frame;
        window.frame.x = cursor_x_ - drag_offset_x_;
        window.frame.y = cursor_y_ - drag_offset_y_;

        // Keep window within screen bounds
        window.frame.x = clampInt(window.frame.x, 0, maxInt(0, static_cast<int32_t>(screen_width_) - window.frame.width));
        window.frame.y = clampInt(window.frame.y, 28, maxInt(28, static_cast<int32_t>(screen_height_) - window.frame.height));

        updateSnapPreview();
        drag_damage_pending_ = true;
        return;
    }

    applyResize(window);
}

void Desktop::updateSelection() {
    previous_selection_frame_ = selection_frame_;
    selection_frame_ = {
        selection_start_x_,
        selection_start_y_,
        cursor_x_ - selection_start_x_,
        cursor_y_ - selection_start_y_,
    };
    selection_damage_pending_ = true;
}

void Desktop::applyResize(WindowModel& window) {
    window.maximized = false;
    window.snapped = false;

    const int32_t dx = cursor_x_ - drag_start_cursor_x_;
    const int32_t dy = cursor_y_ - drag_start_cursor_y_;
    Rect frame = drag_start_frame_;

    switch (drag_target_) {
    case HitTarget::BorderLeft:
    case HitTarget::CornerTopLeft:
    case HitTarget::CornerBottomLeft:
        frame.x += dx;
        frame.width -= dx;
        break;
    default:
        break;
    }

    switch (drag_target_) {
    case HitTarget::BorderRight:
    case HitTarget::CornerTopRight:
    case HitTarget::CornerBottomRight:
        frame.width += dx;
        break;
    default:
        break;
    }

    switch (drag_target_) {
    case HitTarget::BorderTop:
    case HitTarget::CornerTopLeft:
    case HitTarget::CornerTopRight:
        frame.y += dy;
        frame.height -= dy;
        break;
    default:
        break;
    }

    switch (drag_target_) {
    case HitTarget::BorderBottom:
    case HitTarget::CornerBottomLeft:
    case HitTarget::CornerBottomRight:
        frame.height += dy;
        break;
    default:
        break;
    }

    if (frame.width < kMinWindowWidth) {
        frame.width = kMinWindowWidth;
    }
    if (frame.height < kMinWindowHeight) {
        frame.height = kMinWindowHeight;
    }

    window.frame = frame;
}

void Desktop::requestForceRender() {
    requestRender(fullScreenDamageRect());
}

} // namespace sagami::kernel
