#pragma once

#include "sagami/kernel/Multiboot.hpp"

#include <stdint.h>

namespace sagami::kernel {

void initializeAcpiPower(const Multiboot2Info* multiboot_info);
[[nodiscard]] bool acpiPowerReady();
bool acpiPowerOff();

} // namespace sagami::kernel
