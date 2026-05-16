#include "sagami/compositor/WindowManager.hpp"

#include <iostream>
#include <memory>

namespace {

class DemoSurface final : public sagami::compositor::Surface {};

void printWindows(const sagami::compositor::WindowManager& manager) {
    for (const auto& window : manager.windows()) {
        const auto frame = window->frame();
        std::cout << window->id() << " "
                  << window->title() << " "
                  << frame.x << "," << frame.y << " "
                  << frame.width << "x" << frame.height;

        if (window->focused()) {
            std::cout << " focused";
        }
        if (window->state() == sagami::compositor::WindowState::Maximized) {
            std::cout << " maximized";
        }
        if (window->state() == sagami::compositor::WindowState::Minimized) {
            std::cout << " minimized";
        }
        std::cout << "\n";
    }
}

} // namespace

int main() {
    using namespace sagami::compositor;

    WindowManager manager {Theme {}};
    auto surface = std::make_shared<DemoSurface>();

    auto terminal = manager.createWindow("Terminal", {80, 90, 520, 320}, surface);
    manager.createWindow("Files", {340, 160, 560, 360}, surface);

    manager.pointerDown({terminal->frame().x + 40, terminal->frame().y + 12});
    manager.pointerMove({220, 170});
    manager.pointerUp({220, 170});

    manager.toggleMaximized(terminal->id());

    printWindows(manager);
    return 0;
}
