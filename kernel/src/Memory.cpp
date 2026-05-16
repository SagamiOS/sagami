#include <stddef.h>
#include <stdint.h>

extern "C" {

void* memcpy(void* dest, const void* src, size_t n) {
    uint8_t* d = static_cast<uint8_t*>(dest);
    const uint8_t* s = static_cast<const uint8_t*>(src);

    // Try to copy in 32-bit chunks if aligned
    if ((reinterpret_cast<uintptr_t>(d) & 3) == 0 && (reinterpret_cast<uintptr_t>(s) & 3) == 0) {
        size_t n4 = n / 4;
        uint32_t* d4 = reinterpret_cast<uint32_t*>(d);
        const uint32_t* s4 = reinterpret_cast<const uint32_t*>(s);
        for (size_t i = 0; i < n4; ++i) {
            d4[i] = s4[i];
        }
        d += n4 * 4;
        s += n4 * 4;
        n %= 4;
    }

    for (size_t i = 0; i < n; ++i) {
        d[i] = s[i];
    }
    return dest;
}

void* memset(void* s, int c, size_t n) {
    uint8_t* p = static_cast<uint8_t*>(s);
    uint8_t v = static_cast<uint8_t>(c);

    // Try to fill in 32-bit chunks if aligned
    if ((reinterpret_cast<uintptr_t>(p) & 3) == 0) {
        size_t n4 = n / 4;
        uint32_t v4 = (static_cast<uint32_t>(v) << 24) | (static_cast<uint32_t>(v) << 16) | (static_cast<uint32_t>(v) << 8) | static_cast<uint32_t>(v);
        uint32_t* p4 = reinterpret_cast<uint32_t*>(p);
        for (size_t i = 0; i < n4; ++i) {
            p4[i] = v4;
        }
        p += n4 * 4;
        n %= 4;
    }

    for (size_t i = 0; i < n; ++i) {
        p[i] = v;
    }
    return s;
}

// Optimized 32-bit fill
void memset32(uint32_t* dest, uint32_t value, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        dest[i] = value;
    }
}

}
