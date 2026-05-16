#pragma once

#include <stdint.h>

namespace sagami::kernel {

enum class CursorKind : uint32_t {
    NormalSelect,
    Busy,
    WorkingInBackground,
    Move,
    HorizontalResize,
    VerticalResize,
    DiagonalResize1,
    DiagonalResize2,
};

struct CursorBitmap {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t hotspot_x = 0;
    uint32_t hotspot_y = 0;
    const uint32_t* pixels = nullptr;
};

const CursorBitmap& cursorBitmap(CursorKind kind);

} // namespace sagami::kernel
