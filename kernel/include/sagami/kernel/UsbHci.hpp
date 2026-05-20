#pragma once

#include <stdint.h>

namespace sagami::kernel {

void initializeUsbHci();
bool usbHciAvailable();

} // namespace sagami::kernel