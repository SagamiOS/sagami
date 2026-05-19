#include "sagami/kernel/Bga.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {
namespace {
struct DesiredBgaMode {
    uint16_t width;
    uint16_t height;
    uint16_t bits_per_pixel;
    bool valid;
};

DesiredBgaMode g_desired_mode {};

void serialWriteUint(uint16_t value) {
    char buffer[6] {};
    int index = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }

    while (value > 0 && index < static_cast<int>(sizeof(buffer))) {
        buffer[index++] = static_cast<char>('0' + (value % 10));
        value /= 10;
    }

    while (index > 0) {
        char digit[2] {buffer[--index], '\0'};
        serialWrite(digit);
    }
}

void logResolutionChange(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    serialWrite("BGA: resolution changed to ");
    serialWriteUint(width);
    serialWrite("x");
    serialWriteUint(height);
    serialWrite("x");
    serialWriteUint(bits_per_pixel);
    serialWrite("\n");
}
}

uint16_t bgaRead(uint16_t index) {
    out16(kBgaIndexPort, index);
    return in16(kBgaDataPort);
}

void bgaWrite(uint16_t index, uint16_t value) {
    out16(kBgaIndexPort, index);
    out16(kBgaDataPort, value);
}

bool bgaAvailable() {
    const uint16_t id = bgaRead(BgaRegisterId);
    return id >= kBgaId0 && id <= kBgaId5;
}

uint16_t bgaVersion() {
    return bgaRead(BgaRegisterId);
}

void bgaSetVirtualSize(uint16_t width, uint16_t height) {
    bgaWrite(BgaRegisterVirtualWidth, width);
    bgaWrite(BgaRegisterVirtualHeight, height);
}

void bgaSetOffset(uint16_t x, uint16_t y) {
    bgaWrite(BgaRegisterXOffset, x);
    bgaWrite(BgaRegisterYOffset, y);
}

uint16_t bgaCurrentWidth() {
    return bgaRead(BgaRegisterXResolution);
}

uint16_t bgaCurrentHeight() {
    return bgaRead(BgaRegisterYResolution);
}

uint16_t bgaCurrentBitsPerPixel() {
    return bgaRead(BgaRegisterBitsPerPixel);
}

uint16_t bgaCurrentPitchBytes() {
    uint16_t virt_width = bgaRead(BgaRegisterVirtualWidth);
    if (virt_width == 0) {
        virt_width = bgaRead(BgaRegisterXResolution);
    }
    const uint16_t bpp = bgaRead(BgaRegisterBitsPerPixel);
    return virt_width * (bpp / 8);
}

bool bgaReadHostWindowSize(uint16_t* width, uint16_t* height) {
    if (width) {
        *width = 0;
    }
    if (height) {
        *height = 0;
    }

    // Bochs/QEMU BGA exposes guest mode registers, but not the host window size.
    // Keep this hook separate so a future QEMU-specific channel can fill it in.
    return false;
}

void bgaSetResolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    bgaWrite(BgaRegisterEnable, BgaDisabled);
    bgaWrite(BgaRegisterXResolution, width);
    bgaWrite(BgaRegisterYResolution, height);
    bgaWrite(BgaRegisterBitsPerPixel, bits_per_pixel);
    bgaSetVirtualSize(width, height);
    bgaSetOffset(0, 0);
    bgaWrite(BgaRegisterEnable, BgaEnabled | BgaLinearFramebufferEnabled);
}

void bgaSetDesiredResolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    g_desired_mode = {width, height, bits_per_pixel, true};
}

bool bgaResolutionWatchdog() {
    static bool initialized = false;
    static uint16_t previous_width = 0;
    static uint16_t previous_height = 0;
    static uint16_t previous_bits_per_pixel = 0;

    if (!bgaAvailable()) {
        return false;
    }

    if (!initialized) {
        previous_width = bgaCurrentWidth();
        previous_height = bgaCurrentHeight();
        previous_bits_per_pixel = bgaCurrentBitsPerPixel();
        initialized = true;
    }

    uint16_t target_width = 0;
    uint16_t target_height = 0;
    uint16_t target_bits_per_pixel = previous_bits_per_pixel ? previous_bits_per_pixel : 32;
    if (bgaReadHostWindowSize(&target_width, &target_height)) {
        if (target_width == 0 || target_height == 0) {
            return false;
        }
    } else if (g_desired_mode.valid) {
        target_width = g_desired_mode.width;
        target_height = g_desired_mode.height;
        target_bits_per_pixel = g_desired_mode.bits_per_pixel;
    } else {
        return false;
    }

    if (target_width == previous_width &&
        target_height == previous_height &&
        target_bits_per_pixel == previous_bits_per_pixel) {
        return false;
    }

    bgaSetResolution(target_width, target_height, target_bits_per_pixel);
    previous_width = target_width;
    previous_height = target_height;
    previous_bits_per_pixel = target_bits_per_pixel;
    logResolutionChange(target_width, target_height, target_bits_per_pixel);
    return true;
}

void bga_set_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    bgaSetResolution(width, height, bits_per_pixel);
}

} // namespace sagami::kernel

extern "C" void bga_set_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    sagami::kernel::bgaSetResolution(width, height, bits_per_pixel);
}

extern "C" void bga_set_desired_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel) {
    sagami::kernel::bgaSetDesiredResolution(width, height, bits_per_pixel);
}

extern "C" bool bga_resolution_watchdog() {
    return sagami::kernel::bgaResolutionWatchdog();
}
