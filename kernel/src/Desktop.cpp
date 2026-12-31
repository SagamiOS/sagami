#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/WindowManager.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/DisplayDevice.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

SuiteState desktop_internal::g_suite {};

Desktop::Desktop(uint32_t screen_width, uint32_t screen_height)
    : screen_width_(screen_width),
      screen_height_(screen_height),
      cursor_x_(static_cast<int32_t>(screen_width / 2)),
      cursor_y_(static_cast<int32_t>(screen_height / 2)),
      cursor_target_x_(cursor_x_),
      cursor_target_y_(cursor_y_),
      windows_ {
          WindowModel {{330, 150, 640, 420}, {330, 150, 640, 420}, {}, 0, "Files", WindowKind::Files, false, false, false, false},
          WindowModel {{320, 110, 640, 460}, {320, 110, 640, 460}, {}, 0, "Settings", WindowKind::Settings, false, false, false, true},
          WindowModel {{300, 150, 540, 360}, {300, 150, 540, 360}, {}, 0, "About SagamiOS", WindowKind::About, false, false, false, true},
          WindowModel {{150, 44, 700, 420}, {150, 44, 700, 420}, {}, 0, "Terminal", WindowKind::Terminal, true, false, false, true},

          WindowModel {{190, 90, 680, 440}, {190, 90, 680, 440}, {}, 0, "System Monitor", WindowKind::TaskManager, false, false, false, false},
          WindowModel {{230, 110, 620, 440}, {230, 110, 620, 440}, {}, 0, "Minesweeper", WindowKind::Minesweeper, false, false, false, false},
          WindowModel {{170, 90, 680, 460}, {170, 90, 680, 460}, {}, 0, "Paint", WindowKind::Paint, false, false, false, false},
          // Client area fits DOOM's native 640x400 frame.
          WindowModel {{186, 110, 652, 446}, {186, 110, 652, 446}, {}, 0, "DOOM", WindowKind::Doom, false, false, false, false},
      } {
    clearTerminal();
    loadIconPositions();
    clampIconPositions();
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
        // Resolution / monitor change: keep every frame reachable
        // inside the work area (top bar .. taskbar).
        windows_[i].frame = wm::clampFrameToWorkArea(
            windows_[i].frame, screen_width_, screen_height_, 28,
            kTaskbarHeight);
    }

    context_menu_open_ = false;
    dragging_ = false;
    selecting_ = false;
    icon_press_index_ = -1;
    icon_dragging_ = false;
    clampIconPositions();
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
    const int32_t old_cursor_x = cursor_x_;
    const int32_t old_cursor_y = cursor_y_;
    moveCursor(dx, dy);

    const bool pressed = left_button && !left_button_;
    const bool released = !left_button && left_button_;
    const bool right_pressed = right_button && !right_button_;
    left_button_ = left_button;
    right_button_ = right_button;
    bool dirtyTerminalScroll = false;
    bool scene_dirty = false;

    if (right_pressed) {
        // Right-click cancels an icon drag in progress (the icon
        // stays in its cell) before opening the context menu.
        icon_press_index_ = -1;
        icon_dragging_ = false;
        // Right button is an app action inside Minesweeper (flag),
        // Paint (erase) and Files (select); elsewhere it opens the menu.
        for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
            if (!windows_[i].visible || windows_[i].closing ||
                hitTest(windows_[i]) != HitTarget::Client) {
                continue;
            }
            const WindowKind kind = windows_[i].kind;
            if (kind == WindowKind::Doom) {
                // Right button belongs to the client, not the menu.
                focusWindow(static_cast<uint32_t>(i));
                return true;
            }
            if (kind == WindowKind::Minesweeper || kind == WindowKind::Paint ||
                kind == WindowKind::Files) {
                focusWindow(static_cast<uint32_t>(i));
                const WindowModel& top = windows_[window_count - 1];
                if (kind == WindowKind::Minesweeper) activateMinesweeperControl(top);
                else if (kind == WindowKind::Paint) activatePaintControl(top);
                else activateFilesControl(top);
                return true;
            }
            break;
        }
        context_menu_open_ = true;
        context_menu_frame_ = {
            clampInt(cursor_x_, 0, static_cast<int32_t>(screen_width_) - kContextMenuWidth - 1),
            clampInt(cursor_y_, 28, static_cast<int32_t>(screen_height_) - kContextMenuItemHeight * kContextMenuItems - 1),
            kContextMenuWidth,
            kContextMenuItemHeight * kContextMenuItems,
        };
        return true;
    }

    // Hover states need a repaint around the cursor; without this the
    // back buffer keeps the un-hovered frame. Keep the damage to a
    // horizontal band so fast mouse motion cannot flood the renderer
    // and drop input packets.
    if ((dx != 0 || dy != 0) && !dragging_ && !selecting_ && !left_button) {
        const int32_t band_y = (old_cursor_y < cursor_y_ ? old_cursor_y : cursor_y_) - 40;
        const int32_t band_h = (old_cursor_y > cursor_y_ ? old_cursor_y - cursor_y_
                                                          : cursor_y_ - old_cursor_y) + 80;
        if (context_menu_open_) {
            requestRender(windowDamageRect(context_menu_frame_));
        } else {
            bool over_window = false;
            for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
                if (windows_[i].visible && !windows_[i].closing &&
                    rectContains(windows_[i].frame)) {
                    requestRender({windows_[i].frame.x, band_y,
                                   windows_[i].frame.width, band_h});
                    over_window = true;
                    break;
                }
            }
            if (!over_window && cursor_y_ >= 28 &&
                cursor_y_ < static_cast<int32_t>(screen_height_) - kTaskbarHeight) {
                // Icons can live anywhere on the grid now.
                requestRender({0, band_y, static_cast<int32_t>(screen_width_),
                               band_h});
            }
        }
        (void)old_cursor_x;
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

    if (released && icon_press_index_ >= 0) {
        // Click launches, drag drops onto the grid (see DesktopIcons).
        finishIconPress();
        scene_dirty = true;
    }

    if (left_button && icon_press_index_ >= 0) {
        scene_dirty = updateIconDrag() || scene_dirty;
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

                if (target == HitTarget::ButtonClose &&
                    windows_[window_count - 1].kind == WindowKind::Doom) {
                    // The client keeps running; minimize so the
                    // taskbar entry can bring the window back.
                    minimizeWindow(windows_[window_count - 1]);
                } else if (target == HitTarget::ButtonClose) {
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
                    if (activateTerminalControl(windows_[window_count - 1])) {
                        scene_dirty = true;
                    } else if (updateTerminalScrollFromCursor(windows_[window_count - 1])) {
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
                if (menuHit(cursor_x_, cursor_y_, chrome::kTopbarTerminal)) {
                    focusWindowByKind(WindowKind::Terminal);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, chrome::kTopbarFiles)) {
                    focusWindowByKind(WindowKind::Files);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, chrome::kTopbarSettings)) {
                    focusWindowByKind(WindowKind::Settings);
                    return true;
                } else if (menuHit(cursor_x_, cursor_y_, chrome::kTopbarAbout)) {
                    focusWindowByKind(WindowKind::About);
                    return true;
                }
                return false;
            } else {
                const int32_t icon = iconAtCursor();
                if (icon >= 0) {
                    // Press starts a possible drag; the launch
                    // happens on release if it stayed a click.
                    beginIconPress(icon);
                    scene_dirty = true;
                } else {
                    selected_icon_ = -1;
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

    if (left_button && !dragging_ && !selecting_ && icon_press_index_ < 0) {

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
    const Rect text_rect = terminalTextRect(window);
    const int32_t text_x = text_rect.x;
    const int32_t text_y = text_rect.y;
    const int32_t text_width = text_rect.width;
    const int32_t text_height = text_rect.height;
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
    // Twice a second is enough for timers, meters and uptime.
    for (uint32_t i = 0; i < window_count; ++i) {
        if (!windows_[i].visible || windows_[i].minimized) continue;
        if (windows_[i].kind == WindowKind::TaskManager ||
            windows_[i].kind == WindowKind::Minesweeper ||
            windows_[i].kind == WindowKind::Paint ||
            windows_[i].kind == WindowKind::About) {
            requestRender(windowDamageRect(windows_[i].frame));
        }
    }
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

void Desktop::requestForceRender() {
    requestRender(fullScreenDamageRect());
}

void Desktop::showClientWindow() {
    const int32_t index = findWindowByKind(WindowKind::Doom);
    if (index < 0) {
        return;
    }
    const char* title = displayClientTitle();
    bool title_changed = false;
    for (uint32_t i = 0; i < sizeof(client_title_); ++i) {
        if (client_title_[i] != title[i]) title_changed = true;
        client_title_[i] = title[i];
        if (title[i] == '\0') break;
    }
    client_title_[sizeof(client_title_) - 1] = '\0';
    windows_[index].title = client_title_;
    DisplayClientFrame frame;
    const bool have_frame = displayClientFrame(frame) &&
                            frame.width > 0 && frame.height > 0;
    const bool frame_resized =
        have_frame && (frame.width != client_frame_width_ ||
                       frame.height != client_frame_height_);
    if (have_frame) {
        client_frame_width_ = frame.width;
        client_frame_height_ = frame.height;
    }
    if (!windows_[index].visible || frame_resized) {
        // Size the window to the client's frame so GUI programs get
        // their exact geometry instead of letterboxing. This also
        // runs when the frame itself grows (a shell window that
        // starts small and later spans the screen), and the window
        // is fitted into the usable desktop area between the top
        // bar and the taskbar so the frame's bottom edge -- a
        // taskbar strip, say -- is not hidden under our taskbar.
        if (have_frame) {
            WindowModel& window = windows_[index];
            window.maximized = false;
            window.snapped = false;
            const bool raw = displayClientRawChrome();
            const int32_t usable_height =
                static_cast<int32_t>(screen_height_) - 28 -
                kTaskbarHeight;
            window.frame.width = clampInt(
                static_cast<int32_t>(frame.width) + (raw ? 0 : 12), 320,
                maxInt(320, static_cast<int32_t>(screen_width_) -
                                (raw ? 0 : 16)));
            window.frame.height = clampInt(
                static_cast<int32_t>(frame.height) +
                    (raw ? 0 : kTitlebarHeight + 6 + kStatusBarHeight),
                240, maxInt(240, usable_height));
            window.frame.x = clampInt(
                window.frame.x, 0,
                maxInt(0, static_cast<int32_t>(screen_width_) -
                              window.frame.width));
            window.frame.y = clampInt(
                window.frame.y, 28,
                maxInt(28, static_cast<int32_t>(screen_height_) -
                               kTaskbarHeight - window.frame.height));
            window.restore_frame = window.frame;
        }
        if (!windows_[index].visible) {
            focusWindowByKind(WindowKind::Doom);
        }
        title_changed = true;
    }
    // Called on every submitted frame; only repaint the chrome when
    // the window appears or its title changes. Frame damage itself
    // is handled by the caller.
    if (title_changed) {
        requestRender(fullScreenDamageRect());
    }
}

void Desktop::hideClientWindow() {
    const int32_t index = findWindowByKind(WindowKind::Doom);
    if (index < 0 || !windows_[index].visible) {
        return;
    }
    windows_[index].visible = false;
    windows_[index].focused = false;
    windows_[index].minimized = false;
    focusWindowByKind(WindowKind::Terminal);
    requestRender(fullScreenDamageRect());
}

bool Desktop::clientPointer(int32_t& x, int32_t& y) const {
    const int32_t index = findWindowByKind(WindowKind::Doom);
    if (index < 0 || !windows_[index].visible || !windows_[index].focused ||
        windows_[index].minimized || windows_[index].closing) {
        return false;
    }
    DisplayClientFrame frame;
    if (!displayClientFrame(frame)) {
        return false;
    }
    const Rect destination = clientFrameDestination(
        windows_[index].frame, frame.width, frame.height,
        displayClientRawChrome());
    if (destination.width <= 0 || destination.height <= 0 ||
        !containsPoint(destination, cursor_x_, cursor_y_)) {
        return false;
    }
    x = (cursor_x_ - destination.x) * static_cast<int32_t>(frame.width) /
        destination.width;
    y = (cursor_y_ - destination.y) * static_cast<int32_t>(frame.height) /
        destination.height;
    return true;
}

bool Desktop::clientWindowFocused() const {
    const int32_t index = findWindowByKind(WindowKind::Doom);
    return index >= 0 && windows_[index].visible && windows_[index].focused;
}

Rect Desktop::clientWindowDamageRect() const {
    const int32_t index = findWindowByKind(WindowKind::Doom);
    if (index < 0 || !windows_[index].visible || windows_[index].minimized) {
        return {0, 0, 0, 0};
    }
    return windowDamageRect(windows_[index].frame);
}


} // namespace sagami::kernel
