#include "sagami/kernel/UserAccess.hpp"

#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {

bool copyFromUser(void* kernel_destination, uintptr_t user_source, size_t length) {
    if (kernel_destination == nullptr ||
        !isUserRangeMapped(user_source, length, false)) {
        return false;
    }
    const auto* source = reinterpret_cast<const uint8_t*>(user_source);
    auto* destination = static_cast<uint8_t*>(kernel_destination);
    for (size_t i = 0; i < length; ++i) {
        destination[i] = source[i];
    }
    return true;
}

bool copyToUser(uintptr_t user_destination, const void* kernel_source, size_t length) {
    if (kernel_source == nullptr ||
        !isUserRangeMapped(user_destination, length, true)) {
        return false;
    }
    const auto* source = static_cast<const uint8_t*>(kernel_source);
    auto* destination = reinterpret_cast<uint8_t*>(user_destination);
    for (size_t i = 0; i < length; ++i) {
        destination[i] = source[i];
    }
    return true;
}

bool copyUserString(uintptr_t user_source, char* out, uint32_t out_capacity) {
    if (out == nullptr || out_capacity == 0) {
        return false;
    }
    for (uint32_t i = 0; i < out_capacity; ++i) {
        char c = '\0';
        if (!copyFromUser(&c, user_source + i, 1)) {
            return false;
        }
        out[i] = c;
        if (c == '\0') {
            return true;
        }
    }
    out[out_capacity - 1] = '\0';
    return false;
}

} // namespace sagami::kernel
