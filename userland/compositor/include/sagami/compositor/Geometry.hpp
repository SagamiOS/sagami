#pragma once

#include <algorithm>
#include <cstdint>

namespace sagami::compositor {

struct Point {
    int32_t x = 0;
    int32_t y = 0;
};

struct Size {
    int32_t width = 0;
    int32_t height = 0;
};

struct Rect {
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = 0;
    int32_t height = 0;

    [[nodiscard]] int32_t right() const { return x + width; }
    [[nodiscard]] int32_t bottom() const { return y + height; }

    [[nodiscard]] bool contains(Point point) const {
        return point.x >= x && point.y >= y && point.x < right() && point.y < bottom();
    }

    [[nodiscard]] Rect inset(int32_t value) const {
        return {
            x + value,
            y + value,
            std::max<int32_t>(0, width - value * 2),
            std::max<int32_t>(0, height - value * 2),
        };
    }
};

} // namespace sagami::compositor
