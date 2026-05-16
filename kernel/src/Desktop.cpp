#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/Font.hpp"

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

} // namespace

Desktop::Desktop(uint32_t screen_width, uint32_t screen_height)
    : screen_width_(screen_width),
      screen_height_(screen_height),
      cursor_x_(static_cast<int32_t>(screen_width / 2)),
      cursor_y_(static_cast<int32_t>(screen_height / 2)),
      cursor_target_x_(cursor_x_),
      cursor_target_y_(cursor_y_),
      windows_ {
          WindowModel {{360, 198, 560, 360}, {360, 198, 560, 360}, "Files", WindowKind::Files, false, true, false, false},
          WindowModel {{430, 150, 360, 250}, {430, 150, 360, 250}, "Settings", WindowKind::Settings, false, false, false, true},
          WindowModel {{320, 170, 420, 270}, {320, 170, 420, 270}, "About SagamiOS", WindowKind::About, false, false, false, true},
          WindowModel {{92, 92, 520, 330}, {92, 92, 520, 330}, "Terminal", WindowKind::Terminal, true, true, false, false},
      } {}

void Desktop::moveCursor(int32_t dx, int32_t dy) {
    cursor_target_x_ = clampInt(cursor_target_x_ + dx, 0, static_cast<int32_t>(screen_width_) - 20);
    cursor_target_y_ = clampInt(cursor_target_y_ + dy, 0, static_cast<int32_t>(screen_height_) - 22);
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
            clampInt(cursor_y_, 28, static_cast<int32_t>(screen_height_) - kContextMenuItemHeight * 4 - 1),
            kContextMenuWidth,
            kContextMenuItemHeight * 4,
        };
        return true;
    }

    if (wheel != 0) {
        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (!windows_[i].visible || windows_[i].kind != WindowKind::Terminal || !rectContains(windows_[i].frame)) {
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
        dragging_ = false;
        drag_target_ = HitTarget::None;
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

        if (cursor_y_ < 36) {
            if (cursor_x_ >= 128 && cursor_x_ < 222) {
                focusWindowByKind(WindowKind::Terminal);
                return true;
            } else if (cursor_x_ >= 234 && cursor_x_ < 304) {
                focusWindowByKind(WindowKind::Files);
                return true;
            } else if (cursor_x_ >= 316 && cursor_x_ < 420) {
                focusWindowByKind(WindowKind::Settings);
                return true;
            } else if (cursor_x_ >= 444 && cursor_x_ < 590) {
                focusWindowByKind(WindowKind::About);
                return true;
            }
            return false;
        }

        bool hit_window = false;
        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (!windows_[i].visible) {
                continue;
            }

            const HitTarget target = hitTest(windows_[i]);
            if (target != HitTarget::None) {
                hit_window = true;
                focusWindow(static_cast<uint32_t>(i));
                scene_dirty = true;

                if (target == HitTarget::ButtonClose) {
                    windows_[window_count - 1].visible = false;
                    windows_[window_count - 1].minimized = false;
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
                } else if (windows_[window_count - 1].kind == WindowKind::Terminal && target == HitTarget::Client) {
                    dirtyTerminalScroll = updateTerminalScrollFromCursor(windows_[window_count - 1]);
                }
                break;
            }
        }

        if (!hit_window) {
            beginSelection();
            scene_dirty = true;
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
            if (windows_[i].visible && windows_[i].kind == WindowKind::Terminal && rectContains(windows_[i].frame)) {
                dirtyTerminalScroll = updateTerminalScrollFromCursor(windows_[i]) || dirtyTerminalScroll;
                break;
            }
        }
    }

    if (dirtyTerminalScroll) {
        render_requested_ = true;
    }
    return scene_dirty || dirtyTerminalScroll;
}

void Desktop::writeTerminal(const char* text, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        putTerminalChar(text[i]);
    }
    scrollTerminalToCaret();
    caret_visible_ = true;
    render_requested_ = true;
}

void Desktop::putTerminalChar(char c) {
    if (c == '\n') {
        terminal_.cursor_row++;
        terminal_.cursor_col = 0;
    } else if (c == '\b') {
        if (terminal_.cursor_col > 0) {
            terminal_.cursor_col--;
            terminal_.lines[terminal_.cursor_row % terminal_rows][terminal_.cursor_col % terminal_columns] = ' ';
        }
    } else if (c == '\f') {
        for (uint32_t i = 0; i < terminal_rows; ++i) {
            for (uint32_t j = 0; j < terminal_columns; ++j) {
                terminal_.lines[i][j] = ' ';
            }
        }
        terminal_.cursor_row = 0;
        terminal_.cursor_col = 0;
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
    }
}

bool Desktop::consumeRenderRequest() {
    const bool requested = render_requested_;
    render_requested_ = false;
    return requested;
}

void Desktop::toggleCaret() {
    caret_visible_ = !caret_visible_;
}

bool Desktop::animateCursor() {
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

bool Desktop::cursorAnimating() const {
    return cursor_x_ != cursor_target_x_ || cursor_y_ != cursor_target_y_;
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
    framebuffer.drawDesktop();
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    if (context_menu_open_) {
        drawContextMenu(framebuffer);
    }
}

void Desktop::renderWithoutDraggedWindow(Framebuffer& framebuffer) {
    framebuffer.drawDesktop();
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }
        if (dragging_ && drag_target_ == HitTarget::Titlebar && window_index == drag_index_) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    if (context_menu_open_) {
        drawContextMenu(framebuffer);
    }
}

void Desktop::renderDraggedWindow(Framebuffer& framebuffer) {
    if (!dragging_ || drag_target_ != HitTarget::Titlebar || drag_index_ >= window_count || !windows_[drag_index_].visible) {
        return;
    }
    drawWindowContent(framebuffer, windows_[drag_index_]);
}

void Desktop::renderSelection(Framebuffer& framebuffer) {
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
    framebuffer.drawWindow(window.frame, window.title, window.focused);

    if (window.kind == WindowKind::Terminal) {
        drawTerminal(framebuffer, window);
    } else if (window.kind == WindowKind::Files) {
        drawFiles(framebuffer, window);
    } else if (window.kind == WindowKind::Settings) {
        drawSettings(framebuffer, window);
    } else if (window.kind == WindowKind::About) {
        drawAbout(framebuffer, window);
    }
}

void Desktop::drawFiles(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    framebuffer.fillRect(content, {248, 249, 252, 255});

    const int32_t sidebar_width = content.width < 360 ? 96 : 132;
    const Rect sidebar {content.x, content.y, sidebar_width, content.height};
    framebuffer.fillRect(sidebar, {237, 240, 245, 255});
    framebuffer.fillRect({sidebar.x + sidebar.width - 1, sidebar.y, 1, sidebar.height}, {218, 224, 232, 255});
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 18, "Places", {82, 92, 110, 255});
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 48, "Home", {40, 65, 110, 255});
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 72, "System", {55, 65, 80, 255});
    if (content.height > 118) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 96, "Devices", {55, 65, 80, 255});
    }

    const int32_t main_x = content.x + sidebar.width + 12;
    const int32_t main_w = content.width - sidebar.width - 24;
    if (main_w < 120 || content.height < 90) {
        return;
    }

    framebuffer.fillRect({main_x, content.y + 12, main_w, 26}, {255, 255, 255, 255});
    framebuffer.drawRect({main_x, content.y + 12, main_w, 26}, {218, 224, 232, 255});
    font.drawText(framebuffer, main_x + 10, content.y + 18, "/ virtual files", {45, 55, 70, 255});

    if (main_w > 260) {
        const Rect search {main_x + main_w - 116, content.y + 16, 104, 18};
        framebuffer.fillRect(search, {242, 244, 248, 255});
        framebuffer.drawRect(search, {220, 226, 235, 255});
        font.drawText(framebuffer, search.x + 8, search.y + 3, "Search", {120, 130, 145, 255});
    }

    int32_t y = content.y + 56;
    framebuffer.fillRect({main_x, y, main_w, 22}, {232, 240, 255, 255});
    font.drawText(framebuffer, main_x + 10, y + 4, "Name", {70, 82, 100, 255});
    if (main_w > 230) {
        font.drawText(framebuffer, main_x + main_w - 78, y + 4, "Type", {70, 82, 100, 255});
    }
    y += 24;

    const char* names[4] = {"dev", "etc", "home", "motd"};
    const char* types[4] = {"Folder", "Folder", "Folder", "Text"};
    for (uint32_t i = 0; i < 4; ++i) {
        if (y + 24 > content.y + content.height - 8) {
            break;
        }
        const Rgba row_bg = (i % 2 == 0) ? Rgba {255, 255, 255, 255} : Rgba {247, 249, 252, 255};
        framebuffer.fillRect({main_x, y, main_w, 24}, row_bg);
        framebuffer.fillRect({main_x, y + 23, main_w, 1}, {232, 236, 243, 255});

        const Rgba icon = i < 3 ? Rgba {246, 190, 70, 255} : Rgba {105, 140, 210, 255};
        framebuffer.fillRect({main_x + 10, y + 6, 14, 12}, icon);
        if (i < 3) {
            framebuffer.fillRect({main_x + 12, y + 4, 8, 4}, {255, 210, 95, 255});
        }
        font.drawText(framebuffer, main_x + 34, y + 5, names[i], {30, 38, 52, 255});
        if (main_w > 230) {
            font.drawText(framebuffer, main_x + main_w - 78, y + 5, types[i], {85, 95, 110, 255});
        }
        y += 24;
    }
}

void Desktop::drawSettings(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const int32_t x = window.frame.x + 18;
    int32_t y = window.frame.y + 48;
    font.drawText(framebuffer, x, y, "Sagami Settings", {245, 245, 245, 255});
    y += BitmapFont::line_height * 2;
    font.drawText(framebuffer, x, y, "Theme       Classic Blue", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Font        DejaVu Sans Mono", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Cursor      Smooth", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Terminal    History enabled", {225, 225, 225, 255});
}

void Desktop::drawAbout(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const int32_t logo_x = window.frame.x + 28;
    const int32_t logo_y = window.frame.y + 58;
    const Rgba blue {40, 150, 255, 255};

    font.drawText(framebuffer, logo_x + 20, logo_y, "  _____", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height, " / ___/", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 2, " \\__ \\", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 3, "___/ /", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 4, "/____/", blue);

    const int32_t x = window.frame.x + 170;
    int32_t y = window.frame.y + 58;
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
    font.drawText(framebuffer, window.frame.x + 28, y, "A tiny graphical operating system experiment.", {210, 210, 210, 255});
}

void Desktop::drawContextMenu(Framebuffer& framebuffer) {
    BitmapFont font;
    framebuffer.fillRect({context_menu_frame_.x + 4, context_menu_frame_.y + 4, context_menu_frame_.width, context_menu_frame_.height}, {0, 0, 0, 120});
    framebuffer.fillRect(context_menu_frame_, {24, 24, 24, 255});
    framebuffer.drawRect(context_menu_frame_, {100, 100, 100, 255});

    const char* labels[4] = {"Open Terminal", "Open Files", "Open Settings", "About SagamiOS"};
    for (uint32_t i = 0; i < 4; ++i) {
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

    terminal_col_offset_ = clampUint(terminal_col_offset_, terminal_columns - visible_columns);
    terminal_row_offset_ = clampUint(terminal_row_offset_, terminal_rows - visible_rows);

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

    framebuffer.fillRect(vertical_track, {22, 22, 22, 255});
    framebuffer.fillRect(horizontal_track, {22, 22, 22, 255});
    framebuffer.drawRect(vertical_track, {80, 80, 80, 255});
    framebuffer.drawRect(horizontal_track, {80, 80, 80, 255});

    const int32_t vertical_thumb_height = vertical_track.height <= 0 ? 0 : maxInt(18, (vertical_track.height * static_cast<int32_t>(visible_rows)) / static_cast<int32_t>(terminal_rows));
    const int32_t horizontal_thumb_width = horizontal_track.width <= 0 ? 0 : maxInt(24, (horizontal_track.width * static_cast<int32_t>(visible_columns)) / static_cast<int32_t>(terminal_columns));
    const int32_t vertical_range = maxInt(vertical_track.height - vertical_thumb_height, 1);
    const int32_t horizontal_range = maxInt(horizontal_track.width - horizontal_thumb_width, 1);
    const uint32_t max_row_offset = terminal_rows - visible_rows;
    const uint32_t max_col_offset = terminal_columns - visible_columns;
    const int32_t vertical_thumb_y = vertical_track.y + (max_row_offset == 0 ? 0 : (vertical_range * static_cast<int32_t>(terminal_row_offset_)) / static_cast<int32_t>(max_row_offset));
    const int32_t horizontal_thumb_x = horizontal_track.x + (max_col_offset == 0 ? 0 : (horizontal_range * static_cast<int32_t>(terminal_col_offset_)) / static_cast<int32_t>(max_col_offset));

    framebuffer.fillRect({vertical_track.x + 2, vertical_thumb_y + 2, vertical_track.width - 4, vertical_thumb_height - 4}, {150, 150, 150, 255});
    framebuffer.fillRect({horizontal_thumb_x + 2, horizontal_track.y + 2, horizontal_thumb_width - 4, horizontal_track.height - 4}, {150, 150, 150, 255});
}

bool Desktop::updateTerminalScrollFromCursor(const WindowModel& window) {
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

CursorKind Desktop::cursorKind() const {
    if (dragging_) {
        return cursorKindForTarget(drag_target_);
    }

    for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
        if (!windows_[i].visible) {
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
    windows_[index].visible = true;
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
        return;
    }

    window.restore_frame = window.frame;
    window.frame = {0, 28, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_) - 28};
    window.maximized = true;
}

void Desktop::minimizeWindow(WindowModel& window) {
    window.visible = false;
    window.minimized = true;
    window.focused = false;
}

void Desktop::beginDrag(uint32_t index, HitTarget target) {
    dragging_ = true;
    drag_index_ = index;
    drag_target_ = target;
    previous_drag_frame_ = windows_[drag_index_].frame;
    if (target == HitTarget::Titlebar) {
        drag_underlay_requested_ = true;
        drag_damage_pending_ = true;
    }
    drag_offset_x_ = cursor_x_ - windows_[drag_index_].frame.x;
    drag_offset_y_ = cursor_y_ - windows_[drag_index_].frame.y;
    drag_start_cursor_x_ = cursor_x_;
    drag_start_cursor_y_ = cursor_y_;
    drag_start_frame_ = windows_[drag_index_].frame;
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

} // namespace sagami::kernel
