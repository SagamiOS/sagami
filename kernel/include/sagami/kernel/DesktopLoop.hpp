#pragma once

#include "sagami/kernel/Framebuffer.hpp"

namespace sagami::kernel {

// Runs the desktop: first render, init process, interrupt setup and
// the compositor loop. Returns false when the framebuffer is unusable
// so the caller can fall back to VGA text. Does not return on success.
bool runDesktopLoop(FramebufferInfo fb_info);

} // namespace sagami::kernel
