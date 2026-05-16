#pragma once

#include "Geometry.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace sagami::compositor {

enum class WindowState {
    Normal,
    Minimized,
    Maximized,
    Fullscreen,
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

struct WindowVisual {
    float opacity = 0.96f;
    bool blur_behind = true;
    float blur_radius = 18.0f;
    bool shadow = true;
};

class Surface {
public:
    virtual ~Surface() = default;
};

class Window {
public:
    Window(uint64_t id, std::string title, Rect frame, std::shared_ptr<Surface> surface);

    [[nodiscard]] uint64_t id() const { return id_; }
    [[nodiscard]] const std::string& title() const { return title_; }
    [[nodiscard]] Rect frame() const { return frame_; }
    [[nodiscard]] WindowState state() const { return state_; }
    [[nodiscard]] const WindowVisual& visual() const { return visual_; }

    void setFrame(Rect frame);
    void setFocused(bool focused);
    void minimize();
    void toggleMaximized(Rect work_area);
    void restore();

    [[nodiscard]] bool focused() const { return focused_; }
    [[nodiscard]] Rect clientRect(int32_t titlebar_height, int32_t border_width) const;
    [[nodiscard]] HitTarget hitTest(Point point, int32_t titlebar_height, int32_t border_width, int32_t button_size) const;

private:
    uint64_t id_ = 0;
    std::string title_;
    Rect frame_;
    Rect restore_frame_;
    std::shared_ptr<Surface> surface_;
    WindowState state_ = WindowState::Normal;
    WindowVisual visual_;
    bool focused_ = false;
};

} // namespace sagami::compositor
