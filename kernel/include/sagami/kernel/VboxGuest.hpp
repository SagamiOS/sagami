#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeVboxGuest();
[[nodiscard]] bool vboxGuestAvailable();
[[nodiscard]] bool vboxGuestPollDisplayChange(uint32_t current_width, uint32_t current_height);

} // namespace sagami::kernel
