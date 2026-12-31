#pragma once

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/VideoDriver.hpp"

#include <stdint.h>

namespace sagami::kernel {

// BasicDisplay: the display-device layer, modelled on the
// role of Microsoft's Basic Display Adapter.
//
// It guarantees a desktop picture with no vendor GPU driver:
// the firmware GOP/VBE framebuffer (or a virtual BGA/SVGA
// adapter under a hypervisor) is the scanout, and present /
// dirty-rect updates are CPU copies into it. Intel/NVIDIA
// initialisation failure can never take the display away,
// because nothing in this path depends on those drivers.
//
// Display and rendering are independent (see BasicRender.hpp):
// BasicDisplay owns mode information, present and mode
// setting; who drew the pixels is BasicRender's business. A
// future native Intel/NVIDIA display driver registers with a
// higher priority and takes over scanout only after it has
// actually initialised and modeset successfully; until then
// it is listed as unavailable with the reason.

enum class DisplayBackendKind : uint8_t {
    FirmwareFramebuffer = 0, // GOP / VBE / Multiboot
    VirtualBga,              // QEMU/Bochs, VirtualBox
    VirtualSvga,             // VMware
    IntelNative,
    NvidiaNative,
};

struct DisplayDriverInfo {
    const char* name = "";
    DisplayBackendKind kind = DisplayBackendKind::FirmwareFramebuffer;
    int32_t priority = 0; // higher wins when available
    bool available = false;
    bool hardware_modeset = false;
    const char* status = "";
};

// Pure selection: index of the highest-priority available
// driver, or -1 when none is available. Host-testable.
[[nodiscard]] int32_t selectDisplayDriver(
    const DisplayDriverInfo* drivers, uint32_t count);

// Build the registry from the video backend and GPU state,
// select the active display driver and log the outcome.
// Call after initializeVideoDriver() and GPU detection.
void initializeBasicDisplay();
[[nodiscard]] uint32_t basicDisplayDriverCount();
[[nodiscard]] bool basicDisplayDriverAt(uint32_t index,
                                        DisplayDriverInfo& out);
[[nodiscard]] const DisplayDriverInfo& basicDisplayActiveDriver();

// Mode information and setting, delegated to the active
// display path (firmware framebuffer / virtual adapter today).
[[nodiscard]] VideoMode basicDisplayCurrentMode();
[[nodiscard]] bool basicDisplayModeSettingSupported();
bool basicDisplaySetMode(uint32_t width, uint32_t height,
                         uint32_t bpp);

// Present a rendered buffer to scanout: full frame or one
// dirty rectangle. CPU copy today; a native display driver
// would flip/scan out here instead, same contract.
void basicDisplayPresent(uint8_t* scanout, uint32_t scanout_pitch,
                         const uint8_t* source,
                         uint32_t source_pitch, uint32_t width,
                         uint32_t height);
void basicDisplayPresentRect(uint8_t* scanout,
                             uint32_t scanout_pitch,
                             const uint8_t* source,
                             uint32_t source_pitch, uint32_t width,
                             uint32_t height, Rect clip, Rect rect);

} // namespace sagami::kernel
