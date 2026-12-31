// Host unit tests for the pure GPU logic: PCI capability
// parsing, the range allocator, CPU 2D row operations, the
// Intel Gen9 probe preconditions and the Vulkan skeleton.
// These run on the build host (make test-host-gpu); they do not
// prove anything about real GPU hardware, which stays
// unverified until it is measured on a real machine.

#include "sagami/kernel/BasicDisplay.hpp"
#include "sagami/kernel/BasicRender.hpp"
#include "sagami/kernel/Gpu2d.hpp"
#include "sagami/kernel/GpuInfo.hpp"
#include "sagami/kernel/GpuMemory.hpp"
#include "sagami/kernel/IntelGpuInit.hpp"
#include "sagami/kernel/SagamiVulkan.hpp"

#include <cstdio>
#include <cstring>

using namespace sagami::kernel;

// GpuInfo.cpp's probe wrapper reads config space through this;
// the parser tests below never call it.
namespace sagami::kernel {
uint32_t pciReadConfig32(uint8_t, uint8_t, uint8_t, uint8_t) {
    return 0xFFFFFFFFu;
}
// IntelGpuInit.cpp queries the detected-GPU table; the host
// test drives the pure precondition evaluator directly.
uint32_t intelGpuCount() { return 0; }
bool intelGpuAt(uint32_t, IntelGpuInfo&) { return false; }
} // namespace sagami::kernel

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond)                                                     \
    do {                                                                \
        ++g_checks;                                                     \
        if (!(cond)) {                                                  \
            ++g_failures;                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        }                                                               \
    } while (0)

static void put16(uint8_t* config, uint32_t offset, uint16_t value) {
    config[offset] = static_cast<uint8_t>(value);
    config[offset + 1] = static_cast<uint8_t>(value >> 8);
}
static void put32(uint8_t* config, uint32_t offset, uint32_t value) {
    put16(config, offset, static_cast<uint16_t>(value));
    put16(config, offset + 2, static_cast<uint16_t>(value >> 16));
}

static void testCapabilities() {
    uint8_t config[256] {};
    // No capability list advertised.
    PciCapabilityInfo info = parsePciCapabilities(config);
    CHECK(!info.list_present);
    CHECK(!info.malformed);
    CHECK(!info.rebar_known); // unknown, not absent

    // PM at 0x40 -> MSI at 0x48 -> PCIe at 0x50 -> MSI-X 0x70.
    put16(config, 0x06, 0x0010); // status: cap list
    config[0x34] = 0x40;
    config[0x40] = 0x01; config[0x41] = 0x48;
    put16(config, 0x42, 0xC803); // PMC v3, PME from D0..D3hot
    put16(config, 0x44, 0x0000); // PMCSR: D0
    config[0x48] = 0x05; config[0x49] = 0x50;
    put16(config, 0x4A, 0x0085); // MSI on, MMC=2, 64-bit
    config[0x50] = 0x10; config[0x51] = 0x70;
    put16(config, 0x52, 0x0022); // PCIe v2, endpoint
    put32(config, 0x5C, (16u << 4) | 3u); // link cap 8GT/s x16
    put16(config, 0x62, (8u << 4) | 2u);  // link status 5GT/s x8
    config[0x70] = 0x11; config[0x71] = 0x00;
    put16(config, 0x72, 0x000F); // MSI-X 16 entries, off

    info = parsePciCapabilities(config);
    CHECK(info.list_present && !info.malformed);
    CHECK(info.count == 4);
    CHECK(info.pm_present && info.pm_version == 3);
    CHECK(info.pm_power_state == 0 && info.pm_pme_supported);
    CHECK(info.msi_present && info.msi_enabled && info.msi_64bit);
    CHECK(info.msi_multiple_message_capable == 2);
    CHECK(info.pcie_present && info.pcie_version == 2);
    CHECK(info.link_known);
    CHECK(info.link_max_speed == 3 && info.link_max_width == 16);
    CHECK(info.link_current_speed == 2 &&
          info.link_current_width == 8);
    CHECK(info.msix_present && !info.msix_enabled);
    CHECK(info.msix_table_size == 16);
    CHECK(!info.extended_caps_accessible && !info.rebar_known);
    CHECK(std::strcmp(pciLinkSpeedName(3), "8GT/s") == 0);
    CHECK(std::strcmp(pciLinkSpeedName(9), "unknown") == 0);

    // Zeroed link registers (integrated endpoint): unknown link.
    put32(config, 0x5C, 0);
    put16(config, 0x62, 0);
    info = parsePciCapabilities(config);
    CHECK(info.pcie_present && !info.link_known);

    // Looping chain is malformed, and parsing terminates.
    config[0x71] = 0x40;
    info = parsePciCapabilities(config);
    CHECK(info.malformed);

    // Chain escaping the capability window is malformed.
    config[0x34] = 0x20;
    info = parsePciCapabilities(config);
    CHECK(info.malformed);
}

static void testAllocator() {
    GpuRangeAllocator alloc;
    uint64_t offset = 0;
    CHECK(alloc.alloc(16, 1, offset) ==
          GpuMemoryStatus::PoolUnavailable);
    alloc.init(1024);
    CHECK(alloc.alloc(0, 1, offset) ==
          GpuMemoryStatus::InvalidArgument);
    CHECK(alloc.alloc(16, 3, offset) ==
          GpuMemoryStatus::InvalidArgument);
    CHECK(alloc.alloc(2048, 1, offset) ==
          GpuMemoryStatus::OutOfMemory);

    uint64_t a = 0, b = 0, c = 0;
    CHECK(alloc.alloc(100, 1, a) == GpuMemoryStatus::Ok && a == 0);
    CHECK(alloc.alloc(100, 256, b) == GpuMemoryStatus::Ok &&
          b == 256);
    // First-fit: c lands in the [100,256) hole at offset 128.
    CHECK(alloc.alloc(64, 64, c) == GpuMemoryStatus::Ok &&
          c == 128);
    GpuMemoryStats stats = alloc.stats();
    CHECK(stats.used_bytes == 264);
    CHECK(stats.allocation_count == 3);
    // Free blocks: [100,128), [192,256), [356,1024).
    CHECK(stats.free_block_count == 3);
    CHECK(stats.largest_free_bytes == 668);
    CHECK(stats.used_bytes + stats.free_bytes == 1024);

    // Double free and unknown offset are rejected, state intact.
    CHECK(alloc.free(b) == GpuMemoryStatus::Ok);
    CHECK(alloc.free(b) == GpuMemoryStatus::NotAllocated);
    CHECK(alloc.free(999) == GpuMemoryStatus::NotAllocated);
    CHECK(alloc.free(100) == GpuMemoryStatus::NotAllocated);

    // Freed space coalesces and can be reallocated whole.
    CHECK(alloc.free(a) == GpuMemoryStatus::Ok);
    CHECK(alloc.free(c) == GpuMemoryStatus::Ok);
    stats = alloc.stats();
    CHECK(stats.free_block_count == 1);
    CHECK(stats.largest_free_bytes == 1024);
    CHECK(alloc.alloc(1024, 4096, offset) == GpuMemoryStatus::Ok &&
          offset == 0);
    CHECK(alloc.alloc(1, 1, offset) ==
          GpuMemoryStatus::OutOfMemory);
}

static void testPoolsUnavailable() {
    // Without initializeGpuMemory() (and on the host, always),
    // no pool pretends to exist: VRAM allocations must fail
    // honestly instead of being served from system memory.
    GpuMemoryAllocation out {};
    CHECK(gpuMemoryAlloc(GpuMemoryPoolKind::DeviceLocal, 4096,
                         4096, out) ==
          GpuMemoryStatus::PoolUnavailable);
    CHECK(gpuMemoryAlloc(GpuMemoryPoolKind::StolenMemory, 4096,
                         4096, out) ==
          GpuMemoryStatus::PoolUnavailable);
    CHECK(!gpuMemoryPoolAvailable(GpuMemoryPoolKind::DeviceLocal));
}

static IntelGpuInfo makeHd620() {
    static const IntelGpuModel model {
        0x5916, IntelGpuGeneration::Gen9,
        IntelGpuFormFactor::Integrated, "HD Graphics 620",
        "Kaby Lake"};
    IntelGpuInfo info {};
    info.pci.vendor_id = 0x8086;
    info.pci.device_id = 0x5916;
    info.pci.class_code = 0x03;
    info.model = &model;
    info.command = 0x0006; // memory decode + bus master
    info.bar_present[0] = true;
    info.bars[0].is64 = true;
    info.bars[0].base = 0xE0000000ull;
    info.bars[0].size = 16ull * 1024 * 1024;
    info.bars[0].size_known = true;
    info.capabilities.pm_present = true;
    info.capabilities.pm_power_state = 0;
    return info;
}

static void testIntelInitPreconditions() {
    IntelGpuInfo info = makeHd620();
    IntelGpuInitReport report = intelGpuEvaluateInit(info, false);
    CHECK(report.state == IntelGpuInitState::ReadyToProbe);
    CHECK(report.blockers == kIntelBlockerNone);
    CHECK(report.bus_master);
    CHECK(!report.opt_in_compiled);

    // A neighbouring Gen9 part is not silently accepted.
    info.pci.device_id = 0x5917;
    report = intelGpuEvaluateInit(info, true);
    CHECK(report.state == IntelGpuInitState::UnsupportedDevice);

    info = makeHd620();
    info.command = 0x0004; // memory decode off
    report = intelGpuEvaluateInit(info, true);
    CHECK(report.state == IntelGpuInitState::Blocked);
    CHECK((report.blockers & kIntelBlockerMemoryDecodeOff) != 0);

    info = makeHd620();
    info.bars[0].base = 0x800000000ull; // above 4 GiB, in map
    report = intelGpuEvaluateInit(info, true);
    CHECK(report.state == IntelGpuInitState::ReadyToProbe);
    info.bars[0].base = 64ull * 1024 * 1024 * 1024; // at limit
    report = intelGpuEvaluateInit(info, true);
    CHECK((report.blockers & kIntelBlockerBar0Range) != 0);

    info = makeHd620();
    info.bars[0].size = 2ull * 1024 * 1024;
    report = intelGpuEvaluateInit(info, true);
    CHECK((report.blockers & kIntelBlockerBar0Size) != 0);

    info = makeHd620();
    info.capabilities.pm_power_state = 3; // D3hot
    report = intelGpuEvaluateInit(info, true);
    CHECK((report.blockers & kIntelBlockerPowerState) != 0);

    info = makeHd620();
    info.bar_present[0] = false;
    report = intelGpuEvaluateInit(info, true);
    CHECK((report.blockers & kIntelBlockerBar0Missing) != 0);
}

static void testCpu2d() {
    // divideBy255 is exact over the whole blend numerator range.
    for (uint32_t v = 0; v <= 255u * 255u; ++v) {
        if (divideBy255(v) != v / 255u) {
            CHECK(false);
            break;
        }
        if (v == 255u * 255u) {
            CHECK(true);
        }
    }
    // Overflow-hostile rects clip to nothing / the surface.
    Rect clipped = clipRectToSurface(
        {2000000000, 0, 2000000000, 10}, 100, 100,
        {0, 0, 100, 100});
    CHECK(clipped.width <= 0);
    clipped = clipRectToSurface({-5, -5, 20, 20}, 100, 100,
                                {0, 0, 8, 8});
    CHECK(clipped.x == 0 && clipped.y == 0);
    CHECK(clipped.width == 8 && clipped.height == 8);

    uint32_t row[7] {};
    fillPixels32(row, 0xAABBCCDDu, 7);
    for (uint32_t pixel : row) {
        CHECK(pixel == 0xAABBCCDDu);
    }
    fillPixels32(row + 1, 0x11223344u, 5); // odd alignment start
    CHECK(row[0] == 0xAABBCCDDu && row[1] == 0x11223344u);
    CHECK(row[5] == 0x11223344u && row[6] == 0xAABBCCDDu);

    // Copy with different pitches; padding must not be copied.
    uint8_t src[4 * 4 * 2] {};
    uint8_t dst[6 * 4 * 2] {};
    for (int i = 0; i < 8; ++i) {
        reinterpret_cast<uint32_t*>(src)[i] =
            0x1000u + static_cast<uint32_t>(i);
    }
    copyRect32(dst, 24, src, 16, 4, 2, {1, 0, 2, 2},
               {0, 0, 4, 2});
    CHECK(reinterpret_cast<uint32_t*>(dst)[1] == 0x1001u);
    CHECK(reinterpret_cast<uint32_t*>(dst)[2] == 0x1002u);
    CHECK(reinterpret_cast<uint32_t*>(dst)[0] == 0u);
    CHECK(reinterpret_cast<uint32_t*>(dst)[6 + 1] == 0x1005u);

    // Overlapping same-surface copy (scroll down one row).
    uint32_t surface[4 * 3] {};
    for (int i = 0; i < 12; ++i) {
        surface[i] = static_cast<uint32_t>(i);
    }
    copyRect32(reinterpret_cast<uint8_t*>(surface) + 16, 16,
               reinterpret_cast<const uint8_t*>(surface), 16,
               4, 3, {0, 0, 4, 2}, {0, 0, 4, 3});
    CHECK(surface[4] == 0u && surface[7] == 3u);
    CHECK(surface[8] == 4u && surface[11] == 7u);

    // Blend matches the reference formula.
    const PixelLayout layout {};
    const uint32_t dst_pixel = packPixel32({10, 20, 30, 255},
                                           layout);
    const uint32_t blended =
        blendPixel32(dst_pixel, {200, 100, 50, 255}, 128, layout);
    const Rgba out = unpackPixel32(blended, layout);
    CHECK(out.r == (200 * 128 + 10 * 127) / 255);
    CHECK(out.g == (100 * 128 + 20 * 127) / 255);
    CHECK(out.b == (50 * 128 + 30 * 127) / 255);
    CHECK(blendPixel32(dst_pixel, {1, 2, 3, 255}, 0, layout) ==
          dst_pixel);
}

static void testDriverSelection() {
    // Hardware renderer registered but unavailable: the
    // software Basic Render fallback must win.
    const RenderDriverInfo renderers[] = {
        {"basic", RenderBackendKind::SoftwareBasic, 0, true,
         false, ""},
        {"intel", RenderBackendKind::IntelHardware, 100, false,
         true, ""},
        {"nvidia", RenderBackendKind::NvidiaHardware, 100,
         false, true, ""},
    };
    CHECK(selectRenderDriver(renderers, 3) == 0);
    // Once a hardware renderer is genuinely available, it wins.
    RenderDriverInfo with_hw[3] = {renderers[0], renderers[1],
                                   renderers[2]};
    with_hw[1].available = true;
    CHECK(selectRenderDriver(with_hw, 3) == 1);
    CHECK(selectRenderDriver(renderers, 0) == -1);

    const DisplayDriverInfo displays[] = {
        {"basic", DisplayBackendKind::FirmwareFramebuffer, 0,
         true, false, ""},
        {"intel", DisplayBackendKind::IntelNative, 100, false,
         true, ""},
    };
    CHECK(selectDisplayDriver(displays, 2) == 0);
    DisplayDriverInfo display_hw[2] = {displays[0], displays[1]};
    display_hw[1].available = true;
    CHECK(selectDisplayDriver(display_hw, 2) == 1);

    // The registered software renderer is honestly labelled.
    initializeBasicRender();
    CHECK(!basicRenderHardwareAccelerated());
    CHECK(basicRenderActiveDriver().kind ==
          RenderBackendKind::SoftwareBasic);
}

int main() {
    testCapabilities();
    testAllocator();
    testPoolsUnavailable();
    testIntelInitPreconditions();
    testCpu2d();
    testDriverSelection();
    // Vulkan skeleton: version answers, everything else is an
    // honest incompatible-driver failure with zero devices.
    uint32_t version = 0;
    CHECK(sagamiVkEnumerateInstanceVersion(version) ==
          SagamiVkResult::Success);
    CHECK(version == kSagamiVkSkeletonVersion);
    CHECK(sagamiVkCreateInstance() ==
          SagamiVkResult::ErrorIncompatibleDriver);
    uint32_t device_count = 12345;
    CHECK(sagamiVkEnumeratePhysicalDevices(device_count) ==
          SagamiVkResult::ErrorIncompatibleDriver);
    CHECK(device_count == 0);
    CHECK(sagamiVulkanPhysicalDeviceCount() == 0);
    std::printf("gpu host tests: %d checks, %d failures\n",
                g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
