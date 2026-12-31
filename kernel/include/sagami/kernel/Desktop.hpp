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
    TaskManager,
    Minesweeper,
    Paint,
    Doom,
};

struct WindowModel {
    Rect frame;
    Rect restore_frame;
    Rect opening_start_frame;
    uint32_t opening_start_tick = 0;
    const char* title = "";
    WindowKind kind = WindowKind::Terminal;
    bool focused = false;
    bool visible = true;
    bool maximized = false;
    bool minimized = false;
    bool snapped = false;
    bool opening = false;
    bool closing = false;
    bool topmost = false;  // always-on-top band (WindowManager)
    bool modal = false;    // blocks activation of other windows
    uint8_t opacity = 255; // compositor alpha for the frame
    uint8_t opening_progress = 255;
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
    bool consumeRenderDamage(Rect& damage);
    void setAnimationTick(uint32_t tick);
    void toggleCaret();
    bool animateCursor();
    bool animateWindows(uint32_t tick);
    bool consumeWindowAnimationDamage(Rect& damage);
    [[nodiscard]] bool cursorAnimating() const;
    bool updateMovingWindowFromCursor();
    bool updateSelectionFromCursor();
    void render(Framebuffer& framebuffer);
    void render(Framebuffer& framebuffer, Rect clip);
    void renderWithoutDraggedWindow(Framebuffer& framebuffer);
    void renderWithoutDraggedWindow(Framebuffer& framebuffer, Rect clip);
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
    void requestForceRender();
    // Client window (DOOM, Python GUI, ...): opened on the first
    // submitted frame, input is routed to the client while focused.
    void showClientWindow();
    void hideClientWindow();
    [[nodiscard]] bool clientWindowFocused() const;
    [[nodiscard]] Rect clientWindowDamageRect() const;
    // Cursor position in client-frame coordinates when the pointer
    // is over the focused client window's frame area.
    [[nodiscard]] bool clientPointer(int32_t& x, int32_t& y) const;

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
    void requestRender(Rect damage);
    [[nodiscard]] Rect fullScreenDamageRect() const;
    [[nodiscard]] Rect terminalCaretDamageRect() const;
    [[nodiscard]] Rect terminalWindowDamageRect() const;
    void drawOpeningWindowPreview(Framebuffer& framebuffer, const WindowModel& window);
    void drawWindowContent(Framebuffer& framebuffer, const WindowModel& window);
    void drawTerminal(Framebuffer& framebuffer, const WindowModel& window);
    void drawFiles(Framebuffer& framebuffer, const WindowModel& window);
    void drawSettings(Framebuffer& framebuffer, const WindowModel& window);
    void drawAbout(Framebuffer& framebuffer, const WindowModel& window);
    void drawTaskManager(Framebuffer& framebuffer, const WindowModel& window);
    void drawPaint(Framebuffer& framebuffer, const WindowModel& window);
    void drawDoom(Framebuffer& framebuffer, const WindowModel& window);
    void drawMinesweeper(Framebuffer& framebuffer, const WindowModel& window);
    void drawDesktopIcons(Framebuffer& framebuffer);
    void drawDesktopIcon(Framebuffer& framebuffer, int32_t index, Rect cell,
                         bool highlighted);
    void drawDraggedIcon(Framebuffer& framebuffer);
    // Desktop icon grid: 8 native apps then 5 Python apps, each in
    // one cell. Dragging moves an icon; releasing snaps it to the
    // nearest free cell. A press released without moving launches
    // the app, as a plain click always has.
    [[nodiscard]] Rect iconRect(int32_t index) const;
    [[nodiscard]] int32_t iconAtCursor() const;
    [[nodiscard]] int32_t iconGridCols() const;
    [[nodiscard]] int32_t iconGridRows() const;
    void beginIconPress(int32_t index);
    bool updateIconDrag();
    void finishIconPress();
    void launchIcon(int32_t index);
    void clampIconPositions();
    void loadIconPositions();
    void saveIconPositions() const;
    void drawTaskbar(Framebuffer& framebuffer);
    void drawContextMenu(Framebuffer& framebuffer);
    void drawTerminalScrollbars(Framebuffer& framebuffer, const WindowModel& window, uint32_t visible_columns, uint32_t visible_rows);
    bool updateTerminalScrollFromCursor(const WindowModel& window);
    bool updateTerminalBlockFromCursor(const WindowModel& window);
    bool activateFilesControl(const WindowModel& window);
    bool openFilesSelection();
    bool goFilesParent();
    bool activateTerminalControl(const WindowModel& window);
    bool activateSettingsControl(const WindowModel& window);
    bool activateAboutControl(const WindowModel& window);
    bool updateAboutDrag(const WindowModel& window);
    bool activateTaskManagerControl(const WindowModel& window);
    bool activatePaintControl(const WindowModel& window);
    bool updatePaintDrag(const WindowModel& window);
    bool activateMinesweeperControl(const WindowModel& window);
    bool handleAppKey(Key key);
    bool activateTaskbarItem();
    [[nodiscard]] CursorKind cursorKind() const;
    [[nodiscard]] CursorKind cursorKindForTarget(HitTarget target) const;
    [[nodiscard]] HitTarget hitTest(const WindowModel& window) const;
    [[nodiscard]] bool rectContains(Rect rect) const;
    void focusWindow(uint32_t index);
    void focusWindowByKind(WindowKind kind);
    [[nodiscard]] int32_t findWindowByKind(WindowKind kind) const;
    void beginOpenAnimation(WindowModel& window);
    void beginCloseAnimation(WindowModel& window);
    [[nodiscard]] Rect animatedWindowFrame(const WindowModel& window) const;
    [[nodiscard]] uint8_t animatedWindowAlpha(const WindowModel& window) const;
    bool activateContextMenuItem();
    void launchPythonApp(int32_t index);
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
    static constexpr uint32_t window_count = 8;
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
    bool render_damage_pending_ = false;
    Rect render_damage_ {};
    bool video_mode_request_pending_ = false;
    uint32_t requested_video_width_ = 0;
    uint32_t requested_video_height_ = 0;
    uint32_t requested_video_bpp_ = 32;
    AppTheme theme_ = AppTheme::Graphite;
    bool cursor_smoothing_enabled_ = false;
    bool cursor_moved_since_last_frame_ = false;
    bool terminal_history_enabled_ = true;
    char file_browser_path_[64] = "/";
    char file_preview_name_[64] {};
    char file_preview_[384] {};
    uint8_t file_status_ = 0; // 0 ready, 1 created, 2 deleted, 3 failed, 4 preview
    uint8_t settings_page_ = 0; // 0 General, 1 Display, 2 Input
    uint32_t animation_tick_ = 0;
    bool window_animation_damage_pending_ = false;
    Rect window_animation_damage_ {};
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
    char client_title_[64] = "DOOM";
    uint32_t client_frame_width_ = 0;
    uint32_t client_frame_height_ = 0;
    // Icon grid cells, native apps in two columns on the left and
    // Python apps along the bottom row, as before dragging existed.
    static constexpr int32_t icon_count = 13;
    int32_t icon_col_[icon_count] {0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 2, 3, 4};
    int32_t icon_row_[icon_count] {0, 1, 2, 3, 0, 1, 2, 3, 7, 7, 7, 7, 7};
    int32_t selected_icon_ = -1;
    int32_t icon_press_index_ = -1; // pressed, maybe about to drag
    bool icon_dragging_ = false;
    int32_t icon_press_cursor_x_ = 0;
    int32_t icon_press_cursor_y_ = 0;
    int32_t icon_drag_offset_x_ = 0; // cursor inside the cell
    int32_t icon_drag_offset_y_ = 0;
    Rect icon_drag_rect_ {};         // floating cell while dragging
    Rect icon_drag_previous_rect_ {};
};

extern Desktop* g_desktop;

} // namespace sagami::kernel
