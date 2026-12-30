#include "UsbInternal.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

// EHCI host controller driver (EHCI spec 1.0, USB 2.0).
//
// High-speed devices on root ports are enumerated and driven by
// polling: control and bulk transfers run on the asynchronous
// schedule through one reusable queue head, interrupt-IN endpoints on
// the periodic schedule. Full/low-speed root devices are released to
// the companion controller (port-owner bit) so a UHCI/OHCI companion
// can claim them; full/low-speed devices behind a high-speed hub
// would need split transactions and are skipped by the hub driver.
// DMA structures live in identity-mapped frames below 4 GiB, so the
// 64-bit address fields of QHs/qTDs stay zero.

namespace sagami::kernel {
namespace {

// Capability registers.
constexpr uint32_t kCapLength = 0x00;
constexpr uint32_t kCapHcsParams = 0x04;
constexpr uint32_t kCapHccParams = 0x08;
// Operational registers (offset from cap base + CAPLENGTH).
constexpr uint32_t kOpUsbCmd = 0x00;
constexpr uint32_t kOpUsbSts = 0x04;
constexpr uint32_t kOpUsbIntr = 0x08;
constexpr uint32_t kOpFrIndex = 0x0C;
constexpr uint32_t kOpCtrlDsSegment = 0x10;
constexpr uint32_t kOpPeriodicListBase = 0x14;
constexpr uint32_t kOpAsyncListAddr = 0x18;
constexpr uint32_t kOpConfigFlag = 0x40;
constexpr uint32_t kOpPortScBase = 0x44;

// USBCMD bits.
constexpr uint32_t kCmdRun = 1u << 0;
constexpr uint32_t kCmdReset = 1u << 1;
constexpr uint32_t kCmdPeriodicEnable = 1u << 4;
constexpr uint32_t kCmdAsyncEnable = 1u << 5;
constexpr uint32_t kCmdAsyncDoorbell = 1u << 6;
// USBSTS bits.
constexpr uint32_t kStsAsyncAdvance = 1u << 5;
constexpr uint32_t kStsHalted = 1u << 12;
constexpr uint32_t kStsPeriodicStatus = 1u << 14;
constexpr uint32_t kStsAsyncStatus = 1u << 15;
constexpr uint32_t kStsAll = 0x3Fu;
// PORTSC bits. CSC/PEC/OCC are write-1-to-clear.
constexpr uint32_t kPortConnect = 1u << 0;
constexpr uint32_t kPortConnectChange = 1u << 1;
constexpr uint32_t kPortEnable = 1u << 2;
constexpr uint32_t kPortEnableChange = 1u << 3;
constexpr uint32_t kPortOverCurrentChange = 1u << 5;
constexpr uint32_t kPortReset = 1u << 8;
constexpr uint32_t kPortPower = 1u << 12;
constexpr uint32_t kPortOwner = 1u << 13;
constexpr uint32_t kPortChangeMask =
    kPortConnectChange | kPortEnableChange | kPortOverCurrentChange;

// Link pointer bits.
constexpr uint32_t kLinkTerminate = 1u << 0;
constexpr uint32_t kLinkTypeQh = 1u << 1;

// qTD token bits.
constexpr uint32_t kTokenActive = 1u << 7;
constexpr uint32_t kTokenHalted = 1u << 6;
constexpr uint32_t kTokenErrorMask = 0x7Cu; // halted..xact error, babble
constexpr uint32_t kPidOut = 0;
constexpr uint32_t kPidIn = 1;
constexpr uint32_t kPidSetup = 2;

constexpr uint32_t kMaxInstances = 2;
constexpr uint32_t kAsyncSlots = 8;
constexpr uint32_t kBulkChunk = 4096;
constexpr uint32_t kReportBufferSize = 64;

// DMA pool layout inside one frame. QH/qTD slots are 64 bytes so the
// extra high-address dwords of 64-bit-capable controllers fit.
constexpr uint32_t kPoolAsyncHeadQh = 0x000;
constexpr uint32_t kPoolSyncQh = 0x040;
constexpr uint32_t kPoolInterruptQh = 0x080; // kAsyncSlots * 64
constexpr uint32_t kPoolSyncQtd = kPoolInterruptQh + kAsyncSlots * 64;
constexpr uint32_t kPoolInterruptQtd = kPoolSyncQtd + 4 * 64;
static_assert(kPoolInterruptQtd + kAsyncSlots * 64 <= 4096,
              "EHCI DMA pool must fit one frame");
constexpr uint32_t kBufferSetup = 0x000;
constexpr uint32_t kBufferData = 0x010;
constexpr uint32_t kBufferReports = kBufferData + kUsbMaxControlData;
static_assert(kBufferReports + kAsyncSlots * kReportBufferSize <= 4096,
              "EHCI report buffers must fit one frame");

struct Instance {
    bool present = false;
    bool running = false;
    uintptr_t mmio = 0;
    uintptr_t op_base = 0;
    uint32_t root_ports = 0;
    uintptr_t frame_list = 0;
    uintptr_t pool = 0;
    uintptr_t buffers = 0;
    uintptr_t bulk_bounce = 0;
    int32_t controller_index = -1;
    bool interrupt_in_schedule[kAsyncSlots] = {};
    int32_t async_owner[kAsyncSlots] = {};
};

Instance g_instances[kMaxInstances] {};

void barrier() {
    asm volatile("" ::: "memory");
}

uint32_t readCap(const Instance& instance, uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t*>(instance.mmio + offset);
}

uint32_t readOp(const Instance& instance, uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t*>(instance.op_base + offset);
}

void writeOp(const Instance& instance, uint32_t offset, uint32_t value) {
    *reinterpret_cast<volatile uint32_t*>(instance.op_base + offset) = value;
}

uint32_t readPort(const Instance& instance, uint32_t port) {
    return readOp(instance, kOpPortScBase + port * 4);
}

// Writes PORTSC preserving state bits; change bits are only written
// as 1 when the caller asks to clear them.
void writePort(const Instance& instance, uint32_t port, uint32_t value,
               uint32_t clear_changes) {
    value &= ~kPortChangeMask;
    value |= clear_changes & kPortChangeMask;
    writeOp(instance, kOpPortScBase + port * 4, value);
}

volatile uint32_t* asyncHeadQh(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolAsyncHeadQh);
}

volatile uint32_t* syncQh(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolSyncQh);
}

volatile uint32_t* interruptQh(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool +
                                                kPoolInterruptQh + slot * 64);
}

volatile uint32_t* syncQtd(const Instance& instance, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolSyncQtd +
                                                index * 64);
}

volatile uint32_t* interruptQtd(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool +
                                                kPoolInterruptQtd + slot * 64);
}

uint32_t physicalOf(const volatile uint32_t* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

uint32_t speedEncoding(UsbSpeed speed) {
    switch (speed) {
    case UsbSpeed::Low: return 1;
    case UsbSpeed::High: return 2;
    case UsbSpeed::Full: return 0;
    case UsbSpeed::Super: return 2;
    }
    return 0;
}

void buildQh(volatile uint32_t* qh, const UsbDevice& device,
             uint8_t endpoint, uint16_t max_packet, bool control_endpoint,
             bool head, uint32_t nak_reload, uint32_t schedule_mask) {
    for (uint32_t i = 0; i < 16; ++i) {
        qh[i] = 0;
    }
    qh[1] = static_cast<uint32_t>(device.address & 0x7Fu) |
            (static_cast<uint32_t>(endpoint & 0xFu) << 8) |
            (speedEncoding(device.speed) << 12) | (1u << 14) | // DTC
            (head ? (1u << 15) : 0u) |
            (static_cast<uint32_t>(max_packet & 0x7FFu) << 16) |
            (control_endpoint && device.speed != UsbSpeed::High ? (1u << 27)
                                                                : 0u) |
            (nak_reload << 28);
    qh[2] = schedule_mask | (1u << 30); // mult = 1
    qh[3] = 0;                          // current qTD
    qh[4] = kLinkTerminate;             // overlay next qTD
    qh[5] = kLinkTerminate;             // overlay alternate next
    qh[6] = 0;                          // overlay token (inactive)
    barrier();
}

void buildQtd(volatile uint32_t* qtd, uint32_t next, uint32_t alternate,
              uint32_t pid, bool toggle, uint32_t length, uintptr_t buffer) {
    for (uint32_t i = 0; i < 16; ++i) {
        qtd[i] = 0;
    }
    qtd[0] = next;
    qtd[1] = alternate;
    qtd[2] = kTokenActive | (pid << 8) | (3u << 10) | // CERR = 3
             (1u << 15) |                              // IOC
             (length << 16) | (toggle ? (1u << 31) : 0u);
    for (uint32_t i = 0; i < 5; ++i) {
        const uintptr_t page = (buffer & ~static_cast<uintptr_t>(0xFFFu)) +
                               i * 4096;
        qtd[3 + i] = static_cast<uint32_t>(i == 0 ? buffer : page);
    }
    barrier();
}

uint32_t qtdRemaining(uint32_t token) {
    return (token >> 16) & 0x7FFFu;
}

// Links the sync QH into the async schedule, waits for the qTD chain,
// then unlinks with the async-advance doorbell. Returns false on
// timeout; the caller inspects qTD tokens for errors either way.
bool runSyncQh(Instance& instance, uint32_t qtd_count, uint32_t timeout_ms) {
    volatile uint32_t* qh = syncQh(instance);
    qh[4] = physicalOf(syncQtd(instance, 0));
    qh[5] = kLinkTerminate;
    qh[6] = 0;
    barrier();
    qh[0] = physicalOf(asyncHeadQh(instance)) | kLinkTypeQh;
    barrier();
    asyncHeadQh(instance)[0] = physicalOf(qh) | kLinkTypeQh;
    barrier();

    const uint32_t spin_limit = timeout_ms != 0 ? timeout_ms * 1000 : 5000000;
    bool finished = false;
    for (uint32_t spin = 0; spin < spin_limit; ++spin) {
        bool active = false;
        for (uint32_t i = 0; i < qtd_count; ++i) {
            if ((syncQtd(instance, i)[2] & kTokenActive) != 0) {
                active = true;
            }
        }
        if (!active) {
            finished = true;
            break;
        }
        ioWait();
    }

    // Unlink and ring the doorbell so the controller drops every
    // cached reference to the QH before it is reused.
    asyncHeadQh(instance)[0] =
        physicalOf(asyncHeadQh(instance)) | kLinkTypeQh;
    barrier();
    writeOp(instance, kOpUsbSts, kStsAsyncAdvance);
    writeOp(instance, kOpUsbCmd,
            readOp(instance, kOpUsbCmd) | kCmdAsyncDoorbell);
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readOp(instance, kOpUsbSts) & kStsAsyncAdvance) != 0) {
            break;
        }
        ioWait();
    }
    writeOp(instance, kOpUsbSts, kStsAsyncAdvance);
    return finished;
}

bool controlTransfer(UsbController& controller, UsbDevice& device,
                     const uint8_t setup[8], uint8_t* data, uint32_t length,
                     uint32_t* actual_length) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    if (length > kUsbMaxControlData || device.ep0_max_packet == 0) {
        return false;
    }
    const bool data_in = (setup[0] & 0x80u) != 0;
    uint8_t* setup_buffer =
        reinterpret_cast<uint8_t*>(instance.buffers + kBufferSetup);
    uint8_t* data_buffer =
        reinterpret_cast<uint8_t*>(instance.buffers + kBufferData);
    memcpy(setup_buffer, setup, 8);
    if (!data_in && data != nullptr && length > 0) {
        memcpy(data_buffer, data, length);
    }

    buildQh(syncQh(instance), device, 0, device.ep0_max_packet, true, false,
            15, 0);
    uint32_t qtd_count = 0;
    buildQtd(syncQtd(instance, qtd_count), 0, kLinkTerminate, kPidSetup,
             false, 8, reinterpret_cast<uintptr_t>(setup_buffer));
    ++qtd_count;
    if (length > 0) {
        buildQtd(syncQtd(instance, qtd_count), 0, 0,
                 data_in ? kPidIn : kPidOut, true, length,
                 reinterpret_cast<uintptr_t>(data_buffer));
        ++qtd_count;
    }
    buildQtd(syncQtd(instance, qtd_count), kLinkTerminate, kLinkTerminate,
             data_in && length > 0 ? kPidOut : kPidIn, true, 0, 0);
    ++qtd_count;
    for (uint32_t i = 0; i + 1 < qtd_count; ++i) {
        syncQtd(instance, i)[0] = physicalOf(syncQtd(instance, i + 1));
        // Short data stage jumps straight to the status stage.
        syncQtd(instance, i)[1] = physicalOf(syncQtd(instance, qtd_count - 1));
    }
    barrier();

    if (!runSyncQh(instance, qtd_count, 1000)) {
        usbLog("ehci: control transfer timed out\n");
        return false;
    }
    uint32_t transferred = 0;
    for (uint32_t i = 0; i < qtd_count; ++i) {
        const uint32_t token = syncQtd(instance, i)[2];
        if ((token & kTokenErrorMask) != 0) {
            usbLog("ehci: control transfer failed token=");
            usbLogHex(token, 8);
            usbLog("\n");
            return false;
        }
        if (i == 1 && length > 0) {
            transferred = length - qtdRemaining(token);
        }
    }
    if (data_in && data != nullptr && transferred > 0) {
        memcpy(data, data_buffer, transferred <= length ? transferred : length);
    }
    if (actual_length != nullptr) {
        *actual_length = transferred;
    }
    return true;
}

bool bulkTransfer(UsbController& controller, UsbDevice& device,
                  UsbEndpoint& endpoint, uint8_t* data, uint32_t length,
                  uint32_t* actual_length, uint32_t timeout_ms) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const bool in = (endpoint.address & 0x80u) != 0;
    auto* bounce = reinterpret_cast<uint8_t*>(instance.bulk_bounce);
    uint32_t total = 0;

    do {
        uint32_t chunk = length - total;
        if (chunk > kBulkChunk) {
            chunk = kBulkChunk;
        }
        if (!in && chunk > 0) {
            memcpy(bounce, data + total, chunk);
        }
        buildQh(syncQh(instance), device,
                static_cast<uint8_t>(endpoint.address & 0x0Fu),
                endpoint.max_packet, false, false, 15, 0);
        buildQtd(syncQtd(instance, 0), kLinkTerminate, kLinkTerminate,
                 in ? kPidIn : kPidOut, endpoint.toggle, chunk,
                 reinterpret_cast<uintptr_t>(bounce));
        const bool finished = runSyncQh(instance, 1, timeout_ms);
        const uint32_t token = syncQtd(instance, 0)[2];
        const uint32_t transferred = chunk - qtdRemaining(token);
        // Toggle advances once per packet actually transferred; a
        // NAK-only timeout transfers nothing and leaves it untouched.
        uint32_t packets = 0;
        if (transferred > 0) {
            packets = (transferred + endpoint.max_packet - 1) /
                      endpoint.max_packet;
        } else if (finished && chunk == 0) {
            packets = 1;
        }
        if (packets % 2 != 0) {
            endpoint.toggle = !endpoint.toggle;
        }
        if (in && transferred > 0) {
            memcpy(data + total, bounce, transferred);
        }
        total += transferred;
        if (!finished || (token & kTokenErrorMask) != 0) {
            if (actual_length != nullptr) {
                *actual_length = total;
            }
            return false;
        }
        if (transferred < chunk) {
            break; // short packet ends the transfer
        }
    } while (total < length);

    if (actual_length != nullptr) {
        *actual_length = total;
    }
    return true;
}

int32_t asyncSlot(Instance& instance, UsbDevice& device, bool allocate) {
    if (device.ctrl_private[0] != 0) {
        return static_cast<int32_t>(device.ctrl_private[0] - 1);
    }
    if (!allocate) {
        return -1;
    }
    for (uint32_t slot = 0; slot < kAsyncSlots; ++slot) {
        if (instance.async_owner[slot] < 0) {
            instance.async_owner[slot] = device.index;
            device.ctrl_private[0] = slot + 1;
            return static_cast<int32_t>(slot);
        }
    }
    usbLog("ehci: no free interrupt slot\n");
    return -1;
}

// Rebuilds the periodic schedule: every frame-list entry points at
// the first interrupt QH, QHs chain to terminate.
void rebuildPeriodic(Instance& instance) {
    volatile uint32_t* previous = nullptr;
    uint32_t first = kLinkTerminate;
    for (uint32_t slot = 0; slot < kAsyncSlots; ++slot) {
        if (!instance.interrupt_in_schedule[slot]) {
            continue;
        }
        if (previous == nullptr) {
            first = physicalOf(interruptQh(instance, slot)) | kLinkTypeQh;
        } else {
            previous[0] = physicalOf(interruptQh(instance, slot)) | kLinkTypeQh;
        }
        previous = interruptQh(instance, slot);
    }
    if (previous != nullptr) {
        previous[0] = kLinkTerminate;
    }
    auto* frame_list = reinterpret_cast<volatile uint32_t*>(instance.frame_list);
    for (uint32_t i = 0; i < 1024; ++i) {
        frame_list[i] = first;
    }
    barrier();
    uint32_t command = readOp(instance, kOpUsbCmd);
    if (previous != nullptr) {
        command |= kCmdPeriodicEnable;
    } else {
        command &= ~kCmdPeriodicEnable;
    }
    writeOp(instance, kOpUsbCmd, command);
}

bool asyncInStart(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const int32_t slot_index = asyncSlot(instance, device, true);
    if (slot_index < 0) {
        return false;
    }
    const uint32_t slot = static_cast<uint32_t>(slot_index);
    uint32_t length = device.interrupt_ep.max_packet;
    if (length > kReportBufferSize) {
        length = kReportBufferSize;
    }
    buildQh(interruptQh(instance, slot), device,
            static_cast<uint8_t>(device.interrupt_ep.address & 0x0Fu),
            device.interrupt_ep.max_packet, false, false, 0, 0x01);
    buildQtd(interruptQtd(instance, slot), kLinkTerminate, kLinkTerminate,
             kPidIn, device.interrupt_ep.toggle, length,
             instance.buffers + kBufferReports + slot * kReportBufferSize);
    interruptQh(instance, slot)[4] = physicalOf(interruptQtd(instance, slot));
    interruptQh(instance, slot)[5] = kLinkTerminate;
    interruptQh(instance, slot)[6] = 0;
    barrier();
    instance.interrupt_in_schedule[slot] = true;
    rebuildPeriodic(instance);
    return true;
}

int asyncInPoll(UsbController& controller, UsbDevice& device, uint8_t* buffer,
                uint32_t capacity, uint32_t* length) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const int32_t slot_index = asyncSlot(instance, device, false);
    if (slot_index < 0) {
        return -1;
    }
    const uint32_t slot = static_cast<uint32_t>(slot_index);
    const uint32_t token = interruptQtd(instance, slot)[2];
    if ((token & kTokenActive) != 0) {
        return 0;
    }
    instance.interrupt_in_schedule[slot] = false;
    rebuildPeriodic(instance);
    if ((token & kTokenErrorMask) != 0) {
        usbLog("ehci: interrupt transfer error token=");
        usbLogHex(token, 8);
        usbLog("\n");
        return -1;
    }
    uint32_t requested = device.interrupt_ep.max_packet;
    if (requested > kReportBufferSize) {
        requested = kReportBufferSize;
    }
    uint32_t actual = requested - qtdRemaining(token);
    if (actual > capacity) {
        actual = capacity;
    }
    memcpy(buffer,
           reinterpret_cast<const uint8_t*>(instance.buffers + kBufferReports +
                                            slot * kReportBufferSize),
           actual);
    *length = actual;
    device.interrupt_ep.toggle = !device.interrupt_ep.toggle;
    return 1;
}

void asyncInStop(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const int32_t slot_index = asyncSlot(instance, device, false);
    if (slot_index < 0) {
        return;
    }
    const uint32_t slot = static_cast<uint32_t>(slot_index);
    instance.async_owner[slot] = -1;
    device.ctrl_private[0] = 0;
    if (!instance.interrupt_in_schedule[slot]) {
        return;
    }
    instance.interrupt_in_schedule[slot] = false;
    rebuildPeriodic(instance);
    usbDelayMs(2); // let a frame pass without the unlinked QH
}

// Resets a root port. Returns true only for a high-speed device left
// enabled; full/low-speed devices are released to the companion.
bool resetRootPort(Instance& instance, uint32_t port) {
    uint32_t status = readPort(instance, port);
    if ((status & kPortConnect) == 0) {
        return false;
    }
    writePort(instance, port, (status & ~kPortEnable) | kPortReset, 0);
    usbDelayMs(50);
    status = readPort(instance, port);
    writePort(instance, port, status & ~kPortReset, 0);
    for (uint32_t i = 0; i < 20; ++i) {
        usbDelayMs(5);
        status = readPort(instance, port);
        if ((status & kPortEnable) != 0 || (status & kPortConnect) == 0) {
            break;
        }
    }
    writePort(instance, port, status, kPortChangeMask);
    if ((status & kPortConnect) == 0) {
        usbLog("ehci: device vanished during port reset\n");
        return false;
    }
    if ((status & kPortEnable) == 0) {
        // Not high-speed: hand the port to the companion controller.
        usbLog("ehci: full/low-speed device on root port ");
        usbLogDec(port);
        usbLog(" released to companion controller\n");
        writePort(instance, port, readPort(instance, port) | kPortOwner,
                  kPortChangeMask);
        return false;
    }
    return true;
}

void enumerateRootPort(UsbController& controller, Instance& instance,
                       uint32_t port) {
    if (!resetRootPort(instance, port)) {
        return;
    }
    controller.root_child[port] = usbEnumerate(
        instance.controller_index, -1, static_cast<uint8_t>(port),
        UsbSpeed::High);
}

void pollRoot(UsbController& controller) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const uint32_t status = readOp(instance, kOpUsbSts);
    if ((status & kStsAll) != 0) {
        writeOp(instance, kOpUsbSts, status & kStsAll);
    }
    if ((status & kStsHalted) != 0 && instance.running) {
        usbLog("ehci: controller halted, restarting\n");
        writeOp(instance, kOpUsbCmd,
                readOp(instance, kOpUsbCmd) | kCmdRun | kCmdAsyncEnable);
    }
    for (uint32_t port = 0; port < instance.root_ports; ++port) {
        const uint32_t port_status = readPort(instance, port);
        const bool connected = (port_status & kPortConnect) != 0;
        const int32_t child = controller.root_child[port];
        if (child >= 0 && !connected) {
            usbDisconnectDevice(child);
            writePort(instance, port, readPort(instance, port),
                      kPortChangeMask);
            continue;
        }
        if (child < 0 && connected &&
            (port_status & kPortConnectChange) != 0 &&
            (port_status & kPortOwner) == 0) {
            enumerateRootPort(controller, instance, port); // blocks
            continue;
        }
        if ((port_status & kPortChangeMask) != 0) {
            writePort(instance, port, port_status, kPortChangeMask);
        }
    }
}

const UsbHostOps kEhciOps = {
    .control = controlTransfer,
    .bulk = bulkTransfer,
    .asyncInStart = asyncInStart,
    .asyncInPoll = asyncInPoll,
    .asyncInStop = asyncInStop,
    .pollRoot = pollRoot,
};

struct ScanResult {
    PciDevice devices[kMaxInstances] {};
    uint32_t count = 0;
    uint32_t extra = 0;
};

void scanCallback(const PciDevice& device, void* context) {
    if (device.class_code != 0x0C || device.subclass != 0x03 ||
        device.prog_if != 0x20) {
        return;
    }
    auto* result = static_cast<ScanResult*>(context);
    if (result->count < kMaxInstances) {
        result->devices[result->count++] = device;
    } else {
        ++result->extra;
    }
}

// BIOS/OS handoff through the USBLEGSUP PCI capability, when present.
void legacyHandoff(Instance& instance, const PciDevice& pci) {
    const uint32_t hcc_params = readCap(instance, kCapHccParams);
    uint32_t eecp = (hcc_params >> 8) & 0xFFu;
    for (uint32_t i = 0; i < 16 && eecp >= 0x40; ++i) {
        const uint32_t cap = pciReadConfig32(pci.bus, pci.slot, pci.function,
                                             static_cast<uint8_t>(eecp));
        if ((cap & 0xFFu) == 0x01) { // USB legacy support
            if ((cap & (1u << 16)) != 0) { // BIOS owned
                pciWriteConfig32(pci.bus, pci.slot, pci.function,
                                 static_cast<uint8_t>(eecp),
                                 cap | (1u << 24)); // OS owned
                bool handed_off = false;
                for (uint32_t spin = 0; spin < 1000000; ++spin) {
                    const uint32_t now = pciReadConfig32(
                        pci.bus, pci.slot, pci.function,
                        static_cast<uint8_t>(eecp));
                    if ((now & (1u << 16)) == 0) {
                        handed_off = true;
                        break;
                    }
                    ioWait();
                }
                usbLog(handed_off ? "ehci: BIOS handoff complete\n"
                                  : "ehci: BIOS handoff timed out, continuing\n");
            }
            // Disable legacy SMIs.
            pciWriteConfig32(pci.bus, pci.slot, pci.function,
                             static_cast<uint8_t>(eecp + 4), 0);
            return;
        }
        eecp = (cap >> 8) & 0xFFu;
    }
}

bool initInstance(Instance& instance, const PciDevice& pci) {
    const uint32_t bar0 = pciReadBar(pci, 0);
    if ((bar0 & 0x1u) != 0 || (bar0 & ~0xFu) == 0) {
        usbLog("ehci: BAR0 is not a valid memory BAR\n");
        return false;
    }
    uintptr_t mmio = bar0 & ~0xFu;
    if (((bar0 >> 1) & 0x3u) == 0x2u) { // 64-bit BAR
        mmio |= static_cast<uintptr_t>(pciReadBar(pci, 1)) << 32;
    }
    instance.mmio = mmio;
    addDeviceIdentityMapping(mmio, 0x1000);

    // Memory space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(pci.bus, pci.slot, pci.function, 0x04);
    command |= (1u << 1) | (1u << 2) | (1u << 10);
    pciWriteConfig32(pci.bus, pci.slot, pci.function, 0x04, command);

    legacyHandoff(instance, pci);

    const uint32_t cap_length =
        *reinterpret_cast<volatile uint8_t*>(mmio + kCapLength);
    if (cap_length < 0x10) {
        usbLog("ehci: invalid CAPLENGTH\n");
        return false;
    }
    instance.op_base = mmio + cap_length;
    const uint32_t hcs_params = readCap(instance, kCapHcsParams);
    instance.root_ports = hcs_params & 0xFu;
    if (instance.root_ports == 0 || instance.root_ports > 15) {
        usbLog("ehci: invalid root port count\n");
        return false;
    }

    instance.frame_list = allocateFrames(1);
    instance.pool = allocateFrames(1);
    instance.buffers = allocateFrames(1);
    instance.bulk_bounce = allocateFrames(1);
    if (instance.frame_list == 0 || instance.pool == 0 ||
        instance.buffers == 0 || instance.bulk_bounce == 0) {
        usbLog("ehci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(instance.frame_list), 0, 4096);
    memset(reinterpret_cast<void*>(instance.pool), 0, 4096);
    memset(reinterpret_cast<void*>(instance.buffers), 0, 4096);
    memset(reinterpret_cast<void*>(instance.bulk_bounce), 0, 4096);
    for (int32_t& owner : instance.async_owner) {
        owner = -1;
    }

    // Stop, reset, then program schedules.
    writeOp(instance, kOpUsbCmd, readOp(instance, kOpUsbCmd) & ~kCmdRun);
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readOp(instance, kOpUsbSts) & kStsHalted) != 0) {
            break;
        }
        ioWait();
    }
    writeOp(instance, kOpUsbCmd, kCmdReset);
    bool reset_done = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readOp(instance, kOpUsbCmd) & kCmdReset) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        usbLog("ehci: host controller reset did not complete\n");
        return false;
    }

    auto* frame_list = reinterpret_cast<volatile uint32_t*>(instance.frame_list);
    for (uint32_t i = 0; i < 1024; ++i) {
        frame_list[i] = kLinkTerminate;
    }
    UsbDevice dummy {};
    buildQh(asyncHeadQh(instance), dummy, 0, 64, false, true, 15, 0);
    asyncHeadQh(instance)[0] =
        physicalOf(asyncHeadQh(instance)) | kLinkTypeQh;
    barrier();

    writeOp(instance, kOpUsbIntr, 0);
    writeOp(instance, kOpFrIndex, 0);
    writeOp(instance, kOpCtrlDsSegment, 0);
    writeOp(instance, kOpPeriodicListBase,
            static_cast<uint32_t>(instance.frame_list));
    writeOp(instance, kOpAsyncListAddr, physicalOf(asyncHeadQh(instance)));
    writeOp(instance, kOpUsbSts, kStsAll);
    writeOp(instance, kOpConfigFlag, 1); // route ports to EHCI
    writeOp(instance, kOpUsbCmd, kCmdRun | kCmdAsyncEnable);
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readOp(instance, kOpUsbSts) & kStsAsyncStatus) != 0 &&
            (readOp(instance, kOpUsbSts) & kStsHalted) == 0) {
            break;
        }
        ioWait();
    }
    (void)kStsPeriodicStatus;

    // Port power where the controller switches it.
    if ((hcs_params & (1u << 4)) != 0) {
        for (uint32_t port = 0; port < instance.root_ports; ++port) {
            writePort(instance, port, readPort(instance, port) | kPortPower,
                      kPortChangeMask);
        }
    }
    instance.running = true;
    usbLog("ehci: controller running, root ports=");
    usbLogDec(instance.root_ports);
    usbLog(" companions=");
    usbLogDec((hcs_params >> 12) & 0xFu);
    usbLog("\n");
    return true;
}

} // namespace

uint32_t usbInitEhci() {
    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (scan.extra > 0) {
        usbLog("ehci: additional EHCI controllers detected (not driven)\n");
    }
    uint32_t running = 0;
    for (uint32_t i = 0; i < scan.count; ++i) {
        Instance& instance = g_instances[i];
        instance = {};
        instance.present = true;
        if (!initInstance(instance, scan.devices[i])) {
            continue;
        }
        const int32_t index = usbRegisterController(
            UsbControllerKind::Ehci, "ehci", &kEhciOps, &instance,
            static_cast<uint8_t>(instance.root_ports));
        if (index < 0) {
            continue;
        }
        instance.controller_index = index;
        UsbController* controller = usbControllerAt(index);
        controller->running = true;
        ++running;
        usbDelayMs(100); // let attached devices settle
        for (uint32_t port = 0; port < instance.root_ports; ++port) {
            if ((readPort(instance, port) & kPortConnect) != 0) {
                enumerateRootPort(*controller, instance, port);
            }
        }
    }
    return running;
}

} // namespace sagami::kernel
