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
    // Set the client window title. The write buffer is a
    // DisplayCommand (width = title length in bytes) followed by the
    // title text itself (not NUL terminated, at most 63 bytes kept).
    WindowTitle = 3,
    // The client is done: hide the client window until the next frame.
    WindowClose = 4,
    // Raw chrome mode (width != 0): the client frame already contains
    // its own window decoration (the Win32 runtime draws a Windows 7
    // Aero frame), so the desktop shows the frame as the whole window
    // without its own title bar or status bar.
    WindowChrome = 5,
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
// True between the first frame and a WindowClose command.
bool displayClientActive();
// Title set with WindowTitle ("DOOM" until a client sets one).
const char* displayClientTitle();
// True while the client supplies its own window decoration.
bool displayClientRawChrome();

} // namespace sagami::kernel
