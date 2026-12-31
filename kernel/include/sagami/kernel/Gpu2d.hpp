#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

// CPU 2D primitives shared by the BasicRender software
// renderer and the BasicDisplay present path.
//
// This is software rendering on the CPU. It is not GPU
// acceleration, and nothing here claims otherwise: no GPU is
// initialised, so there is no blitter to submit to. The point
// of isolating these operations is that a future Intel/NVIDIA
// blitter can replace them behind the BasicRender interface
// without touching the desktop, while the CPU path remains the
// guaranteed fallback (the same role Microsoft's Basic Render
// Driver plays when no vendor driver is available).
//
// All functions are pure memory operations and host-testable.

// Intersect `rect` with the surface [0,width)x[0,height) and
// with `clip`, using 64-bit arithmetic so hostile/huge rect
// coordinates cannot overflow into a valid-looking region.
// Returns a rect with width/height <= 0 when nothing remains.
[[nodiscard]] Rect clipRectToSurface(Rect rect, uint32_t width,
                                     uint32_t height, Rect clip);

// Fill `count` 32-bit pixels. Uses 64-bit paired stores when
// the destination alignment allows.
void fillPixels32(uint32_t* destination, uint32_t pixel,
                  size_t count);

// Copy a clipped rectangle between 32bpp surfaces with
// independent pitches. Handles overlapping source/destination
// (same-surface scroll) by choosing the row order that cannot
// overwrite rows still to be read; within a row, overlapping
// ranges are copied in the safe direction.
void copyRect32(uint8_t* destination, uint32_t destination_pitch,
                const uint8_t* source, uint32_t source_pitch,
                uint32_t width, uint32_t height, Rect rect,
                Rect clip);

// Exact replacement for value / 255 for value <= 255*255,
// without a division. Verified exhaustively in the host tests.
[[nodiscard]] inline uint32_t divideBy255(uint32_t value) {
    return (value + (value >> 8) + 1u) >> 8;
}

// Alpha-blend one packed destination pixel toward `color`.
// Channel scaling follows the surface layout, matching
// Framebuffer::pack/unpack semantics.
[[nodiscard]] uint32_t blendPixel32(uint32_t destination,
                                    Rgba color, uint8_t alpha,
                                    const PixelLayout& layout);
[[nodiscard]] uint32_t packPixel32(Rgba color,
                                   const PixelLayout& layout);
[[nodiscard]] Rgba unpackPixel32(uint32_t pixel,
                                 const PixelLayout& layout);

} // namespace sagami::kernel
