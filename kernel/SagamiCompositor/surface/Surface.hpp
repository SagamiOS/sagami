#pragma once

// Surface: non-owning premultiplied-alpha pixel views over
// caller-owned memory (never allocates, never frees), pixel
// formats and format conversion. See docs/compositor.md for
// the ownership rules.

#include "SagamiCompositor/compositor/Status.hpp"
#include "sagami/kernel/Framebuffer.hpp"

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel::compositor {

// ----------------------------------------------------------------
// surface: pixel formats and premultiplied colour
// ----------------------------------------------------------------

// 32bpp formats. The name lists channels from the most
// significant byte of the uint32_t value to the least, so
// Argb8888 is 0xAARRGGBB in a register (which is B,G,R,A byte
// order in little-endian memory, the usual framebuffer layout).
// X channels are ignored on read (alpha reads as 255) and
// written as 0xFF. Colour channels are premultiplied by alpha
// in every format that carries alpha; see PremultipliedPixel.
enum class PixelFormat : uint8_t {
    Argb8888 = 0, // 0xAARRGGBB, canonical internal format
    Bgra8888,     // 0xBBGGRRAA
    Rgba8888,     // 0xRRGGBBAA
    Abgr8888,     // 0xAABBGGRR
    Xrgb8888,     // 0xFFRRGGBB, opaque
    Bgrx8888,     // 0xBBGGRRFF, opaque
};

[[nodiscard]] bool formatHasAlpha(PixelFormat format);
[[nodiscard]] const char* formatName(PixelFormat format);

// Premultiplied colour: each colour channel is already scaled
// by alpha/255, so r,g,b <= a always holds. Compositing works
// in this space because Source Over is then a plain
// src + dst*(1-src.a) per channel with no division.
struct PremultipliedPixel {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
    uint8_t a = 0;
    [[nodiscard]] bool operator==(const PremultipliedPixel&) const = default;
};

// Straight (non-premultiplied) Rgba <-> premultiplied.
[[nodiscard]] PremultipliedPixel premultiply(Rgba color);
[[nodiscard]] Rgba unpremultiply(PremultipliedPixel pixel);

[[nodiscard]] uint32_t packPixel(PremultipliedPixel pixel,
                                 PixelFormat format);
[[nodiscard]] PremultipliedPixel unpackPixel(uint32_t value,
                                             PixelFormat format);
// Convert one packed pixel between formats. Going to an X
// format drops alpha (colour is unpremultiplied first so the
// visible colour survives); coming from an X format alpha is
// 255. Between alpha formats the premultiplied values are
// preserved exactly.
[[nodiscard]] uint32_t convertPixel(uint32_t value,
                                    PixelFormat from,
                                    PixelFormat to);

// Non-owning view over caller-owned 32bpp pixels.
// stride_pixels is the row length in pixels (>= width); the
// padding between width and stride is never touched.
struct Surface {
    uint32_t* pixels = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t stride_pixels = 0;
    PixelFormat format = PixelFormat::Argb8888;

    [[nodiscard]] bool valid() const;
    // Checked byte size of the backing buffer this view needs,
    // or 0 when the geometry is invalid / would overflow.
    [[nodiscard]] size_t byteSize() const;
    [[nodiscard]] Rect bounds() const {
        return {0, 0, static_cast<int32_t>(width),
                static_cast<int32_t>(height)};
    }
};

// Validate geometry and build a view. Rejects null buffers,
// zero/oversized dimensions (16384 cap, matching the
// framebuffer), stride < width and overflowing sizes.
[[nodiscard]] Status makeSurface(uint32_t* pixels, uint32_t width,
                                 uint32_t height,
                                 uint32_t stride_pixels,
                                 PixelFormat format, Surface& out);
// Tight-packed convenience form (stride == width).
[[nodiscard]] Status makeSurface(uint32_t* pixels, uint32_t width,
                                 uint32_t height,
                                 PixelFormat format, Surface& out);

// Bounds-checked canonical access; out-of-bounds reads return
// transparent black and writes are dropped.
[[nodiscard]] PremultipliedPixel surfacePixel(const Surface& surface,
                                              int32_t x, int32_t y);
void setSurfacePixel(Surface& surface, int32_t x, int32_t y,
                     PremultipliedPixel pixel);

// Fill / blend a clipped rect with a straight colour.
void clearSurface(Surface& surface, Rgba color);
void fillSurfaceRect(Surface& surface, Rect rect, Rgba color);
void blendSurfaceRect(Surface& surface, Rect rect, Rgba color);

// Convert a region between surfaces of (possibly) different
// formats. The region is clipped to both surfaces; source and
// destination coordinates are the same. In-place conversion
// (same buffer) is safe because each pixel is read before it
// is written.
[[nodiscard]] Status convertSurfaceRegion(Surface& destination,
                                          const Surface& source,
                                          Rect rect);

} // namespace sagami::kernel::compositor
