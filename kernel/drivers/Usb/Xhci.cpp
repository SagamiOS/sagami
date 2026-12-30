#include "UsbInternal.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"

// xHCI host controller driver (xHCI spec 1.2, USB 3.x).
//
// Devices are driven by polling: command and event rings, one
// transfer ring per claimed endpoint, Address Device / Configure
// Endpoint / Evaluate Context for enumeration, and transfer events
// collected by an event pump (no interrupts). Route strings and TT
// information are filled in for devices behind hubs, so mixed-speed
// topologies work through the controller's own scheduling. DMA
// structures live in identity-mapped frames below 4 GiB.

namespace sagami::kernel {
namespace {

// Capability registers.
constexpr uint32_t kCapLength = 0x00;
constexpr uint32_t kCapHcsParams1 = 0x04;
constexpr uint32_t kCapHcsParams2 = 0x08;
constexpr uint32_t kCapHccParams1 = 0x10;
constexpr uint32_t kCapDbOff = 0x14;
constexpr uint32_t kCapRtsOff = 0x18;
// Operational registers.
constexpr uint32_t kOpUsbCmd = 0x00;
constexpr uint32_t kOpUsbSts = 0x04;
constexpr uint32_t kOpPageSize = 0x08;
constexpr uint32_t kOpDnCtrl = 0x14;
constexpr uint32_t kOpCrcr = 0x18;
constexpr uint32_t kOpDcbaap = 0x30;
constexpr uint32_t kOpConfig = 0x38;
constexpr uint32_t kOpPortScBase = 0x400;

// USBCMD / USBSTS bits.
constexpr uint32_t kCmdRun = 1u << 0;
constexpr uint32_t kCmdReset = 1u << 1;
constexpr uint32_t kStsHalted = 1u << 0;
constexpr uint32_t kStsEventInterrupt = 1u << 3;
constexpr uint32_t kStsPortChange = 1u << 4;
constexpr uint32_t kStsControllerNotReady = 1u << 11;
// PORTSC bits. Change bits are write-1-to-clear; PED is write-1-to-
// disable and must be written as 0 unless disabling the port.
constexpr uint32_t kPortConnect = 1u << 0;
constexpr uint32_t kPortEnable = 1u << 1;
constexpr uint32_t kPortReset = 1u << 4;
constexpr uint32_t kPortPower = 1u << 9;
constexpr uint32_t kPortSpeedShift = 10;
constexpr uint32_t kPortConnectChange = 1u << 17;
constexpr uint32_t kPortEnableChange = 1u << 18;
constexpr uint32_t kPortWarmResetChange = 1u << 19;
constexpr uint32_t kPortOverCurrentChange = 1u << 20;
constexpr uint32_t kPortResetChange = 1u << 21;
constexpr uint32_t kPortLinkChange = 1u << 22;
constexpr uint32_t kPortConfigErrorChange = 1u << 23;
constexpr uint32_t kPortChangeMask =
    kPortConnectChange | kPortEnableChange | kPortWarmResetChange |
    kPortOverCurrentChange | kPortResetChange | kPortLinkChange |
    kPortConfigErrorChange;

// TRB types.
constexpr uint32_t kTrbNormal = 1;
constexpr uint32_t kTrbSetup = 2;
constexpr uint32_t kTrbData = 3;
constexpr uint32_t kTrbStatus = 4;
constexpr uint32_t kTrbLink = 6;
constexpr uint32_t kTrbEnableSlot = 9;
constexpr uint32_t kTrbDisableSlot = 10;
constexpr uint32_t kTrbAddressDevice = 11;
constexpr uint32_t kTrbConfigureEndpoint = 12;
constexpr uint32_t kTrbEvaluateContext = 13;
constexpr uint32_t kTrbResetEndpoint = 14;
constexpr uint32_t kTrbStopEndpoint = 15;
constexpr uint32_t kTrbSetTrDequeue = 16;
constexpr uint32_t kTrbTransferEvent = 32;
constexpr uint32_t kTrbCommandCompletion = 33;
constexpr uint32_t kTrbPortStatusChange = 34;
// Completion codes.
constexpr uint32_t kCcSuccess = 1;
constexpr uint32_t kCcShortPacket = 13;

constexpr uint32_t kMaxInstances = 2;
constexpr uint32_t kRingTrbs = 64;
constexpr uint32_t kBulkChunk = 4096;
constexpr uint32_t kReportBufferSize = 64;

struct Ring {
    uintptr_t frame = 0;
    uint32_t enqueue = 0;
    bool cycle = true;
};

struct DeviceState {
    bool in_use = false;
    uint8_t slot = 0;
    uintptr_t input_context = 0;
    uintptr_t device_context = 0;
    Ring ep0_ring {};
    Ring bulk_in_ring {};
    Ring bulk_out_ring {};
    Ring interrupt_ring {};
    bool ep_done[32] = {};
    uint8_t ep_code[32] = {};
    uint32_t ep_residual[32] = {};
    bool async_pending = false;
};

struct Instance {
    bool present = false;
    bool running = false;
    uintptr_t mmio = 0;
    uintptr_t op_base = 0;
    uintptr_t runtime_base = 0;
    uintptr_t doorbell_base = 0;
    uint32_t root_ports = 0;
    uint32_t max_slots = 0;
    uint32_t context_size = 32; // bytes per context (CSZ)
    uintptr_t dcbaa = 0;
    uintptr_t command_ring_frame = 0;
    uint32_t command_enqueue = 0;
    bool command_cycle = true;
    uintptr_t event_ring_frame = 0;
    uintptr_t erst_frame = 0;
    uint32_t event_dequeue = 0;
    bool event_cycle = true;
    uintptr_t buffers = 0;
    uintptr_t bulk_bounce = 0;
    int32_t controller_index = -1;
    // Last command completion recorded by the event pump.
    bool command_done = false;
    uint32_t command_trb = 0;
    uint8_t command_code = 0;
    uint8_t command_slot = 0;
    DeviceState devices[kUsbMaxDevices] {};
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

void writeRuntime(const Instance& instance, uint32_t offset, uint32_t value) {
    *reinterpret_cast<volatile uint32_t*>(instance.runtime_base + offset) =
        value;
}

uint32_t readPort(const Instance& instance, uint32_t port) {
    return readOp(instance, kOpPortScBase + port * 0x10);
}

// Writes PORTSC without disabling the port or changing the link state;
// change bits are cleared only when listed in clear_changes.
void writePort(const Instance& instance, uint32_t port, uint32_t value,
               uint32_t clear_changes) {
    value &= ~(kPortEnable | kPortChangeMask | (0xFu << 5) | (1u << 16));
    value |= clear_changes & kPortChangeMask;
    writeOp(instance, kOpPortScBase + port * 0x10, value);
}

void ringDoorbell(const Instance& instance, uint32_t slot, uint32_t target) {
    *reinterpret_cast<volatile uint32_t*>(instance.doorbell_base + slot * 4) =
        target;
}

volatile uint32_t* trbAt(uintptr_t frame, uint32_t index) {
    return reinterpret_cast<volatile uint32_t*>(frame + index * 16);
}

// Enqueues one TRB, inserting the link TRB at the ring end. Returns
// the physical address of the TRB written.
uint32_t enqueueTrb(Ring& ring, uint32_t param_lo, uint32_t param_hi,
                    uint32_t status, uint32_t control) {
    if (ring.enqueue == kRingTrbs - 1) {
        volatile uint32_t* link = trbAt(ring.frame, ring.enqueue);
        link[0] = static_cast<uint32_t>(ring.frame);
        link[1] = 0;
        link[2] = 0;
        barrier();
        link[3] = (kTrbLink << 10) | (1u << 1) | // toggle cycle
                  (ring.cycle ? 1u : 0u);
        ring.enqueue = 0;
        ring.cycle = !ring.cycle;
    }
    volatile uint32_t* trb = trbAt(ring.frame, ring.enqueue);
    trb[0] = param_lo;
    trb[1] = param_hi;
    trb[2] = status;
    barrier();
    trb[3] = control | (ring.cycle ? 1u : 0u);
    barrier();
    const uint32_t address =
        static_cast<uint32_t>(ring.frame + ring.enqueue * 16);
    ++ring.enqueue;
    return address;
}

DeviceState* stateForSlot(Instance& instance, uint32_t slot) {
    for (DeviceState& state : instance.devices) {
        if (state.in_use && state.slot == slot) {
            return &state;
        }
    }
    return nullptr;
}

// Consumes every pending event, recording command and transfer
// completions for the wait loops.
void pumpEvents(Instance& instance) {
    for (;;) {
        volatile uint32_t* event =
            trbAt(instance.event_ring_frame, instance.event_dequeue);
        const uint32_t control = event[3];
        if ((control & 1u) != (instance.event_cycle ? 1u : 0u)) {
            break;
        }
        const uint32_t param_lo = event[0];
        const uint32_t status = event[2];
        const uint32_t type = (control >> 10) & 0x3Fu;
        const uint32_t slot = (control >> 24) & 0xFFu;
        const uint32_t endpoint = (control >> 16) & 0x1Fu;
        const uint8_t code = static_cast<uint8_t>(status >> 24);
        const uint32_t residual = status & 0xFFFFFFu;

        ++instance.event_dequeue;
        if (instance.event_dequeue == kRingTrbs) {
            instance.event_dequeue = 0;
            instance.event_cycle = !instance.event_cycle;
        }
        // Advance the event ring dequeue pointer (EHB set to clear
        // the event-handler-busy state).
        const uintptr_t erdp = instance.event_ring_frame +
                               instance.event_dequeue * 16;
        writeRuntime(instance, 0x20 + 0x18,
                     static_cast<uint32_t>(erdp) | (1u << 3));
        writeRuntime(instance, 0x20 + 0x1C, 0);

        if (type == kTrbCommandCompletion) {
            instance.command_done = true;
            instance.command_trb = param_lo;
            instance.command_code = code;
            instance.command_slot = static_cast<uint8_t>(slot);
        } else if (type == kTrbTransferEvent) {
            DeviceState* state = stateForSlot(instance, slot);
            if (state != nullptr && endpoint < 32) {
                state->ep_done[endpoint] = true;
                state->ep_code[endpoint] = code;
                state->ep_residual[endpoint] = residual;
            }
        } else if (type == kTrbPortStatusChange) {
            // Root-port polling observes the change directly.
        }
    }
    const uint32_t status = readOp(instance, kOpUsbSts);
    if ((status & (kStsEventInterrupt | kStsPortChange)) != 0) {
        writeOp(instance, kOpUsbSts,
                status & (kStsEventInterrupt | kStsPortChange));
    }
}

// Submits a command TRB and waits for its completion. Returns the
// completion code, or 0 on timeout.
uint8_t submitCommand(Instance& instance, uint32_t param_lo, uint32_t status,
                      uint32_t control, uint8_t* slot_out) {
    Ring ring {instance.command_ring_frame, instance.command_enqueue,
               instance.command_cycle};
    const uint32_t trb_address = enqueueTrb(ring, param_lo, 0, status, control);
    instance.command_enqueue = ring.enqueue;
    instance.command_cycle = ring.cycle;
    instance.command_done = false;
    barrier();
    ringDoorbell(instance, 0, 0);
    for (uint32_t spin = 0; spin < 2000000; ++spin) {
        pumpEvents(instance);
        if (instance.command_done &&
            instance.command_trb == trb_address) {
            if (slot_out != nullptr) {
                *slot_out = instance.command_slot;
            }
            return instance.command_code;
        }
        ioWait();
    }
    usbLog("xhci: command timed out type=");
    usbLogDec((control >> 10) & 0x3Fu);
    usbLog(" usbsts=");
    usbLogHex(readOp(instance, kOpUsbSts), 8);
    usbLog(" usbcmd=");
    usbLogHex(readOp(instance, kOpUsbCmd), 8);
    usbLog(" crcr=");
    usbLogHex(readOp(instance, kOpCrcr), 8);
    usbLog(" dcbaap=");
    usbLogHex(readOp(instance, kOpDcbaap), 8);
    usbLog(" event0=");
    usbLogHex(trbAt(instance.event_ring_frame, 0)[3], 8);
    usbLog(" cmd0=");
    usbLogHex(trbAt(instance.command_ring_frame, 0)[3], 8);
    usbLog("\n");
    return 0;
}

uint32_t endpointId(const UsbEndpoint& endpoint) {
    const uint32_t number = endpoint.address & 0x0Fu;
    return number * 2 + ((endpoint.address & 0x80u) != 0 ? 1 : 0);
}

// Waits for a transfer event on one endpoint. Returns the completion
// code (0 on timeout) and the residual byte count.
uint8_t waitTransfer(Instance& instance, DeviceState& state,
                     uint32_t endpoint_id, uint32_t timeout_ms,
                     uint32_t& residual) {
    const uint32_t spin_limit = timeout_ms != 0 ? timeout_ms * 1000 : 5000000;
    for (uint32_t spin = 0; spin < spin_limit; ++spin) {
        pumpEvents(instance);
        if (state.ep_done[endpoint_id]) {
            state.ep_done[endpoint_id] = false;
            residual = state.ep_residual[endpoint_id];
            return state.ep_code[endpoint_id];
        }
        ioWait();
    }
    residual = 0;
    return 0;
}

// Stops an endpoint after a timeout and resets its dequeue pointer to
// the software enqueue position so the ring can be reused.
void recoverEndpoint(Instance& instance, DeviceState& state, Ring& ring,
                     uint32_t endpoint_id) {
    submitCommand(instance, 0, 0,
                  (kTrbStopEndpoint << 10) | (endpoint_id << 16) |
                      (static_cast<uint32_t>(state.slot) << 24),
                  nullptr);
    const uint32_t dequeue =
        static_cast<uint32_t>(ring.frame + ring.enqueue * 16) |
        (ring.cycle ? 1u : 0u);
    submitCommand(instance, dequeue, 0,
                  (kTrbSetTrDequeue << 10) | (endpoint_id << 16) |
                      (static_cast<uint32_t>(state.slot) << 24),
                  nullptr);
    state.ep_done[endpoint_id] = false;
}

uint32_t* contextAt(const Instance& instance, uintptr_t base,
                    uint32_t index) {
    return reinterpret_cast<uint32_t*>(base + index * instance.context_size);
}

uint32_t speedEncoding(UsbSpeed speed) {
    switch (speed) {
    case UsbSpeed::Full: return 1;
    case UsbSpeed::Low: return 2;
    case UsbSpeed::High: return 3;
    case UsbSpeed::Super: return 4;
    }
    return 1;
}

uint16_t ep0MaxPacket(UsbSpeed speed) {
    switch (speed) {
    case UsbSpeed::Low: return 8;
    case UsbSpeed::Full: return 8;
    case UsbSpeed::High: return 64;
    case UsbSpeed::Super: return 512;
    }
    return 8;
}

void fillSlotContext(Instance& instance, UsbDevice& device,
                     uint32_t* slot_context, uint32_t context_entries) {
    // Collect ports from the device up to the root: chain[0] is the
    // port on the nearest hub, the last entry is the root port. The
    // route string packs hub ports outermost-first in nibbles.
    uint8_t chain[7] = {};
    uint32_t chain_length = 0;
    chain[chain_length++] = device.port;
    for (int32_t parent = device.parent; parent >= 0 && chain_length < 7;) {
        const UsbDevice* ancestor = usbDeviceSlot(parent);
        if (ancestor == nullptr) {
            break;
        }
        chain[chain_length++] = ancestor->port;
        parent = ancestor->parent;
    }
    const uint32_t root_port = chain[chain_length - 1];
    const uint32_t hub_tiers = chain_length - 1;
    uint32_t route = 0;
    for (uint32_t i = 0; i < hub_tiers; ++i) {
        route |= static_cast<uint32_t>((chain[hub_tiers - 1 - i] + 1) & 0xFu)
                 << (i * 4);
    }
    slot_context[0] = route | (speedEncoding(device.speed) << 20) |
                      (context_entries << 27);
    slot_context[1] = (root_port + 1) << 16;
    slot_context[2] = 0;
    // TT info for full/low-speed devices behind a high-speed hub.
    if (device.parent >= 0 && device.speed != UsbSpeed::High &&
        device.speed != UsbSpeed::Super) {
        const UsbDevice* hub = usbDeviceSlot(device.parent);
        if (hub != nullptr && hub->speed == UsbSpeed::High) {
            DeviceState& hub_state = instance.devices[hub->index];
            if (hub_state.in_use) {
                slot_context[2] = hub_state.slot |
                                  ((static_cast<uint32_t>(device.port) + 1)
                                   << 8);
            }
        }
    }
    slot_context[3] = 0;
}

void fillEndpointContext(uint32_t* ep_context, uint32_t ep_type,
                         uint16_t max_packet, uint8_t interval,
                         UsbSpeed speed, const Ring& ring) {
    uint32_t interval_value = 0;
    if (ep_type == 7 || ep_type == 3) { // interrupt
        if (speed == UsbSpeed::High || speed == UsbSpeed::Super) {
            interval_value = interval > 0 ? interval - 1 : 0;
        } else {
            // bInterval is in 1 ms frames; xHCI counts 125 us units.
            uint32_t ms = interval > 0 ? interval : 1;
            interval_value = 3;
            while (ms > 1 && interval_value < 10) {
                ms >>= 1;
                ++interval_value;
            }
        }
        if (interval_value > 15) {
            interval_value = 15;
        }
    }
    ep_context[0] = interval_value << 16;
    ep_context[1] = (3u << 1) | (ep_type << 3) | // CErr, EP type
                    (static_cast<uint32_t>(max_packet) << 16);
    ep_context[2] = static_cast<uint32_t>(ring.frame) | 1u; // DCS
    ep_context[3] = 0;
    ep_context[4] = max_packet; // average TRB length
    if (ep_type == 7 || ep_type == 3) {
        ep_context[4] |= static_cast<uint32_t>(max_packet) << 16; // max ESIT
    }
}

bool allocateRing(Ring& ring) {
    ring.frame = allocateFrames(1);
    if (ring.frame == 0) {
        return false;
    }
    memset(reinterpret_cast<void*>(ring.frame), 0, 4096);
    ring.enqueue = 0;
    ring.cycle = true;
    return true;
}

void freeRing(Ring& ring) {
    if (ring.frame != 0) {
        freeFrames(ring.frame, 1);
        ring.frame = 0;
    }
}

bool prepareDevice(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    state = {};
    uint8_t slot = 0;
    const uint8_t code = submitCommand(instance, 0, 0, kTrbEnableSlot << 10,
                                       &slot);
    if (code != kCcSuccess || slot == 0) {
        usbLog("xhci: Enable Slot failed code=");
        usbLogDec(code);
        usbLog("\n");
        return false;
    }
    state.in_use = true;
    state.slot = slot;
    state.input_context = allocateFrames(1);
    state.device_context = allocateFrames(1);
    if (state.input_context == 0 || state.device_context == 0 ||
        !allocateRing(state.ep0_ring)) {
        usbLog("xhci: context allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(state.input_context), 0, 4096);
    memset(reinterpret_cast<void*>(state.device_context), 0, 4096);

    uint32_t* input_control = contextAt(instance, state.input_context, 0);
    input_control[0] = 0;      // drop flags
    input_control[1] = 0x3;    // add slot + EP0
    fillSlotContext(instance, device,
                    contextAt(instance, state.input_context, 1), 1);
    fillEndpointContext(contextAt(instance, state.input_context, 2), 4,
                        ep0MaxPacket(device.speed), 0, device.speed,
                        state.ep0_ring);
    auto* dcbaa = reinterpret_cast<volatile uint64_t*>(instance.dcbaa);
    dcbaa[slot] = state.device_context;
    barrier();

    // Address with BSR set: the device stays at address 0 while the
    // core reads bMaxPacketSize0, then setAddress issues the real
    // Address Device.
    const uint8_t address_code = submitCommand(
        instance, static_cast<uint32_t>(state.input_context), 0,
        (kTrbAddressDevice << 10) | (1u << 9) |
            (static_cast<uint32_t>(slot) << 24),
        nullptr);
    if (address_code != kCcSuccess) {
        usbLog("xhci: Address Device (BSR) failed code=");
        usbLogDec(address_code);
        usbLog("\n");
        return false;
    }
    return true;
}

bool setAddress(UsbController& controller, UsbDevice& device,
                uint8_t /*requested*/) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    // Update EP0 max packet size if the descriptor disagreed with the
    // speed default (super-speed always uses 512 in the context).
    const uint16_t wanted = device.speed == UsbSpeed::Super
                                ? 512
                                : device.ep0_max_packet;
    if (wanted != ep0MaxPacket(device.speed)) {
        memset(reinterpret_cast<void*>(state.input_context), 0, 4096);
        uint32_t* input_control = contextAt(instance, state.input_context, 0);
        input_control[1] = 0x2; // add EP0 only
        fillEndpointContext(contextAt(instance, state.input_context, 2), 4,
                            wanted, 0, device.speed, state.ep0_ring);
        const uint8_t code = submitCommand(
            instance, static_cast<uint32_t>(state.input_context), 0,
            (kTrbEvaluateContext << 10) |
                (static_cast<uint32_t>(state.slot) << 24),
            nullptr);
        if (code != kCcSuccess) {
            usbLog("xhci: Evaluate Context failed code=");
            usbLogDec(code);
            usbLog("\n");
            return false;
        }
    }
    memset(reinterpret_cast<void*>(state.input_context), 0, 4096);
    uint32_t* input_control = contextAt(instance, state.input_context, 0);
    input_control[1] = 0x3;
    fillSlotContext(instance, device,
                    contextAt(instance, state.input_context, 1), 1);
    fillEndpointContext(contextAt(instance, state.input_context, 2), 4,
                        wanted, 0, device.speed, state.ep0_ring);
    const uint8_t code = submitCommand(
        instance, static_cast<uint32_t>(state.input_context), 0,
        (kTrbAddressDevice << 10) |
            (static_cast<uint32_t>(state.slot) << 24),
        nullptr);
    if (code != kCcSuccess) {
        usbLog("xhci: Address Device failed code=");
        usbLogDec(code);
        usbLog("\n");
        return false;
    }
    const uint32_t* slot_context =
        contextAt(instance, state.device_context, 0);
    device.address = static_cast<uint8_t>(slot_context[3] & 0xFFu);
    return device.address != 0;
}

bool configureEndpoints(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    // Endpoint contexts for the claimed endpoints. The core has
    // already selected the claim; bulk/interrupt endpoints are the
    // ones the class drivers recorded or will record from the same
    // interface descriptors, so scan the claim interface here.
    struct Pending {
        UsbEndpoint endpoint;
        uint32_t ep_type;
        Ring* ring;
    };
    Pending pending[3] = {};
    uint32_t pending_count = 0;
    if (device.claim_interface >= 0) {
        const UsbInterface& iface =
            device.interfaces[device.claim_interface];
        for (uint32_t i = 0; i < iface.endpoint_count && pending_count < 3;
             ++i) {
            const UsbEndpoint& endpoint = iface.endpoints[i];
            const bool in = (endpoint.address & 0x80u) != 0;
            if (endpoint.type == 2) {
                pending[pending_count++] = {
                    endpoint, in ? 6u : 2u,
                    in ? &state.bulk_in_ring : &state.bulk_out_ring};
            } else if (endpoint.type == 3 && in) {
                pending[pending_count++] = {endpoint, 7u,
                                            &state.interrupt_ring};
            }
        }
    }
    // CDC data endpoints live on a second interface.
    if (device.claim == UsbClaim::Serial) {
        for (uint32_t i = 0; i < device.interface_count; ++i) {
            if (static_cast<int32_t>(i) == device.claim_interface) {
                continue;
            }
            const UsbInterface& iface = device.interfaces[i];
            for (uint32_t e = 0; e < iface.endpoint_count &&
                                pending_count < 3;
                 ++e) {
                const UsbEndpoint& endpoint = iface.endpoints[e];
                if (endpoint.type != 2) {
                    continue;
                }
                const bool in = (endpoint.address & 0x80u) != 0;
                pending[pending_count++] = {
                    endpoint, in ? 6u : 2u,
                    in ? &state.bulk_in_ring : &state.bulk_out_ring};
            }
        }
    }
    if (pending_count == 0) {
        return true; // hub status endpoint is not used, nothing to add
    }

    memset(reinterpret_cast<void*>(state.input_context), 0, 4096);
    uint32_t* input_control = contextAt(instance, state.input_context, 0);
    uint32_t add_flags = 0x1; // slot context
    uint32_t max_ep_id = 1;
    for (uint32_t i = 0; i < pending_count; ++i) {
        const uint32_t ep_id = endpointId(pending[i].endpoint);
        if (!allocateRing(*pending[i].ring)) {
            usbLog("xhci: endpoint ring allocation failed\n");
            return false;
        }
        add_flags |= 1u << ep_id;
        if (ep_id > max_ep_id) {
            max_ep_id = ep_id;
        }
        fillEndpointContext(contextAt(instance, state.input_context,
                                      ep_id + 1),
                            pending[i].ep_type,
                            pending[i].endpoint.max_packet,
                            pending[i].endpoint.interval, device.speed,
                            *pending[i].ring);
    }
    input_control[1] = add_flags;
    fillSlotContext(instance, device,
                    contextAt(instance, state.input_context, 1), max_ep_id);
    const uint8_t code = submitCommand(
        instance, static_cast<uint32_t>(state.input_context), 0,
        (kTrbConfigureEndpoint << 10) |
            (static_cast<uint32_t>(state.slot) << 24),
        nullptr);
    if (code != kCcSuccess) {
        usbLog("xhci: Configure Endpoint failed code=");
        usbLogDec(code);
        usbLog("\n");
        return false;
    }
    return true;
}

bool controlTransfer(UsbController& controller, UsbDevice& device,
                     const uint8_t setup[8], uint8_t* data, uint32_t length,
                     uint32_t* actual_length) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use || length > kUsbMaxControlData) {
        return false;
    }
    const bool data_in = (setup[0] & 0x80u) != 0;
    uint8_t* data_buffer =
        reinterpret_cast<uint8_t*>(instance.buffers + 0x10);
    if (!data_in && data != nullptr && length > 0) {
        memcpy(data_buffer, data, length);
    }
    uint32_t setup_lo = 0;
    uint32_t setup_hi = 0;
    memcpy(&setup_lo, setup, 4);
    memcpy(&setup_hi, setup + 4, 4);
    const uint32_t transfer_type = length == 0 ? 0 : (data_in ? 3 : 2);
    enqueueTrb(state.ep0_ring, setup_lo, setup_hi, 8,
               (kTrbSetup << 10) | (1u << 6) | (transfer_type << 16));
    if (length > 0) {
        enqueueTrb(state.ep0_ring,
                   static_cast<uint32_t>(reinterpret_cast<uintptr_t>(
                       data_buffer)),
                   0, length,
                   (kTrbData << 10) | (data_in ? (1u << 16) : 0u));
    }
    enqueueTrb(state.ep0_ring, 0, 0, 0,
               (kTrbStatus << 10) | (1u << 5) |
                   (data_in && length > 0 ? 0u : (1u << 16)));
    state.ep_done[1] = false;
    barrier();
    ringDoorbell(instance, state.slot, 1);
    uint32_t residual = 0;
    const uint8_t code = waitTransfer(instance, state, 1, 1000, residual);
    if (code == 0) {
        usbLog("xhci: control transfer timed out\n");
        recoverEndpoint(instance, state, state.ep0_ring, 1);
        return false;
    }
    if (code != kCcSuccess && code != kCcShortPacket) {
        usbLog("xhci: control transfer failed code=");
        usbLogDec(code);
        usbLog("\n");
        if (code == 6) { // STALL: reset EP0 so later requests work
            submitCommand(instance, 0, 0,
                          (kTrbResetEndpoint << 10) | (1u << 16) |
                              (static_cast<uint32_t>(state.slot) << 24),
                          nullptr);
            const uint32_t dequeue =
                static_cast<uint32_t>(state.ep0_ring.frame +
                                      state.ep0_ring.enqueue * 16) |
                (state.ep0_ring.cycle ? 1u : 0u);
            submitCommand(instance, dequeue, 0,
                          (kTrbSetTrDequeue << 10) | (1u << 16) |
                              (static_cast<uint32_t>(state.slot) << 24),
                          nullptr);
        }
        return false;
    }
    const uint32_t transferred =
        length > residual ? length - residual : 0;
    if (data_in && data != nullptr && transferred > 0) {
        memcpy(data, data_buffer, transferred);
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
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use) {
        return false;
    }
    const bool in = (endpoint.address & 0x80u) != 0;
    Ring& ring = in ? state.bulk_in_ring : state.bulk_out_ring;
    if (ring.frame == 0) {
        usbLog("xhci: bulk endpoint was not configured\n");
        return false;
    }
    const uint32_t ep_id = endpointId(endpoint);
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
        enqueueTrb(ring, static_cast<uint32_t>(instance.bulk_bounce), 0,
                   chunk, (kTrbNormal << 10) | (1u << 5));
        state.ep_done[ep_id] = false;
        barrier();
        ringDoorbell(instance, state.slot, ep_id);
        uint32_t residual = 0;
        const uint8_t code =
            waitTransfer(instance, state, ep_id, timeout_ms, residual);
        const uint32_t transferred = chunk > residual ? chunk - residual : 0;
        if (in && transferred > 0) {
            memcpy(data + total, bounce, transferred);
        }
        total += transferred;
        if (code == 0) {
            recoverEndpoint(instance, state, ring, ep_id);
            if (actual_length != nullptr) {
                *actual_length = total;
            }
            return false;
        }
        if (code != kCcSuccess && code != kCcShortPacket) {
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

constexpr uint32_t kBufferReports = 0x210;

bool asyncInStart(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use || state.interrupt_ring.frame == 0) {
        usbLogDevice(device, "xHCI interrupt endpoint was not configured\n");
        return false;
    }
    uint32_t length = device.interrupt_ep.max_packet;
    if (length > kReportBufferSize) {
        length = kReportBufferSize;
    }
    const uintptr_t report = instance.buffers + kBufferReports +
                             static_cast<uint32_t>(device.index) *
                                 kReportBufferSize;
    enqueueTrb(state.interrupt_ring, static_cast<uint32_t>(report), 0,
               length, (kTrbNormal << 10) | (1u << 5));
    const uint32_t ep_id = endpointId(device.interrupt_ep);
    state.ep_done[ep_id] = false;
    state.async_pending = true;
    barrier();
    ringDoorbell(instance, state.slot, ep_id);
    return true;
}

int asyncInPoll(UsbController& controller, UsbDevice& device, uint8_t* buffer,
                uint32_t capacity, uint32_t* length) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use || !state.async_pending) {
        return -1;
    }
    pumpEvents(instance);
    const uint32_t ep_id = endpointId(device.interrupt_ep);
    if (!state.ep_done[ep_id]) {
        return 0;
    }
    state.ep_done[ep_id] = false;
    state.async_pending = false;
    const uint8_t code = state.ep_code[ep_id];
    if (code != kCcSuccess && code != kCcShortPacket) {
        usbLog("xhci: interrupt transfer error code=");
        usbLogDec(code);
        usbLog("\n");
        return -1;
    }
    uint32_t requested = device.interrupt_ep.max_packet;
    if (requested > kReportBufferSize) {
        requested = kReportBufferSize;
    }
    uint32_t actual =
        requested > state.ep_residual[ep_id]
            ? requested - state.ep_residual[ep_id]
            : 0;
    if (actual > capacity) {
        actual = capacity;
    }
    memcpy(buffer,
           reinterpret_cast<const uint8_t*>(
               instance.buffers + kBufferReports +
               static_cast<uint32_t>(device.index) * kReportBufferSize),
           actual);
    *length = actual;
    return 1;
}

void asyncInStop(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use || !state.async_pending) {
        return;
    }
    state.async_pending = false;
    recoverEndpoint(instance, state, state.interrupt_ring,
                    endpointId(device.interrupt_ep));
}

bool clearHalt(UsbController& controller, UsbDevice& device,
               UsbEndpoint& endpoint) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    const uint32_t ep_id = endpointId(endpoint);
    Ring* ring = &state.interrupt_ring;
    if (endpoint.type == 2) {
        ring = (endpoint.address & 0x80u) != 0 ? &state.bulk_in_ring
                                               : &state.bulk_out_ring;
    }
    // Reset the controller endpoint, point its dequeue at the software
    // enqueue position, then clear the device-side halt feature.
    submitCommand(instance, 0, 0,
                  (kTrbResetEndpoint << 10) | (ep_id << 16) |
                      (static_cast<uint32_t>(state.slot) << 24),
                  nullptr);
    if (ring->frame != 0) {
        const uint32_t dequeue =
            static_cast<uint32_t>(ring->frame + ring->enqueue * 16) |
            (ring->cycle ? 1u : 0u);
        submitCommand(instance, dequeue, 0,
                      (kTrbSetTrDequeue << 10) | (ep_id << 16) |
                          (static_cast<uint32_t>(state.slot) << 24),
                      nullptr);
    }
    const uint8_t setup[8] = {0x02, 1, 0, 0, endpoint.address, 0, 0, 0};
    const bool ok = controlTransfer(controller, device, setup, nullptr, 0,
                                    nullptr);
    endpoint.toggle = false;
    return ok;
}

void releaseDevice(UsbController& controller, UsbDevice& device) {
    auto& instance = *static_cast<Instance*>(controller.priv);
    DeviceState& state = instance.devices[device.index];
    if (!state.in_use) {
        return;
    }
    submitCommand(instance, 0, 0,
                  (kTrbDisableSlot << 10) |
                      (static_cast<uint32_t>(state.slot) << 24),
                  nullptr);
    auto* dcbaa = reinterpret_cast<volatile uint64_t*>(instance.dcbaa);
    dcbaa[state.slot] = 0;
    freeRing(state.ep0_ring);
    freeRing(state.bulk_in_ring);
    freeRing(state.bulk_out_ring);
    freeRing(state.interrupt_ring);
    if (state.input_context != 0) {
        freeFrames(state.input_context, 1);
    }
    if (state.device_context != 0) {
        freeFrames(state.device_context, 1);
    }
    state = {};
}

bool resetRootPort(Instance& instance, uint32_t port, UsbSpeed& speed) {
    uint32_t status = readPort(instance, port);
    if ((status & kPortConnect) == 0) {
        return false;
    }
    writePort(instance, port, status | kPortReset, kPortChangeMask);
    bool reset_done = false;
    for (uint32_t i = 0; i < 50; ++i) {
        usbDelayMs(10);
        status = readPort(instance, port);
        if ((status & kPortReset) == 0) {
            reset_done = true;
            break;
        }
    }
    writePort(instance, port, readPort(instance, port), kPortChangeMask);
    status = readPort(instance, port);
    if (!reset_done || (status & kPortConnect) == 0 ||
        (status & kPortEnable) == 0) {
        usbLog("xhci: root port did not enable after reset\n");
        return false;
    }
    switch ((status >> kPortSpeedShift) & 0xFu) {
    case 1: speed = UsbSpeed::Full; break;
    case 2: speed = UsbSpeed::Low; break;
    case 3: speed = UsbSpeed::High; break;
    case 4: speed = UsbSpeed::Super; break;
    default:
        usbLog("xhci: unknown port speed value, assuming full-speed\n");
        speed = UsbSpeed::Full;
        break;
    }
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
    pumpEvents(instance);
    for (uint32_t port = 0; port < instance.root_ports; ++port) {
        const uint32_t status = readPort(instance, port);
        const bool connected = (status & kPortConnect) != 0;
        const int32_t child = controller.root_child[port];
        if (child >= 0 && !connected) {
            usbDisconnectDevice(child);
            writePort(instance, port, readPort(instance, port),
                      kPortChangeMask);
            continue;
        }
        if (child < 0 && connected &&
            (status & kPortConnectChange) != 0) {
            enumerateRootPort(controller, instance, port); // blocks
            continue;
        }
        if ((status & kPortChangeMask) != 0) {
            writePort(instance, port, status, kPortChangeMask);
        }
    }
}

const UsbHostOps kXhciOps = {
    .control = controlTransfer,
    .bulk = bulkTransfer,
    .asyncInStart = asyncInStart,
    .asyncInPoll = asyncInPoll,
    .asyncInStop = asyncInStop,
    .pollRoot = pollRoot,
    .prepareDevice = prepareDevice,
    .setAddress = setAddress,
    .configureEndpoints = configureEndpoints,
    .clearHalt = clearHalt,
    .releaseDevice = releaseDevice,
};

struct ScanResult {
    PciDevice devices[kMaxInstances] {};
    uint32_t count = 0;
    uint32_t extra = 0;
};

void scanCallback(const PciDevice& device, void* context) {
    if (device.class_code != 0x0C || device.subclass != 0x03 ||
        device.prog_if != 0x30) {
        return;
    }
    auto* result = static_cast<ScanResult*>(context);
    if (result->count < kMaxInstances) {
        result->devices[result->count++] = device;
    } else {
        ++result->extra;
    }
}

// BIOS/OS handoff through the USB legacy support extended capability.
void legacyHandoff(Instance& instance, const PciDevice& pci) {
    (void)pci;
    uint32_t offset = ((readCap(instance, kCapHccParams1) >> 16) & 0xFFFFu) * 4;
    for (uint32_t i = 0; i < 32 && offset != 0; ++i) {
        const uint32_t cap = readCap(instance, offset);
        if ((cap & 0xFFu) == 1) { // USB legacy support
            if ((cap & (1u << 16)) != 0) { // BIOS owned
                *reinterpret_cast<volatile uint32_t*>(instance.mmio + offset) =
                    cap | (1u << 24); // OS owned
                bool handed_off = false;
                for (uint32_t spin = 0; spin < 1000000; ++spin) {
                    if ((readCap(instance, offset) & (1u << 16)) == 0) {
                        handed_off = true;
                        break;
                    }
                    ioWait();
                }
                usbLog(handed_off ? "xhci: BIOS handoff complete\n"
                                  : "xhci: BIOS handoff timed out, continuing\n");
            }
            // Disable legacy SMIs.
            *reinterpret_cast<volatile uint32_t*>(instance.mmio + offset + 4) =
                0;
            return;
        }
        const uint32_t next = (cap >> 8) & 0xFFu;
        if (next == 0) {
            break;
        }
        offset += next * 4;
    }
}

bool waitStatusClear(Instance& instance, uint32_t mask, uint32_t spins) {
    for (uint32_t spin = 0; spin < spins; ++spin) {
        if ((readOp(instance, kOpUsbSts) & mask) == 0) {
            return true;
        }
        ioWait();
    }
    return false;
}

bool initInstance(Instance& instance, const PciDevice& pci) {
    const uint32_t bar0 = pciReadBar(pci, 0);
    if ((bar0 & 0x1u) != 0 || (bar0 & ~0xFu) == 0) {
        usbLog("xhci: BAR0 is not a valid memory BAR\n");
        return false;
    }
    uintptr_t mmio = bar0 & ~0xFu;
    if (((bar0 >> 1) & 0x3u) == 0x2u) { // 64-bit BAR
        mmio |= static_cast<uintptr_t>(pciReadBar(pci, 1)) << 32;
    }
    instance.mmio = mmio;
    addDeviceIdentityMapping(mmio, 0x10000);

    // Memory space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(pci.bus, pci.slot, pci.function, 0x04);
    command |= (1u << 1) | (1u << 2) | (1u << 10);
    pciWriteConfig32(pci.bus, pci.slot, pci.function, 0x04, command);

    legacyHandoff(instance, pci);

    const uint32_t cap_length =
        *reinterpret_cast<volatile uint8_t*>(mmio + kCapLength);
    if (cap_length < 0x20) {
        usbLog("xhci: invalid CAPLENGTH\n");
        return false;
    }
    instance.op_base = mmio + cap_length;
    instance.runtime_base = mmio + (readCap(instance, kCapRtsOff) & ~0x1Fu);
    instance.doorbell_base = mmio + (readCap(instance, kCapDbOff) & ~0x3u);
    const uint32_t hcs_params1 = readCap(instance, kCapHcsParams1);
    instance.max_slots = hcs_params1 & 0xFFu;
    instance.root_ports = (hcs_params1 >> 24) & 0xFFu;
    const uint32_t hcc_params1 = readCap(instance, kCapHccParams1);
    instance.context_size = (hcc_params1 & (1u << 2)) != 0 ? 64 : 32;
    if (instance.max_slots == 0 || instance.root_ports == 0 ||
        instance.root_ports > 15) {
        usbLog("xhci: invalid slot/port counts\n");
        return false;
    }

    instance.dcbaa = allocateFrames(1);
    instance.command_ring_frame = allocateFrames(1);
    instance.event_ring_frame = allocateFrames(1);
    instance.erst_frame = allocateFrames(1);
    instance.buffers = allocateFrames(1);
    instance.bulk_bounce = allocateFrames(1);
    if (instance.dcbaa == 0 || instance.command_ring_frame == 0 ||
        instance.event_ring_frame == 0 || instance.erst_frame == 0 ||
        instance.buffers == 0 || instance.bulk_bounce == 0) {
        usbLog("xhci: DMA frame allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(instance.dcbaa), 0, 4096);
    memset(reinterpret_cast<void*>(instance.command_ring_frame), 0, 4096);
    memset(reinterpret_cast<void*>(instance.event_ring_frame), 0, 4096);
    memset(reinterpret_cast<void*>(instance.erst_frame), 0, 4096);
    memset(reinterpret_cast<void*>(instance.buffers), 0, 4096);
    memset(reinterpret_cast<void*>(instance.bulk_bounce), 0, 4096);

    // Scratchpad buffers, when the controller requires them.
    const uint32_t hcs_params2 = readCap(instance, kCapHcsParams2);
    const uint32_t scratchpads =
        (((hcs_params2 >> 27) & 0x1Fu) << 5) | ((hcs_params2 >> 21) & 0x1Fu);
    if (scratchpads > 0) {
        const uintptr_t array = allocateFrames(1);
        if (array == 0) {
            usbLog("xhci: scratchpad allocation failed\n");
            return false;
        }
        memset(reinterpret_cast<void*>(array), 0, 4096);
        auto* entries = reinterpret_cast<volatile uint64_t*>(array);
        for (uint32_t i = 0; i < scratchpads; ++i) {
            entries[i] = allocateFrames(1);
            if (entries[i] == 0) {
                usbLog("xhci: scratchpad allocation failed\n");
                return false;
            }
            memset(reinterpret_cast<void*>(static_cast<uintptr_t>(entries[i])),
                   0, 4096);
        }
        reinterpret_cast<volatile uint64_t*>(instance.dcbaa)[0] = array;
    }

    if (!waitStatusClear(instance, kStsControllerNotReady, 1000000)) {
        usbLog("xhci: controller not ready\n");
        return false;
    }
    // Stop and reset.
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
        if ((readOp(instance, kOpUsbCmd) & kCmdReset) == 0 &&
            (readOp(instance, kOpUsbSts) & kStsControllerNotReady) == 0) {
            reset_done = true;
            break;
        }
        ioWait();
    }
    if (!reset_done) {
        usbLog("xhci: host controller reset did not complete\n");
        return false;
    }

    const uint32_t slots_enabled = instance.max_slots < kUsbMaxDevices
                                       ? instance.max_slots
                                       : kUsbMaxDevices;
    writeOp(instance, kOpConfig, slots_enabled);
    writeOp(instance, kOpDcbaap, static_cast<uint32_t>(instance.dcbaa));
    writeOp(instance, kOpDcbaap + 4, 0);
    writeOp(instance, kOpCrcr,
            static_cast<uint32_t>(instance.command_ring_frame) | 1u);
    writeOp(instance, kOpCrcr + 4, 0);
    writeOp(instance, kOpDnCtrl, 0);

    // Event ring segment table with one segment; interrupter 0 with
    // interrupts disabled (polled).
    auto* erst = reinterpret_cast<volatile uint32_t*>(instance.erst_frame);
    erst[0] = static_cast<uint32_t>(instance.event_ring_frame);
    erst[1] = 0;
    erst[2] = kRingTrbs;
    erst[3] = 0;
    barrier();
    writeRuntime(instance, 0x20 + 0x08, 1); // ERSTSZ
    writeRuntime(instance, 0x20 + 0x18,
                 static_cast<uint32_t>(instance.event_ring_frame) | (1u << 3));
    writeRuntime(instance, 0x20 + 0x1C, 0);
    writeRuntime(instance, 0x20 + 0x10,
                 static_cast<uint32_t>(instance.erst_frame));
    writeRuntime(instance, 0x20 + 0x14, 0);
    writeRuntime(instance, 0x20 + 0x00, 0); // IMAN: IP/IE clear
    writeRuntime(instance, 0x20 + 0x04, 0); // IMOD

    writeOp(instance, kOpUsbSts, readOp(instance, kOpUsbSts));
    writeOp(instance, kOpUsbCmd, kCmdRun);
    bool running = false;
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((readOp(instance, kOpUsbSts) & kStsHalted) == 0) {
            running = true;
            break;
        }
        ioWait();
    }
    if (!running) {
        usbLog("xhci: controller did not start\n");
        return false;
    }

    // Port power where the controller switches it.
    if ((hcc_params1 & (1u << 3)) != 0) {
        for (uint32_t port = 0; port < instance.root_ports; ++port) {
            writePort(instance, port, readPort(instance, port) | kPortPower,
                      kPortChangeMask);
        }
    }
    instance.running = true;
    usbLog("xhci: controller running, root ports=");
    usbLogDec(instance.root_ports);
    usbLog(" slots=");
    usbLogDec(slots_enabled);
    usbLog("\n");
    return true;
}

} // namespace

uint32_t usbInitXhci() {
    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (scan.extra > 0) {
        usbLog("xhci: additional xHCI controllers detected (not driven)\n");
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
            UsbControllerKind::Xhci, "xhci", &kXhciOps, &instance,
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
