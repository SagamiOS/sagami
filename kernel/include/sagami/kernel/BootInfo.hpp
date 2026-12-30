#pragma once

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Multiboot.hpp"

namespace sagami::kernel {

// Finds the framebuffer tag in the Multiboot2 information structure.
bool findFramebufferInfo(const Multiboot2Info* info, FramebufferInfo& out);

} // namespace sagami::kernel
