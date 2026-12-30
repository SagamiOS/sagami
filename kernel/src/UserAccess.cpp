#include "sagami/kernel/UserAccess.hpp"

#include "sagami/kernel/Paging.hpp"

namespace sagami::kernel {
namespace {

// Opens the SMAP window (EFLAGS.AC = 1) for one user copy and closes it
// on scope exit.
//
// stac/clac are only executed when CR4.SMAP is actually set, which
// initializePaging() does only after confirming CPUID leaf 7 EBX bit 20.
// That gating is deliberate: whether stac/clac decode as NOPs on a CPU
// without SMAP is not something to rely on, so on such a CPU (or before
// paging setup) the instructions are never issued. When CR4.SMAP is set
// the CPU by definition supports stac/clac.
//
// Note: an interrupt taken inside the window runs its handler with
// AC = 1 (the saved flags restore AC on iret). Handlers must therefore
// not dereference user addresses, which they currently do not; only the
// copy helpers below touch user memory.
class SmapWindow {
public:
    SmapWindow() : active_(smapEnabled()) {
        if (active_) {
            asm volatile("stac" ::: "memory");
        }
    }
    ~SmapWindow() {
        if (active_) {
            asm volatile("clac" ::: "memory");
        }
    }
    SmapWindow(const SmapWindow&) = delete;
    SmapWindow& operator=(const SmapWindow&) = delete;

private:
    static bool smapEnabled() {
        uintptr_t cr4;
        asm volatile("mov %%cr4, %0" : "=r"(cr4));
        return (cr4 & (1ull << 21)) != 0; // CR4.SMAP
    }

    bool active_;
};

} // namespace

bool copyFromUser(void* kernel_destination, uintptr_t user_source, size_t length) {
    if (kernel_destination == nullptr ||
        !isUserRangeMapped(user_source, length, false)) {
        return false;
    }
    const auto* source = reinterpret_cast<const uint8_t*>(user_source);
    auto* destination = static_cast<uint8_t*>(kernel_destination);
    const SmapWindow window;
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
    const SmapWindow window;
    for (size_t i = 0; i < length; ++i) {
        destination[i] = source[i];
    }
    return true;
}

bool copyUserString(uintptr_t user_source, char* out, uint32_t out_capacity) {
    if (out == nullptr || out_capacity == 0) {
        return false;
    }
    // Each byte goes through copyFromUser, so the SMAP window is opened
    // and closed per byte; correct, just not optimised.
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
