#include "sagami/kernel/BasicRender.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/IntelGpuInit.hpp"
#include "sagami/kernel/NvidiaGpu.hpp"
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {
namespace {

RenderDriverInfo g_drivers[3] {};
uint32_t g_driver_count = 0;
int32_t g_active = -1;

} // namespace

int32_t selectRenderDriver(const RenderDriverInfo* drivers,
                           uint32_t count) {
    int32_t best = -1;
    for (uint32_t i = 0; i < count; ++i) {
        if (!drivers[i].available) {
            continue;
        }
        if (best < 0 ||
            drivers[i].priority > drivers[best].priority) {
            best = static_cast<int32_t>(i);
        }
    }
    return best;
}

void initializeBasicRender() {
    g_driver_count = 0;
    g_drivers[g_driver_count++] = {
        "Sagami Basic Render (software)",
        RenderBackendKind::SoftwareBasic, 0, true, false,
        "CPU fill/blend/blit; always available fallback"};
#ifndef SAGAMI_HOST_TEST
    const bool intel_present =
        intelGpuInitReport().state !=
        IntelGpuInitState::NotPresent;
    g_drivers[g_driver_count++] = {
        "Intel GPU renderer (hardware)",
        RenderBackendKind::IntelHardware, 100, false, true,
        intel_present ? "GPU not initialised (no command "
                        "submission); software fallback in use"
                      : "no Intel GPU detected"};
    g_drivers[g_driver_count++] = {
        "NVIDIA GPU renderer (hardware)",
        RenderBackendKind::NvidiaHardware, 100, false, true,
        nvidiaGpuCount() > 0
            ? "detection only (no firmware/command submission); "
              "software fallback in use"
            : "no NVIDIA GPU detected"};
#endif
    g_active = selectRenderDriver(g_drivers, g_driver_count);
#ifndef SAGAMI_HOST_TEST
    serialWrite("basic-render: active=");
    serialWrite(basicRenderActiveDriver().name);
    serialWrite(" hardware-accelerated=");
    serialWrite(basicRenderHardwareAccelerated() ? "yes" : "no");
    serialWrite("\n");
#endif
}

uint32_t basicRenderDriverCount() {
    return g_driver_count;
}

bool basicRenderDriverAt(uint32_t index, RenderDriverInfo& out) {
    if (index >= g_driver_count) {
        return false;
    }
    out = g_drivers[index];
    return true;
}

const RenderDriverInfo& basicRenderActiveDriver() {
    static const RenderDriverInfo kFallback {
        "Sagami Basic Render (software)",
        RenderBackendKind::SoftwareBasic, 0, true, false,
        "CPU fill/blend/blit; always available fallback"};
    return g_active >= 0 ? g_drivers[g_active] : kFallback;
}

bool basicRenderHardwareAccelerated() {
    return basicRenderActiveDriver().hardware_accelerated;
}

void basicRenderFillRect(uint8_t* buffer, uint32_t pitch,
                         uint32_t width, uint32_t height,
                         Rect clip, Rect rect, uint32_t pixel) {
    if (buffer == nullptr) {
        return;
    }
    const Rect clipped = clipRectToSurface(rect, width, height, clip);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height;
         ++y) {
        auto* row = reinterpret_cast<uint32_t*>(
                        buffer + static_cast<size_t>(y) * pitch) +
                    clipped.x;
        fillPixels32(row, pixel,
                     static_cast<size_t>(clipped.width));
    }
}

void basicRenderBlendRect(uint8_t* buffer, uint32_t pitch,
                          uint32_t width, uint32_t height,
                          Rect clip, Rect rect, Rgba color,
                          uint8_t alpha,
                          const PixelLayout& layout) {
    if (buffer == nullptr || alpha == 0) {
        return;
    }
    if (alpha == 255) {
        basicRenderFillRect(buffer, pitch, width, height, clip,
                            rect, packPixel32(color, layout));
        return;
    }
    const Rect clipped = clipRectToSurface(rect, width, height, clip);
    for (int32_t y = clipped.y; y < clipped.y + clipped.height;
         ++y) {
        auto* row = reinterpret_cast<uint32_t*>(
                        buffer + static_cast<size_t>(y) * pitch) +
                    clipped.x;
        for (int32_t x = 0; x < clipped.width; ++x) {
            row[x] = blendPixel32(row[x], color, alpha, layout);
        }
    }
}

void basicRenderCopyRect(uint8_t* destination,
                         uint32_t destination_pitch,
                         const uint8_t* source,
                         uint32_t source_pitch, uint32_t width,
                         uint32_t height, Rect clip, Rect rect) {
    copyRect32(destination, destination_pitch, source,
               source_pitch, width, height, rect, clip);
}

} // namespace sagami::kernel
