#include "sagami/kernel/VmwareGuest.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/VideoDriver.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kVmwareVendorId = 0x15AD;
constexpr uint16_t kVmwareDeviceId = 0x0405;

constexpr uint32_t kSvgaRegId = 0;
constexpr uint32_t kSvgaRegEnable = 1;
constexpr uint32_t kSvgaRegWidth = 2;
constexpr uint32_t kSvgaRegHeight = 3;
constexpr uint32_t kSvgaRegBpp = 7;
constexpr uint32_t kSvgaRegBytesPerLine = 12;
constexpr uint32_t kSvgaRegFbStart = 13;

constexpr uint32_t kSvgaIdVersion2 = 0x90000002u;

struct VmwareScanResult {
    PciDevice device {};
    bool found = false;
};

bool g_available = false;
uint32_t g_io_port = 0;
VmwareScanResult g_scan_result {};

bool saneRequestedMode(uint32_t width, uint32_t height, uint32_t bpp) {
    return width >= 320 && height >= 200 &&
        width <= 3840 && height <= 2160 &&
        (bpp == 0 || bpp == 24 || bpp == 32);
}

void writeVmwareReg(uint32_t reg, uint32_t value) {
    out32(static_cast<uint16_t>(g_io_port), reg);
    out32(static_cast<uint16_t>(g_io_port + 1), value);
}

uint32_t readVmwareReg(uint32_t reg) {
    out32(static_cast<uint16_t>(g_io_port), reg);
    return in32(static_cast<uint16_t>(g_io_port + 1));
}

void scanVmwareDevice(const PciDevice& device, void* context) {
    if (device.vendor_id != kVmwareVendorId || device.device_id != kVmwareDeviceId) {
        return;
    }

    auto* result = reinterpret_cast<VmwareScanResult*>(context);
    result->device = device;
    result->found = true;
}

} // namespace

void initializeVmwareGuest() {
    g_available = false;
    g_io_port = 0;
    g_scan_result = {};

    pciScan(scanVmwareDevice, &g_scan_result);
    if (!g_scan_result.found) {
        return;
    }

    const uint32_t bar0 = pciReadBar(g_scan_result.device, 0);
    if ((bar0 & 1u) == 0) {
        serialWrite("vmware: VMWare I/O BAR missing\n");
        return;
    }
    g_io_port = bar0 & 0xFFFFFFFCu;

    const uint32_t command_status = pciReadConfig32(g_scan_result.device.bus, g_scan_result.device.slot, g_scan_result.device.function, 0x04);
    pciWriteConfig32(g_scan_result.device.bus, g_scan_result.device.slot, g_scan_result.device.function, 0x04, command_status | 0x00000005u);

    // Negotiate the SVGA ID; only claim the device when it answers
    // with a version this driver understands.
    writeVmwareReg(kSvgaRegId, kSvgaIdVersion2);
    const uint32_t id = readVmwareReg(kSvgaRegId);
    if (id < 0x90000000u || id > kSvgaIdVersion2) {
        serialWrite("vmware: unsupported SVGA id ");
        serialWriteHex(id);
        serialWrite("\n");
        g_io_port = 0;
        return;
    }

    g_available = true;
    serialWrite("vmware: VMWare SVGA II driver ready\n");
    (void)vmwareGuestPollDisplayChange(currentVideoMode().width, currentVideoMode().height);
}

bool vmwareGuestAvailable() {
    return g_available;
}

bool vmwareGuestPollDisplayChange(uint32_t current_width, uint32_t current_height) {
    if (!g_available || g_io_port == 0) {
        return false;
    }

    // Read the current mode from the SVGA registers
    uint32_t width = readVmwareReg(kSvgaRegWidth);
    uint32_t height = readVmwareReg(kSvgaRegHeight);

    // SagamiOS Framebuffer assumes 32-bpp (4 bytes per pixel).
    // If we accept 24-bpp, Framebuffer will write out of bounds and shear.
    const uint32_t requested_bpp = 32;
    if (!saneRequestedMode(width, height, requested_bpp)) {
        return false;
    }
    if (width == current_width && height == current_height) {
        return false;
    }

    serialWrite("vmware: display change request ");
    serialWriteHex(width);
    serialWrite("x");
    serialWriteHex(height);
    serialWrite("\n");

    // Set the new mode (force 32-bpp)
    writeVmwareReg(kSvgaRegEnable, 0);
    writeVmwareReg(kSvgaRegId, 0);
    writeVmwareReg(kSvgaRegWidth, width);
    writeVmwareReg(kSvgaRegHeight, height);
    writeVmwareReg(kSvgaRegBpp, requested_bpp);
    writeVmwareReg(kSvgaRegEnable, 1);

    return true;
}

} // namespace sagami::kernel