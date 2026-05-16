#pragma once

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Cursor.hpp"
#include "sagami/kernel/Ps2Keyboard.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class WindowKind {
    Terminal,
    Files,
    Settings,
    About,
};

struct WindowModel {
    Rect frame;
    Rect restore_frame;
    const char* title = "";
    WindowKind kind = WindowKind::Terminal;
    bool focused = false;
    bool visible = true;
    bool maximized = false;
    bool minimized = false;
    bool snapped = false;
};

enum class HitTarget {
    None,
    Client,
    Titlebar,
    BorderLeft,
    BorderRight,
    BorderTop,
    BorderBottom,
    CornerTopLeft,
    CornerTopRight,
    CornerBottomLeft,
    CornerBottomRight,
    ButtonMinimize,
    ButtonMaximize,
    ButtonClose,
};

class Desktop {
public:
    Desktop(uint32_t screen_width, uint32_t screen_height);

    void resize(uint32_t screen_width, uint32_t screen_height);
    void moveCursor(int32_t dx, int32_t dy);
    bool handleMouse(int32_t dx, int32_t dy, int32_t wheel, bool left_button, bool right_button);
    void handleKey(Key key);
    void writeTerminal(const char* text, uint32_t length);
    bool consumeRenderRequest();
    void toggleCaret();
    bool animateCursor();
    [[nodiscard]] bool cursorAnimating() const;
    bool updateMovingWindowFromCursor();
    bool updateSelectionFromCursor();
    void render(Framebuffer& framebuffer);
    void renderWithoutDraggedWindow(Framebuffer& framebuffer);
    void renderDraggedWindow(Framebuffer& framebuffer);
    void renderSelection(Framebuffer& framebuffer);
    void renderCursor(Framebuffer& framebuffer);
    [[nodiscard]] Rect cursorDamageRect() const;
    bool consumeDragUnderlayRequest();
    bool consumeDragCommitRequest();
    bool consumeDragDamage(Rect& previous, Rect& current);
    bool consumeSelectionDamage(Rect& previous, Rect& current);
    [[nodiscard]] bool movingWindow() const;
    [[nodiscard]] bool selectingRegion() const;
    bool consumeVideoModeRequest(uint32_t& width, uint32_t& height, uint32_t& bpp);

private:
    enum class AppTheme : uint8_t {
        Light,
        Blue,
        Graphite,
    };

    static constexpr uint32_t terminal_rows = 128;
    static constexpr uint32_t terminal_columns = 96;

    struct TerminalState {
        char lines[terminal_rows][terminal_columns];
        uint32_t cursor_row = 0;
        uint32_t cursor_col = 0;
    };

    TerminalState terminal_ {};
    void putTerminalChar(char c);
    bool handleTerminalEscape(char c);
    void clearTerminal();
    void clearTerminalLine(uint32_t row);
    void scrollTerminal();
    void scrollTerminalToCaret();
    void drawWindowContent(Framebuffer& framebuffer, const WindowModel& window);
    void drawTerminal(Framebuffer& framebuffer, const WindowModel& window);
    void drawFiles(Framebuffer& framebuffer, const WindowModel& window);
    void drawSettings(Framebuffer& framebuffer, const WindowModel& window);
    void drawAbout(Framebuffer& framebuffer, const WindowModel& window);
    void drawContextMenu(Framebuffer& framebuffer);
    void drawTerminalScrollbars(Framebuffer& framebuffer, const WindowModel& window, uint32_t visible_columns, uint32_t visible_rows);
    bool updateTerminalScrollFromCursor(const WindowModel& window);
    bool updateTerminalBlockFromCursor(const WindowModel& window);
    bool activateSettingsControl(const WindowModel& window);
    [[nodiscard]] CursorKind cursorKind() const;
    [[nodiscard]] CursorKind cursorKindForTarget(HitTarget target) const;
    [[nodiscard]] HitTarget hitTest(const WindowModel& window) const;
    [[nodiscard]] bool rectContains(Rect rect) const;
    void focusWindow(uint32_t index);
    void focusWindowByKind(WindowKind kind);
    [[nodiscard]] int32_t findWindowByKind(WindowKind kind) const;
    bool activateContextMenuItem();
    void toggleMaximized(WindowModel& window);
    void minimizeWindow(WindowModel& window);
    void beginDrag(uint32_t index, HitTarget target);
    bool applyWindowSnap(WindowModel& window);
    void updateSnapPreview();
    [[nodiscard]] Rect snapFrameForCursor(bool& should_snap, bool& maximize) const;
    void beginSelection();
    void updateDrag();
    void updateSelection();
    void applyResize(WindowModel& window);

    uint32_t screen_width_ = 0;
    uint32_t screen_height_ = 0;
    int32_t cursor_x_ = 0;
    int32_t cursor_y_ = 0;
    int32_t cursor_target_x_ = 0;
    int32_t cursor_target_y_ = 0;
    static constexpr uint32_t window_count = 4;
    WindowModel windows_[window_count];
    uint32_t terminal_col_offset_ = 0;
    uint32_t terminal_row_offset_ = 0;
    uint8_t terminal_escape_state_ = 0;
    uint32_t terminal_csi_values_[2] {};
    uint8_t terminal_csi_index_ = 0;
    bool terminal_ansi_output_ = false;
    bool terminal_csi_private_ = false;
    bool terminal_application_mode_ = false;
    bool terminal_block_active_ = false;
    bool terminal_block_dragging_ = false;
    uint32_t terminal_block_start_row_ = 0;
    uint32_t terminal_block_end_row_ = 0;
    uint32_t terminal_block_start_col_ = 0;
    uint32_t terminal_block_end_col_ = 0;
    bool render_requested_ = false;
    bool video_mode_request_pending_ = false;
    uint32_t requested_video_width_ = 0;
    uint32_t requested_video_height_ = 0;
    uint32_t requested_video_bpp_ = 32;
    AppTheme theme_ = AppTheme::Graphite;
    bool cursor_smoothing_enabled_ = true;
    bool terminal_history_enabled_ = true;
    bool caret_visible_ = true;
    bool left_button_ = false;
    bool right_button_ = false;
    bool context_menu_open_ = false;
    Rect context_menu_frame_ {};
    bool dragging_ = false;
    bool drag_underlay_requested_ = false;
    bool drag_commit_requested_ = false;
    bool drag_damage_pending_ = false;
    uint32_t drag_index_ = 0;
    HitTarget drag_target_ = HitTarget::None;
    Rect previous_drag_frame_;
    bool snap_preview_visible_ = false;
    bool previous_snap_preview_visible_ = false;
    Rect snap_preview_frame_;
    Rect previous_snap_preview_frame_;
    int32_t drag_offset_x_ = 0;
    int32_t drag_offset_y_ = 0;
    int32_t drag_start_cursor_x_ = 0;
    int32_t drag_start_cursor_y_ = 0;
    Rect drag_start_frame_;
    bool selecting_ = false;
    bool selection_damage_pending_ = false;
    Rect previous_selection_frame_;
    Rect selection_frame_;
    int32_t selection_start_x_ = 0;
    int32_t selection_start_y_ = 0;
};

extern Desktop* g_desktop;

} // namespace sagami::kernel
