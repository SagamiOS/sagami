#pragma once

#include "Theme.hpp"
#include "Window.hpp"

#include <memory>
#include <vector>

namespace sagami::compositor {

enum class PointerAction {
    None,
    Move,
    Resize,
};

struct PointerGrab {
    PointerAction action = PointerAction::None;
    uint64_t window_id = 0;
    HitTarget resize_target = HitTarget::None;
    Point start_pointer;
    Rect start_frame;
};

class WindowManager {
public:
    explicit WindowManager(Theme theme);

    std::shared_ptr<Window> createWindow(std::string title, Rect frame, std::shared_ptr<Surface> surface);

    void pointerDown(Point point);
    void pointerMove(Point point);
    void pointerUp(Point point);

    void focus(uint64_t window_id);
    void close(uint64_t window_id);
    void minimize(uint64_t window_id);
    void toggleMaximized(uint64_t window_id);

    [[nodiscard]] const std::vector<std::shared_ptr<Window>>& windows() const { return windows_; }
    [[nodiscard]] Rect workArea() const;

private:
    std::shared_ptr<Window> windowAt(Point point);
    std::shared_ptr<Window> findWindow(uint64_t window_id);
    void raise(uint64_t window_id);
    void applyResize(Window& window, Point point);

    Theme theme_;
    Size screen_size_ {1280, 720};
    uint64_t next_window_id_ = 1;
    std::vector<std::shared_ptr<Window>> windows_;
    PointerGrab grab_;
};

} // namespace sagami::compositor
