#include "sagami/compositor/Renderer.hpp"

namespace sagami::compositor {

class SoftwareRenderer final : public Renderer {
public:
    void beginFrame(Size size) override {
        size_ = size;
    }

    void drawDesktop(const Theme&) override {
        // TODO: Fill the framebuffer with a vertical gradient.
    }

    void drawTaskbar(const Theme&, const std::vector<std::shared_ptr<Window>>&) override {
        // TODO: Draw Linux-like taskbar with focused/minimized window entries.
    }

    void drawWindow(const Theme&, const Window&) override {
        // TODO: Draw shadow, border, titlebar buttons, and client buffer.
    }

    void drawCursor(Point) override {
        // TODO: Draw software cursor until hardware cursor plane exists.
    }

    void endFrame() override {
        // TODO: Submit or page-flip the completed framebuffer.
    }

private:
    Size size_;
};

} // namespace sagami::compositor
