#pragma once

#include <stddef.h>
#include <stdint.h>

// SVG path parser for Material icons, ported from the hand-written
// no_std parser first made for SagamiOS-Rust (kernel/src/svg.rs) via
// the C port in SagamiLinux (src/wm/svg.c). Material path data is
// 24x24 with M/L/H/V/C/S/Q/T/A/Z commands; curves are flattened to
// polygons and filled with a supersampled scanline rasteriser.
// Freestanding: fixed buffers, no heap, no libm.
namespace sagami::kernel {

struct SvgPoint {
    float x = 0.0f;
    float y = 0.0f;
};

class SvgPath {
public:
    static constexpr size_t kMaxPoints = 4096;
    static constexpr size_t kMaxPolygons = 64;

    // Parse path data scaled to `size` pixels (24 units -> size).
    bool parse(const char* text, int32_t size);
    // Rasterise into a size*size alpha mask (0-255 coverage).
    bool rasterize(int32_t size, uint8_t* alpha) const;

private:
    SvgPoint points_[kMaxPoints] {};
    size_t starts_[kMaxPolygons] {};
    size_t count_ = 0;
    size_t polygons_ = 0;
};

} // namespace sagami::kernel
