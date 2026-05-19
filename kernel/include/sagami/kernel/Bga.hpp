#pragma once

#include <stdint.h>

namespace sagami::kernel {

constexpr uint16_t kBgaIndexPort = 0x01CE;
constexpr uint16_t kBgaDataPort = 0x01CF;

enum BgaRegister : uint16_t {
    BgaRegisterId = 0x00,
    BgaRegisterXResolution = 0x01,
    BgaRegisterYResolution = 0x02,
    BgaRegisterBitsPerPixel = 0x03,
    BgaRegisterEnable = 0x04,
    BgaRegisterBank = 0x05,
    BgaRegisterVirtualWidth = 0x06,
    BgaRegisterVirtualHeight = 0x07,
    BgaRegisterXOffset = 0x08,
    BgaRegisterYOffset = 0x09,
};

enum BgaEnableFlag : uint16_t {
    BgaDisabled = 0x00,
    BgaEnabled = 0x01,
    BgaLinearFramebufferEnabled = 0x40,
    BgaNoClearMemory = 0x80,
};

constexpr uint16_t kBgaId0 = 0xB0C0;
constexpr uint16_t kBgaId1 = 0xB0C1;
constexpr uint16_t kBgaId2 = 0xB0C2;
constexpr uint16_t kBgaId3 = 0xB0C3;
constexpr uint16_t kBgaId4 = 0xB0C4;
constexpr uint16_t kBgaId5 = 0xB0C5;

uint16_t bgaRead(uint16_t index);
void bgaWrite(uint16_t index, uint16_t value);
bool bgaAvailable();
uint16_t bgaVersion();
void bgaSetResolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel);
void bgaSetVirtualSize(uint16_t width, uint16_t height);
void bgaSetOffset(uint16_t x, uint16_t y);
uint16_t bgaCurrentWidth();
uint16_t bgaCurrentHeight();
uint16_t bgaCurrentBitsPerPixel();
uint16_t bgaCurrentPitchBytes();
bool bgaReadHostWindowSize(uint16_t* width, uint16_t* height);
void bgaSetDesiredResolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel);
bool bgaResolutionWatchdog();

// C-style alias kept for low-level OSDev snippets and tests.
void bga_set_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel);

} // namespace sagami::kernel

extern "C" void bga_set_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel);
extern "C" void bga_set_desired_resolution(uint16_t width, uint16_t height, uint16_t bits_per_pixel);
extern "C" bool bga_resolution_watchdog();
