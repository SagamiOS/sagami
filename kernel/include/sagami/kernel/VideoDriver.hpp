#pragma once

#include "sagami/kernel/Framebuffer.hpp"
#include "sagami/kernel/Multiboot.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class VideoBackend : uint32_t {
    Unknown,
    MultibootFramebuffer,
    Vbe,
    Gop,
    Bga,
    VirtualBoxBga,
    QemuBgaMmio,
    VmwareSvga,
};

struct VideoMode {
    uint64_t address = 0;
    uint32_t pitch = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint8_t bpp = 0;
    uint8_t type = 0;
    uint8_t red_pos = 16;
    uint8_t green_pos = 8;
    uint8_t blue_pos = 0;
    uint8_t red_mask = 8;
    uint8_t green_mask = 8;
    uint8_t blue_mask = 8;
};

void initializeVideoDriver(const Multiboot2Info* multiboot_info);
[[nodiscard]] bool videoDriverReady();
[[nodiscard]] VideoBackend videoBackend();
[[nodiscard]] const char* videoBackendName();
[[nodiscard]] const VideoMode& currentVideoMode();
[[nodiscard]] FramebufferInfo currentFramebufferInfo();
[[nodiscard]] bool videoModeSettingSupported();
[[nodiscard]] const char* videoModeSettingStatus();
bool setVideoMode(uint32_t width, uint32_t height, uint32_t bpp);

} // namespace sagami::kernel
