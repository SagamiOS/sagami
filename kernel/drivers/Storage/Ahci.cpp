#include "sagami/kernel/Ahci.hpp"

#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

// AHCI host bus adapter driver (Serial ATA AHCI 1.3.1), polling only,
// command slot 0 only. DMA structures live in frames from
// allocateFrames(), which are identity mapped below 4 GiB, so a frame's
// physical address is also its kernel virtual address. Sector data goes
// through a shared bounce buffer: callers need no alignment guarantees,
// and transfers are synchronous so sharing it between ports is safe.

namespace sagami::kernel {
namespace {

// Generic host control registers (ABAR offsets).
constexpr uint32_t kRegCap = 0x00;
constexpr uint32_t kRegGhc = 0x04;
constexpr uint32_t kRegIs = 0x08;
constexpr uint32_t kRegPi = 0x0C;
constexpr uint32_t kRegVs = 0x10;
constexpr uint32_t kRegCap2 = 0x24;
constexpr uint32_t kRegBohc = 0x28;

constexpr uint32_t kCapPortsMask = 0x1Fu;        // NP: ports - 1
constexpr uint32_t kCapCommandSlotsShift = 8;    // NCS: slots - 1
constexpr uint32_t kCapSupports64Bit = 1u << 31; // S64A
constexpr uint32_t kCap2BiosHandoff = 1u << 0;   // BOH

constexpr uint32_t kGhcHostReset = 1u << 0;  // HR
constexpr uint32_t kGhcInterruptEnable = 1u << 1; // IE
constexpr uint32_t kGhcAhciEnable = 1u << 31;     // AE

constexpr uint32_t kBohcBiosOwned = 1u << 0; // BOS
constexpr uint32_t kBohcOsOwned = 1u << 1;   // OOS

// Port register offsets from the port base (0x100 + port * 0x80).
constexpr uint32_t kPortClb = 0x00;
constexpr uint32_t kPortClbu = 0x04;
constexpr uint32_t kPortFb = 0x08;
constexpr uint32_t kPortFbu = 0x0C;
constexpr uint32_t kPortIs = 0x10;
constexpr uint32_t kPortIe = 0x14;
constexpr uint32_t kPortCmd = 0x18;
constexpr uint32_t kPortTfd = 0x20;
constexpr uint32_t kPortSig = 0x24;
constexpr uint32_t kPortSsts = 0x28;
constexpr uint32_t kPortSctl = 0x2C;
constexpr uint32_t kPortSerr = 0x30;
constexpr uint32_t kPortCi = 0x38;

constexpr uint32_t kPortCmdStart = 1u << 0;          // ST
constexpr uint32_t kPortCmdFisReceiveEnable = 1u << 4; // FRE
constexpr uint32_t kPortCmdFisReceiveRunning = 1u << 14; // FR
constexpr uint32_t kPortCmdCommandListRunning = 1u << 15; // CR

constexpr uint32_t kPortIsTaskFileError = 1u << 30; // TFES

constexpr uint32_t kTfdError = 1u << 0;
constexpr uint32_t kTfdDrq = 1u << 3;
constexpr uint32_t kTfdBusy = 1u << 7;

constexpr uint32_t kSigSataDisk = 0x00000101;
constexpr uint32_t kSigAtapi = 0xEB140101;

constexpr uint32_t kMaxPorts = 32;
constexpr uint32_t kBounceSectors = 128; // 64 KiB at 512 bytes/sector
constexpr uint32_t kBounceBytes = kBounceSectors * 512;

// Per-port DMA frame layout: command list (1 KiB, 1 KiB aligned),
// received FIS area (256 bytes, 256-byte aligned), command table
// (128-byte aligned) with one PRDT entry after its 128-byte header.
constexpr uint32_t kFrameCommandList = 0x000;
constexpr uint32_t kFrameReceivedFis = 0x400;
constexpr uint32_t kFrameCommandTable = 0x500;

struct Port {
    AhciDiskInfo info {};
    bool usable = false; // SATA disk, IDENTIFYed, 512-byte sectors
    uintptr_t dma_frame = 0;
};

bool g_initialized = false;
bool g_available = false;
volatile uint32_t* g_abar = nullptr;
Port g_ports[kMaxPorts] {};
uintptr_t g_bounce = 0;

void logHex(uint32_t value, uint32_t digits) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    char text[9] = {};
    for (uint32_t i = 0; i < digits && i < 8; ++i) {
        text[i] = kDigits[(value >> ((digits - 1 - i) * 4)) & 0xFu];
    }
    serialWrite(text);
}

void logDecimal(uint64_t value) {
    char digits[21] = {};
    uint32_t count = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && count < 20) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    char text[21] = {};
    for (uint32_t i = 0; i < count; ++i) {
        text[i] = digits[count - 1 - i];
    }
    serialWrite(text);
}

// HPET-calibrated delays when available (interrupt-controller init
// runs before AHCI init); port-0x80 iteration counts are only the
// fallback, as their duration varies between chipsets and a too
// short COMRESET pulse can fail to reset a real PHY.
void delayMs(uint32_t milliseconds) {
    if (delayMicroseconds(milliseconds * 1000)) {
        return;
    }
    for (uint32_t i = 0; i < milliseconds * 1000; ++i) {
        ioWait();
    }
}

void barrier() {
    asm volatile("" ::: "memory");
}

uint32_t readReg(uint32_t offset) {
    return g_abar[offset / 4];
}

void writeReg(uint32_t offset, uint32_t value) {
    g_abar[offset / 4] = value;
}

uint32_t portOffset(uint32_t port, uint32_t offset) {
    return 0x100 + port * 0x80 + offset;
}

uint32_t readPort(uint32_t port, uint32_t offset) {
    return readReg(portOffset(port, offset));
}

void writePort(uint32_t port, uint32_t offset, uint32_t value) {
    writeReg(portOffset(port, offset), value);
}

bool waitPortBitsClear(uint32_t port, uint32_t offset, uint32_t mask,
                       uint32_t timeout_ms) {
    const uint64_t deadline = monotonicMicroseconds() +
                              static_cast<uint64_t>(timeout_ms) * 1000ull;
    for (uint32_t spin = 0;; ++spin) {
        if ((readPort(port, offset) & mask) == 0) {
            return true;
        }
        if (monotonicMicroseconds() != 0) {
            if (monotonicMicroseconds() >= deadline) {
                return false;
            }
        } else if (spin >= timeout_ms * 1000u) {
            return false;
        }
        ioWait();
    }
}

bool stopPort(uint32_t port) {
    uint32_t command = readPort(port, kPortCmd);
    command &= ~kPortCmdStart;
    writePort(port, kPortCmd, command);
    if (!waitPortBitsClear(port, kPortCmd, kPortCmdCommandListRunning, 500)) {
        serialWrite("ahci: port command list did not stop\n");
        return false;
    }
    command = readPort(port, kPortCmd);
    command &= ~kPortCmdFisReceiveEnable;
    writePort(port, kPortCmd, command);
    if (!waitPortBitsClear(port, kPortCmd, kPortCmdFisReceiveRunning, 500)) {
        serialWrite("ahci: port FIS receive did not stop\n");
        return false;
    }
    return true;
}

void startPort(uint32_t port) {
    uint32_t command = readPort(port, kPortCmd);
    command |= kPortCmdFisReceiveEnable;
    writePort(port, kPortCmd, command);
    command = readPort(port, kPortCmd);
    command |= kPortCmdStart;
    writePort(port, kPortCmd, command);
}

// COMRESET via PxSCTL.DET, then wait for the PHY to report a device.
bool resetPortPhy(uint32_t port) {
    const uint32_t sctl = readPort(port, kPortSctl);
    writePort(port, kPortSctl, (sctl & ~0xFu) | 1u);
    delayMs(1);
    writePort(port, kPortSctl, sctl & ~0xFu);
    const uint64_t deadline = monotonicMicroseconds() + 1000000ull;
    for (uint32_t spin = 0;; ++spin) {
        if ((readPort(port, kPortSsts) & 0xFu) == 3) {
            writePort(port, kPortSerr, 0xFFFFFFFFu);
            writePort(port, kPortIs, 0xFFFFFFFFu);
            return true;
        }
        if (monotonicMicroseconds() != 0
                ? monotonicMicroseconds() >= deadline
                : spin >= 1000000u) {
            return false;
        }
        ioWait();
    }
}

// Best-effort recovery after a failed or timed-out command: stop the
// command list so the HBA cannot keep DMAing into the bounce buffer,
// clear error state, and restart the port.
void recoverPort(uint32_t port) {
    stopPort(port);
    writePort(port, kPortSerr, 0xFFFFFFFFu);
    writePort(port, kPortIs, 0xFFFFFFFFu);
    startPort(port);
    waitPortBitsClear(port, kPortTfd, kTfdBusy | kTfdDrq, 1000);
}

// Issue one command in slot 0. fis is a 20-byte Register Host-to-Device
// FIS. When byte_count is non-zero, one PRDT entry moves that many bytes
// between the device and the bounce buffer.
bool issueCommand(uint32_t port, const uint8_t fis[20], bool write_to_device,
                  uint32_t byte_count) {
    Port& state = g_ports[port];
    if (state.dma_frame == 0 || byte_count > kBounceBytes) {
        return false;
    }
    if (!waitPortBitsClear(port, kPortTfd, kTfdBusy | kTfdDrq, 1000)) {
        serialWrite("ahci: port stuck busy before command\n");
        return false;
    }

    auto* table = reinterpret_cast<uint8_t*>(state.dma_frame + kFrameCommandTable);
    memset(table, 0, 256);
    memcpy(table, fis, 20);
    if (byte_count > 0) {
        auto* prdt = reinterpret_cast<volatile uint32_t*>(table + 0x80);
        prdt[0] = static_cast<uint32_t>(g_bounce);
        prdt[1] = static_cast<uint32_t>(g_bounce >> 32);
        prdt[2] = 0;
        prdt[3] = byte_count - 1; // DBC is zero-based; IOC stays off
    }

    auto* header = reinterpret_cast<volatile uint32_t*>(
        state.dma_frame + kFrameCommandList);
    header[1] = 0; // PRDBC
    header[2] = static_cast<uint32_t>(state.dma_frame + kFrameCommandTable);
    header[3] = static_cast<uint32_t>((state.dma_frame + kFrameCommandTable) >> 32);
    header[4] = 0;
    header[5] = 0;
    header[6] = 0;
    header[7] = 0;
    barrier();
    // CFL = 5 dwords, W for host-to-device data, PRDTL entries.
    header[0] = 5u | (write_to_device ? (1u << 6) : 0u) |
                ((byte_count > 0 ? 1u : 0u) << 16);

    writePort(port, kPortIs, 0xFFFFFFFFu);
    barrier();
    writePort(port, kPortCi, 1u); // issue slot 0

    const uint64_t deadline = monotonicMicroseconds() + 5000000ull;
    for (uint32_t spin = 0;; ++spin) {
        const uint32_t interrupt_status = readPort(port, kPortIs);
        if ((interrupt_status & kPortIsTaskFileError) != 0) {
            serialWrite("ahci: task file error, TFD=");
            logHex(readPort(port, kPortTfd), 8);
            serialWrite("\n");
            recoverPort(port);
            return false;
        }
        if ((readPort(port, kPortCi) & 1u) == 0) {
            barrier();
            if ((readPort(port, kPortTfd) & kTfdError) != 0) {
                serialWrite("ahci: command finished with ERR, TFD=");
                logHex(readPort(port, kPortTfd), 8);
                serialWrite("\n");
                return false;
            }
            return true;
        }
        if (monotonicMicroseconds() != 0
                ? monotonicMicroseconds() >= deadline
                : spin >= 5000000u) {
            break;
        }
        ioWait();
    }
    serialWrite("ahci: command timed out\n");
    recoverPort(port);
    return false;
}

void buildAtaFis(uint8_t fis[20], uint8_t command, uint64_t lba,
                 uint32_t sector_count) {
    memset(fis, 0, 20);
    fis[0] = 0x27;       // Register Host-to-Device FIS
    fis[1] = 0x80;       // C bit: this FIS updates the command register
    fis[2] = command;
    fis[3] = 0;          // features (low)
    fis[4] = static_cast<uint8_t>(lba);
    fis[5] = static_cast<uint8_t>(lba >> 8);
    fis[6] = static_cast<uint8_t>(lba >> 16);
    fis[7] = 0x40;       // device: LBA mode
    fis[8] = static_cast<uint8_t>(lba >> 24);
    fis[9] = static_cast<uint8_t>(lba >> 32);
    fis[10] = static_cast<uint8_t>(lba >> 40);
    fis[11] = 0;         // features (high)
    fis[12] = static_cast<uint8_t>(sector_count);
    fis[13] = static_cast<uint8_t>(sector_count >> 8);
}

uint16_t identifyWord(const uint8_t* data, uint32_t word) {
    return static_cast<uint16_t>(data[word * 2] | (data[word * 2 + 1] << 8));
}

// IDENTIFY strings store each word high byte first, space padded.
void copyIdentifyString(char* out, uint32_t capacity, const uint8_t* data,
                        uint32_t first_word, uint32_t word_count) {
    uint32_t index = 0;
    for (uint32_t word = 0; word < word_count && index + 2 < capacity; ++word) {
        out[index++] = static_cast<char>(data[(first_word + word) * 2 + 1]);
        out[index++] = static_cast<char>(data[(first_word + word) * 2]);
    }
    while (index > 0 && out[index - 1] == ' ') {
        --index;
    }
    out[index] = '\0';
}

bool identifyDisk(uint32_t port) {
    uint8_t fis[20];
    buildAtaFis(fis, 0xEC, 0, 0); // IDENTIFY DEVICE
    fis[7] = 0;                   // device register is 0 for IDENTIFY
    memset(reinterpret_cast<void*>(g_bounce), 0, 512);
    if (!issueCommand(port, fis, false, 512)) {
        return false;
    }
    const auto* data = reinterpret_cast<const uint8_t*>(g_bounce);
    Port& state = g_ports[port];
    copyIdentifyString(state.info.model, sizeof(state.info.model), data, 27, 20);
    copyIdentifyString(state.info.serial, sizeof(state.info.serial), data, 10, 10);

    if ((identifyWord(data, 83) & (1u << 10)) != 0) { // LBA48 supported
        state.info.sector_count =
            static_cast<uint64_t>(identifyWord(data, 100)) |
            (static_cast<uint64_t>(identifyWord(data, 101)) << 16) |
            (static_cast<uint64_t>(identifyWord(data, 102)) << 32) |
            (static_cast<uint64_t>(identifyWord(data, 103)) << 48);
    } else {
        state.info.sector_count =
            static_cast<uint64_t>(identifyWord(data, 60)) |
            (static_cast<uint64_t>(identifyWord(data, 61)) << 16);
    }

    state.info.sector_size = 512;
    const uint16_t sector_info = identifyWord(data, 106);
    if ((sector_info & (1u << 14)) != 0 && (sector_info & (1u << 15)) == 0) {
        const uint32_t words = static_cast<uint32_t>(identifyWord(data, 117)) |
                               (static_cast<uint32_t>(identifyWord(data, 118)) << 16);
        if (words > 0) {
            state.info.sector_size = words * 2;
        }
    }
    return state.info.sector_count > 0;
}

bool initializePort(uint32_t port) {
    Port& state = g_ports[port];
    state = {};
    state.info.port = static_cast<uint8_t>(port);

    // Staggered spin-up: when CAP.SSS is set the HBA will not spin
    // the device up until PxCMD.SUD is written, and DET can stay at
    // 1 forever on a disk firmware left powered down.
    if ((readReg(kRegCap) & (1u << 27)) != 0) {
        writePort(port, kPortCmd,
                  readPort(port, kPortCmd) | (1u << 1)); // SUD
        delayMs(10);
    }

    uint32_t detect = readPort(port, kPortSsts) & 0xFu;
    if (detect == 1) { // device present, PHY not established
        resetPortPhy(port);
        detect = readPort(port, kPortSsts) & 0xFu;
    }
    if (detect != 3) {
        return false; // nothing attached; not an error
    }

    if (!stopPort(port)) {
        return false;
    }
    state.dma_frame = allocateFrames(1);
    if (state.dma_frame == 0) {
        serialWrite("ahci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(state.dma_frame), 0, 4096);
    writePort(port, kPortClb,
              static_cast<uint32_t>(state.dma_frame + kFrameCommandList));
    writePort(port, kPortClbu,
              static_cast<uint32_t>((state.dma_frame + kFrameCommandList) >> 32));
    writePort(port, kPortFb,
              static_cast<uint32_t>(state.dma_frame + kFrameReceivedFis));
    writePort(port, kPortFbu,
              static_cast<uint32_t>((state.dma_frame + kFrameReceivedFis) >> 32));
    writePort(port, kPortSerr, 0xFFFFFFFFu);
    writePort(port, kPortIs, 0xFFFFFFFFu);
    writePort(port, kPortIe, 0); // polling only
    startPort(port);

    if (!waitPortBitsClear(port, kPortTfd, kTfdBusy | kTfdDrq, 2000)) {
        // One COMRESET retry for a device left busy by firmware.
        serialWrite("ahci: port busy after start, trying COMRESET\n");
        if (!stopPort(port) || !resetPortPhy(port)) {
            return false;
        }
        writePort(port, kPortSerr, 0xFFFFFFFFu);
        writePort(port, kPortIs, 0xFFFFFFFFu);
        startPort(port);
        if (!waitPortBitsClear(port, kPortTfd, kTfdBusy | kTfdDrq, 2000)) {
            serialWrite("ahci: port still busy, giving up on it\n");
            return false;
        }
    }

    uint32_t signature = readPort(port, kPortSig);
    if (signature != kSigSataDisk && signature != kSigAtapi) {
        // PxSIG is only updated when the device sends its first D2H FIS.
        // After an HBA reset that FIS may not have been resent yet, so
        // force one with COMRESET and look again before giving up.
        if (stopPort(port) && resetPortPhy(port)) {
            writePort(port, kPortSerr, 0xFFFFFFFFu);
            writePort(port, kPortIs, 0xFFFFFFFFu);
            startPort(port);
            waitPortBitsClear(port, kPortTfd, kTfdBusy | kTfdDrq, 2000);
            signature = readPort(port, kPortSig);
        }
    }
    state.info.present = true;
    if (signature == kSigAtapi) {
        state.info.atapi = true;
        serialWrite("ahci: port ");
        logDecimal(port);
        serialWrite(" ATAPI device (no PACKET driver)\n");
        return true;
    }
    if (signature != kSigSataDisk) {
        serialWrite("ahci: port ");
        logDecimal(port);
        serialWrite(" unknown signature ");
        logHex(signature, 8);
        serialWrite(" (not driven)\n");
        return true;
    }

    if (!identifyDisk(port)) {
        serialWrite("ahci: IDENTIFY failed on port ");
        logDecimal(port);
        serialWrite("\n");
        return true;
    }
    if (state.info.sector_size != 512) {
        serialWrite("ahci: port ");
        logDecimal(port);
        serialWrite(" has non-512-byte sectors (not driven)\n");
        return true;
    }
    state.usable = true;
    serialWrite("ahci: port ");
    logDecimal(port);
    serialWrite(" SATA disk \"");
    serialWrite(state.info.model);
    serialWrite("\" sectors=");
    logDecimal(state.info.sector_count);
    serialWrite("\n");
    return true;
}

struct ScanResult {
    bool found = false;
    PciDevice device {};
    uint32_t extra = 0;
};

void scanCallback(const PciDevice& device, void* context) {
    if (device.class_code != 0x01 || device.subclass != 0x06 ||
        device.prog_if != 0x01) {
        return;
    }
    auto* result = static_cast<ScanResult*>(context);
    if (!result->found) {
        result->found = true;
        result->device = device;
    } else {
        ++result->extra;
    }
}

bool transferSectors(uint8_t port, uint64_t lba, uint32_t count,
                     uint8_t* buffer, bool write_to_device) {
    if (!g_available || port >= kMaxPorts || buffer == nullptr || count == 0) {
        return false;
    }
    Port& state = g_ports[port];
    if (!state.usable || lba >= state.info.sector_count ||
        count > state.info.sector_count - lba) {
        return false;
    }
    uint32_t done = 0;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > kBounceSectors) {
            chunk = kBounceSectors;
        }
        const uint32_t bytes = chunk * 512;
        if (write_to_device) {
            memcpy(reinterpret_cast<void*>(g_bounce), buffer + done * 512, bytes);
        }
        uint8_t fis[20];
        // READ DMA EXT / WRITE DMA EXT (LBA48).
        buildAtaFis(fis, write_to_device ? 0x35 : 0x25, lba + done, chunk);
        if (!issueCommand(port, fis, write_to_device, bytes)) {
            return false;
        }
        if (!write_to_device) {
            memcpy(buffer + done * 512, reinterpret_cast<const void*>(g_bounce),
                   bytes);
        }
        done += chunk;
    }
    return true;
}

} // namespace

bool initializeAhci() {
    if (g_initialized) {
        return g_available;
    }
    g_initialized = true;

    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (!scan.found) {
        serialWrite("ahci: no AHCI controller found\n");
        return false;
    }
    if (scan.extra > 0) {
        serialWrite("ahci: additional AHCI controllers detected (not driven)\n");
    }

    // ABAR is BAR5, a 32-bit memory BAR.
    const uintptr_t abar = pciEnsureMemoryBar(scan.device, 5);
    if (abar == 0) {
        serialWrite("ahci: BAR5 is not a valid memory BAR\n");
        return false;
    }
    addDeviceIdentityMapping(abar, 0x2000);
    g_abar = reinterpret_cast<volatile uint32_t*>(abar);

    g_bounce = allocateFrames(kBounceBytes / 4096);
    if (g_bounce == 0) {
        serialWrite("ahci: bounce buffer allocation failed\n");
        return false;
    }

    // Memory space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(scan.device.bus, scan.device.slot,
                                       scan.device.function, 0x04);
    command |= (1u << 1) | (1u << 2) | (1u << 10);
    pciWriteConfig32(scan.device.bus, scan.device.slot, scan.device.function,
                     0x04, command);

    // BIOS/OS handoff when the controller supports it and firmware owns
    // the HBA. Bounded wait; on timeout we log and continue, matching
    // the pragmatic behaviour needed on firmware that never answers.
    if ((readReg(kRegCap2) & kCap2BiosHandoff) != 0 &&
        (readReg(kRegBohc) & kBohcBiosOwned) != 0) {
        writeReg(kRegBohc, readReg(kRegBohc) | kBohcOsOwned);
        bool handed_off = false;
        for (uint32_t spin = 0; spin < 1000000; ++spin) {
            if ((readReg(kRegBohc) & kBohcBiosOwned) == 0) {
                handed_off = true;
                break;
            }
            ioWait();
        }
        serialWrite(handed_off ? "ahci: BIOS handoff complete\n"
                               : "ahci: BIOS handoff timed out, continuing\n");
    }

    // AHCI enable, HBA reset (self-clearing), AHCI enable again; the
    // reset clears AE on spec-compliant controllers.
    writeReg(kRegGhc, readReg(kRegGhc) | kGhcAhciEnable);
    writeReg(kRegGhc, readReg(kRegGhc) | kGhcHostReset);
    bool reset_done = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readReg(kRegGhc) & kGhcHostReset) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        serialWrite("ahci: HBA reset did not complete\n");
        return false;
    }
    writeReg(kRegGhc, (readReg(kRegGhc) | kGhcAhciEnable) &
                          ~kGhcInterruptEnable);
    writeReg(kRegIs, 0xFFFFFFFFu);

    const uint32_t cap = readReg(kRegCap);
    const uint32_t ports_implemented = readReg(kRegPi);
    serialWrite("ahci: version=");
    logHex(readReg(kRegVs), 8);
    serialWrite(" ports=");
    logDecimal((cap & kCapPortsMask) + 1);
    serialWrite(" slots=");
    logDecimal(((cap >> kCapCommandSlotsShift) & 0x1Fu) + 1);
    serialWrite((cap & kCapSupports64Bit) != 0 ? " 64-bit DMA\n" : " 32-bit DMA\n");

    delayMs(10); // let PHYs report device presence after the reset
    g_available = true;
    for (uint32_t port = 0; port < kMaxPorts; ++port) {
        if ((ports_implemented & (1u << port)) != 0) {
            initializePort(port);
        }
    }
    return true;
}

bool ahciAvailable() {
    return g_available;
}

uint32_t ahciDiskCount() {
    uint32_t count = 0;
    for (uint32_t port = 0; port < kMaxPorts; ++port) {
        if (g_ports[port].info.present) {
            ++count;
        }
    }
    return count;
}

int32_t ahciFirstDiskPort() {
    for (uint32_t port = 0; port < kMaxPorts; ++port) {
        if (g_ports[port].usable) {
            return static_cast<int32_t>(port);
        }
    }
    return -1;
}

bool ahciDiskInfo(uint8_t port, AhciDiskInfo& out) {
    if (port >= kMaxPorts || !g_ports[port].info.present) {
        return false;
    }
    out = g_ports[port].info;
    return true;
}

bool ahciReadSectors(uint8_t port, uint64_t lba, uint32_t count,
                     uint8_t* buffer) {
    return transferSectors(port, lba, count, buffer, false);
}

bool ahciWriteSectors(uint8_t port, uint64_t lba, uint32_t count,
                      const uint8_t* buffer) {
    return transferSectors(port, lba, count, const_cast<uint8_t*>(buffer), true);
}

bool ahciReadSector(uint8_t port, uint64_t lba, uint8_t* buffer) {
    return transferSectors(port, lba, 1, buffer, false);
}

bool ahciWriteSector(uint8_t port, uint64_t lba, const uint8_t* buffer) {
    return transferSectors(port, lba, 1, const_cast<uint8_t*>(buffer), true);
}

bool ahciFlush(uint8_t port) {
    if (!g_available || port >= kMaxPorts || !g_ports[port].usable) {
        return false;
    }
    uint8_t fis[20];
    buildAtaFis(fis, 0xEA, 0, 0); // FLUSH CACHE EXT
    return issueCommand(port, fis, false, 0);
}

} // namespace sagami::kernel
