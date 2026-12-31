#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/WindowManager.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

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

    if (window.kind == WindowKind::Doom && displayClientRawChrome()) {
        // The frame carries its own decoration: caption buttons are
        // the client's, the caption strip (minus the buttons at the
        // right) drags the window, and the outer edge resizes it.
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
        if (bottom) return HitTarget::BorderBottom;
        if (cursor_y_ < frame.y + 30 &&
            cursor_x_ < frame.x + frame.width - 150) {
            return HitTarget::Titlebar;
        }
        return HitTarget::Client;
    }

    const Rect close_button {frame.x + chrome::buttonX(frame.width, 0), frame.y + chrome::kButtonTop, kButtonSize, kButtonSize};
    const Rect max_button {frame.x + chrome::buttonX(frame.width, 1), frame.y + chrome::kButtonTop, kButtonSize, kButtonSize};
    const Rect min_button {frame.x + chrome::buttonX(frame.width, 2), frame.y + chrome::kButtonTop, kButtonSize, kButtonSize};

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
    // Modal windows block activation of others (Windows behaviour);
    // the modal window itself takes focus instead.
    bool modal_flags[16] {};
    bool visible_flags[16] {};
    bool topmost_flags[16] {};
    const uint32_t count = window_count < 16 ? window_count : 16;
    for (uint32_t i = 0; i < count; ++i) {
        modal_flags[i] = windows_[i].modal;
        visible_flags[i] = windows_[i].visible && !windows_[i].minimized;
        topmost_flags[i] = windows_[i].topmost;
    }
    const int32_t blocker =
        wm::modalBlocker(modal_flags, visible_flags, count, index);
    if (blocker >= 0) {
        index = static_cast<uint32_t>(blocker);
    }

    WindowModel selected = windows_[index];
    const bool opening = !selected.visible || selected.minimized || selected.closing;
    if (opening) {
        beginOpenAnimation(selected);
    }
    for (uint32_t i = 0; i < window_count; ++i) {
        windows_[i].focused = false;
    }

    // Raise within its band: normal windows stay below topmost ones.
    const uint32_t insert =
        wm::raiseInsertionIndex(topmost_flags, count, index);
    for (uint32_t i = index; i + 1 < window_count; ++i) {
        windows_[i] = windows_[i + 1];
    }
    for (uint32_t i = window_count - 1; i > insert; --i) {
        windows_[i] = windows_[i - 1];
    }
    windows_[insert] = selected;
    windows_[insert].visible = true;
    windows_[insert].minimized = false;
    windows_[insert].focused = true;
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
    if (item >= 0 && item < 8) {
        focusWindowByKind(kAppEntries[item].kind);
    } else if (item >= 8 && item < kContextMenuItems) {
        launchPythonApp(item - 8);
    }
    return true;
}

void Desktop::launchPythonApp(int32_t index) {
    if (index < 0 || index >= kPythonAppCount) {
        return;
    }
    // One client window is shared by DOOM and Python GUI programs;
    // if it is already open, bring it forward instead of queueing a
    // second GUI program behind it.
    const int32_t client = findWindowByKind(WindowKind::Doom);
    if (client >= 0 && windows_[client].visible &&
        !windows_[client].closing) {
        focusWindowByKind(WindowKind::Doom);
        return;
    }
    requestPythonAppLaunch(index);
    focusWindowByKind(WindowKind::Terminal);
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
    window.frame = {0, chrome::kTopbarHeight, static_cast<int32_t>(screen_width_),
                    static_cast<int32_t>(screen_height_) - chrome::kTopbarHeight - kTaskbarHeight};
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

    const int32_t work_top = chrome::kTopbarHeight;
    const int32_t work_height = static_cast<int32_t>(screen_height_) - work_top - kTaskbarHeight;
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
        window.frame.y = clampInt(window.frame.y, chrome::kTopbarHeight,
                                  maxInt(chrome::kTopbarHeight,
                                         static_cast<int32_t>(screen_height_) - kTaskbarHeight - window.frame.height));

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
    // Keep the frame inside the work area (below the topbar,
    // above the taskbar).
    if (frame.x < 0) frame.x = 0;
    if (frame.y < chrome::kTopbarHeight) frame.y = chrome::kTopbarHeight;
    if (frame.x + frame.width > static_cast<int32_t>(screen_width_)) {
        frame.width = static_cast<int32_t>(screen_width_) - frame.x;
    }
    const int32_t work_bottom = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    if (frame.y + frame.height > work_bottom) {
        frame.height = work_bottom - frame.y;
    }

    window.frame = frame;
}


} // namespace sagami::kernel
