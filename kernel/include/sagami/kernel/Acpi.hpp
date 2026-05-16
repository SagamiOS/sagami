#pragma once

#include "sagami/kernel/Multiboot.hpp"

#include <stdint.h>

namespace sagami::kernel {

void initializeAcpiPower(const Multiboot2Info* multiboot_info);
bool acpiPowerOff();

} // namespace sagami::kernel
