#include "UsbInternal.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

// UHCI host controller driver (Intel UHCI Design Guide, USB 1.1).
//
// Every UHCI function on PCI is driven (ICH companion controllers
// included). The schedule is deliberately simple: every frame-list
// entry points at one control queue head, which chains to one bulk
// queue head and then one interrupt queue head per claimed HID device.
// All transfers are polled; interrupt enables stay off. DMA structures
// live in frames from allocateFrames(), which are identity mapped, so
// a frame's physical address is also its kernel virtual address.

namespace sagami::kernel {
namespace {

// I/O register offsets.
constexpr uint16_t kRegCmd = 0x00;
constexpr uint16_t kRegSts = 0x02;
constexpr uint16_t kRegIntr = 0x04;
constexpr uint16_t kRegFrnum = 0x06;
constexpr uint16_t kRegFlbaseadd = 0x08;
constexpr uint16_t kRegSofmod = 0x0C;
constexpr uint16_t kRegPortscBase = 0x10;

// USBCMD bits.
constexpr uint16_t kCmdRun = 1u << 0;
constexpr uint16_t kCmdHostReset = 1u << 1;
constexpr uint16_t kCmdGlobalReset = 1u << 2;
constexpr uint16_t kCmdConfigureFlag = 1u << 6;
constexpr uint16_t kCmdMaxPacket = 1u << 7; // 64-byte bulk packets

// USBSTS bits (all read/write-clear).
constexpr uint16_t kStsHostSystemError = 1u << 3;
constexpr uint16_t kStsHostControllerProcessError = 1u << 4;
constexpr uint16_t kStsHalted = 1u << 5;
constexpr uint16_t kStsAll = 0x003F;

// PORTSC bits. Connect-status-change and port-enable-change are
// read/write-clear: they must be written as 0 unless clearing them.
constexpr uint16_t kPortConnectStatus = 1u << 0;
constexpr uint16_t kPortConnectChange = 1u << 1;
constexpr uint16_t kPortEnable = 1u << 2;
constexpr uint16_t kPortEnableChange = 1u << 3;
constexpr uint16_t kPortLowSpeed = 1u << 8;
constexpr uint16_t kPortReset = 1u << 9;

// Frame-list / queue-head / transfer-descriptor link pointer bits.
constexpr uint32_t kLinkTerminate = 1u << 0;
constexpr uint32_t kLinkQueueHead = 1u << 1;
constexpr uint32_t kLinkDepthFirst = 1u << 2;

// TD control/status dword.
constexpr uint32_t kTdActualLengthMask = 0x7FFu;
constexpr uint32_t kTdBitstuffError = 1u << 17;
constexpr uint32_t kTdCrcTimeoutError = 1u << 18;
constexpr uint32_t kTdBabbleError = 1u << 20;
constexpr uint32_t kTdDataBufferError = 1u << 21;
constexpr uint32_t kTdStalled = 1u << 22;
constexpr uint32_t kTdActive = 1u << 23;
constexpr uint32_t kTdLowSpeed = 1u << 26;
constexpr uint32_t kTdErrorCountShift = 27; // 2 bits, 3 = retry limit
constexpr uint32_t kTdShortPacketDetect = 1u << 29;
constexpr uint32_t kTdErrorMask = kTdBitstuffError | kTdCrcTimeoutError |
                                  kTdBabbleError | kTdDataBufferError |
                                  kTdStalled;

// TD token dword PIDs.
constexpr uint32_t kPidIn = 0x69;
constexpr uint32_t kPidOut = 0xE1;
constexpr uint32_t kPidSetup = 0x2D;

constexpr uint32_t kPortCount = 2; // UHCI root hub ports
constexpr uint32_t kMaxControlTds = 72; // setup + 512/8 data + status
constexpr uint32_t kBulkChunk = 1024;
constexpr uint32_t kAsyncSlots = 8; // concurrent interrupt-IN endpoints
constexpr uint32_t kMaxBulkTds = kBulkChunk / 8; // smallest bulk packet
constexpr uint32_t kReportBufferSize = 64;
constexpr uint32_t kMaxInstances = 6;

// DMA pool layout inside one frame.
constexpr uint32_t kPoolControlQh = 0x000;
constexpr uint32_t kPoolBulkQh = 0x010;
constexpr uint32_t kPoolAsyncQh = 0x020; // kAsyncSlots slots of 16 B
constexpr uint32_t kPoolControlTds = kPoolAsyncQh + kAsyncSlots * 16;
constexpr uint32_t kPoolBulkTds = kPoolControlTds + kMaxControlTds * 16;
constexpr uint32_t kPoolAsyncTds = kPoolBulkTds + kMaxBulkTds * 16;
static_assert(kPoolAsyncTds + kAsyncSlots * 16 <= 4096,
              "UHCI DMA pool must fit one frame");

// Buffer frame layout.
constexpr uint32_t kBufferSetup = 0x000;
constexpr uint32_t kBufferData = 0x010;
constexpr uint32_t kBufferReports = kBufferData + kUsbMaxControlData;
static_assert(kBufferReports + kAsyncSlots * kReportBufferSize <= 4096,
              "UHCI report buffers must fit one frame");

struct Instance {
    bool present = false;
    bool running = false;
    uint16_t io_base = 0;
    uintptr_t frame_list = 0;
    uintptr_t pool = 0;
    uintptr_t buffers = 0;
    uintptr_t bulk_bounce = 0;
    int32_t controller_index = -1;
    bool async_in_schedule[kAsyncSlots] = {};
    int32_t async_owner[kAsyncSlots] = {}; // device index or -1
};

Instance g_instances[kMaxInstances] {};

void barrier() {
    asm volatile("" ::: "memory");
}

uint16_t readReg16(const Instance& instance, uint16_t offset) {
    return in16(static_cast<uint16_t>(instance.io_base + offset));
}

void writeReg16(const Instance& instance, uint16_t offset, uint16_t value) {
    out16(static_cast<uint16_t>(instance.io_base + offset), value);
}

uint16_t readPort(const Instance& instance, uint32_t port) {
    return readReg16(instance, static_cast<uint16_t>(kRegPortscBase + port * 2));
}

// Writes PORTSC without accidentally clearing the change bits.
void writePort(const Instance& instance, uint32_t port, uint16_t value) {
    value = static_cast<uint16_t>(value & ~(kPortConnectChange | kPortEnableChange));
    writeReg16(instance, static_cast<uint16_t>(kRegPortscBase + port * 2), value);
}

void clearPortChanges(const Instance& instance, uint32_t port) {
    const uint16_t status = readPort(instance, port);
    writeReg16(instance, static_cast<uint16_t>(kRegPortscBase + port * 2),
               static_cast<uint16_t>(status | kPortConnectChange | kPortEnableChange));
}

volatile uint32_t* controlQh(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolControlQh);
}

volatile uint32_t* bulkQh(const Instance& instance) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolBulkQh);
}

volatile uint32_t* asyncQh(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolAsyncQh +
                                                slot * 16);
}

volatile uint32_t* controlTd(const Instance& instance, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolControlTds +
                                                index * 16);
}

volatile uint32_t* bulkTd(const Instance& instance, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolBulkTds +
                                                index * 16);
}

volatile uint32_t* asyncTd(const Instance& instance, uint32_t slot) {
    return reinterpret_cast<volatile uint32_t*>(instance.pool + kPoolAsyncTds +
                                                slot * 16);
}

uint32_t physicalOf(const volatile uint32_t* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

void buildTd(volatile uint32_t* td, uint32_t link, uint8_t address,
             uint8_t endpoint, bool low_speed, uint32_t pid, bool toggle,
             uint32_t length, uintptr_t buffer, bool short_packet_detect) {
    // MaxLen is length-1; 0x7FF encodes a zero-length packet.
    const uint32_t max_length = length == 0 ? 0x7FFu : length - 1;
    td[0] = link;
    td[3] = static_cast<uint32_t>(buffer);
    td[2] = pid | (static_cast<uint32_t>(address & 0x7Fu) << 8) |
            (static_cast<uint32_t>(endpoint & 0xFu) << 15) |
            (toggle ? (1u << 19) : 0u) | (max_length << 21);
    barrier();
    td[1] = kTdActive | (low_speed ? kTdLowSpeed : 0u) |
            (short_packet_detect ? kTdShortPacketDetect : 0u) |
            (3u << kTdErrorCountShift) | kTdActualLengthMask;
}

// Rebuilds control QH -> bulk QH -> async QHs -> terminate.
void rebuildSchedule(Instance& instance) {
    controlQh(instance)[0] = physicalOf(bulkQh(instance)) | kLinkQueueHead;
    volatile uint32_t* previous = bulkQh(instance);
    for (uint32_t slot = 0; slot < kAsyncSlots; ++slot) {
        if (!instance.async_in_schedule[slot]) {
            continue;
        }
        previous[0] = physicalOf(asyncQh(instance, slot)) | kLinkQueueHead;
        previous = asyncQh(instance, slot);
    }
    previous[0] = kLinkTerminate;
    barrier();
}

uint32_t tdActualLength(uint32_t status) {
    const uint32_t actual = status & kTdActualLengthMask;
    return actual == kTdActualLengthMask ? 0 : actual + 1;
}

// One synchronous control transfer on endpoint 0. Requests must ask for
// exactly the number of bytes the device will return: without the
// short-packet-detect bit a short data stage would leave IN TDs queued
// against a device that already expects the status stage. Callers read
// variable-length descriptors in two steps (header, then exact body).
bool controlTransfer(UsbController& controller, UsbDevice& device,
                     const uint8_t setup[8], uint8_t* data, uint32_t length,
                     uint32_t* actual_length) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const bool low_speed = device.speed == UsbSpeed::Low;
    const uint8_t max_packet = device.ep0_max_packet;
    if (length > kUsbMaxControlData || max_packet == 0) {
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
    buildTd(controlTd(instance, td_count), 0, device.address, 0, low_speed,
            kPidSetup, false, 8, reinterpret_cast<uintptr_t>(setup_buffer),
            false);
    ++td_count;
    bool toggle = true;
    uint32_t offset = 0;
    while (offset < length) {
        uint32_t chunk = length - offset;
        if (chunk > max_packet) {
            chunk = max_packet;
        }
        buildTd(controlTd(instance, td_count), 0, device.address, 0, low_speed,
                data_in ? kPidIn : kPidOut, toggle, chunk,
                reinterpret_cast<uintptr_t>(data_buffer + offset), false);
        ++td_count;
        toggle = !toggle;
        offset += chunk;
    }
    // Status stage runs opposite to the data stage (IN when there is no
    // data stage or the data stage was OUT), always with DATA1 toggle.
    buildTd(controlTd(instance, td_count), 0, device.address, 0, low_speed,
            data_in && length > 0 ? kPidOut : kPidIn, true, 0, 0, false);
    ++td_count;

    for (uint32_t i = 0; i < td_count; ++i) {
        controlTd(instance, i)[0] =
            i + 1 < td_count
                ? physicalOf(controlTd(instance, i + 1)) | kLinkDepthFirst
                : kLinkTerminate;
    }
    barrier();
    controlQh(instance)[1] = physicalOf(controlTd(instance, 0));

    bool completed = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((controlTd(instance, td_count - 1)[1] & kTdActive) == 0) {
            completed = true;
            break;
        }
        ioWait();
    }

    // Detach before touching the TDs again, and give the controller a
    // frame to drop any reference it still holds after a timeout.
    controlQh(instance)[1] = kLinkTerminate;
    barrier();
    if (!completed) {
        usbDelayMs(2);
        usbLog("uhci: control transfer timed out\n");
        return false;
    }

    uint32_t transferred = 0;
    for (uint32_t i = 0; i < td_count; ++i) {
        const uint32_t status = controlTd(instance, i)[1];
        if ((status & kTdActive) != 0 || (status & kTdErrorMask) != 0) {
            usbLog("uhci: control transfer failed status=");
            usbLogHex(status, 8);
            usbLog("\n");
            return false;
        }
        if (i > 0 && i + 1 < td_count) {
            transferred += tdActualLength(status);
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

// Synchronous bulk transfer through the bulk QH, chunked through a
// 4 KiB bounce buffer. IN transfers use short-packet-detect so a short
// final packet (CDC-ACM input, BOT residue) ends the transfer; the
// endpoint toggle advances once per packet actually transferred, and a
// timed-out (NAK-only) transfer leaves it untouched.
bool bulkTransfer(UsbController& controller, UsbDevice& device,
                  UsbEndpoint& endpoint, uint8_t* data, uint32_t length,
                  uint32_t* actual_length, uint32_t timeout_ms) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const bool in = (endpoint.address & 0x80u) != 0;
    const bool low_speed = device.speed == UsbSpeed::Low;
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
        uint32_t td_count = 0;
        uint32_t offset = 0;
        bool toggle = endpoint.toggle;
        if (chunk == 0) {
            buildTd(bulkTd(instance, 0), kLinkTerminate, device.address,
                    static_cast<uint8_t>(endpoint.address & 0x0Fu), low_speed,
                    in ? kPidIn : kPidOut, toggle, 0,
                    reinterpret_cast<uintptr_t>(bounce), in);
            td_count = 1;
        }
        while (offset < chunk) {
            uint32_t packet = chunk - offset;
            if (packet > endpoint.max_packet) {
                packet = endpoint.max_packet;
            }
            buildTd(bulkTd(instance, td_count), 0, device.address,
                    static_cast<uint8_t>(endpoint.address & 0x0Fu), low_speed,
                    in ? kPidIn : kPidOut, toggle, packet,
                    reinterpret_cast<uintptr_t>(bounce + offset), in);
            ++td_count;
            toggle = !toggle;
            offset += packet;
        }
        for (uint32_t i = 0; i < td_count; ++i) {
            bulkTd(instance, i)[0] =
                i + 1 < td_count
                    ? physicalOf(bulkTd(instance, i + 1)) | kLinkDepthFirst
                    : kLinkTerminate;
        }
        barrier();
        bulkQh(instance)[1] = physicalOf(bulkTd(instance, 0));

        const uint32_t spin_limit =
            timeout_ms != 0 ? timeout_ms * 1000 : 5000000;
        bool finished = false;
        for (uint32_t spin = 0; spin < spin_limit; ++spin) {
            bool done = true;
            for (uint32_t i = 0; i < td_count; ++i) {
                const uint32_t status = bulkTd(instance, i)[1];
                if ((status & kTdActive) != 0) {
                    done = false;
                    break;
                }
                if ((status & kTdErrorMask) != 0) {
                    done = true; // error stops the queue
                    break;
                }
                if (in && tdActualLength(status) < endpoint.max_packet &&
                    i + 1 < td_count) {
                    done = true; // short packet ends the transfer
                    break;
                }
            }
            if (done) {
                // All TDs inactive, or an error/short packet stopped
                // the queue before the last TD.
                finished = true;
                break;
            }
            ioWait();
        }
        bulkQh(instance)[1] = kLinkTerminate;
        barrier();

        uint32_t packets = 0;
        uint32_t transferred = 0;
        bool error = false;
        bool short_packet = false;
        for (uint32_t i = 0; i < td_count; ++i) {
            const uint32_t status = bulkTd(instance, i)[1];
            if ((status & kTdActive) != 0) {
                break;
            }
            if ((status & kTdErrorMask) != 0) {
                error = true;
                break;
            }
            ++packets;
            const uint32_t actual = tdActualLength(status);
            transferred += actual;
            if (in && actual < endpoint.max_packet) {
                short_packet = true;
                break;
            }
        }
        if (packets % 2 != 0) {
            endpoint.toggle = !endpoint.toggle;
        }
        if (in && transferred > 0) {
            memcpy(data + total, bounce, transferred);
        }
        total += transferred;
        if (!finished) {
            usbDelayMs(2); // let the controller drop the detached queue
            if (actual_length != nullptr) {
                *actual_length = total;
            }
            return false;
        }
        if (error) {
            if (actual_length != nullptr) {
                *actual_length = total;
            }
            return false;
        }
        if (short_packet || chunk == 0) {
            break;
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
    usbLog("uhci: no free interrupt slot\n");
    return -1;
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
    buildTd(asyncTd(instance, slot), kLinkTerminate, device.address,
            static_cast<uint8_t>(device.interrupt_ep.address & 0x0Fu),
            device.speed == UsbSpeed::Low, kPidIn,
            device.interrupt_ep.toggle, length,
            instance.buffers + kBufferReports + slot * kReportBufferSize,
            false);
    barrier();
    asyncQh(instance, slot)[1] = physicalOf(asyncTd(instance, slot));
    instance.async_in_schedule[slot] = true;
    rebuildSchedule(instance);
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
    const uint32_t status = asyncTd(instance, slot)[1];
    if ((status & kTdActive) != 0) {
        return 0; // still waiting for the device (NAK retries in HW)
    }
    asyncQh(instance, slot)[1] = kLinkTerminate;
    instance.async_in_schedule[slot] = false;
    rebuildSchedule(instance);
    if ((status & kTdErrorMask) != 0) {
        usbLog("uhci: interrupt transfer error status=");
        usbLogHex(status, 8);
        usbLog("\n");
        return -1;
    }
    uint32_t actual = tdActualLength(status);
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
    if (!instance.async_in_schedule[slot]) {
        return;
    }
    asyncQh(instance, slot)[1] = kLinkTerminate;
    instance.async_in_schedule[slot] = false;
    rebuildSchedule(instance);
    usbDelayMs(2); // let the controller drop the unlinked QH/TD
}

// Resets a root port. On success the port is enabled and speed is set.
bool resetRootPort(Instance& instance, uint32_t port, UsbSpeed& speed) {
    uint16_t status = readPort(instance, port);
    if ((status & kPortConnectStatus) == 0) {
        return false;
    }
    // Port reset: hold PR for at least 10 ms (50 ms here), then enable.
    writePort(instance, port,
              static_cast<uint16_t>((status & ~kPortEnable) | kPortReset));
    usbDelayMs(50);
    status = readPort(instance, port);
    writePort(instance, port, static_cast<uint16_t>(status & ~kPortReset));
    usbDelayMs(10);
    status = readPort(instance, port);
    if ((status & kPortConnectStatus) == 0) {
        usbLog("uhci: device vanished during port reset\n");
        clearPortChanges(instance, port);
        return false;
    }
    writePort(instance, port, static_cast<uint16_t>(status | kPortEnable));
    usbDelayMs(1);
    status = readPort(instance, port);
    clearPortChanges(instance, port);
    if ((status & kPortConnectStatus) == 0 || (status & kPortEnable) == 0) {
        usbLog("uhci: port did not enable after reset\n");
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
    const int32_t child = usbEnumerate(instance.controller_index, -1,
                                       static_cast<uint8_t>(port), speed);
    controller.root_child[port] = child;
}

void pollRoot(UsbController& controller) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    const uint16_t status = readReg16(instance, kRegSts);
    if (status != 0) {
        writeReg16(instance, kRegSts, static_cast<uint16_t>(status & kStsAll));
        if ((status & (kStsHostSystemError | kStsHostControllerProcessError)) != 0) {
            usbLog("uhci: host error status=");
            usbLogHex(status, 4);
            usbLog("\n");
        }
        if ((status & kStsHalted) != 0) {
            usbLog("uhci: controller halted, restarting\n");
            writeReg16(instance, kRegCmd,
                       kCmdRun | kCmdConfigureFlag | kCmdMaxPacket);
        }
    }

    for (uint32_t port = 0; port < kPortCount; ++port) {
        const uint16_t port_status = readPort(instance, port);
        const bool connected = (port_status & kPortConnectStatus) != 0;
        const int32_t child = controller.root_child[port];
        if (child >= 0 && !connected) {
            usbDisconnectDevice(child); // clears root_child
            clearPortChanges(instance, port);
            continue;
        }
        if (child < 0 && connected &&
            (port_status & kPortConnectChange) != 0) {
            enumerateRootPort(controller, instance, port); // blocks
            continue;
        }
        if ((port_status & (kPortConnectChange | kPortEnableChange)) != 0) {
            clearPortChanges(instance, port);
        }
    }
}

const UsbHostOps kUhciOps = {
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
        device.prog_if != 0x00) {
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
    const uint32_t bar4 = pciReadBar(pci, 4);
    if ((bar4 & 0x1u) == 0 || (bar4 & ~0x3u) == 0) {
        usbLog("uhci: BAR4 is not a valid I/O BAR\n");
        return false;
    }
    instance.io_base = static_cast<uint16_t>(bar4 & ~0x3u);
    instance.frame_list = allocateFrames(1);
    instance.pool = allocateFrames(1);
    instance.buffers = allocateFrames(1);
    instance.bulk_bounce = allocateFrames(1);
    if (instance.frame_list == 0 || instance.pool == 0 ||
        instance.buffers == 0 || instance.bulk_bounce == 0) {
        usbLog("uhci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(instance.frame_list), 0, 4096);
    memset(reinterpret_cast<void*>(instance.pool), 0, 4096);
    memset(reinterpret_cast<void*>(instance.buffers), 0, 4096);
    memset(reinterpret_cast<void*>(instance.bulk_bounce), 0, 4096);

    // I/O space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(pci.bus, pci.slot, pci.function, 0x04);
    command |= (1u << 0) | (1u << 2) | (1u << 10);
    pciWriteConfig32(pci.bus, pci.slot, pci.function, 0x04, command);

    // Global reset, then host-controller reset (self-clearing).
    writeReg16(instance, kRegCmd, kCmdGlobalReset);
    usbDelayMs(10);
    writeReg16(instance, kRegCmd, 0);
    usbDelayMs(10);
    writeReg16(instance, kRegCmd, kCmdHostReset);
    bool reset_done = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg16(instance, kRegCmd) & kCmdHostReset) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        usbLog("uhci: host controller reset did not complete\n");
        return false;
    }

    controlQh(instance)[1] = kLinkTerminate;
    bulkQh(instance)[1] = kLinkTerminate;
    for (uint32_t slot = 0; slot < kAsyncSlots; ++slot) {
        asyncQh(instance, slot)[1] = kLinkTerminate;
        instance.async_owner[slot] = -1;
    }
    rebuildSchedule(instance);
    auto* frame_list = reinterpret_cast<volatile uint32_t*>(instance.frame_list);
    for (uint32_t i = 0; i < 1024; ++i) {
        frame_list[i] = physicalOf(controlQh(instance)) | kLinkQueueHead;
    }
    barrier();

    writeReg16(instance, kRegIntr, 0);
    writeReg16(instance, kRegFrnum, 0);
    out32(static_cast<uint16_t>(instance.io_base + kRegFlbaseadd),
          static_cast<uint32_t>(instance.frame_list));
    out8(static_cast<uint16_t>(instance.io_base + kRegSofmod), 0x40);
    writeReg16(instance, kRegSts, kStsAll);
    writeReg16(instance, kRegCmd, kCmdRun | kCmdConfigureFlag | kCmdMaxPacket);

    // Confirm the frame counter actually advances before trusting the
    // schedule; a controller that never runs would otherwise look like
    // "no devices attached".
    const uint16_t first_frame = readReg16(instance, kRegFrnum);
    bool advancing = false;
    for (uint32_t spin = 0; spin < 200000; ++spin) {
        if (readReg16(instance, kRegFrnum) != first_frame) {
            advancing = true;
            break;
        }
        ioWait();
    }
    if (!advancing) {
        usbLog("uhci: frame counter is not advancing\n");
        return false;
    }
    instance.running = true;
    usbLog("uhci: controller running at I/O ");
    usbLogHex(instance.io_base, 4);
    usbLog("\n");
    return true;
}

} // namespace

uint32_t usbInitUhci() {
    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (scan.extra > 0) {
        usbLog("uhci: additional UHCI controllers detected (not driven)\n");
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
            UsbControllerKind::Uhci, "uhci", &kUhciOps, &instance,
            static_cast<uint8_t>(kPortCount));
        if (index < 0) {
            continue;
        }
        instance.controller_index = index;
        UsbController* controller = usbControllerAt(index);
        controller->running = true;
        ++running;
        usbDelayMs(100); // let attached devices settle after reset
        for (uint32_t port = 0; port < kPortCount; ++port) {
            if ((readPort(instance, port) & kPortConnectStatus) != 0) {
                enumerateRootPort(*controller, instance, port);
            }
        }
    }
    return running;
}

} // namespace sagami::kernel
