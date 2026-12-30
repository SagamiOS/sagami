#include "UsbInternal.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

// OHCI host controller driver (OpenHCI spec 1.0a, USB 1.1).
//
// Full/low-speed devices are driven by polling: control and bulk
// transfers run through one reusable endpoint descriptor each on the
// control/bulk lists, interrupt-IN endpoints through the periodic
// list headed by the HCCA interrupt table. DMA structures live in
// identity-mapped frames below 4 GiB.

namespace sagami::kernel {
namespace {

// Operational registers.
constexpr uint32_t kRegControl = 0x04;
constexpr uint32_t kRegCommandStatus = 0x08;
constexpr uint32_t kRegInterruptStatus = 0x0C;
constexpr uint32_t kRegInterruptEnable = 0x10;
constexpr uint32_t kRegInterruptDisable = 0x14;
constexpr uint32_t kRegHcca = 0x18;
constexpr uint32_t kRegControlHeadEd = 0x20;
constexpr uint32_t kRegControlCurrentEd = 0x24;
constexpr uint32_t kRegBulkHeadEd = 0x28;
constexpr uint32_t kRegBulkCurrentEd = 0x2C;
constexpr uint32_t kRegDoneHead = 0x30;
constexpr uint32_t kRegFmInterval = 0x34;
constexpr uint32_t kRegPeriodicStart = 0x40;
constexpr uint32_t kRegLsThreshold = 0x44;
constexpr uint32_t kRegRhDescriptorA = 0x48;
constexpr uint32_t kRegRhStatus = 0x50;
constexpr uint32_t kRegRhPortStatusBase = 0x54;

// HcControl bits.
constexpr uint32_t kControlPeriodicEnable = 1u << 2;
constexpr uint32_t kControlIsochronousEnable = 1u << 3;
constexpr uint32_t kControlControlEnable = 1u << 4;
constexpr uint32_t kControlBulkEnable = 1u << 5;
constexpr uint32_t kControlOperational = 2u << 6; // HCFS
constexpr uint32_t kControlInterruptRouting = 1u << 8;
// HcCommandStatus bits.
constexpr uint32_t kCommandReset = 1u << 0;
constexpr uint32_t kCommandControlFilled = 1u << 1;
constexpr uint32_t kCommandBulkFilled = 1u << 2;
constexpr uint32_t kCommandOwnershipChange = 1u << 3;
// HcRhDescriptorA bits.
constexpr uint32_t kRhPerPortPowerSwitching = 1u << 8;
constexpr uint32_t kRhNoPowerSwitching = 1u << 9;
// HcRhPortStatus bits. Writes are action bits, not read-modify-write:
// writing 1 to CCS clears enable, to PES sets enable, to PRS starts
// reset, to PPS sets power, and to the change bits clears them.
constexpr uint32_t kPortConnect = 1u << 0;
constexpr uint32_t kPortEnable = 1u << 1;
constexpr uint32_t kPortReset = 1u << 4;
constexpr uint32_t kPortPower = 1u << 8;
constexpr uint32_t kPortLowSpeed = 1u << 9;
constexpr uint32_t kPortConnectChange = 1u << 16;
constexpr uint32_t kPortEnableChange = 1u << 17;
constexpr uint32_t kPortSuspendChange = 1u << 18;
constexpr uint32_t kPortOverCurrentChange = 1u << 19;
constexpr uint32_t kPortResetChange = 1u << 20;
constexpr uint32_t kPortChangeMask = kPortConnectChange | kPortEnableChange |
                                     kPortSuspendChange |
                                     kPortOverCurrentChange |
                                     kPortResetChange;

// TD condition codes.
constexpr uint32_t kCcNoError = 0;
constexpr uint32_t kCcNotAccessed = 0xF;
// TD direction PIDs.
constexpr uint32_t kPidSetup = 0;
constexpr uint32_t kPidOut = 1;
constexpr uint32_t kPidIn = 2;

constexpr uint32_t kMaxInstances = 2;
constexpr uint32_t kAsyncSlots = 8;
constexpr uint32_t kBulkChunk = 4096;
constexpr uint32_t kReportBufferSize = 64;

// DMA pool layout inside one frame (ED/TD slots are 16 bytes).
constexpr uint32_t kPoolControlEd = 0x000;
constexpr uint32_t kPoolBulkEd = 0x010;
constexpr uint32_t kPoolInterruptEd = 0x020; // kAsyncSlots * 16
constexpr uint32_t kPoolControlTd = kPoolInterruptEd + kAsyncSlots * 16;
constexpr uint32_t kPoolBulkTd = kPoolControlTd + 4 * 16;
constexpr uint32_t kPoolInterruptTd = kPoolBulkTd + 2 * 16;
constexpr uint32_t kPoolInterruptDummy = kPoolInterruptTd + kAsyncSlots * 16;
static_assert(kPoolInterruptDummy + kAsyncSlots * 16 <= 4096,
              "OHCI DMA pool must fit one frame");
constexpr uint32_t kBufferSetup = 0x000;
constexpr uint32_t kBufferData = 0x010;
constexpr uint32_t kBufferReports = kBufferData + kUsbMaxControlData;
static_assert(kBufferReports + kAsyncSlots * kReportBufferSize <= 4096,
              "OHCI report buffers must fit one frame");

struct Instance {
    bool present = false;
    bool running = false;
    uintptr_t mmio = 0;
    uint32_t root_ports = 0;
    uintptr_t hcca = 0;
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

uint32_t readReg(const Instance& instance, uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t*>(instance.mmio + offset);
}

void writeReg(const Instance& instance, uint32_t offset, uint32_t value) {
    *reinterpret_cast<volatile uint32_t*>(instance.mmio + offset) = value;
}

uint32_t readPort(const Instance& instance, uint32_t port) {
    return readReg(instance, kRegRhPortStatusBase + port * 4);
}

void writePort(const Instance& instance, uint32_t port, uint32_t action_bits) {
    writeReg(instance, kRegRhPortStatusBase + port * 4, action_bits);
}

volatile uint32_t* controlEd(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolControlEd);
}

volatile uint32_t* bulkEd(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolBulkEd);
}

volatile uint32_t* interruptEd(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool +
                                                kPoolInterruptEd + slot * 16);
}

volatile uint32_t* controlTd(const Instance& instance, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolControlTd +
                                                index * 16);
}

volatile uint32_t* bulkTd(const Instance& instance, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolBulkTd +
                                                index * 16);
}

volatile uint32_t* interruptTd(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool +
                                                kPoolInterruptTd + slot * 16);
}

volatile uint32_t* interruptDummy(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool +
                                                kPoolInterruptDummy + slot * 16);
}

uint32_t physicalOf(const volatile uint32_t* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

// direction: 0 = from TD (control), 1 = OUT, 2 = IN.
void buildEd(volatile uint32_t* ed, const UsbDevice& device, uint8_t endpoint,
             uint16_t max_packet, uint32_t direction,
             volatile uint32_t* head_td, volatile uint32_t* tail_td,
             uint32_t next_ed) {
    ed[0] = static_cast<uint32_t>(device.address & 0x7Fu) |
            (static_cast<uint32_t>(endpoint & 0xFu) << 7) |
            (direction << 11) |
            (device.speed == UsbSpeed::Low ? (1u << 13) : 0u) |
            (static_cast<uint32_t>(max_packet & 0x7FFu) << 16);
    ed[1] = physicalOf(tail_td);
    ed[2] = physicalOf(head_td); // halted/toggle-carry bits clear
    ed[3] = next_ed;
    barrier();
}

void buildTd(volatile uint32_t* td, uint32_t pid, bool toggle, bool rounding,
             uintptr_t buffer, uint32_t length, uint32_t next_td) {
    td[0] = (kCcNotAccessed << 28) | (7u << 21) | // DI = no interrupt
            ((toggle ? 3u : 2u) << 24) | (pid << 19) |
            (rounding ? (1u << 18) : 0u);
    td[1] = length > 0 ? static_cast<uint32_t>(buffer) : 0;
    td[2] = next_td;
    td[3] = length > 0 ? static_cast<uint32_t>(buffer + length - 1) : 0;
    barrier();
}

uint32_t tdConditionCode(const volatile uint32_t* td) {
    return (td[0] >> 28) & 0xFu;
}

uint32_t tdTransferred(const volatile uint32_t* td, uint32_t length) {
    const uint32_t current = td[1];
    if (current == 0) {
        return length;
    }
    const uint32_t end = td[3];
    if (current > end) {
        return length;
    }
    const uint32_t remaining = end - current + 1;
    return remaining >= length ? 0 : length - remaining;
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

    uint32_t td_count = 0;
    buildTd(controlTd(instance, td_count), kPidSetup, false, false,
            reinterpret_cast<uintptr_t>(setup_buffer), 8, 0);
    ++td_count;
    if (length > 0) {
        buildTd(controlTd(instance, td_count), data_in ? kPidIn : kPidOut,
                true, data_in, reinterpret_cast<uintptr_t>(data_buffer),
                length, 0);
        ++td_count;
    }
    buildTd(controlTd(instance, td_count),
            data_in && length > 0 ? kPidOut : kPidIn, true, false, 0, 0, 0);
    ++td_count;
    // Dummy tail TD.
    volatile uint32_t* dummy = controlTd(instance, td_count);
    dummy[0] = 0;
    dummy[1] = 0;
    dummy[2] = 0;
    dummy[3] = 0;
    for (uint32_t i = 0; i < td_count; ++i) {
        controlTd(instance, i)[2] = physicalOf(controlTd(instance, i + 1));
    }
    buildEd(controlEd(instance), device, 0, device.ep0_max_packet, 0,
            controlTd(instance, 0), dummy, 0);
    barrier();
    writeReg(instance, kRegControlHeadEd, physicalOf(controlEd(instance)));
    writeReg(instance, kRegControlCurrentEd, 0);
    writeReg(instance, kRegCommandStatus, kCommandControlFilled);

    bool finished = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        bool active = false;
        for (uint32_t i = 0; i < td_count; ++i) {
            if (tdConditionCode(controlTd(instance, i)) == kCcNotAccessed) {
                active = true;
            }
        }
        if (!active) {
            finished = true;
            break;
        }
        ioWait();
    }
    if (!finished) {
        // Stop the control list before reusing the ED/TDs.
        writeReg(instance, kRegControl,
                 readReg(instance, kRegControl) & ~kControlControlEnable);
        usbDelayMs(2);
        writeReg(instance, kRegControl,
                 readReg(instance, kRegControl) | kControlControlEnable);
        usbLog("ohci: control transfer timed out\n");
        return false;
    }
    uint32_t transferred = 0;
    for (uint32_t i = 0; i < td_count; ++i) {
        const uint32_t cc = tdConditionCode(controlTd(instance, i));
        if (cc != kCcNoError) {
            usbLog("ohci: control transfer failed cc=");
            usbLogHex(cc, 1);
            usbLog("\n");
            return false;
        }
        if (i == 1 && length > 0) {
            transferred = tdTransferred(controlTd(instance, i), length);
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
        volatile uint32_t* dummy = bulkTd(instance, 1);
        dummy[0] = 0;
    dummy[1] = 0;
    dummy[2] = 0;
    dummy[3] = 0;
        buildTd(bulkTd(instance, 0), in ? kPidIn : kPidOut, endpoint.toggle,
                in, reinterpret_cast<uintptr_t>(bounce), chunk,
                physicalOf(dummy));
        buildEd(bulkEd(instance), device,
                static_cast<uint8_t>(endpoint.address & 0x0Fu),
                endpoint.max_packet, in ? 2 : 1, bulkTd(instance, 0), dummy,
                0);
        barrier();
        writeReg(instance, kRegBulkHeadEd, physicalOf(bulkEd(instance)));
        writeReg(instance, kRegBulkCurrentEd, 0);
        writeReg(instance, kRegCommandStatus, kCommandBulkFilled);

        const uint32_t spin_limit =
            timeout_ms != 0 ? timeout_ms * 1000 : 5000000;
        bool finished = false;
        for (uint32_t spin = 0; spin < spin_limit; ++spin) {
            if (tdConditionCode(bulkTd(instance, 0)) != kCcNotAccessed) {
                finished = true;
                break;
            }
            ioWait();
        }
        if (!finished) {
            writeReg(instance, kRegControl,
                     readReg(instance, kRegControl) & ~kControlBulkEnable);
            usbDelayMs(2);
            writeReg(instance, kRegControl,
                     readReg(instance, kRegControl) | kControlBulkEnable);
        }
        const uint32_t cc = tdConditionCode(bulkTd(instance, 0));
        const uint32_t transferred =
            tdTransferred(bulkTd(instance, 0), chunk);
        uint32_t packets = 0;
        if (transferred > 0) {
            packets = (transferred + endpoint.max_packet - 1) /
                      endpoint.max_packet;
        } else if (finished && chunk == 0 && cc == kCcNoError) {
            packets = 1;
        }
        if (packets % 2 != 0) {
            endpoint.toggle = !endpoint.toggle;
        }
        if (in && transferred > 0) {
            memcpy(data + total, bounce, transferred);
        }
        total += transferred;
        if (!finished || cc != kCcNoError) {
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
    usbLog("ohci: no free interrupt slot\n");
    return -1;
}

// Rebuilds the periodic list: every HCCA interrupt-table entry points
// at the first interrupt ED, EDs chain to 0.
void rebuildPeriodic(Instance& instance) {
    volatile uint32_t* previous = nullptr;
    uint32_t first = 0;
    for (uint32_t slot = 0; slot < kAsyncSlots; ++slot) {
        if (!instance.interrupt_in_schedule[slot]) {
            continue;
        }
        if (previous == nullptr) {
            first = physicalOf(interruptEd(instance, slot));
        } else {
            previous[3] = physicalOf(interruptEd(instance, slot));
        }
        previous = interruptEd(instance, slot);
    }
    if (previous != nullptr) {
        previous[3] = 0;
    }
    auto* table = reinterpret_cast<volatile uint32_t*>(instance.hcca);
    for (uint32_t i = 0; i < 32; ++i) {
        table[i] = first;
    }
    barrier();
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
    volatile uint32_t* dummy = interruptDummy(instance, slot);
    dummy[0] = 0;
    dummy[1] = 0;
    dummy[2] = 0;
    dummy[3] = 0;
    buildTd(interruptTd(instance, slot), kPidIn, device.interrupt_ep.toggle,
            true,
            instance.buffers + kBufferReports + slot * kReportBufferSize,
            length, physicalOf(dummy));
    buildEd(interruptEd(instance, slot), device,
            static_cast<uint8_t>(device.interrupt_ep.address & 0x0Fu),
            device.interrupt_ep.max_packet, 2, interruptTd(instance, slot),
            dummy, 0);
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
    const uint32_t cc = tdConditionCode(interruptTd(instance, slot));
    if (cc == kCcNotAccessed) {
        return 0;
    }
    instance.interrupt_in_schedule[slot] = false;
    rebuildPeriodic(instance);
    if (cc != kCcNoError) {
        usbLog("ohci: interrupt transfer error cc=");
        usbLogHex(cc, 1);
        usbLog("\n");
        return -1;
    }
    uint32_t requested = device.interrupt_ep.max_packet;
    if (requested > kReportBufferSize) {
        requested = kReportBufferSize;
    }
    uint32_t actual = tdTransferred(interruptTd(instance, slot), requested);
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
    usbDelayMs(2); // let a frame pass without the unlinked ED
}

bool resetRootPort(Instance& instance, uint32_t port, UsbSpeed& speed) {
    uint32_t status = readPort(instance, port);
    if ((status & kPortConnect) == 0) {
        return false;
    }
    writePort(instance, port, kPortReset);
    bool reset_done = false;
    for (uint32_t i = 0; i < 50; ++i) {
        usbDelayMs(10);
        status = readPort(instance, port);
        if ((status & kPortResetChange) != 0 ||
            (status & kPortReset) == 0) {
            reset_done = true;
            break;
        }
    }
    writePort(instance, port, kPortChangeMask);
    status = readPort(instance, port);
    if (!reset_done || (status & kPortConnect) == 0) {
        usbLog("ohci: device vanished during port reset\n");
        return false;
    }
    if ((status & kPortEnable) == 0) {
        writePort(instance, port, kPortEnable);
        usbDelayMs(1);
        status = readPort(instance, port);
    }
    if ((status & kPortEnable) == 0) {
        usbLog("ohci: port did not enable after reset\n");
        return false;
    }
    speed = (status & kPortLowSpeed) != 0 ? UsbSpeed::Low : UsbSpeed::Full;
    return true;
}

void enumerateRootPort(UsbController& controller, Instance& instance,
                       uint32_t port) {
    UsbSpeed speed = UsbSpeed::Full;
    if (!resetRootPort(instance, port, speed)) {
        return;
    }
    controller.root_child[port] = usbEnumerate(
        instance.controller_index, -1, static_cast<uint8_t>(port), speed);
}

void pollRoot(UsbController& controller) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const uint32_t status = readReg(instance, kRegInterruptStatus);
    if (status != 0) {
        writeReg(instance, kRegInterruptStatus, status);
    }
    for (uint32_t port = 0; port < instance.root_ports; ++port) {
        const uint32_t port_status = readPort(instance, port);
        const bool connected = (port_status & kPortConnect) != 0;
        const int32_t child = controller.root_child[port];
        if (child >= 0 && !connected) {
            usbDisconnectDevice(child);
            writePort(instance, port, kPortChangeMask);
            continue;
        }
        if (child < 0 && connected &&
            (port_status & kPortConnectChange) != 0) {
            enumerateRootPort(controller, instance, port); // blocks
            continue;
        }
        if ((port_status & kPortChangeMask) != 0) {
            writePort(instance, port, kPortChangeMask);
        }
    }
}

const UsbHostOps kOhciOps = {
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
        device.prog_if != 0x10) {
        return;
    }
    auto* result = static_cast<ScanResult*>(context);
    if (result->count < kMaxInstances) {
        result->devices[result->count++] = device;
    } else {
        ++result->extra;
    }
}

bool initInstance(Instance& instance, const PciDevice& pci) {
    const uint32_t bar0 = pciReadBar(pci, 0);
    if ((bar0 & 0x1u) != 0 || (bar0 & ~0xFu) == 0) {
        usbLog("ohci: BAR0 is not a valid memory BAR\n");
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

    // SMM ownership handoff when firmware routes interrupts to SMM.
    if ((readReg(instance, kRegControl) & kControlInterruptRouting) != 0) {
        writeReg(instance, kRegCommandStatus, kCommandOwnershipChange);
        bool handed_off = false;
        for (uint32_t spin = 0; spin < 1000000; ++spin) {
            if ((readReg(instance, kRegControl) &
                 kControlInterruptRouting) == 0) {
                handed_off = true;
                break;
            }
            ioWait();
        }
        usbLog(handed_off ? "ohci: SMM handoff complete\n"
                          : "ohci: SMM handoff timed out, continuing\n");
    }

    instance.hcca = allocateFrames(1);
    instance.pool = allocateFrames(1);
    instance.buffers = allocateFrames(1);
    instance.bulk_bounce = allocateFrames(1);
    if (instance.hcca == 0 || instance.pool == 0 || instance.buffers == 0 ||
        instance.bulk_bounce == 0) {
        usbLog("ohci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(instance.hcca), 0, 4096);
    memset(reinterpret_cast<void*>(instance.pool), 0, 4096);
    memset(reinterpret_cast<void*>(instance.buffers), 0, 4096);
    memset(reinterpret_cast<void*>(instance.bulk_bounce), 0, 4096);
    for (int32_t& owner : instance.async_owner) {
        owner = -1;
    }

    writeReg(instance, kRegInterruptDisable, 0xC000007Fu);
    writeReg(instance, kRegCommandStatus, kCommandReset);
    bool reset_done = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readReg(instance, kRegCommandStatus) & kCommandReset) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        usbLog("ohci: host controller reset did not complete\n");
        return false;
    }

    const uint32_t rh_descriptor_a = readReg(instance, kRegRhDescriptorA);
    instance.root_ports = rh_descriptor_a & 0xFFu;
    if (instance.root_ports == 0 || instance.root_ports > 15) {
        usbLog("ohci: invalid root port count\n");
        return false;
    }

    // Frame interval 11999 with the largest-packet field, flipping
    // the frame-interval toggle bit as the spec requires on write.
    constexpr uint32_t kFrameInterval = 11999;
    constexpr uint32_t kFsLargestPacket = 10104;
    const uint32_t old_interval = readReg(instance, kRegFmInterval);
    writeReg(instance, kRegFmInterval,
             ((old_interval ^ (1u << 31)) & (1u << 31)) |
                 (kFsLargestPacket << 16) | kFrameInterval);
    writeReg(instance, kRegPeriodicStart, kFrameInterval * 9 / 10);
    writeReg(instance, kRegLsThreshold, 0x628);
    writeReg(instance, kRegHcca, static_cast<uint32_t>(instance.hcca));
    writeReg(instance, kRegControlHeadEd, 0);
    writeReg(instance, kRegBulkHeadEd, 0);
    writeReg(instance, kRegDoneHead, 0);
    writeReg(instance, kRegInterruptStatus, 0xC000007Fu);
    writeReg(instance, kRegInterruptDisable, 0xC000007Fu);
    writeReg(instance, kRegControl,
             kControlOperational | kControlPeriodicEnable |
                 kControlControlEnable | kControlBulkEnable);
    writeReg(instance, kRegCommandStatus,
             kCommandControlFilled | kCommandBulkFilled);

    // Root-port power: global or per-port depending on the hub type.
    if ((rh_descriptor_a & kRhNoPowerSwitching) == 0) {
        if ((rh_descriptor_a & kRhPerPortPowerSwitching) != 0) {
            for (uint32_t port = 0; port < instance.root_ports; ++port) {
                writePort(instance, port, kPortPower);
            }
        } else {
            writeReg(instance, kRegRhStatus, 1u << 16); // set global power
        }
    }
    const uint32_t power_delay_ms = ((rh_descriptor_a >> 24) & 0xFFu) * 2;
    usbDelayMs(power_delay_ms + 20);

    instance.running = true;
    usbLog("ohci: controller running, root ports=");
    usbLogDec(instance.root_ports);
    usbLog("\n");
    return true;
}

} // namespace

uint32_t usbInitOhci() {
    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (scan.extra > 0) {
        usbLog("ohci: additional OHCI controllers detected (not driven)\n");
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
            UsbControllerKind::Ohci, "ohci", &kOhciOps, &instance,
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
