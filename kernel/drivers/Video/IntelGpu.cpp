#include "sagami/kernel/IntelGpu.hpp"

#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {
namespace {

constexpr uint16_t kIntelVendorId = 0x8086;
constexpr uint8_t kPciClassDisplay = 0x03;
constexpr uint32_t kMaxIntelGpus = 8;

constexpr IntelGpuGeneration kGen6 = IntelGpuGeneration::Gen6;
constexpr IntelGpuGeneration kGen7 = IntelGpuGeneration::Gen7;
constexpr IntelGpuGeneration kGen8 = IntelGpuGeneration::Gen8;
constexpr IntelGpuGeneration kGen9 = IntelGpuGeneration::Gen9;
constexpr IntelGpuGeneration kGen11 = IntelGpuGeneration::Gen11;
constexpr IntelGpuGeneration kXeLp = IntelGpuGeneration::Gen12XeLp;
constexpr IntelGpuGeneration kXeHpg = IntelGpuGeneration::XeHpg;
constexpr IntelGpuGeneration kXeLpg = IntelGpuGeneration::XeLpg;
constexpr IntelGpuFormFactor kIntegrated = IntelGpuFormFactor::Integrated;
constexpr IntelGpuFormFactor kDiscrete = IntelGpuFormFactor::Discrete;

// Known Intel GPU device IDs, grouped by generation. Product names
// and codenames follow Intel's published PCI ID tables
// (dgpu-docs.intel.com supported-hardware pages); generic names
// ("HD Graphics", "Graphics") are used where Intel lists no
// specific SKU name for an ID, rather than guessing one. An ID
// missing here is reported as an unknown Intel display controller,
// never assigned a guessed generation.
constexpr IntelGpuModel kModels[] {
    // Gen6, Sandy Bridge (identified for completeness; the Phase 1
    // target range starts at Gen7).
    {0x0102, kGen6, kIntegrated, "HD Graphics 2000", "Sandy Bridge"},
    {0x0106, kGen6, kIntegrated, "HD Graphics 2000", "Sandy Bridge"},
    {0x010A, kGen6, kIntegrated, "HD Graphics 2000", "Sandy Bridge"},
    {0x0112, kGen6, kIntegrated, "HD Graphics 3000", "Sandy Bridge"},
    {0x0116, kGen6, kIntegrated, "HD Graphics 3000", "Sandy Bridge"},
    {0x0122, kGen6, kIntegrated, "HD Graphics 3000", "Sandy Bridge"},
    {0x0126, kGen6, kIntegrated, "HD Graphics 3000", "Sandy Bridge"},
    // Gen7, Ivy Bridge.
    {0x0152, kGen7, kIntegrated, "HD Graphics 2500", "Ivy Bridge"},
    {0x0156, kGen7, kIntegrated, "HD Graphics 2500", "Ivy Bridge"},
    {0x015A, kGen7, kIntegrated, "HD Graphics", "Ivy Bridge"},
    {0x0162, kGen7, kIntegrated, "HD Graphics 4000", "Ivy Bridge"},
    {0x0166, kGen7, kIntegrated, "HD Graphics 4000", "Ivy Bridge"},
    {0x016A, kGen7, kIntegrated, "HD Graphics P4000", "Ivy Bridge"},
    // Gen7, Bay Trail.
    {0x0155, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    {0x0157, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    {0x0F30, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    {0x0F31, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    {0x0F32, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    {0x0F33, kGen7, kIntegrated, "HD Graphics", "Bay Trail"},
    // Gen7, Haswell.
    {0x0402, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0406, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x040A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x040B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x040E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0412, kGen7, kIntegrated, "HD Graphics 4600", "Haswell"},
    {0x0416, kGen7, kIntegrated, "HD Graphics 4600", "Haswell"},
    {0x041A, kGen7, kIntegrated, "HD Graphics P4600/P4700", "Haswell"},
    {0x041B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x041E, kGen7, kIntegrated, "HD Graphics 4400", "Haswell"},
    {0x0422, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0426, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x042A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x042B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x042E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A02, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A06, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A0A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A0B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A0E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A12, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A16, kGen7, kIntegrated, "HD Graphics 4400", "Haswell"},
    {0x0A1A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A1B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A1E, kGen7, kIntegrated, "HD Graphics 4200", "Haswell"},
    {0x0A22, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A26, kGen7, kIntegrated, "HD Graphics 5000", "Haswell"},
    {0x0A2A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A2B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0A2E, kGen7, kIntegrated, "Iris Graphics 5100", "Haswell"},
    {0x0C02, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C06, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C0A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C0B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C0E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C12, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C16, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C1A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C1B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C1E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C22, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C26, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C2A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C2B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0C2E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D02, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D06, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D0A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D0B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D0E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D12, kGen7, kIntegrated, "HD Graphics 4600", "Haswell"},
    {0x0D16, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D1A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D1B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D1E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D22, kGen7, kIntegrated, "Iris Pro Graphics 5200", "Haswell"},
    {0x0D26, kGen7, kIntegrated, "Iris Pro Graphics P5200", "Haswell"},
    {0x0D2A, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D2B, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    {0x0D2E, kGen7, kIntegrated, "HD Graphics", "Haswell"},
    // Gen8, Broadwell.
    {0x1602, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x1606, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x160A, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x160B, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x160D, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x160E, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x1612, kGen8, kIntegrated, "HD Graphics 5600", "Broadwell"},
    {0x1616, kGen8, kIntegrated, "HD Graphics 5500", "Broadwell"},
    {0x161A, kGen8, kIntegrated, "HD Graphics P5700", "Broadwell"},
    {0x161B, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x161D, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x161E, kGen8, kIntegrated, "HD Graphics 5300", "Broadwell"},
    {0x1622, kGen8, kIntegrated, "Iris Pro Graphics 6200", "Broadwell"},
    {0x1626, kGen8, kIntegrated, "HD Graphics 6000", "Broadwell"},
    {0x162A, kGen8, kIntegrated, "Iris Pro Graphics P6300", "Broadwell"},
    {0x162B, kGen8, kIntegrated, "Iris Graphics 6100", "Broadwell"},
    {0x162D, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x162E, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x1632, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x1636, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x163A, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x163B, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x163D, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    {0x163E, kGen8, kIntegrated, "HD Graphics", "Broadwell"},
    // Gen8, Cherryview.
    {0x22B0, kGen8, kIntegrated, "HD Graphics", "Cherryview"},
    {0x22B1, kGen8, kIntegrated, "HD Graphics", "Cherryview"},
    {0x22B2, kGen8, kIntegrated, "HD Graphics", "Cherryview"},
    {0x22B3, kGen8, kIntegrated, "HD Graphics", "Cherryview"},
    // Gen9, Skylake.
    {0x1902, kGen9, kIntegrated, "HD Graphics 510", "Skylake"},
    {0x1906, kGen9, kIntegrated, "HD Graphics 510", "Skylake"},
    {0x190A, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x190B, kGen9, kIntegrated, "HD Graphics 510", "Skylake"},
    {0x190E, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x1912, kGen9, kIntegrated, "HD Graphics 530", "Skylake"},
    {0x1913, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x1915, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x1916, kGen9, kIntegrated, "HD Graphics 520", "Skylake"},
    {0x1917, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x191A, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x191B, kGen9, kIntegrated, "HD Graphics 530", "Skylake"},
    {0x191D, kGen9, kIntegrated, "HD Graphics P530", "Skylake"},
    {0x191E, kGen9, kIntegrated, "HD Graphics 515", "Skylake"},
    {0x1921, kGen9, kIntegrated, "HD Graphics 520", "Skylake"},
    {0x1923, kGen9, kIntegrated, "HD Graphics 535", "Skylake"},
    {0x1926, kGen9, kIntegrated, "Iris Graphics 540", "Skylake"},
    {0x1927, kGen9, kIntegrated, "Iris Graphics 550", "Skylake"},
    {0x192A, kGen9, kIntegrated, "HD Graphics", "Skylake"},
    {0x192B, kGen9, kIntegrated, "Iris Graphics 555", "Skylake"},
    {0x192D, kGen9, kIntegrated, "Iris Graphics P555", "Skylake"},
    {0x1932, kGen9, kIntegrated, "Iris Pro Graphics 580", "Skylake"},
    {0x193A, kGen9, kIntegrated, "Iris Pro Graphics P580", "Skylake"},
    {0x193B, kGen9, kIntegrated, "Iris Pro Graphics 580", "Skylake"},
    {0x193D, kGen9, kIntegrated, "Iris Pro Graphics P580", "Skylake"},
    // Gen9, Apollo Lake / Gemini Lake.
    {0x0A84, kGen9, kIntegrated, "HD Graphics", "Apollo Lake"},
    {0x1A84, kGen9, kIntegrated, "HD Graphics", "Apollo Lake"},
    {0x1A85, kGen9, kIntegrated, "HD Graphics", "Apollo Lake"},
    {0x3184, kGen9, kIntegrated, "UHD Graphics 605", "Gemini Lake"},
    {0x3185, kGen9, kIntegrated, "UHD Graphics 600", "Gemini Lake"},
    {0x5A84, kGen9, kIntegrated, "HD Graphics 505", "Apollo Lake"},
    {0x5A85, kGen9, kIntegrated, "HD Graphics 500", "Apollo Lake"},
    // Gen9, Kaby Lake.
    {0x5902, kGen9, kIntegrated, "HD Graphics 610", "Kaby Lake"},
    {0x5906, kGen9, kIntegrated, "HD Graphics 610", "Kaby Lake"},
    {0x5908, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x590A, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x590B, kGen9, kIntegrated, "HD Graphics 610", "Kaby Lake"},
    {0x590E, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x5912, kGen9, kIntegrated, "HD Graphics 630", "Kaby Lake"},
    {0x5913, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x5915, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x5916, kGen9, kIntegrated, "HD Graphics 620", "Kaby Lake"},
    {0x5917, kGen9, kIntegrated, "UHD Graphics 620", "Kaby Lake"},
    {0x591A, kGen9, kIntegrated, "HD Graphics P630", "Kaby Lake"},
    {0x591B, kGen9, kIntegrated, "HD Graphics 630", "Kaby Lake"},
    {0x591C, kGen9, kIntegrated, "UHD Graphics 615", "Kaby Lake"},
    {0x591D, kGen9, kIntegrated, "HD Graphics P630", "Kaby Lake"},
    {0x591E, kGen9, kIntegrated, "HD Graphics 615", "Kaby Lake"},
    {0x5921, kGen9, kIntegrated, "HD Graphics 620", "Kaby Lake"},
    {0x5923, kGen9, kIntegrated, "HD Graphics 635", "Kaby Lake"},
    {0x5926, kGen9, kIntegrated, "Iris Plus Graphics 640", "Kaby Lake"},
    {0x5927, kGen9, kIntegrated, "Iris Plus Graphics 650", "Kaby Lake"},
    {0x593B, kGen9, kIntegrated, "HD Graphics", "Kaby Lake"},
    {0x87C0, kGen9, kIntegrated, "UHD Graphics 617", "Kaby Lake"},
    // Gen9, Coffee Lake / Whiskey Lake.
    {0x3E90, kGen9, kIntegrated, "UHD Graphics 610", "Coffee Lake"},
    {0x3E91, kGen9, kIntegrated, "UHD Graphics 630", "Coffee Lake"},
    {0x3E92, kGen9, kIntegrated, "UHD Graphics 630", "Coffee Lake"},
    {0x3E93, kGen9, kIntegrated, "UHD Graphics 610", "Coffee Lake"},
    {0x3E94, kGen9, kIntegrated, "UHD Graphics P630", "Coffee Lake"},
    {0x3E96, kGen9, kIntegrated, "UHD Graphics P630", "Coffee Lake"},
    {0x3E98, kGen9, kIntegrated, "UHD Graphics 630", "Coffee Lake"},
    {0x3E99, kGen9, kIntegrated, "UHD Graphics 610", "Coffee Lake"},
    {0x3E9A, kGen9, kIntegrated, "UHD Graphics P630", "Coffee Lake"},
    {0x3E9B, kGen9, kIntegrated, "UHD Graphics 630", "Coffee Lake"},
    {0x3E9C, kGen9, kIntegrated, "UHD Graphics 610", "Coffee Lake"},
    {0x3EA0, kGen9, kIntegrated, "UHD Graphics 620", "Whiskey Lake"},
    {0x3EA1, kGen9, kIntegrated, "UHD Graphics 610", "Coffee Lake"},
    {0x3EA2, kGen9, kIntegrated, "UHD Graphics", "Coffee Lake"},
    {0x3EA3, kGen9, kIntegrated, "UHD Graphics", "Coffee Lake"},
    {0x3EA4, kGen9, kIntegrated, "UHD Graphics", "Coffee Lake"},
    {0x3EA5, kGen9, kIntegrated, "Iris Plus Graphics 655", "Coffee Lake"},
    {0x3EA6, kGen9, kIntegrated, "Iris Plus Graphics 645", "Coffee Lake"},
    {0x3EA7, kGen9, kIntegrated, "HD Graphics", "Coffee Lake"},
    {0x3EA8, kGen9, kIntegrated, "Iris Plus Graphics 655", "Coffee Lake"},
    {0x3EA9, kGen9, kIntegrated, "UHD Graphics 620", "Coffee Lake"},
    {0x87CA, kGen9, kIntegrated, "UHD Graphics", "Coffee Lake"},
    // Gen9, Comet Lake.
    {0x9B21, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9B41, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BA0, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BA2, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BA4, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BA5, kGen9, kIntegrated, "UHD Graphics 610", "Comet Lake"},
    {0x9BA8, kGen9, kIntegrated, "UHD Graphics 610", "Comet Lake"},
    {0x9BAA, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BAB, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BAC, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BC0, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BC2, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BC4, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BC5, kGen9, kIntegrated, "UHD Graphics 630", "Comet Lake"},
    {0x9BC6, kGen9, kIntegrated, "UHD Graphics P630", "Comet Lake"},
    {0x9BC8, kGen9, kIntegrated, "UHD Graphics 630", "Comet Lake"},
    {0x9BCA, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BCB, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BCC, kGen9, kIntegrated, "UHD Graphics", "Comet Lake"},
    {0x9BE6, kGen9, kIntegrated, "UHD Graphics P630", "Comet Lake"},
    {0x9BF6, kGen9, kIntegrated, "UHD Graphics P630", "Comet Lake"},
    // Gen11, Ice Lake.
    {0x8A50, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A51, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A52, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A53, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A54, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A56, kGen11, kIntegrated, "UHD Graphics", "Ice Lake"},
    {0x8A57, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A58, kGen11, kIntegrated, "UHD Graphics", "Ice Lake"},
    {0x8A59, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A5A, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A5B, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A5C, kGen11, kIntegrated, "Iris Plus Graphics", "Ice Lake"},
    {0x8A5D, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A70, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    {0x8A71, kGen11, kIntegrated, "HD Graphics", "Ice Lake"},
    // Gen11, Elkhart Lake / Jasper Lake.
    {0x4541, kGen11, kIntegrated, "UHD Graphics", "Elkhart Lake"},
    {0x4551, kGen11, kIntegrated, "UHD Graphics", "Elkhart Lake"},
    {0x4555, kGen11, kIntegrated, "UHD Graphics", "Elkhart Lake"},
    {0x4557, kGen11, kIntegrated, "UHD Graphics", "Elkhart Lake"},
    {0x4571, kGen11, kIntegrated, "UHD Graphics", "Elkhart Lake"},
    {0x4E51, kGen11, kIntegrated, "UHD Graphics", "Jasper Lake"},
    {0x4E55, kGen11, kIntegrated, "UHD Graphics", "Jasper Lake"},
    {0x4E57, kGen11, kIntegrated, "UHD Graphics", "Jasper Lake"},
    {0x4E61, kGen11, kIntegrated, "UHD Graphics", "Jasper Lake"},
    {0x4E71, kGen11, kIntegrated, "UHD Graphics", "Jasper Lake"},
    // Gen12 Xe-LP, Tiger Lake.
    {0x9A40, kXeLp, kIntegrated, "Iris Xe Graphics", "Tiger Lake"},
    {0x9A49, kXeLp, kIntegrated, "Iris Xe Graphics", "Tiger Lake"},
    {0x9A59, kXeLp, kIntegrated, "UHD Graphics", "Tiger Lake"},
    {0x9A60, kXeLp, kIntegrated, "UHD Graphics", "Tiger Lake"},
    {0x9A68, kXeLp, kIntegrated, "UHD Graphics", "Tiger Lake"},
    {0x9A70, kXeLp, kIntegrated, "UHD Graphics", "Tiger Lake"},
    {0x9A78, kXeLp, kIntegrated, "UHD Graphics", "Tiger Lake"},
    {0x9AC0, kXeLp, kIntegrated, "Graphics", "Tiger Lake"},
    {0x9AC9, kXeLp, kIntegrated, "Graphics", "Tiger Lake"},
    {0x9AD9, kXeLp, kIntegrated, "Graphics", "Tiger Lake"},
    {0x9AF8, kXeLp, kIntegrated, "Graphics", "Tiger Lake"},
    // Gen12 Xe-LP, Rocket Lake.
    {0x4C8A, kXeLp, kIntegrated, "UHD Graphics 750", "Rocket Lake"},
    {0x4C8B, kXeLp, kIntegrated, "UHD Graphics 730", "Rocket Lake"},
    {0x4C90, kXeLp, kIntegrated, "UHD Graphics P750", "Rocket Lake"},
    {0x4C9A, kXeLp, kIntegrated, "UHD Graphics P750", "Rocket Lake"},
    // Gen12 Xe-LP, Alder Lake-S.
    {0x4680, kXeLp, kIntegrated, "UHD Graphics 770", "Alder Lake-S"},
    {0x4682, kXeLp, kIntegrated, "UHD Graphics 730", "Alder Lake-S"},
    {0x4688, kXeLp, kIntegrated, "UHD Graphics 770", "Alder Lake-S"},
    {0x468A, kXeLp, kIntegrated, "UHD Graphics 770", "Alder Lake-S"},
    {0x468B, kXeLp, kIntegrated, "UHD Graphics 770", "Alder Lake-S"},
    {0x4690, kXeLp, kIntegrated, "UHD Graphics 770", "Alder Lake-S"},
    {0x4692, kXeLp, kIntegrated, "UHD Graphics 730", "Alder Lake-S"},
    {0x4693, kXeLp, kIntegrated, "UHD Graphics 710", "Alder Lake-S"},
    // Gen12 Xe-LP, Alder Lake-P.
    {0x4626, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x4628, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x462A, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46A0, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46A1, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46A2, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46A3, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46A6, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46A8, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46AA, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46B0, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46B1, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46B2, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46B3, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46C0, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46C1, kXeLp, kIntegrated, "Iris Xe Graphics", "Alder Lake-P"},
    {0x46C2, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    {0x46C3, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-P"},
    // Gen12 Xe-LP, Alder Lake-N / Twin Lake.
    {0x46D0, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-N"},
    {0x46D1, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-N"},
    {0x46D2, kXeLp, kIntegrated, "UHD Graphics", "Alder Lake-N"},
    {0x46D3, kXeLp, kIntegrated, "Graphics", "Twin Lake"},
    {0x46D4, kXeLp, kIntegrated, "Graphics", "Twin Lake"},
    // Gen12 Xe-LP, Raptor Lake-S.
    {0xA780, kXeLp, kIntegrated, "UHD Graphics 770", "Raptor Lake-S"},
    {0xA781, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-S"},
    {0xA782, kXeLp, kIntegrated, "UHD Graphics 730", "Raptor Lake-S"},
    {0xA783, kXeLp, kIntegrated, "UHD Graphics 710", "Raptor Lake-S"},
    {0xA788, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-S"},
    {0xA789, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-S"},
    {0xA78A, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-S"},
    {0xA78B, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-S"},
    // Gen12 Xe-LP, Raptor Lake-P/U.
    {0xA720, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-P"},
    {0xA721, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-P"},
    {0xA7A0, kXeLp, kIntegrated, "Iris Xe Graphics", "Raptor Lake-P"},
    {0xA7A1, kXeLp, kIntegrated, "Iris Xe Graphics", "Raptor Lake-P"},
    {0xA7A8, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-P"},
    {0xA7A9, kXeLp, kIntegrated, "UHD Graphics", "Raptor Lake-P"},
    {0xA7AA, kXeLp, kIntegrated, "Graphics", "Raptor Lake-P"},
    {0xA7AB, kXeLp, kIntegrated, "Graphics", "Raptor Lake-P"},
    {0xA7AC, kXeLp, kIntegrated, "Graphics", "Raptor Lake-U"},
    {0xA7AD, kXeLp, kIntegrated, "Graphics", "Raptor Lake-U"},
    // Gen12 Xe-LP, DG1 discrete.
    {0x4905, kXeLp, kDiscrete, "Iris Xe MAX Graphics", "DG1"},
    {0x4907, kXeLp, kDiscrete, "Server GPU SG-18M", "DG1"},
    {0x4908, kXeLp, kDiscrete, "Iris Xe Graphics", "DG1"},
    {0x4909, kXeLp, kDiscrete, "Iris Xe MAX 100 Graphics", "DG1"},
    // Xe-HPG, DG2 Alchemist (Arc A-series).
    {0x5690, kXeHpg, kDiscrete, "Arc A770M Graphics", "DG2 Alchemist"},
    {0x5691, kXeHpg, kDiscrete, "Arc A730M Graphics", "DG2 Alchemist"},
    {0x5692, kXeHpg, kDiscrete, "Arc A550M Graphics", "DG2 Alchemist"},
    {0x5693, kXeHpg, kDiscrete, "Arc A370M Graphics", "DG2 Alchemist"},
    {0x5694, kXeHpg, kDiscrete, "Arc A350M Graphics", "DG2 Alchemist"},
    {0x5696, kXeHpg, kDiscrete, "Arc A570M Graphics", "DG2 Alchemist"},
    {0x5697, kXeHpg, kDiscrete, "Arc A530M Graphics", "DG2 Alchemist"},
    {0x56A0, kXeHpg, kDiscrete, "Arc A770 Graphics", "DG2 Alchemist"},
    {0x56A1, kXeHpg, kDiscrete, "Arc A750 Graphics", "DG2 Alchemist"},
    {0x56A2, kXeHpg, kDiscrete, "Arc A580 Graphics", "DG2 Alchemist"},
    {0x56A5, kXeHpg, kDiscrete, "Arc A380 Graphics", "DG2 Alchemist"},
    {0x56A6, kXeHpg, kDiscrete, "Arc A310 Graphics", "DG2 Alchemist"},
    {0x56B0, kXeHpg, kDiscrete, "Arc Pro A30M Graphics", "DG2 Alchemist"},
    {0x56B1, kXeHpg, kDiscrete, "Arc Pro A40/A50 Graphics", "DG2 Alchemist"},
    {0x56B2, kXeHpg, kDiscrete, "Arc Pro A60M Graphics", "DG2 Alchemist"},
    {0x56B3, kXeHpg, kDiscrete, "Arc Pro A60 Graphics", "DG2 Alchemist"},
    {0x56BA, kXeHpg, kDiscrete, "Arc A380E Graphics", "DG2 Alchemist"},
    {0x56BB, kXeHpg, kDiscrete, "Arc A310E Graphics", "DG2 Alchemist"},
    {0x56BC, kXeHpg, kDiscrete, "Arc A370E Graphics", "DG2 Alchemist"},
    {0x56BD, kXeHpg, kDiscrete, "Arc A350E Graphics", "DG2 Alchemist"},
    // Xe-LPG, Meteor Lake / Arrow Lake.
    {0x7D40, kXeLpg, kIntegrated, "Graphics", "Meteor Lake"},
    {0x7D41, kXeLpg, kIntegrated, "Graphics", "Arrow Lake-U"},
    {0x7D45, kXeLpg, kIntegrated, "Graphics", "Meteor Lake"},
    {0x7D51, kXeLpg, kIntegrated, "Graphics", "Arrow Lake-H"},
    {0x7D55, kXeLpg, kIntegrated, "Arc Graphics", "Meteor Lake"},
    {0x7D67, kXeLpg, kIntegrated, "Graphics", "Arrow Lake-S"},
    {0x7DD5, kXeLpg, kIntegrated, "Graphics", "Meteor Lake"},
};

IntelGpuInfo g_gpus[kMaxIntelGpus];
uint32_t g_gpu_count = 0;

void serialWriteHexFixed(uint64_t value, uint32_t digits, bool prefix = true) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    if (prefix) {
        serialWrite("0x");
    }
    for (uint32_t i = 0; i < digits; ++i) {
        const uint32_t shift = (digits - 1 - i) * 4;
        char text[2] {kDigits[(value >> shift) & 0xFu], '\0'};
        serialWrite(text);
    }
}

void serialWriteDecimal(uint64_t value) {
    char buffer[20] {};
    uint32_t index = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && index < sizeof(buffer)) {
        buffer[index++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (index > 0) {
        char text[2] {buffer[--index], '\0'};
        serialWrite(text);
    }
}

void serialWriteSize(uint64_t bytes) {
    constexpr uint64_t kKiB = 1024ull;
    constexpr uint64_t kMiB = 1024ull * kKiB;
    constexpr uint64_t kGiB = 1024ull * kMiB;
    if (bytes >= kGiB && bytes % kGiB == 0) {
        serialWriteDecimal(bytes / kGiB);
        serialWrite(" GiB");
    } else if (bytes >= kMiB && bytes % kMiB == 0) {
        serialWriteDecimal(bytes / kMiB);
        serialWrite(" MiB");
    } else if (bytes >= kKiB && bytes % kKiB == 0) {
        serialWriteDecimal(bytes / kKiB);
        serialWrite(" KiB");
    } else {
        serialWriteDecimal(bytes);
        serialWrite(" B");
    }
}

// Conventional BAR roles. Only claimed for generations whose
// layout is documented this way; anything else stays a plain BAR
// number so the log never invents a role.
const char* barRole(const IntelGpuInfo& info, uint8_t bar_index) {
    const IntelGpuModel* model = info.model;
    if (model == nullptr) {
        return nullptr;
    }
    const bool integrated = model->form_factor == kIntegrated;
    if (bar_index == 0) {
        if (integrated && model->generation != kXeLpg) {
            return "GTTMMADR (MMIO+GTT)";
        }
        return "MMIO";
    }
    if (bar_index == 2) {
        if (integrated && model->generation != kXeLpg) {
            return "GMADR aperture";
        }
        if (model->generation == kXeHpg) {
            return "local-memory aperture";
        }
        return "aperture";
    }
    if (bar_index == 4 && integrated) {
        return "IOBAR";
    }
    return nullptr;
}

void logGpu(const IntelGpuInfo& info) {
    serialWrite("intel-gpu: ");
    serialWriteHexFixed(info.pci.bus, 2, false);
    serialWrite(":");
    serialWriteHexFixed(info.pci.slot, 2, false);
    serialWrite(".");
    serialWriteDecimal(info.pci.function);
    serialWrite(" 8086:");
    serialWriteHexFixed(info.pci.device_id, 4, false);
    serialWrite(" rev ");
    serialWriteHexFixed(info.pci.revision_id, 2);
    serialWrite(" class ");
    serialWriteHexFixed(info.pci.class_code, 2, false);
    serialWriteHexFixed(info.pci.subclass, 2, false);
    serialWrite(" Intel ");
    if (info.model != nullptr) {
        serialWrite(info.model->name);
        serialWrite(" gen=");
        serialWrite(intelGpuGenerationName(info.model->generation));
        serialWrite(" codename=");
        serialWrite(info.model->codename);
        serialWrite(" form=");
        serialWrite(intelGpuFormFactorName(info.model->form_factor));
    } else {
        serialWrite("display controller (unknown model; generation unknown)");
    }
    serialWrite(" subsystem=");
    serialWriteHexFixed(info.subsystem_vendor_id, 4, false);
    serialWrite(":");
    serialWriteHexFixed(info.subsystem_device_id, 4, false);
    serialWrite(" command=");
    serialWriteHexFixed(info.command, 4);
    serialWrite(" irq=");
    serialWriteDecimal(info.interrupt_line);
    serialWrite("/");
    serialWriteDecimal(info.interrupt_pin);
    serialWrite(" status=");
    serialWrite(intelGpuSupportStatus());
    serialWrite("\n");

    for (uint8_t i = 0; i < 6; ++i) {
        if (!info.bar_present[i]) {
            continue;
        }
        const PciBarInfo& bar = info.bars[i];
        serialWrite("intel-gpu:   BAR");
        serialWriteDecimal(i);
        const char* role = barRole(info, i);
        if (role != nullptr) {
            serialWrite(" ");
            serialWrite(role);
        }
        serialWrite(bar.io ? " io" : " mem");
        if (bar.is64) {
            serialWrite("64");
        }
        if (bar.prefetchable) {
            serialWrite(" prefetchable");
        }
        serialWrite(" base=");
        serialWriteHexFixed(bar.base, bar.base > 0xFFFFFFFFull ? 16 : 8);
        serialWrite(" size=");
        if (bar.size_known) {
            serialWriteSize(bar.size);
        } else {
            serialWrite("unknown");
        }
        if (i == 2 && !bar.io) {
            // The aperture is a CPU-visible window (into system
            // memory via the GTT on integrated parts, into local
            // memory on Arc), not the total GPU memory.
            serialWrite(" (aperture window, not total GPU memory)");
        }
        serialWrite("\n");
    }

    if (info.model != nullptr && info.model->form_factor == kIntegrated) {
        serialWrite("intel-gpu:   DSM ");
        if (info.stolen_known) {
            serialWrite("base=");
            serialWriteHexFixed(info.stolen_base,
                                info.stolen_base > 0xFFFFFFFFull ? 16 : 8);
            serialWrite(" size=");
            serialWriteSize(info.stolen_size);
        } else {
            serialWrite("unknown (no decodable firmware reservation)");
        }
        serialWrite(" gmch=");
        serialWriteHexFixed(info.gmch_raw, 8);
        if (info.stolen_reserved) {
            serialWrite(" reserved-in-pmm");
        }
        serialWrite("\n");
    }
    const PciCommandState command = decodePciCommand(info.command);
    serialWrite("intel-gpu:   decode mem=");
    serialWrite(command.memory_decode ? "on" : "off");
    serialWrite(" io=");
    serialWrite(command.io_decode ? "on" : "off");
    serialWrite(" bus-master=");
    serialWrite(command.bus_master ? "on" : "off");
    serialWrite(" intx=");
    serialWrite(command.intx_disabled ? "disabled" : "enabled");
    serialWrite("\n");
    logPciCapabilities("intel-gpu:   ", info.capabilities);
}

// Decode the firmware Data Stolen Memory reservation for an
// integrated GPU from the GMCH graphics-mode-select field and the
// BDSM base register. Field positions follow the i915/QEMU IGD
// layout: GMS at bits 3..7 up to Gen7, bits 8..15 from Gen8, with
// the Gen9+ small-size encoding above 0xF0; BDSM at config 0x5C,
// moving to 0xC0/0xC4 (64-bit) on Gen11 and later. Implausible
// decodes are reported as unknown instead of trusted.
void probeStolenMemory(IntelGpuInfo& info) {
    const IntelGpuModel* model = info.model;
    if (model == nullptr || model->form_factor != kIntegrated) {
        return;
    }
    const PciDevice& pci = info.pci;
    info.gmch_raw = pciReadConfig32(pci.bus, pci.slot, pci.function, 0x50);
    uint64_t size = 0;
    if (model->generation == kGen6 || model->generation == kGen7) {
        const uint32_t gms = (info.gmch_raw >> 3) & 0x1Fu;
        size = static_cast<uint64_t>(gms) * 32ull * 1024 * 1024;
    } else {
        const uint32_t gms = (info.gmch_raw >> 8) & 0xFFu;
        if (model->generation == kGen8) {
            size = static_cast<uint64_t>(gms) * 32ull * 1024 * 1024;
        } else if (gms < 0xF0u) {
            size = static_cast<uint64_t>(gms) * 32ull * 1024 * 1024;
        } else {
            size = static_cast<uint64_t>(gms - 0xF0u + 1u) * 4ull * 1024 * 1024;
        }
    }
    uint64_t base = 0;
    if (model->generation == kGen11 || model->generation == kXeLp ||
        model->generation == kXeLpg) {
        base = static_cast<uint64_t>(
                   pciReadConfig32(pci.bus, pci.slot, pci.function, 0xC0)) |
               (static_cast<uint64_t>(
                    pciReadConfig32(pci.bus, pci.slot, pci.function, 0xC4))
                << 32);
    } else {
        base = pciReadConfig32(pci.bus, pci.slot, pci.function, 0x5C);
    }
    base &= ~static_cast<uint64_t>(0xFFFFFu); // 1 MiB alignment
    constexpr uint64_t kMaxPlausibleStolen = 2ull * 1024 * 1024 * 1024;
    constexpr uint64_t kMaxPlausibleBase = 1024ull * 1024 * 1024 * 1024;
    if (size == 0 || size > kMaxPlausibleStolen || base == 0 ||
        base >= kMaxPlausibleBase) {
        return; // stolen_known stays false: unknown, not zero
    }
    info.stolen_base = base;
    info.stolen_size = size;
    info.stolen_known = true;
}

void probeGpu(const PciDevice& pci) {
    if (g_gpu_count >= kMaxIntelGpus) {
        serialWrite("intel-gpu: more Intel GPUs than the Phase 1 table "
                    "holds; extras not recorded\n");
        return;
    }
    IntelGpuInfo info {};
    info.pci = pci;
    info.model = intelGpuLookupModel(pci.device_id);
    const uint32_t subsystem =
        pciReadConfig32(pci.bus, pci.slot, pci.function, 0x2C);
    info.subsystem_vendor_id = static_cast<uint16_t>(subsystem & 0xFFFFu);
    info.subsystem_device_id = static_cast<uint16_t>(subsystem >> 16);
    const uint32_t command_status =
        pciReadConfig32(pci.bus, pci.slot, pci.function, 0x04);
    info.command = static_cast<uint16_t>(command_status & 0xFFFFu);
    info.status = static_cast<uint16_t>(command_status >> 16);
    const uint32_t interrupt =
        pciReadConfig32(pci.bus, pci.slot, pci.function, 0x3C);
    info.interrupt_line = static_cast<uint8_t>(interrupt & 0xFFu);
    info.interrupt_pin = static_cast<uint8_t>((interrupt >> 8) & 0xFFu);
    for (uint8_t i = 0; i < 6; ++i) {
        PciBarInfo bar {};
        if (!pciProbeBar(pci, i, bar)) {
            continue;
        }
        info.bars[i] = bar;
        info.bar_present[i] = true;
        if (bar.is64) {
            ++i; // upper half is part of this BAR, not a separate one
        }
    }
    probeStolenMemory(info);
    if (info.stolen_known) {
        // Firmware sometimes reports DSM as ordinary available
        // memory. Reserve it explicitly so no allocation is ever
        // handed frames set aside for the GPU. This protects the
        // range; it does not use it (no GGTT or scanout writes).
        reservePhysicalRange(info.stolen_base, info.stolen_size);
        info.stolen_reserved = true;
    }
    info.capabilities = probePciCapabilities(pci);
    g_gpus[g_gpu_count++] = info;
    logGpu(info);
}

void scanCallback(const PciDevice& pci, void*) {
    if (isIntelGpuPciDevice(pci)) {
        probeGpu(pci);
    }
}

} // namespace

bool isIntelGpuPciDevice(const PciDevice& device) {
    return device.vendor_id == kIntelVendorId &&
           device.class_code == kPciClassDisplay;
}

const IntelGpuModel* intelGpuLookupModel(uint16_t device_id) {
    for (const IntelGpuModel& model : kModels) {
        if (model.device_id == device_id) {
            return &model;
        }
    }
    return nullptr;
}

void initializeIntelGpus() {
    g_gpu_count = 0;
    pciScan(scanCallback, nullptr);
    if (g_gpu_count == 0) {
        serialWrite("intel-gpu: none detected (no PCI 8086 class 03 "
                    "device); display stays on the firmware "
                    "framebuffer or virtual GPU\n");
    }
}

uint32_t intelGpuCount() {
    return g_gpu_count;
}

bool intelGpuAt(uint32_t index, IntelGpuInfo& out) {
    if (index >= g_gpu_count) {
        return false;
    }
    out = g_gpus[index];
    return true;
}

const char* intelGpuGenerationName(IntelGpuGeneration generation) {
    switch (generation) {
    case IntelGpuGeneration::Gen6:
        return "Gen6";
    case IntelGpuGeneration::Gen7:
        return "Gen7";
    case IntelGpuGeneration::Gen8:
        return "Gen8";
    case IntelGpuGeneration::Gen9:
        return "Gen9";
    case IntelGpuGeneration::Gen11:
        return "Gen11";
    case IntelGpuGeneration::Gen12XeLp:
        return "Gen12 Xe-LP";
    case IntelGpuGeneration::XeHpg:
        return "Xe-HPG";
    case IntelGpuGeneration::XeLpg:
        return "Xe-LPG";
    default:
        return "unknown";
    }
}

const char* intelGpuFormFactorName(IntelGpuFormFactor form_factor) {
    switch (form_factor) {
    case IntelGpuFormFactor::Integrated:
        return "integrated";
    case IntelGpuFormFactor::Discrete:
        return "discrete";
    default:
        return "unknown";
    }
}

const char* intelGpuSupportStatus() {
    return "detection-only (Phase 1; no acceleration, no modesetting)";
}

} // namespace sagami::kernel
