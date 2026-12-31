#include "sagami/kernel/BasicDisplay.hpp"

#include "sagami/kernel/Gpu2d.hpp"

#ifndef SAGAMI_HOST_TEST
#include "sagami/kernel/IntelGpuInit.hpp"
#include "sagami/kernel/NvidiaGpu.hpp"
#include "sagami/kernel/Serial.hpp"
#endif

namespace sagami::kernel {
namespace {

DisplayDriverInfo g_drivers[5] {};
uint32_t g_driver_count = 0;
int32_t g_active = -1;

#ifndef SAGAMI_HOST_TEST
DisplayBackendKind kindForBackend(VideoBackend backend) {
    switch (backend) {
    case VideoBackend::Bga:
    case VideoBackend::VirtualBoxBga:
    case VideoBackend::QemuBgaMmio:
        return DisplayBackendKind::VirtualBga;
    case VideoBackend::VmwareSvga:
        return DisplayBackendKind::VirtualSvga;
    default:
        return DisplayBackendKind::FirmwareFramebuffer;
    }
}
#endif

} // namespace

int32_t selectDisplayDriver(const DisplayDriverInfo* drivers,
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

void initializeBasicDisplay() {
    g_driver_count = 0;
#ifndef SAGAMI_HOST_TEST
    const VideoBackend backend = videoBackend();
    const bool ready = videoDriverReady();
    g_drivers[g_driver_count++] = {
        "Sagami Basic Display (firmware/virtual framebuffer)",
        kindForBackend(backend), 0, ready,
        videoModeSettingSupported(),
        ready ? videoBackendName()
              : "no usable firmware framebuffer"};
    const bool intel_present =
        intelGpuInitReport().state !=
        IntelGpuInitState::NotPresent;
    g_drivers[g_driver_count++] = {
        "Intel native display driver",
        DisplayBackendKind::IntelNative, 100, false, true,
        intel_present ? "GPU not initialised (no modesetting); "
                        "Basic Display fallback in use"
                      : "no Intel GPU detected"};
    g_drivers[g_driver_count++] = {
        "NVIDIA native display driver",
        DisplayBackendKind::NvidiaNative, 100, false, true,
        nvidiaGpuCount() > 0
            ? "detection only (no modesetting); Basic Display "
              "fallback in use"
            : "no NVIDIA GPU detected"};
#endif
    g_active = selectDisplayDriver(g_drivers, g_driver_count);
#ifndef SAGAMI_HOST_TEST
    serialWrite("basic-display: active=");
    serialWrite(g_active >= 0 ? g_drivers[g_active].name
                              : "none (no usable framebuffer)");
    serialWrite(" backend=");
    serialWrite(videoBackendName());
    serialWrite(" modeset=");
    serialWrite(videoModeSettingSupported() ? "virtual-adapter"
                                            : "firmware-only");
    serialWrite("\n");
#endif
}

uint32_t basicDisplayDriverCount() {
    return g_driver_count;
}

bool basicDisplayDriverAt(uint32_t index, DisplayDriverInfo& out) {
    if (index >= g_driver_count) {
        return false;
    }
    out = g_drivers[index];
    return true;
}

const DisplayDriverInfo& basicDisplayActiveDriver() {
    static const DisplayDriverInfo kFallback {
        "Sagami Basic Display (firmware/virtual framebuffer)",
        DisplayBackendKind::FirmwareFramebuffer, 0, false, false,
        "not initialised"};
    return g_active >= 0 ? g_drivers[g_active] : kFallback;
}

VideoMode basicDisplayCurrentMode() {
#ifdef SAGAMI_HOST_TEST
    return {};
#else
    return currentVideoMode();
#endif
}

bool basicDisplayModeSettingSupported() {
#ifdef SAGAMI_HOST_TEST
    return false;
#else
    return videoModeSettingSupported();
#endif
}

bool basicDisplaySetMode(uint32_t width, uint32_t height,
                         uint32_t bpp) {
#ifdef SAGAMI_HOST_TEST
    (void)width;
    (void)height;
    (void)bpp;
    return false;
#else
    return setVideoMode(width, height, bpp);
#endif
}

void basicDisplayPresent(uint8_t* scanout, uint32_t scanout_pitch,
                         const uint8_t* source,
                         uint32_t source_pitch, uint32_t width,
                         uint32_t height) {
    // Only the visible pixels are copied: pitch padding is not
    // part of the picture, and the two pitches may differ.
    copyRect32(scanout, scanout_pitch, source, source_pitch,
               width, height,
               {0, 0, static_cast<int32_t>(width),
                static_cast<int32_t>(height)},
               {0, 0, static_cast<int32_t>(width),
                static_cast<int32_t>(height)});
}

void basicDisplayPresentRect(uint8_t* scanout,
                             uint32_t scanout_pitch,
                             const uint8_t* source,
                             uint32_t source_pitch, uint32_t width,
                             uint32_t height, Rect clip, Rect rect) {
    copyRect32(scanout, scanout_pitch, source, source_pitch,
               width, height, rect, clip);
}

} // namespace sagami::kernel
