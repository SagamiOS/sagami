#pragma once

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Gpu2d.hpp"

#include <stdint.h>

namespace sagami::kernel {

// BasicRender: the render-device layer, modelled on the role
// of Microsoft's Basic Render Driver.
//
// Rendering and display are separate systems here, as they are
// in Windows: BasicDisplay (BasicDisplay.hpp) owns scanout and
// mode information, BasicRender owns drawing. Either can be
// replaced independently -- a future Intel/NVIDIA hardware
// renderer can draw while BasicDisplay still presents, and a
// future native display driver can scan out buffers the
// software renderer drew.
//
// Today the only available renderer is the software one: CPU
// fill/blend/blit over the framebuffer. It is registered as
// "Sagami Basic Render (software)" with
// hardware_accelerated=false, and the Intel/NVIDIA hardware
// renderers are registered as unavailable with the reason
// (GPU not initialised / detection only). Selection picks the
// highest-priority available renderer, so the software path is
// the guaranteed fallback and a hardware renderer only takes
// over once it actually initialises -- never on a claim.

enum class RenderBackendKind : uint8_t {
    SoftwareBasic = 0,
    IntelHardware,
    NvidiaHardware,
};

struct RenderDriverInfo {
    const char* name = "";
    RenderBackendKind kind = RenderBackendKind::SoftwareBasic;
    int32_t priority = 0; // higher wins when available
    bool available = false;
    bool hardware_accelerated = false;
    const char* status = ""; // why available / why not
};

// Pure selection: index of the highest-priority available
// driver, or -1 when none is available. Host-testable.
[[nodiscard]] int32_t selectRenderDriver(
    const RenderDriverInfo* drivers, uint32_t count);

// Build the registry from current GPU state, select the active
// renderer and log the outcome. The software renderer is
// always available, so selection cannot fail.
void initializeBasicRender();
[[nodiscard]] uint32_t basicRenderDriverCount();
[[nodiscard]] bool basicRenderDriverAt(uint32_t index,
                                       RenderDriverInfo& out);
[[nodiscard]] const RenderDriverInfo& basicRenderActiveDriver();
[[nodiscard]] bool basicRenderHardwareAccelerated();

// Drawing operations routed through the active renderer.
// With the software renderer these are the CPU 2D primitives;
// a hardware renderer would submit blitter commands here
// instead, with the same clipping contract.
void basicRenderFillRect(uint8_t* buffer, uint32_t pitch,
                         uint32_t width, uint32_t height,
                         Rect clip, Rect rect, uint32_t pixel);
void basicRenderBlendRect(uint8_t* buffer, uint32_t pitch,
                          uint32_t width, uint32_t height,
                          Rect clip, Rect rect, Rgba color,
                          uint8_t alpha,
                          const PixelLayout& layout);
void basicRenderCopyRect(uint8_t* destination,
                         uint32_t destination_pitch,
                         const uint8_t* source,
                         uint32_t source_pitch, uint32_t width,
                         uint32_t height, Rect clip, Rect rect);

} // namespace sagami::kernel
