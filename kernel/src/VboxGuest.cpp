#include "sagami/kernel/VboxGuest.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/VideoDriver.hpp"

namespace sagami::kernel {

namespace {

constexpr uint16_t kVboxVendorId = 0x80EE;
constexpr uint16_t kVboxDeviceId = 0xCAFE;

constexpr uint32_t kVmmDevVersion = 0x00010003;
constexpr uint32_t kVboxRequestHeaderVersion = 0x00010001;

constexpr uint32_t kVmmReportGuestInfo = 50;
constexpr uint32_t kVmmGetDisplayChangeRequest = 51;
constexpr uint32_t kVmmReportGuestCapabilities = 55;

constexpr uint32_t kVmmCapGraphics = 1u << 2;
constexpr uint32_t kMaxSupportedWidth = 3840;
constexpr uint32_t kMaxSupportedHeight = 2160;

struct VboxHeader {
    uint32_t size;
    uint32_t version;
    uint32_t request_type;
    int32_t rc;
    uint32_t reserved1;
    uint32_t reserved2;
} __attribute__((packed));

struct VboxGuestInfo {
    VboxHeader header;
    uint32_t version;
    uint32_t os_type;
} __attribute__((packed));

struct VboxGuestCaps {
    VboxHeader header;
    uint32_t caps;
} __attribute__((packed));

struct VboxDisplayChange {
    VboxHeader header;
    uint32_t xres;
    uint32_t yres;
    uint32_t bpp;
    uint32_t event_ack;
} __attribute__((packed));

bool g_available = false;
uint32_t g_port = 0;
VboxDisplayChange* g_display_request = nullptr;
uint32_t g_display_request_phys = 0;

void clearPage(uint8_t* page) {
    for (uint32_t i = 0; i < kPageSize; ++i) {
        page[i] = 0;
    }
}

template<typename T>
T* allocateRequestPage(uint32_t& physical_address) {
    physical_address = allocatePage();
    if (physical_address == 0) {
        return nullptr;
    }
    clearPage(reinterpret_cast<uint8_t*>(physical_address));
    return reinterpret_cast<T*>(physical_address);
}

void initHeader(VboxHeader& header, uint32_t size, uint32_t request_type) {
    header.size = size;
    header.version = kVboxRequestHeaderVersion;
    header.request_type = request_type;
    header.rc = 0;
    header.reserved1 = 0;
    header.reserved2 = 0;
}

struct VboxScanResult {
    PciDevice device {};
    bool found = false;
};

void scanVboxDevice(const PciDevice& device, void* context) {
    if (device.vendor_id != kVboxVendorId || device.device_id != kVboxDeviceId) {
        return;
    }

    auto* result = reinterpret_cast<VboxScanResult*>(context);
    result->device = device;
    result->found = true;
}

bool saneRequestedMode(uint32_t width, uint32_t height, uint32_t bpp) {
    return width >= 320 && height >= 200 &&
        width <= kMaxSupportedWidth && height <= kMaxSupportedHeight &&
        (bpp == 0 || bpp == 24 || bpp == 32);
}

} // namespace

void initializeVboxGuest() {
    g_available = false;
    g_port = 0;
    g_display_request = nullptr;
    g_display_request_phys = 0;

    VboxScanResult result {};
    pciScan(scanVboxDevice, &result);
    if (!result.found) {
        return;
    }

    const uint32_t bar0 = pciReadBar(result.device, 0);
    if ((bar0 & 1u) == 0) {
        serialWrite("vbox: VMMDev I/O BAR missing\n");
        return;
    }
    g_port = bar0 & 0xFFFFFFFCu;

    const uint32_t command_status = pciReadConfig32(result.device.bus, result.device.slot, result.device.function, 0x04);
    pciWriteConfig32(result.device.bus, result.device.slot, result.device.function, 0x04, command_status | 0x00000005u);

    uint32_t phys = 0;
    auto* guest_info = allocateRequestPage<VboxGuestInfo>(phys);
    if (guest_info == nullptr) {
        return;
    }
    initHeader(guest_info->header, sizeof(VboxGuestInfo), kVmmReportGuestInfo);
    guest_info->version = kVmmDevVersion;
    guest_info->os_type = 0x100;
    out32(static_cast<uint16_t>(g_port), phys);

    auto* caps = allocateRequestPage<VboxGuestCaps>(phys);
    if (caps == nullptr) {
        return;
    }
    initHeader(caps->header, sizeof(VboxGuestCaps), kVmmReportGuestCapabilities);
    caps->caps = kVmmCapGraphics;
    out32(static_cast<uint16_t>(g_port), phys);

    g_display_request = allocateRequestPage<VboxDisplayChange>(g_display_request_phys);
    if (g_display_request == nullptr) {
        return;
    }
    initHeader(g_display_request->header, sizeof(VboxDisplayChange), kVmmGetDisplayChangeRequest);
    g_display_request->event_ack = 1;

    g_available = true;
    serialWrite("vbox: guest display-change driver ready\n");
    (void)vboxGuestPollDisplayChange(currentVideoMode().width, currentVideoMode().height);
}

bool vboxGuestAvailable() {
    return g_available;
}

bool vboxGuestPollDisplayChange(uint32_t current_width, uint32_t current_height) {
    if (!g_available || g_display_request == nullptr || g_port == 0) {
        return false;
    }

    g_display_request->header.rc = 0;
    g_display_request->xres = 0;
    g_display_request->yres = 0;
    g_display_request->bpp = 0;
    g_display_request->event_ack = 1;
    asm volatile("" ::: "memory");
    out32(static_cast<uint16_t>(g_port), g_display_request_phys);
    out32(static_cast<uint16_t>(g_port), g_display_request_phys);
    asm volatile("" ::: "memory");

    const uint32_t requested_width = g_display_request->xres;
    const uint32_t requested_height = g_display_request->yres;
    // SagamiOS Framebuffer assumes 32-bpp (4 bytes per pixel).
    // If we accept 24-bpp, Framebuffer will write out of bounds and shear.
    const uint32_t requested_bpp = 32;
    if (!saneRequestedMode(requested_width, requested_height, requested_bpp)) {
        return false;
    }
    if (requested_width == current_width && requested_height == current_height) {
        return false;
    }

    serialWrite("vbox: display change request ");
    serialWriteHex(requested_width);
    serialWrite("x");
    serialWriteHex(requested_height);
    serialWrite("\n");

    return setVideoMode(requested_width, requested_height, requested_bpp);
}

} // namespace sagami::kernel
