#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeUsbHci();
bool usbHciAvailable();
uint32_t usbControllerCount();

} // namespace sagami::kernel