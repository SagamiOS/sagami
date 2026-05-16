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

} // namespace sagami::kernel
