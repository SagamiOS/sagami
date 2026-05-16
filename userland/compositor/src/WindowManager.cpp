#include "sagami/compositor/WindowManager.hpp"

#include <algorithm>
#include <utility>

namespace sagami::compositor {

WindowManager::WindowManager(Theme theme)
    : theme_(theme) {}

std::shared_ptr<Window> WindowManager::createWindow(std::string title, Rect frame, std::shared_ptr<Surface> surface) {
    auto window = std::make_shared<Window>(next_window_id_++, std::move(title), frame, std::move(surface));
    windows_.push_back(window);
    focus(window->id());
    return window;
}

void WindowManager::pointerDown(Point point) {
    auto window = windowAt(point);
    if (!window) {
        return;
    }

    focus(window->id());

    const HitTarget target = window->hitTest(point, theme_.titlebar_height, theme_.border_width, theme_.button_size);
    if (target == HitTarget::ButtonClose) {
        close(window->id());
        return;
    }
    if (target == HitTarget::ButtonMinimize) {
        minimize(window->id());
        return;
    }
    if (target == HitTarget::ButtonMaximize) {
        toggleMaximized(window->id());
        return;
    }

    grab_.window_id = window->id();
    grab_.start_pointer = point;
    grab_.start_frame = window->frame();
    grab_.resize_target = target;

    if (target == HitTarget::Titlebar) {
        grab_.action = PointerAction::Move;
    } else if (target != HitTarget::Client && target != HitTarget::None) {
        grab_.action = PointerAction::Resize;
    }
}

void WindowManager::pointerMove(Point point) {
    if (grab_.action == PointerAction::None) {
        return;
    }

    auto window = findWindow(grab_.window_id);
    if (!window) {
        grab_ = {};
        return;
    }

    if (grab_.action == PointerAction::Move) {
        const int32_t dx = point.x - grab_.start_pointer.x;
        const int32_t dy = point.y - grab_.start_pointer.y;
        Rect frame = grab_.start_frame;
        frame.x += dx;
        frame.y += dy;
        window->setFrame(frame);
        return;
    }

    applyResize(*window, point);
}

void WindowManager::pointerUp(Point) {
    grab_ = {};
}

void WindowManager::focus(uint64_t window_id) {
    for (auto& window : windows_) {
        window->setFocused(window->id() == window_id);
    }
    raise(window_id);
}

void WindowManager::close(uint64_t window_id) {
    windows_.erase(
        std::remove_if(windows_.begin(), windows_.end(), [window_id](const auto& window) {
            return window->id() == window_id;
        }),
        windows_.end());
}

void WindowManager::minimize(uint64_t window_id) {
    if (auto window = findWindow(window_id)) {
        window->minimize();
    }
}

void WindowManager::toggleMaximized(uint64_t window_id) {
    if (auto window = findWindow(window_id)) {
        window->toggleMaximized(workArea());
    }
}

Rect WindowManager::workArea() const {
    return {0, theme_.taskbar_height, screen_size_.width, screen_size_.height - theme_.taskbar_height};
}

std::shared_ptr<Window> WindowManager::windowAt(Point point) {
    for (auto it = windows_.rbegin(); it != windows_.rend(); ++it) {
        if ((*it)->state() != WindowState::Minimized && (*it)->frame().contains(point)) {
            return *it;
        }
    }
    return nullptr;
}

std::shared_ptr<Window> WindowManager::findWindow(uint64_t window_id) {
    auto it = std::find_if(windows_.begin(), windows_.end(), [window_id](const auto& window) {
        return window->id() == window_id;
    });
    return it == windows_.end() ? nullptr : *it;
}

void WindowManager::raise(uint64_t window_id) {
    auto it = std::find_if(windows_.begin(), windows_.end(), [window_id](const auto& window) {
        return window->id() == window_id;
    });
    if (it == windows_.end()) {
        return;
    }

    auto window = *it;
    windows_.erase(it);
    windows_.push_back(std::move(window));
}

void WindowManager::applyResize(Window& window, Point point) {
    const int32_t dx = point.x - grab_.start_pointer.x;
    const int32_t dy = point.y - grab_.start_pointer.y;
    Rect frame = grab_.start_frame;

    switch (grab_.resize_target) {
    case HitTarget::BorderLeft:
    case HitTarget::CornerTopLeft:
    case HitTarget::CornerBottomLeft:
        frame.x += dx;
        frame.width -= dx;
        break;
    default:
        break;
    }

    switch (grab_.resize_target) {
    case HitTarget::BorderRight:
    case HitTarget::CornerTopRight:
    case HitTarget::CornerBottomRight:
        frame.width += dx;
        break;
    default:
        break;
    }

    switch (grab_.resize_target) {
    case HitTarget::BorderTop:
    case HitTarget::CornerTopLeft:
    case HitTarget::CornerTopRight:
        frame.y += dy;
        frame.height -= dy;
        break;
    default:
        break;
    }

    switch (grab_.resize_target) {
    case HitTarget::BorderBottom:
    case HitTarget::CornerBottomLeft:
    case HitTarget::CornerBottomRight:
        frame.height += dy;
        break;
    default:
        break;
    }

    window.setFrame(frame);
}

} // namespace sagami::compositor
