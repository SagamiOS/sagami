#pragma once

#include "Geometry.hpp"
#include "Theme.hpp"
#include "Window.hpp"

namespace sagami::compositor {

class EffectPipeline {
public:
    virtual ~EffectPipeline() = default;

    virtual void drawShadow(const Rect& frame, const Theme& theme) = 0;
    virtual void drawBlurBehind(const Rect& frame, float radius) = 0;
    virtual void drawTranslucentFrame(const Window& window, const Theme& theme) = 0;
};

} // namespace sagami::compositor
