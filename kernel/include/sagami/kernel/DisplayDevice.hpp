#pragma once

#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct DisplayModeInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t pitch = 0;
    uint32_t bpp = 0;
    uint32_t framebuffer_size = 0;
};

enum class DisplayCommandType : uint32_t {
    PageFlip = 1,
    // Submit a tightly packed width*height 0xAARRGGBB frame for the
    // desktop to composite inside a window instead of taking over
    // the whole screen (x/y are unused).
    WindowFrame = 2,
};

struct DisplayCommand {
    uint32_t type = 0;
    uint32_t buffer_fd = 0;
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
};

enum class DisplayEventType : uint32_t {
    VBlank = 1,
    PageFlipComplete = 2,
};

struct DisplayEvent {
    uint32_t type = 0;
    uint32_t sequence = 0;
};

void initializeDisplayDevice(const FramebufferInfo& info);
File* displayDeviceFile();
void displayDeviceOnVBlank();

// Latest WindowFrame submitted by a userland client, for the desktop
// compositor. pixels stays valid until the next submission; sequence
// increases with every accepted frame (0 = none yet).
struct DisplayClientFrame {
    const uint32_t* pixels = nullptr;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t sequence = 0;
};

bool displayClientFrame(DisplayClientFrame& frame);
uint32_t displayClientFrameSequence();

} // namespace sagami::kernel
