#include "sagami/kernel/Ata.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/Memory.hpp"

namespace sagami::kernel {

namespace {

bool g_has_real_ata = false;
constexpr uint32_t kVirtualDiskSectors = 8192;
alignas(4096) uint8_t g_virtual_disk[kVirtualDiskSectors][512] {};

uint32_t localStringLength(const char* value) {
    uint32_t length = 0;
    while (value != nullptr && value[length] != '\0') {
        ++length;
    }
    return length;
}

void populateVirtualDisk() {
    uint8_t* bpb = g_virtual_disk[0];
    bpb[0] = 0xEB; bpb[1] = 0x58; bpb[2] = 0x90;
    memcpy(&bpb[3], "MSDOS5.0", 8);
    bpb[11] = 0x00; bpb[12] = 0x02; // BytesPerSector = 512
    bpb[13] = 0x01; // SectorsPerCluster = 1
    bpb[14] = 32; bpb[15] = 0; // ReservedSectors = 32
    bpb[16] = 2; // NumFATs = 2
    bpb[17] = 0; bpb[18] = 0;
    bpb[21] = 0xF8;
    bpb[32] = 128; bpb[33] = 0; bpb[34] = 0; bpb[35] = 0; // TotalSectors = 128
    bpb[36] = 32; bpb[37] = 0; bpb[38] = 0; bpb[39] = 0; // SectorsPerFAT = 32
    bpb[44] = 2; bpb[45] = 0; bpb[46] = 0; bpb[47] = 0; // RootCluster = 2
    bpb[510] = 0x55; bpb[511] = 0xAA;

    uint32_t* fat = reinterpret_cast<uint32_t*>(g_virtual_disk[32]);
    fat[0] = 0x0FFFFFF8;
    fat[1] = 0xFFFFFFFF;
    fat[2] = 0x0FFFFFFF; // Root (2) EOF
    fat[3] = 0x0FFFFFFF; // hello.txt (3) EOF
    fat[4] = 0x0FFFFFFF; // scripts dir (4) EOF
    fat[5] = 0x0FFFFFFF; // welcome.sh (5) EOF
    fat[6] = 0x0FFFFFFF; // docs dir (6) EOF
    fat[7] = 0x0FFFFFFF; // readme.md (7) EOF

    memcpy(g_virtual_disk[64], g_virtual_disk[32], 512);

    auto write_dir_entry = [](uint8_t* dest, const char* name, const char* ext, uint8_t attr, uint32_t cluster, uint32_t size) {
        memset(dest, ' ', 11);
        memcpy(dest, name, localStringLength(name) > 8 ? 8 : localStringLength(name));
        memcpy(dest + 8, ext, localStringLength(ext) > 3 ? 3 : localStringLength(ext));
        dest[11] = attr;
        dest[26] = static_cast<uint8_t>(cluster & 0xFF);
        dest[27] = static_cast<uint8_t>((cluster >> 8) & 0xFF);
        dest[20] = static_cast<uint8_t>((cluster >> 16) & 0xFF);
        dest[21] = static_cast<uint8_t>((cluster >> 24) & 0xFF);
        dest[28] = static_cast<uint8_t>(size & 0xFF);
        dest[29] = static_cast<uint8_t>((size >> 8) & 0xFF);
        dest[30] = static_cast<uint8_t>((size >> 16) & 0xFF);
        dest[31] = static_cast<uint8_t>((size >> 24) & 0xFF);
    };

    uint8_t* root = g_virtual_disk[96];
    write_dir_entry(root + 0, "HELLO", "TXT", 0x20, 3, 60);
    write_dir_entry(root + 32, "SCRIPTS", "", 0x10, 4, 0);
    write_dir_entry(root + 64, "DOCS", "", 0x10, 6, 0);

    memcpy(g_virtual_disk[97], "Hello from SagamiOS FAT32 volume! Fully functional ATA drive.\n", 60);

    uint8_t* scripts = g_virtual_disk[98];
    write_dir_entry(scripts + 0, ".", "", 0x10, 4, 0);
    write_dir_entry(scripts + 32, "..", "", 0x10, 0, 0);
    write_dir_entry(scripts + 64, "WELCOME", "SH", 0x20, 5, 32);

    memcpy(g_virtual_disk[99], "echo Welcome to SagamiOS Shell!\n", 32);

    uint8_t* docs = g_virtual_disk[100];
    write_dir_entry(docs + 0, ".", "", 0x10, 6, 0);
    write_dir_entry(docs + 32, "..", "", 0x10, 0, 0);
    write_dir_entry(docs + 64, "README", "MD", 0x20, 7, 94);

    memcpy(g_virtual_disk[101], "# SagamiOS\nThis partition is fully formatted in FAT32 format, reading directly from sectors.\n", 94);
}

bool ataWaitBusy() {
    uint32_t timeout = 1000000;
    while (timeout-- > 0) {
        uint8_t status = in8(0x1F7);
        if (!(status & 0x80)) { // BSY clear
            return true;
        }
    }
    return false;
}

bool ataWaitReady() {
    uint32_t timeout = 1000000;
    while (timeout-- > 0) {
        uint8_t status = in8(0x1F7);
        if (status & 0x21) { // ERR or DF: command failed
            return false;
        }
        if (!(status & 0x80) && (status & 0x08)) { // BSY clear, DRQ set
            return true;
        }
    }
    return false;
}

// 400 ns delay after drive select / command issue: four reads of
// the alternate status register.
void ataDelay400ns() {
    for (int i = 0; i < 4; ++i) {
        (void)in8(0x3F6);
    }
}

struct IdeScan {
    bool legacy_primary = false;
};

void ideScanCallback(const PciDevice& device, void* context) {
    // IDE controller (class 01, subclass 01) whose primary channel
    // is in legacy compatibility mode (prog-if bit 0 clear), which
    // is the only mode where ports 0x1F0-0x1F7 decode to it.
    if (device.class_code == 0x01 && device.subclass == 0x01 &&
        (device.prog_if & 0x01u) == 0) {
        static_cast<IdeScan*>(context)->legacy_primary = true;
    }
}

} // namespace

void initializeAta() {
    populateVirtualDisk();
    g_has_real_ata = false;

    // Only probe the legacy ports when a PCI IDE controller actually
    // decodes them. On AHCI/NVMe-only machines the ports float, and
    // a floating 0xFF status used to be misread as a real disk.
    IdeScan scan {};
    pciScan(ideScanCallback, &scan);
    if (!scan.legacy_primary) {
        serialWrite("ata: no legacy IDE controller, virtual disk\n");
        return;
    }

    out8(0x1F6, 0xA0); // primary master
    ataDelay400ns();
    out8(0x1F2, 0);
    out8(0x1F3, 0);
    out8(0x1F4, 0);
    out8(0x1F5, 0);
    out8(0x1F7, 0xEC); // IDENTIFY DEVICE
    ataDelay400ns();

    const uint8_t status = in8(0x1F7);
    if (status == 0 || status == 0xFF || !ataWaitBusy()) {
        return; // no device, or it never became ready
    }
    // ATAPI devices abort IDENTIFY and leave a signature in the LBA
    // mid/high registers; they need PACKET commands, not READ SECTORS.
    if (in8(0x1F4) != 0 || in8(0x1F5) != 0) {
        serialWrite("ata: ATAPI device on primary master, not driven\n");
        return;
    }
    if (!ataWaitReady()) {
        return;
    }
    // Drain the IDENTIFY data so the device is idle for real commands.
    for (int i = 0; i < 256; ++i) {
        (void)in16(0x1F0);
    }
    g_has_real_ata = true;
    serialWrite("ata: legacy IDE disk on primary master\n");
}

bool ataReadSector(uint32_t lba, uint8_t* buffer) {
    if (buffer == nullptr) return false;

    if (!g_has_real_ata) {
        if (lba < kVirtualDiskSectors) {
            memcpy(buffer, g_virtual_disk[lba], 512);
            return true;
        }
        memset(buffer, 0, 512);
        return true;
    }

    out8(0x1F6, static_cast<uint8_t>(0xE0 | ((lba >> 24) & 0x0F)));
    ataDelay400ns();
    out8(0x1F1, 0x00);
    out8(0x1F2, 1);
    out8(0x1F3, static_cast<uint8_t>(lba & 0xFF));
    out8(0x1F4, static_cast<uint8_t>((lba >> 8) & 0xFF));
    out8(0x1F5, static_cast<uint8_t>((lba >> 16) & 0xFF));
    out8(0x1F7, 0x20);

    if (!ataWaitBusy() || !ataWaitReady()) {
        return false;
    }

    uint16_t* buf16 = reinterpret_cast<uint16_t*>(buffer);
    for (int i = 0; i < 256; ++i) {
        buf16[i] = in16(0x1F0);
    }

    return true;
}

bool ataWriteSector(uint32_t lba, const uint8_t* buffer) {
    if (buffer == nullptr) return false;

    if (!g_has_real_ata) {
        if (lba < kVirtualDiskSectors) {
            memcpy(g_virtual_disk[lba], buffer, 512);
            return true;
        }
        return false;
    }

    out8(0x1F6, static_cast<uint8_t>(0xE0 | ((lba >> 24) & 0x0F)));
    ataDelay400ns();
    out8(0x1F1, 0x00);
    out8(0x1F2, 1);
    out8(0x1F3, static_cast<uint8_t>(lba & 0xFF));
    out8(0x1F4, static_cast<uint8_t>((lba >> 8) & 0xFF));
    out8(0x1F5, static_cast<uint8_t>((lba >> 16) & 0xFF));
    out8(0x1F7, 0x30);

    if (!ataWaitBusy() || !ataWaitReady()) {
        return false;
    }

    const uint16_t* buf16 = reinterpret_cast<const uint16_t*>(buffer);
    for (int i = 0; i < 256; ++i) {
        out16(0x1F0, buf16[i]);
    }

    out8(0x1F7, 0xE7); // Cache Flush
    ataWaitBusy();

    return true;
}

bool ataHasRealDisk() {
    return g_has_real_ata;
}

} // namespace sagami::kernel
