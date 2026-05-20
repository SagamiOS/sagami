#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeVmwareGuest();
[[nodiscard]] bool vmwareGuestAvailable();
[[nodiscard]] bool vmwareGuestPollDisplayChange(uint32_t current_width, uint32_t current_height);

} // namespace sagami::kernel