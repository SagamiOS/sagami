#include "sagami/kernel/Hardware.hpp"

#include "sagami/kernel/Ahci.hpp"
#include "sagami/kernel/BasicDisplay.hpp"
#include "sagami/kernel/BasicRender.hpp"
#include "sagami/kernel/GpuMemory.hpp"
#include "sagami/kernel/Hda.hpp"
#include "sagami/kernel/IntelGpu.hpp"
#include "sagami/kernel/IntelGpuInit.hpp"
#include "sagami/kernel/NvidiaGpu.hpp"
#include "sagami/kernel/SagamiVulkan.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Uhci.hpp"

namespace sagami::kernel {
namespace {

constexpr uint32_t kMaxHardwareDevices = 64;
HardwareDevice g_devices[kMaxHardwareDevices];
uint32_t g_device_count = 0;

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text != nullptr && text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendHexNibble(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    if (index + 1 >= capacity) {
        return;
    }
    value &= 0x0F;
    out[index++] = static_cast<char>(value < 10 ? '0' + value : 'A' + value - 10);
    out[index] = '\0';
}

void appendHex8(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    appendHexNibble(out, index, capacity, value >> 4);
    appendHexNibble(out, index, capacity, value);
}

void appendHex16(char* out, uint32_t& index, uint32_t capacity, uint16_t value) {
    appendHex8(out, index, capacity, static_cast<uint8_t>(value >> 8));
    appendHex8(out, index, capacity, static_cast<uint8_t>(value));
}

void appendDecimal(char* out, uint32_t& index, uint32_t capacity, uint64_t value) {
    char buffer[20] {};
    uint32_t count = 0;
    if (value == 0) {
        appendText(out, index, capacity, "0");
        return;
    }
    while (value > 0 && count < sizeof(buffer)) {
        buffer[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0) {
        char text[2] {buffer[--count], '\0'};
        appendText(out, index, capacity, text);
    }
}

void appendSize(char* out, uint32_t& index, uint32_t capacity, uint64_t bytes) {
    constexpr uint64_t kKiB = 1024ull;
    constexpr uint64_t kMiB = 1024ull * kKiB;
    constexpr uint64_t kGiB = 1024ull * kMiB;
    if (bytes >= kGiB && bytes % kGiB == 0) {
        appendDecimal(out, index, capacity, bytes / kGiB);
        appendText(out, index, capacity, "GiB");
    } else if (bytes >= kMiB && bytes % kMiB == 0) {
        appendDecimal(out, index, capacity, bytes / kMiB);
        appendText(out, index, capacity, "MiB");
    } else if (bytes >= kKiB && bytes % kKiB == 0) {
        appendDecimal(out, index, capacity, bytes / kKiB);
        appendText(out, index, capacity, "KiB");
    } else {
        appendDecimal(out, index, capacity, bytes);
        appendText(out, index, capacity, "B");
    }
}

// Compact Intel GPU summary appended to the device list. The full
// BAR/DSM report goes to the serial log; this keeps the list file
// (a fixed 2 KiB virtual file) readable without truncating the
// generic table on typical machines.
// Compact capability tail shared by the Intel/NVIDIA summaries:
// interrupt mechanism presence and PCIe link, with extended
// capabilities (ReBAR etc.) honestly unknown without ECAM.
void appendCapsSummary(char* out, uint32_t& index, uint32_t capacity,
                       const PciCapabilityInfo& caps) {
    if (caps.msix_present) {
        appendText(out, index, capacity, " MSI-X");
    } else if (caps.msi_present) {
        appendText(out, index, capacity, " MSI");
    }
    if (caps.pcie_present) {
        appendText(out, index, capacity, " PCIe link=");
        if (caps.link_known) {
            appendText(out, index, capacity,
                       pciLinkSpeedName(caps.link_current_speed));
            appendText(out, index, capacity, "x");
            appendDecimal(out, index, capacity,
                          caps.link_current_width);
        } else {
            appendText(out, index, capacity, "unknown");
        }
    }
    appendText(out, index, capacity, " ReBAR=unknown");
}

void appendIntelGpuSummary(char* out, uint32_t& index, uint32_t capacity) {
    appendText(out, index, capacity,
               "\nIntel GPU (Phase 1 detection only; no acceleration, "
               "no modesetting):\n");
    if (intelGpuCount() == 0) {
        appendText(out, index, capacity, "none detected\n");
        return;
    }
    for (uint32_t i = 0; i < intelGpuCount(); ++i) {
        IntelGpuInfo info {};
        if (!intelGpuAt(i, info)) {
            continue;
        }
        appendHex8(out, index, capacity, info.pci.bus);
        appendText(out, index, capacity, ":");
        appendHex8(out, index, capacity, info.pci.slot);
        appendText(out, index, capacity, ".");
        appendDecimal(out, index, capacity, info.pci.function);
        appendText(out, index, capacity, " 8086:");
        appendHex16(out, index, capacity, info.pci.device_id);
        appendText(out, index, capacity, " Intel ");
        if (info.model != nullptr) {
            appendText(out, index, capacity, info.model->name);
            appendText(out, index, capacity, " ");
            appendText(out, index, capacity,
                       intelGpuGenerationName(info.model->generation));
            appendText(out, index, capacity, " ");
            appendText(out, index, capacity, info.model->codename);
            appendText(out, index, capacity, " ");
            appendText(out, index, capacity,
                       intelGpuFormFactorName(info.model->form_factor));
        } else {
            appendText(out, index, capacity,
                       "display controller (unknown model)");
        }
        if (info.bar_present[0]) {
            appendText(out, index, capacity, " BAR0=");
            if (info.bars[0].size_known) {
                appendSize(out, index, capacity, info.bars[0].size);
            } else {
                appendText(out, index, capacity, "unknown");
            }
        }
        if (info.bar_present[2]) {
            appendText(out, index, capacity, " BAR2-aperture=");
            if (info.bars[2].size_known) {
                appendSize(out, index, capacity, info.bars[2].size);
            } else {
                appendText(out, index, capacity, "unknown");
            }
        }
        if (info.model != nullptr &&
            info.model->form_factor == IntelGpuFormFactor::Integrated) {
            appendText(out, index, capacity, " DSM=");
            if (info.stolen_known) {
                appendSize(out, index, capacity, info.stolen_size);
            } else {
                appendText(out, index, capacity, "unknown");
            }
        }
        appendCapsSummary(out, index, capacity, info.capabilities);
        appendText(out, index, capacity, " init=");
        appendText(out, index, capacity,
                   intelGpuInitStateName(
                       intelGpuInitReport().state));
        appendText(out, index, capacity, "\n");
    }
}

const char* usbControllerName(uint8_t prog_if) {
    switch (prog_if) {
    case 0x00:
        return "USB UHCI controller";
    case 0x10:
        return "USB OHCI controller";
    case 0x20:
        return "USB EHCI controller";
    case 0x30:
        return "USB xHCI controller";
    default:
        return "USB controller";
    }
}

HardwareDevice classifyDevice(const PciDevice& pci) {
    HardwareDevice device {};
    device.pci = pci;

    switch (pci.class_code) {
    case 0x01:
        device.category = HardwareCategory::Storage;
        if (pci.subclass == 0x01) {
            device.driver = "ide";
            device.description = "IDE/PATA storage controller";
            device.supported = true;
        } else if (pci.subclass == 0x06 && pci.prog_if == 0x01) {
            device.driver = "ahci";
            device.description = "AHCI SATA storage controller";
            device.supported = ahciAvailable();
        } else if (pci.subclass == 0x06) {
            device.driver = "sata";
            device.description = "SATA storage controller";
        } else if (pci.subclass == 0x08) {
            device.driver = "nvme";
            device.description = "NVMe storage controller";
        } else {
            device.driver = "storage";
            device.description = "Mass storage controller";
        }
        break;
    case 0x02:
        device.category = HardwareCategory::Network;
        if (pci.vendor_id == 0x8086 && pci.subclass == 0x00) {
            device.driver = "e1000";
            device.description = "Intel e1000 Ethernet controller";
            device.supported = true;
        } else {
            device.driver = pci.subclass == 0x00 ? "ethernet" : "network";
            device.description = pci.subclass == 0x00 ? "Ethernet network controller" : "Network controller";
            device.supported = false;
        }
        break;
    case 0x03:
        device.category = HardwareCategory::Display;
        if (isIntelGpuPciDevice(pci)) {
            // Phase 1 is detection only: no modesetting and no
            // acceleration, so this must not claim a driver.
            const IntelGpuModel* model = intelGpuLookupModel(pci.device_id);
            device.driver = "intel-gpu-detect";
            device.description = model != nullptr
                ? model->name
                : "Intel display controller (unknown model)";
            device.supported = false;
        } else if (isNvidiaGpuPciDevice(pci)) {
            // Phase 1 is detection only, same as Intel above.
            device.driver = "nvidia-gpu-detect";
            device.description =
                "NVIDIA display controller (generation in summary)";
            device.supported = false;
        } else if (pci.vendor_id == 0x1234 && pci.device_id == 0x1111) {
            device.driver = "bochs-bga";
            device.description = "QEMU/Bochs VGA (BGA) display controller";
            device.supported = true;
        } else if (pci.vendor_id == 0x80EE && pci.device_id == 0xBEEF) {
            device.driver = "virtualbox-bga";
            device.description = "VirtualBox VGA (BGA) display controller";
            device.supported = true;
        } else if (pci.vendor_id == 0x15AD && pci.device_id == 0x0405) {
            device.driver = "vmware-svga";
            device.description = "VMware SVGA display controller";
            device.supported = true;
        } else {
            device.driver = "display-detect";
            device.description = pci.subclass == 0x00
                ? "VGA compatible display controller (no native driver)"
                : "Display controller (no native driver)";
            device.supported = false;
        }
        break;
    case 0x04:
        device.category = HardwareCategory::Audio;
        if (pci.subclass == 0x03) {
            device.driver = "hda";
            device.description = "High Definition Audio controller";
            device.supported = hdaAvailable();
        } else if (pci.subclass == 0x01) {
            device.driver = "audio";
            device.description = "Multimedia audio controller";
        } else {
            device.driver = "multimedia";
            device.description = "Multimedia controller";
        }
        break;
    case 0x06:
        device.category = HardwareCategory::Bridge;
        device.driver = "bridge";
        device.description = "PCI bridge device";
        break;
    case 0x0C:
        if (pci.subclass == 0x03) {
            device.category = HardwareCategory::Usb;
            device.driver = pci.prog_if == 0x30 ? "xhci" :
                            pci.prog_if == 0x20 ? "ehci" :
                            pci.prog_if == 0x10 ? "ohci" :
                            pci.prog_if == 0x00 ? "uhci" : "usb";
            device.description = usbControllerName(pci.prog_if);
            device.supported = pci.prog_if == 0x00 && uhciAvailable();
        }
        break;
    default:
        break;
    }

    return device;
}

bool shouldTrack(const HardwareDevice& device) {
    return device.category != HardwareCategory::Unknown;
}

void addDevice(const HardwareDevice& device) {
    if (g_device_count >= kMaxHardwareDevices || !shouldTrack(device)) {
        return;
    }
    g_devices[g_device_count++] = device;
}

void appendNvidiaGpuSummary(char* out, uint32_t& index,
                            uint32_t capacity) {
    appendText(out, index, capacity,
               "\nNVIDIA GPU (Phase 1 detection only; no "
               "acceleration, no modesetting):\n");
    if (nvidiaGpuCount() == 0) {
        appendText(out, index, capacity, "none detected\n");
        return;
    }
    for (uint32_t i = 0; i < nvidiaGpuCount(); ++i) {
        NvidiaGpuInfo info {};
        if (!nvidiaGpuAt(i, info)) continue;
        appendHex8(out, index, capacity, info.pci.bus);
        appendText(out, index, capacity, ":");
        appendHex8(out, index, capacity, info.pci.slot);
        appendText(out, index, capacity, ".");
        appendDecimal(out, index, capacity, info.pci.function);
        appendText(out, index, capacity, " 10de:");
        appendHex16(out, index, capacity, info.pci.device_id);
        appendText(out, index, capacity, " NVIDIA ");
        appendText(out, index, capacity,
                   nvidiaGpuGenerationName(
                       info.classification.generation));
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity,
                   nvidiaGpuSegmentName(info.classification.segment));
        appendText(out, index, capacity, " VRAM unknown (Phase 1)");
        appendCapsSummary(out, index, capacity, info.capabilities);
        appendText(out, index, capacity, "\n");
    }
}

void scanCallback(const PciDevice& pci, void*) {
    addDevice(classifyDevice(pci));
}

} // namespace

void initializeHardwareDevices() {
    g_device_count = 0;
    // Probe Intel GPUs first so their serial report precedes the
    // generic scan summary; classification below only reads the
    // static model table.
    initializeIntelGpus();
    initializeNvidiaGpus();
    initializeGpuMemory();
    initializeIntelGpuInit();
    // Display/render selection after GPU state is known. Both
    // fall back to the basic paths when no vendor driver is
    // initialised, which is always the case today.
    initializeBasicDisplay();
    initializeBasicRender();
    initializeSagamiVulkan();
    pciScan(scanCallback, nullptr);
    serialWrite("hardware: pci device scan complete\n");
}

uint32_t hardwareDeviceCount() {
    return g_device_count;
}

bool hardwareDeviceAt(uint32_t index, HardwareDevice& out) {
    if (index >= g_device_count) {
        return false;
    }
    out = g_devices[index];
    return true;
}

const char* hardwareCategoryName(HardwareCategory category) {
    switch (category) {
    case HardwareCategory::Storage:
        return "storage";
    case HardwareCategory::Usb:
        return "usb";
    case HardwareCategory::Network:
        return "network";
    case HardwareCategory::Audio:
        return "audio";
    case HardwareCategory::Display:
        return "display";
    case HardwareCategory::Bridge:
        return "bridge";
    default:
        return "unknown";
    }
}

uint32_t formatHardwareDeviceList(char* out, uint32_t capacity) {
    if (capacity == 0) {
        return 0;
    }

    uint32_t index = 0;
    appendText(out, index, capacity, "BUS DEV FN VID:DID CLASS SUB IF CATEGORY DRIVER STATUS DESCRIPTION\n");
    for (uint32_t i = 0; i < g_device_count; ++i) {
        const HardwareDevice& device = g_devices[i];
        appendHex8(out, index, capacity, device.pci.bus);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.slot);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.function);
        appendText(out, index, capacity, " ");
        appendHex16(out, index, capacity, device.pci.vendor_id);
        appendText(out, index, capacity, ":");
        appendHex16(out, index, capacity, device.pci.device_id);
        appendText(out, index, capacity, " ");
        appendHex8(out, index, capacity, device.pci.class_code);
        appendText(out, index, capacity, "    ");
        appendHex8(out, index, capacity, device.pci.subclass);
        appendText(out, index, capacity, "  ");
        appendHex8(out, index, capacity, device.pci.prog_if);
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, hardwareCategoryName(device.category));
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.driver);
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.supported ? "driver" : "detected");
        appendText(out, index, capacity, " ");
        appendText(out, index, capacity, device.description);
        appendText(out, index, capacity, "\n");
    }
    appendIntelGpuSummary(out, index, capacity);
    appendNvidiaGpuSummary(out, index, capacity);
    appendText(out, index, capacity, "\nDisplay: ");
    appendText(out, index, capacity,
               basicDisplayActiveDriver().name);
    appendText(out, index, capacity, " (");
    appendText(out, index, capacity,
               basicDisplayActiveDriver().status);
    appendText(out, index, capacity, ")\nRender: ");
    appendText(out, index, capacity,
               basicRenderActiveDriver().name);
    appendText(out, index, capacity,
               basicRenderHardwareAccelerated()
                   ? " (hardware accelerated)\n"
                   : " (software, no GPU acceleration)\n");
    appendText(out, index, capacity, "Vulkan: ");
    appendText(out, index, capacity, sagamiVulkanStatus());
    appendText(out, index, capacity, "\n");
    return index;
}

} // namespace sagami::kernel
