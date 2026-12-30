#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

// Copying between kernel and user memory. Every page of the user range
// must be present and user-accessible (and writable for copyToUser);
// anything else fails instead of faulting in the kernel. The range must
// also lie inside the user window, so kernel and device addresses are
// rejected even though the identity map makes them reachable.
bool copyFromUser(void* kernel_destination, uintptr_t user_source, size_t length);
bool copyToUser(uintptr_t user_destination, const void* kernel_source, size_t length);
bool copyUserString(uintptr_t user_source, char* out, uint32_t out_capacity);

} // namespace sagami::kernel
