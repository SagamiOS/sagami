#include "sagami/kernel/VideoDriver.hpp"

#include "sagami/kernel/Bga.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/VmwareGuest.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kMultiboot2TagTypeVbe = 7;
constexpr uint32_t kMultiboot2TagTypeEfi32 = 11;
constexpr uint32_t kMultiboot2TagTypeEfi64 = 12;

struct Multiboot2VbeTag {
    uint32_t type;
    uint32_t size;
    uint16_t mode;
    uint16_t interface_segment;
    uint16_t interface_offset;
    uint16_t interface_length;
    uint8_t control_info[512];
    uint8_t mode_info[256];
} __attribute__((packed));

VideoBackend g_backend = VideoBackend::Unknown;
VideoMode g_current_mode {};
bool g_ready = false;
bool g_seen_efi = false;
bool g_bga_available = false;
bool g_virtualbox_bga_available = false;
bool g_qemu_mmio_available = false;
bool g_vmware_available = false;
uintptr_t g_qemu_framebuffer = 0;
uintptr_t g_qemu_mmio = 0;
uint32_t g_vmware_io = 0;

bool tagFits(const Multiboot2Tag* tag, uint32_t minimum_size) {
    return tag != nullptr && tag->size >= minimum_size;
}

bool isMemoryBar(uint32_t bar) {
    return bar != 0 && (bar & 0x1u) == 0;
}

bool isIoBar(uint32_t bar) {
    return bar != 0 && (bar & 0x1u) != 0;
}

uintptr_t memoryBarAddress(uint32_t bar) {
    return static_cast<uintptr_t>(bar & 0xFFFFFFF0u);
}

uint32_t ioBarAddress(uint32_t bar) {
    return bar & 0xFFFFFFFCu;
}

void detectVideoPciDevice(const PciDevice& device, void*) {
    // Only the QEMU/Bochs VGA (1234:1111) speaks the BGA MMIO
    // protocol. 10DE:0A20 is a real GeForce GT 220 (GT216); it
    // must never be treated as a BGA adapter, or BGA register
    // writes would land in a real NVIDIA BAR. NVIDIA devices are
    // reported by the detection-only NVIDIA module instead.
    if (device.vendor_id == 0x1234 && device.device_id == 0x1111) {
        const uint32_t bar0 = pciReadBar(device, 0);
        const uint32_t bar2 = pciReadBar(device, 2);
        if (isMemoryBar(bar0) && isMemoryBar(bar2)) {
            g_qemu_framebuffer = memoryBarAddress(bar0);
            g_qemu_mmio = memoryBarAddress(bar2);
            addDeviceIdentityMapping(g_qemu_mmio, 0x1000);
            g_qemu_mmio_available = true;
        }
    } else if (device.vendor_id == 0x80EE && device.device_id == 0xBEEF) {
        g_bga_available = g_bga_available || bgaAvailable();
        g_virtualbox_bga_available = g_bga_available;
    } else if (device.vendor_id == 0x15AD && device.device_id == 0x0405) {
        const uint32_t bar0 = pciReadBar(device, 0);
        if (isIoBar(bar0)) {
            g_vmware_io = ioBarAddress(bar0);
            g_vmware_available = true;
        }
    }
}

uint16_t qemuMmioRead(uint16_t offset) {
    return *reinterpret_cast<volatile uint16_t*>(g_qemu_mmio + 0x500u + offset);
}

void qemuMmioWrite(uint16_t offset, uint16_t value) {
    *reinterpret_cast<volatile uint16_t*>(g_qemu_mmio + 0x500u + offset) = value;
}

void qemuMmioSetMode(uint16_t width, uint16_t height, uint16_t bpp) {
    constexpr uint16_t kId = 0x00;
    constexpr uint16_t kEnabled = 0x08;
    constexpr uint16_t kWidth = 0x02;
    constexpr uint16_t kHeight = 0x04;
    constexpr uint16_t kBpp = 0x06;
    constexpr uint16_t kVirtualWidth = 0x0C;
    constexpr uint16_t kVirtualHeight = 0x0E;

    qemuMmioWrite(kId, kBgaId4);
    qemuMmioWrite(kEnabled, 0);
    qemuMmioWrite(kWidth, width);
    qemuMmioWrite(kHeight, height);
    qemuMmioWrite(kBpp, bpp);
    qemuMmioWrite(kVirtualWidth, width);
    qemuMmioWrite(kVirtualHeight, height);
    qemuMmioWrite(kEnabled, BgaEnabled | BgaLinearFramebufferEnabled);
    *reinterpret_cast<volatile uint8_t*>(g_qemu_mmio + 0x400u) = 0x20;
}

void vmwareWrite(uint32_t register_index, uint32_t value) {
    out32(static_cast<uint16_t>(g_vmware_io), register_index);
    out32(static_cast<uint16_t>(g_vmware_io + 1), value);
}

uint32_t vmwareRead(uint32_t register_index) {
    out32(static_cast<uint16_t>(g_vmware_io), register_index);
    return in32(static_cast<uint16_t>(g_vmware_io + 1));
}

void vmwareSetMode(uint16_t width, uint16_t height, uint16_t bpp) {
    constexpr uint32_t kSvgaRegId = 0;
    constexpr uint32_t kSvgaRegEnable = 1;
    constexpr uint32_t kSvgaRegWidth = 2;
    constexpr uint32_t kSvgaRegHeight = 3;
    constexpr uint32_t kSvgaRegBpp = 7;

    vmwareWrite(kSvgaRegEnable, 0);
    vmwareWrite(kSvgaRegId, 0);
    vmwareWrite(kSvgaRegWidth, width);
    vmwareWrite(kSvgaRegHeight, height);
    vmwareWrite(kSvgaRegBpp, bpp);
    vmwareWrite(kSvgaRegEnable, 1);
}

} // namespace

void initializeVideoDriver(const Multiboot2Info* multiboot_info) {
    g_backend = VideoBackend::Unknown;
    g_current_mode = {};
    g_ready = false;
    g_seen_efi = false;
    g_bga_available = bgaAvailable();
    g_virtualbox_bga_available = false;
    g_qemu_mmio_available = false;
    g_vmware_available = false;
    g_qemu_framebuffer = 0;
    g_qemu_mmio = 0;
    g_vmware_io = 0;
    pciScan(detectVideoPciDevice, nullptr);
    initializeVmwareGuest();

    if (multiboot_info == nullptr) {
        return;
    }

    const uintptr_t start = reinterpret_cast<uintptr_t>(multiboot_info) + sizeof(Multiboot2Info);
    const uintptr_t end = reinterpret_cast<uintptr_t>(multiboot_info) + multiboot_info->total_size;
    bool seen_vbe = false;

    for (uintptr_t scan = start; scan < end;) {
        const auto* tag = reinterpret_cast<const Multiboot2Tag*>(scan);
        if (tag->type == kMultiboot2TagTypeEnd) {
            break;
        }

        if (tag->type == kMultiboot2TagTypeEfi32 || tag->type == kMultiboot2TagTypeEfi64) {
            g_seen_efi = true;
        } else if (tag->type == kMultiboot2TagTypeVbe && tagFits(tag, sizeof(Multiboot2VbeTag))) {
            seen_vbe = true;
        } else if (tag->type == kMultiboot2TagTypeFramebuffer && tagFits(tag, sizeof(Multiboot2FramebufferTag))) {
            const auto* framebuffer = reinterpret_cast<const Multiboot2FramebufferTag*>(tag);
            g_current_mode = {
                .address = framebuffer->framebuffer_addr,
                .pitch = framebuffer->framebuffer_pitch,
                .width = framebuffer->framebuffer_width,
                .height = framebuffer->framebuffer_height,
                .bpp = framebuffer->framebuffer_bpp,
                .type = framebuffer->framebuffer_type,
                .red_pos = framebuffer->color_info[0],
                .green_pos = framebuffer->color_info[2],
                .blue_pos = framebuffer->color_info[4],
                .red_mask = framebuffer->color_info[1],
                .green_mask = framebuffer->color_info[3],
                .blue_mask = framebuffer->color_info[5],
            };
            g_ready = framebufferInfoUsable(currentFramebufferInfo());
            serialWrite(g_ready ? "video: framebuffer mode usable\n"
                                : "video: framebuffer mode not usable (bpp/type/geometry)\n");
        }

        scan += (tag->size + 7u) & ~static_cast<uintptr_t>(7u);
    }

    if (!g_ready) {
        if (g_qemu_mmio_available) {
            g_backend = VideoBackend::QemuBgaMmio;
        } else if (g_vmware_available) {
            g_backend = VideoBackend::VmwareSvga;
        } else if (g_virtualbox_bga_available) {
            g_backend = VideoBackend::VirtualBoxBga;
        } else if (g_bga_available) {
            g_backend = VideoBackend::Bga;
        }
        return;
    }

    if (g_qemu_mmio_available) {
        g_backend = VideoBackend::QemuBgaMmio;
    } else if (g_vmware_available) {
        g_backend = VideoBackend::VmwareSvga;
    } else if (g_virtualbox_bga_available) {
        g_backend = VideoBackend::VirtualBoxBga;
    } else if (g_bga_available) {
        g_backend = VideoBackend::Bga;
    } else if (g_seen_efi) {
        g_backend = VideoBackend::Gop;
    } else if (seen_vbe) {
        g_backend = VideoBackend::Vbe;
    } else {
        g_backend = VideoBackend::MultibootFramebuffer;
    }

    if (g_ready && (g_current_mode.width != 1024 || g_current_mode.height != 768)) {
        if (g_qemu_mmio_available || g_vmware_available || g_bga_available) {
            setVideoMode(1024, 768, 32);
        }
    }
}

bool videoDriverReady() {
    return g_ready;
}

VideoBackend videoBackend() {
    return g_backend;
}

const char* videoBackendName() {
    switch (g_backend) {
    case VideoBackend::Vbe:
        return "VBE";
    case VideoBackend::Gop:
        return "GOP";
    case VideoBackend::Bga:
        return "BGA";
    case VideoBackend::VirtualBoxBga:
        return "VirtualBox BGA";
    case VideoBackend::QemuBgaMmio:
        return "QEMU BGA MMIO";
    case VideoBackend::VmwareSvga:
        return "VMware SVGA";
    case VideoBackend::MultibootFramebuffer:
        return "Multiboot framebuffer";
    default:
        return "Unknown";
    }
}

const VideoMode& currentVideoMode() {
    return g_current_mode;
}

FramebufferInfo currentFramebufferInfo() {
    return {
        .address = g_current_mode.address,
        .pitch = g_current_mode.pitch,
        .width = g_current_mode.width,
        .height = g_current_mode.height,
        .bpp = g_current_mode.bpp,
        .type = g_current_mode.type,
        .red_pos = g_current_mode.red_pos,
        .green_pos = g_current_mode.green_pos,
        .blue_pos = g_current_mode.blue_pos,
        .red_mask = g_current_mode.red_mask,
        .green_mask = g_current_mode.green_mask,
        .blue_mask = g_current_mode.blue_mask,
    };
}

bool videoModeSettingSupported() {
    return g_qemu_mmio_available || g_vmware_available || g_bga_available;
}

const char* videoModeSettingStatus() {
    switch (g_backend) {
    case VideoBackend::Bga:
        return "BGA available";
    case VideoBackend::VirtualBoxBga:
        return "VirtualBox BGA available";
    case VideoBackend::QemuBgaMmio:
        return "QEMU MMIO available";
    case VideoBackend::VmwareSvga:
        return "VMware SVGA available";
    case VideoBackend::Vbe:
        return "boot VBE";
    case VideoBackend::Gop:
        return "boot GOP";
    case VideoBackend::MultibootFramebuffer:
        return "boot framebuffer";
    default:
        return "unavailable";
    }
}

bool setVideoMode(uint32_t width, uint32_t height, uint32_t bpp) {
    if (!videoModeSettingSupported()) {
        return false;
    }
    if (width == 0 || height == 0 || bpp == 0 || width > 0xFFFFu || height > 0xFFFFu || bpp > 0xFFFFu) {
        return false;
    }
    const uint16_t mode_width = static_cast<uint16_t>(width);
    const uint16_t mode_height = static_cast<uint16_t>(height);
    const uint16_t mode_bpp = static_cast<uint16_t>(bpp);

    if (g_backend == VideoBackend::QemuBgaMmio && g_qemu_mmio_available) {
        qemuMmioSetMode(mode_width, mode_height, mode_bpp);
        g_current_mode.address = g_qemu_framebuffer;
        width = qemuMmioRead(0x02);
        height = qemuMmioRead(0x04);
        bpp = qemuMmioRead(0x06);
    } else if (g_backend == VideoBackend::VmwareSvga && g_vmware_available) {
        vmwareSetMode(mode_width, mode_height, mode_bpp);
        constexpr uint32_t kSvgaRegBytesPerLine = 12;
        constexpr uint32_t kSvgaRegFbStart = 13;
        g_current_mode.address = vmwareRead(kSvgaRegFbStart);
        g_current_mode.pitch = vmwareRead(kSvgaRegBytesPerLine);
    } else if (g_bga_available) {
        bgaSetResolution(mode_width, mode_height, mode_bpp);
        width = bgaCurrentWidth();
        height = bgaCurrentHeight();
        bpp = bgaCurrentBitsPerPixel();
    } else {
        return false;
    }
    g_current_mode.width = width;
    g_current_mode.height = height;
    g_current_mode.bpp = static_cast<uint8_t>(bpp);
    if (g_current_mode.pitch == 0 || g_backend != VideoBackend::VmwareSvga) {
        if (g_backend == VideoBackend::Bga || g_backend == VideoBackend::VirtualBoxBga) {
            g_current_mode.pitch = bgaCurrentPitchBytes();
        } else {
            g_current_mode.pitch = width * (bpp / 8u);
        }
    }
    g_current_mode.type = 1;
    // BGA/VMware modes are plain 8/8/8 direct colour.
    g_current_mode.red_pos = 16;
    g_current_mode.green_pos = 8;
    g_current_mode.blue_pos = 0;
    g_current_mode.red_mask = 8;
    g_current_mode.green_mask = 8;
    g_current_mode.blue_mask = 8;
    g_ready = framebufferInfoUsable(currentFramebufferInfo());
    serialWrite("video: mode set\n");
    return true;
}

} // namespace sagami::kernel
