#include "sagami/compositor/Window.hpp"

#include <algorithm>
#include <utility>

namespace sagami::compositor {

Window::Window(uint64_t id, std::string title, Rect frame, std::shared_ptr<Surface> surface)
    : id_(id),
      title_(std::move(title)),
      frame_(frame),
      restore_frame_(frame),
      surface_(std::move(surface)) {}

void Window::setFrame(Rect frame) {
    frame.width = std::max<int32_t>(160, frame.width);
    frame.height = std::max<int32_t>(100, frame.height);
    frame_ = frame;
    if (state_ == WindowState::Normal) {
        restore_frame_ = frame;
    }
}

void Window::setFocused(bool focused) {
    focused_ = focused;
    visual_.opacity = focused ? 0.96f : 0.88f;
}

void Window::minimize() {
    state_ = WindowState::Minimized;
}

void Window::toggleMaximized(Rect work_area) {
    if (state_ == WindowState::Maximized) {
        restore();
        return;
    }

    if (state_ == WindowState::Normal) {
        restore_frame_ = frame_;
    }

    frame_ = work_area;
    state_ = WindowState::Maximized;
}

void Window::restore() {
    frame_ = restore_frame_;
    state_ = WindowState::Normal;
}

Rect Window::clientRect(int32_t titlebar_height, int32_t border_width) const {
    return {
        frame_.x + border_width,
        frame_.y + titlebar_height,
        frame_.width - border_width * 2,
        frame_.height - titlebar_height - border_width,
    };
}

HitTarget Window::hitTest(Point point, int32_t titlebar_height, int32_t border_width, int32_t button_size) const {
    if (state_ == WindowState::Minimized || !frame_.contains(point)) {
        return HitTarget::None;
    }

    const bool left = point.x < frame_.x + border_width;
    const bool right = point.x >= frame_.right() - border_width;
    const bool top = point.y < frame_.y + border_width;
    const bool bottom = point.y >= frame_.bottom() - border_width;

    if (top && left) return HitTarget::CornerTopLeft;
    if (top && right) return HitTarget::CornerTopRight;
    if (bottom && left) return HitTarget::CornerBottomLeft;
    if (bottom && right) return HitTarget::CornerBottomRight;
    if (left) return HitTarget::BorderLeft;
    if (right) return HitTarget::BorderRight;
    if (top) return HitTarget::BorderTop;
    if (bottom) return HitTarget::BorderBottom;

    const Rect close_button {frame_.right() - button_size - 6, frame_.y + 4, button_size, button_size};
    const Rect maximize_button {close_button.x - button_size - 6, frame_.y + 4, button_size, button_size};
    const Rect minimize_button {maximize_button.x - button_size - 6, frame_.y + 4, button_size, button_size};

    if (close_button.contains(point)) return HitTarget::ButtonClose;
    if (maximize_button.contains(point)) return HitTarget::ButtonMaximize;
    if (minimize_button.contains(point)) return HitTarget::ButtonMinimize;

    if (point.y < frame_.y + titlebar_height) {
        return HitTarget::Titlebar;
    }

    return HitTarget::Client;
}

} // namespace sagami::compositor
