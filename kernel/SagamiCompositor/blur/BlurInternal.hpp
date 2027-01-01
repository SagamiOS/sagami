#pragma once

// Internal blur helper shared with shadow (which blurs its
// silhouette). Not public API.

#include "SagamiCompositor/blur/Blur.hpp"

#include <stdint.h>

namespace sagami::kernel::compositor::detail {

inline uint32_t clampRadius(uint32_t radius) {
    return radius > max_blur_radius ? max_blur_radius : radius;
}

} // namespace sagami::kernel::compositor::detail
