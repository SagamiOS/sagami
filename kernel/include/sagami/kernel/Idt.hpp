#pragma once

#include "sagami/kernel/Framebuffer.hpp"

#include <stdint.h>

namespace sagami::kernel {

using IrqHandler = void (*)();

void initializeIdt();
void setIrqHandler(uint8_t irq, IrqHandler handler);
// Framebuffer for the kernel-exception screen. On a real PC there
// is usually no serial console, so a fatal exception must say
// something on the display instead of freezing the last frame.
void setPanicFramebuffer(const FramebufferInfo& info);

} // namespace sagami::kernel
