#pragma once

#include "Theme.hpp"
#include "Window.hpp"

#include <memory>
#include <vector>

namespace sagami::compositor {

class Renderer {
public:
    virtual ~Renderer() = default;

    virtual void beginFrame(Size size) = 0;
    virtual void drawDesktop(const Theme& theme) = 0;
    virtual void drawTaskbar(const Theme& theme, const std::vector<std::shared_ptr<Window>>& windows) = 0;
    virtual void drawWindow(const Theme& theme, const Window& window) = 0;
    virtual void drawCursor(Point point) = 0;
    virtual void endFrame() = 0;
};

} // namespace sagami::compositor
