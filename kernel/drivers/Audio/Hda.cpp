#include "sagami/kernel/Hda.hpp"

#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Memory.hpp"
#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Serial.hpp"

// High Definition Audio controller driver (Intel HD Audio specification),
// polling only: CORB/RIRB verbs are synchronous and the output stream is
// fed by the caller through hdaPlaySamples(). DMA structures live in
// frames from allocateFrames(), which are identity mapped below 4 GiB,
// so a frame's physical address is also its kernel virtual address.

namespace sagami::kernel {
namespace {

// Controller register offsets.
constexpr uint32_t kRegGcap = 0x00;     // 16-bit
constexpr uint32_t kRegGctl = 0x08;     // 32-bit
constexpr uint32_t kRegWakeen = 0x0C;   // 16-bit
constexpr uint32_t kRegStatests = 0x0E; // 16-bit
constexpr uint32_t kRegIntctl = 0x20;   // 32-bit
constexpr uint32_t kRegIntsts = 0x24;   // 32-bit
constexpr uint32_t kRegCorblbase = 0x40;
constexpr uint32_t kRegCorbubase = 0x44;
constexpr uint32_t kRegCorbwp = 0x48;   // 16-bit
constexpr uint32_t kRegCorbrp = 0x4A;   // 16-bit
constexpr uint32_t kRegCorbctl = 0x4C;  // 8-bit
constexpr uint32_t kRegCorbsts = 0x4D;  // 8-bit
constexpr uint32_t kRegCorbsize = 0x4E; // 8-bit
constexpr uint32_t kRegRirblbase = 0x50;
constexpr uint32_t kRegRirbubase = 0x54;
constexpr uint32_t kRegRirbwp = 0x58;   // 16-bit
constexpr uint32_t kRegRintcnt = 0x5A;  // 16-bit
constexpr uint32_t kRegRirbctl = 0x5C;  // 8-bit
constexpr uint32_t kRegRirbsts = 0x5D;  // 8-bit
constexpr uint32_t kRegRirbsize = 0x5E; // 8-bit

constexpr uint32_t kGctlReset = 1u << 0; // CRST

constexpr uint8_t kCorbctlRun = 1u << 1;
constexpr uint8_t kRirbctlDmaEnable = 1u << 1;

// Stream descriptor offsets (base 0x80 + stream * 0x20). SDCTL is three
// bytes followed by the SDSTS byte; accessed as one dword with the
// status byte written as zero so pending status is not cleared.
constexpr uint32_t kStreamBase = 0x80;
constexpr uint32_t kStreamSize = 0x20;
constexpr uint32_t kSdCtl = 0x00;
constexpr uint32_t kSdLpos = 0x04;
constexpr uint32_t kSdCbl = 0x08;
constexpr uint32_t kSdLvi = 0x0C;  // 16-bit
constexpr uint32_t kSdFmt = 0x12;  // 16-bit
constexpr uint32_t kSdBdpl = 0x18;
constexpr uint32_t kSdBdpu = 0x1C;

constexpr uint32_t kSdCtlReset = 1u << 0; // SRST
constexpr uint32_t kSdCtlRun = 1u << 1;   // RUN
constexpr uint32_t kSdCtlTagShift = 20;

// 48 kHz base, multiplier 1, divisor 1, 16-bit, 2 channels:
// format bits [3:0] channels-1, [6:4] bits-per-sample code (1 = 16).
constexpr uint16_t kStreamFormat = 0x0011;
constexpr uint8_t kStreamTag = 1;

constexpr uint32_t kRingBuffers = 8;
constexpr uint32_t kRingBufferBytes = 4096;
constexpr uint32_t kRingBytes = kRingBuffers * kRingBufferBytes;
// Keep this much of the ring ahead of the write position untouched so a
// copy never races the DMA engine's read position.
constexpr uint32_t kRingSafetyBytes = 1024;

// Codec parameters (GET_PARAMETER payload).
constexpr uint8_t kParamVendorId = 0x00;
constexpr uint8_t kParamSubNodeCount = 0x04;
constexpr uint8_t kParamFunctionGroupType = 0x05;
constexpr uint8_t kParamWidgetCaps = 0x09;
constexpr uint8_t kParamPinCaps = 0x0C;
constexpr uint8_t kParamInputAmpCaps = 0x0D;
constexpr uint8_t kParamConnectionListLength = 0x0E;
constexpr uint8_t kParamOutputAmpCaps = 0x12;

// Audio widget types (widget caps bits 23:20).
constexpr uint32_t kWidgetAudioOutput = 0;
constexpr uint32_t kWidgetMixer = 2;
constexpr uint32_t kWidgetSelector = 3;
constexpr uint32_t kWidgetPinComplex = 4;

constexpr uint32_t kMaxPathNodes = 8;

bool g_initialized = false;
bool g_available = false;
bool g_paused = false;
uintptr_t g_mmio = 0;
uint32_t g_codec_count = 0;

uintptr_t g_corb = 0;
uintptr_t g_rirb = 0;
uint32_t g_corb_entries = 0;
uint32_t g_rirb_entries = 0;
uint32_t g_corb_write = 0; // last CORB index handed to the controller
uint32_t g_rirb_read = 0;  // last RIRB index consumed

uint8_t g_codec = 0;
uint8_t g_function_group = 0;
uint8_t g_dac = 0;
uint8_t g_pin = 0;
uint8_t g_path_nodes[kMaxPathNodes] = {};
uint8_t g_path_connection[kMaxPathNodes] = {}; // input index towards DAC
uint32_t g_path_length = 0;

uint32_t g_stream_offset = 0;
uintptr_t g_ring = 0;
uint32_t g_write_position = 0;
uint32_t g_last_position = 0;
uint64_t g_written_total = 0;
uint64_t g_played_total = 0;

void logHex(uint32_t value, uint32_t digits) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    char text[9] = {};
    for (uint32_t i = 0; i < digits && i < 8; ++i) {
        text[i] = kDigits[(value >> ((digits - 1 - i) * 4)) & 0xFu];
    }
    serialWrite(text);
}

void logDecimal(uint32_t value) {
    char digits[11] = {};
    uint32_t count = 0;
    if (value == 0) {
        serialWrite("0");
        return;
    }
    while (value > 0 && count < 10) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    char text[11] = {};
    for (uint32_t i = 0; i < count; ++i) {
        text[i] = digits[count - 1 - i];
    }
    serialWrite(text);
}

// Approximate delays: one port-0x80 write is about a microsecond on real
// hardware. No calibrated timer is running this early, so timeouts are
// iteration counts.
void delayMs(uint32_t milliseconds) {
    for (uint32_t i = 0; i < milliseconds * 1000; ++i) {
        ioWait();
    }
}

void barrier() {
    asm volatile("" ::: "memory");
}

uint8_t readReg8(uint32_t offset) {
    return *reinterpret_cast<volatile uint8_t*>(g_mmio + offset);
}

uint16_t readReg16(uint32_t offset) {
    return *reinterpret_cast<volatile uint16_t*>(g_mmio + offset);
}

uint32_t readReg32(uint32_t offset) {
    return *reinterpret_cast<volatile uint32_t*>(g_mmio + offset);
}

void writeReg8(uint32_t offset, uint8_t value) {
    *reinterpret_cast<volatile uint8_t*>(g_mmio + offset) = value;
}

void writeReg16(uint32_t offset, uint16_t value) {
    *reinterpret_cast<volatile uint16_t*>(g_mmio + offset) = value;
}

void writeReg32(uint32_t offset, uint32_t value) {
    *reinterpret_cast<volatile uint32_t*>(g_mmio + offset) = value;
}

// One synchronous codec verb through CORB/RIRB. payload is the low
// 20 bits of the verb dword (12-bit verb + 8-bit payload, or a 4-bit
// verb in bits 19:16 with a 16-bit payload).
bool sendVerb(uint8_t codec, uint8_t node, uint32_t payload, uint32_t* response) {
    const uint32_t next = (g_corb_write + 1) % g_corb_entries;
    auto* corb = reinterpret_cast<volatile uint32_t*>(g_corb);
    corb[next] = (static_cast<uint32_t>(codec) << 28) |
                 (static_cast<uint32_t>(node) << 20) | (payload & 0xFFFFFu);
    barrier();
    writeReg16(kRegCorbwp, static_cast<uint16_t>(next));
    g_corb_write = next;

    auto* rirb = reinterpret_cast<volatile uint32_t*>(g_rirb);
    for (uint32_t spin = 0; spin < 200000; ++spin) {
        const uint32_t write_pointer = readReg16(kRegRirbwp) & 0xFFu;
        while (g_rirb_read != write_pointer) {
            g_rirb_read = (g_rirb_read + 1) % g_rirb_entries;
            const uint32_t value = rirb[g_rirb_read * 2];
            const uint32_t extended = rirb[g_rirb_read * 2 + 1];
            // Skip unsolicited responses and answers from other codecs.
            if ((extended & (1u << 4)) != 0 ||
                (extended & 0xFu) != codec) {
                continue;
            }
            if (response != nullptr) {
                *response = value;
            }
            return true;
        }
        ioWait();
    }
    serialWrite("hda: codec verb timed out node=");
    logHex(node, 2);
    serialWrite(" payload=");
    logHex(payload, 5);
    serialWrite("\n");
    return false;
}

bool getParameter(uint8_t codec, uint8_t node, uint8_t parameter,
                  uint32_t* value) {
    return sendVerb(codec, node, 0xF0000u | parameter, value);
}

uint32_t widgetType(uint8_t codec, uint8_t node, uint32_t* caps_out) {
    uint32_t caps = 0;
    if (!getParameter(codec, node, kParamWidgetCaps, &caps)) {
        return 0xFFFFFFFFu;
    }
    if (caps_out != nullptr) {
        *caps_out = caps;
    }
    return (caps >> 20) & 0xFu;
}

// Depth-first search from a pin complex towards a DAC, following
// connection lists. On success g_path_* holds pin..DAC and, for each
// node except the DAC, which of its inputs leads towards the DAC.
bool findPath(uint8_t codec, uint8_t node, uint32_t depth, bool* visited) {
    if (depth >= kMaxPathNodes || visited[node]) {
        return false;
    }
    visited[node] = true;
    g_path_nodes[depth] = node;
    if (depth > 0 && widgetType(codec, node, nullptr) == kWidgetAudioOutput) {
        g_path_length = depth + 1;
        return true;
    }

    uint32_t list_info = 0;
    if (!getParameter(codec, node, kParamConnectionListLength, &list_info)) {
        return false;
    }
    const uint32_t count = list_info & 0x7Fu;
    const bool long_form = (list_info & 0x80u) != 0;
    for (uint32_t index = 0; index < count; ++index) {
        const uint32_t per_response = long_form ? 2 : 4;
        uint32_t entries = 0;
        if (!sendVerb(codec, node,
                      0xF0200u | (index / per_response), &entries)) {
            return false;
        }
        const uint32_t shift = (index % per_response) * (long_form ? 16 : 8);
        const uint32_t mask = long_form ? 0xFFFFu : 0xFFu;
        const uint32_t next = (entries >> shift) & mask;
        if (next == 0 || next > 0xFFu) {
            continue;
        }
        g_path_connection[depth] = static_cast<uint8_t>(index);
        if (findPath(codec, static_cast<uint8_t>(next), depth + 1, visited)) {
            return true;
        }
    }
    return false;
}

void unmuteAmp(uint8_t codec, uint8_t function_group, uint8_t node,
               uint32_t widget_caps, bool output, uint8_t index) {
    const bool present = (widget_caps & (output ? (1u << 2) : (1u << 1))) != 0;
    if (!present) {
        return;
    }
    // Amp capabilities come from the widget when it overrides them
    // (caps bit 3), otherwise from the function group.
    const uint8_t caps_node = (widget_caps & (1u << 3)) != 0 ? node
                                                             : function_group;
    uint32_t amp_caps = 0;
    uint32_t gain = 0;
    if (getParameter(codec, caps_node,
                     output ? kParamOutputAmpCaps : kParamInputAmpCaps,
                     &amp_caps)) {
        gain = (amp_caps >> 16) & 0x7Fu; // number of steps = maximum gain
    }
    const uint32_t payload = (output ? (1u << 15) : (1u << 14)) |
                             (1u << 13) | (1u << 12) | // left + right
                             (static_cast<uint32_t>(index & 0xFu) << 8) | gain;
    sendVerb(codec, node, 0x30000u | payload, nullptr);
}

bool configureCodecPath(uint8_t codec, uint8_t function_group) {
    // Power the function group and every widget on the path to D0.
    sendVerb(codec, function_group, 0x70500u, nullptr);
    for (uint32_t i = 0; i < g_path_length; ++i) {
        sendVerb(codec, g_path_nodes[i], 0x70500u, nullptr);
    }

    for (uint32_t i = 0; i < g_path_length; ++i) {
        const uint8_t node = g_path_nodes[i];
        uint32_t caps = 0;
        const uint32_t type = widgetType(codec, node, &caps);
        unmuteAmp(codec, function_group, node, caps, true, 0);
        if (i + 1 < g_path_length) {
            unmuteAmp(codec, function_group, node, caps, false,
                      g_path_connection[i]);
            if (type == kWidgetSelector) {
                sendVerb(codec, node, 0x70100u | g_path_connection[i], nullptr);
            }
        }
        if (type == kWidgetPinComplex) {
            uint32_t pin_caps = 0;
            getParameter(codec, node, kParamPinCaps, &pin_caps);
            uint32_t pin_control = 1u << 6; // OUT_EN
            if ((pin_caps & (1u << 3)) != 0) {
                pin_control |= 1u << 7; // HP_EN
            }
            sendVerb(codec, node, 0x70700u | pin_control, nullptr);
            if ((pin_caps & (1u << 16)) != 0) { // EAPD capable
                sendVerb(codec, node, 0x70C00u | (1u << 1), nullptr);
            }
        }
    }

    // DAC: stream format and stream/channel assignment. The channel is
    // 0, matching the first (left) channel of the stream.
    if (!sendVerb(codec, g_dac, 0x20000u | kStreamFormat, nullptr)) {
        return false;
    }
    if (!sendVerb(codec, g_dac, 0x70600u | (kStreamTag << 4), nullptr)) {
        return false;
    }
    return true;
}

// Walk one codec looking for a usable output path. Preferred pins are
// line-out/speaker/headphone jacks that report a connection; any other
// output-capable pin is tried in a second pass.
bool probeCodec(uint8_t codec) {
    uint32_t vendor = 0;
    if (!getParameter(codec, 0, kParamVendorId, &vendor)) {
        return false;
    }
    ++g_codec_count;
    serialWrite("hda: codec ");
    logDecimal(codec);
    serialWrite(" vendor/device=");
    logHex(vendor, 8);
    serialWrite("\n");

    uint32_t sub_nodes = 0;
    if (!getParameter(codec, 0, kParamSubNodeCount, &sub_nodes)) {
        return false;
    }
    const uint32_t group_start = (sub_nodes >> 16) & 0xFFu;
    const uint32_t group_count = sub_nodes & 0xFFu;

    for (uint32_t group = 0; group < group_count; ++group) {
        const uint8_t group_node = static_cast<uint8_t>(group_start + group);
        uint32_t group_type = 0;
        if (!getParameter(codec, group_node, kParamFunctionGroupType,
                          &group_type) ||
            (group_type & 0x7Fu) != 1) { // 1 = audio function group
            continue;
        }
        uint32_t widgets = 0;
        if (!getParameter(codec, group_node, kParamSubNodeCount, &widgets)) {
            continue;
        }
        const uint32_t widget_start = (widgets >> 16) & 0xFFu;
        const uint32_t widget_count = widgets & 0xFFu;

        for (uint32_t pass = 0; pass < 2; ++pass) {
            for (uint32_t w = 0; w < widget_count; ++w) {
                const uint8_t node = static_cast<uint8_t>(widget_start + w);
                uint32_t caps = 0;
                if (widgetType(codec, node, &caps) != kWidgetPinComplex) {
                    continue;
                }
                uint32_t pin_caps = 0;
                if (!getParameter(codec, node, kParamPinCaps, &pin_caps) ||
                    (pin_caps & (1u << 4)) == 0) { // output capable
                    continue;
                }
                uint32_t config = 0;
                sendVerb(codec, node, 0xF1C00u, &config); // config default
                const uint32_t device_type = (config >> 20) & 0xFu;
                const uint32_t connectivity = (config >> 30) & 0x3u;
                const bool preferred = connectivity != 1 &&
                                       (device_type == 0 || device_type == 1 ||
                                        device_type == 2);
                if ((pass == 0) != preferred) {
                    continue;
                }
                bool visited[256] = {};
                g_path_length = 0;
                if (!findPath(codec, node, 0, visited)) {
                    continue;
                }
                g_codec = codec;
                g_function_group = group_node;
                g_pin = node;
                g_dac = g_path_nodes[g_path_length - 1];
                serialWrite("hda: output path pin=");
                logHex(g_pin, 2);
                serialWrite(" dac=");
                logHex(g_dac, 2);
                serialWrite(" hops=");
                logDecimal(g_path_length);
                serialWrite("\n");
                return configureCodecPath(codec, group_node);
            }
        }
    }
    serialWrite("hda: codec ");
    logDecimal(codec);
    serialWrite(" has no usable output path\n");
    return false;
}

uint32_t ringSizeForCaps(uint8_t size_register, uint8_t* size_field) {
    // Size capability bits 6/5/4 advertise 256/16/2 entries; the size
    // field in bits 1:0 encodes 2/16/256 as 0/1/2.
    if ((size_register & (1u << 6)) != 0) {
        *size_field = 2;
        return 256;
    }
    if ((size_register & (1u << 5)) != 0) {
        *size_field = 1;
        return 16;
    }
    *size_field = 0;
    return 2;
}

bool setupCorbRirb() {
    g_corb = allocateFrames(1);
    g_rirb = allocateFrames(1);
    if (g_corb == 0 || g_rirb == 0) {
        serialWrite("hda: CORB/RIRB allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(g_corb), 0, 4096);
    memset(reinterpret_cast<void*>(g_rirb), 0, 4096);

    writeReg8(kRegCorbctl, static_cast<uint8_t>(readReg8(kRegCorbctl) &
                                                ~kCorbctlRun));
    writeReg8(kRegRirbctl, static_cast<uint8_t>(readReg8(kRegRirbctl) &
                                                ~kRirbctlDmaEnable));
    delayMs(1);

    uint8_t corb_size_field = 0;
    uint8_t rirb_size_field = 0;
    g_corb_entries = ringSizeForCaps(readReg8(kRegCorbsize), &corb_size_field);
    g_rirb_entries = ringSizeForCaps(readReg8(kRegRirbsize), &rirb_size_field);
    writeReg8(kRegCorbsize, corb_size_field);
    writeReg8(kRegRirbsize, rirb_size_field);

    writeReg32(kRegCorblbase, static_cast<uint32_t>(g_corb));
    writeReg32(kRegCorbubase, static_cast<uint32_t>(g_corb >> 32));
    writeReg32(kRegRirblbase, static_cast<uint32_t>(g_rirb));
    writeReg32(kRegRirbubase, static_cast<uint32_t>(g_rirb >> 32));

    // Reset the CORB read pointer: set CORBRPRST, wait for it to read
    // back set, then clear it and wait for it to read back clear.
    writeReg16(kRegCorbrp, 1u << 15);
    for (uint32_t spin = 0; spin < 100000 &&
                            (readReg16(kRegCorbrp) & (1u << 15)) == 0;
         ++spin) {
        ioWait();
    }
    writeReg16(kRegCorbrp, 0);
    for (uint32_t spin = 0; spin < 100000 &&
                            (readReg16(kRegCorbrp) & (1u << 15)) != 0;
         ++spin) {
        ioWait();
    }
    writeReg16(kRegCorbwp, 0);
    g_corb_write = 0;

    writeReg16(kRegRirbwp, 1u << 15); // RIRBWPRST resets the write pointer
    g_rirb_read = 0;
    writeReg16(kRegRintcnt, 0xFF); // interrupts stay disabled below
    writeReg8(kRegRirbsts, static_cast<uint8_t>(readReg8(kRegRirbsts) & 0x05u));
    writeReg8(kRegCorbsts, static_cast<uint8_t>(readReg8(kRegCorbsts) & 0x01u));

    barrier();
    writeReg8(kRegRirbctl, kRirbctlDmaEnable);
    writeReg8(kRegCorbctl, kCorbctlRun);
    return true;
}

bool setupOutputStream(uint32_t input_streams) {
    const uintptr_t bdl_frame = allocateFrames(1);
    g_ring = allocateFrames(kRingBytes / 4096);
    if (bdl_frame == 0 || g_ring == 0) {
        serialWrite("hda: stream buffer allocation failed\n");
        return false;
    }
    memset(reinterpret_cast<void*>(bdl_frame), 0, 4096);
    memset(reinterpret_cast<void*>(g_ring), 0, kRingBytes);
    auto* bdl = reinterpret_cast<volatile uint32_t*>(bdl_frame);
    for (uint32_t i = 0; i < kRingBuffers; ++i) {
        const uintptr_t buffer = g_ring + i * kRingBufferBytes;
        bdl[i * 4 + 0] = static_cast<uint32_t>(buffer);
        bdl[i * 4 + 1] = static_cast<uint32_t>(buffer >> 32);
        bdl[i * 4 + 2] = kRingBufferBytes;
        bdl[i * 4 + 3] = 0; // IOC off: the caller polls the position
    }

    g_stream_offset = kStreamBase + input_streams * kStreamSize;

    // Reset the stream descriptor, then program it while stopped.
    writeReg32(g_stream_offset + kSdCtl, kSdCtlReset);
    bool reset_seen = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg32(g_stream_offset + kSdCtl) & kSdCtlReset) != 0) {
            reset_seen = true;
            break;
        }
        ioWait();
    }
    writeReg32(g_stream_offset + kSdCtl, 0);
    bool reset_cleared = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg32(g_stream_offset + kSdCtl) & kSdCtlReset) == 0) {
            reset_cleared = true;
            break;
        }
        ioWait();
    }
    if (!reset_seen || !reset_cleared) {
        serialWrite("hda: output stream reset did not complete\n");
        return false;
    }

    writeReg32(g_stream_offset + kSdBdpl, static_cast<uint32_t>(bdl_frame));
    writeReg32(g_stream_offset + kSdBdpu,
               static_cast<uint32_t>(bdl_frame >> 32));
    writeReg32(g_stream_offset + kSdCbl, kRingBytes);
    writeReg16(g_stream_offset + kSdLvi,
               static_cast<uint16_t>(kRingBuffers - 1));
    writeReg16(g_stream_offset + kSdFmt, kStreamFormat);
    writeReg32(g_stream_offset + kSdCtl,
               static_cast<uint32_t>(kStreamTag) << kSdCtlTagShift);
    barrier();
    return true;
}

void updatePlayedPosition(bool zero_consumed) {
    const uint32_t position = readReg32(g_stream_offset + kSdLpos) % kRingBytes;
    const uint32_t delta = (position + kRingBytes - g_last_position) % kRingBytes;
    if (zero_consumed && delta > 0) {
        // Silence what just played so an underrun loops silence instead
        // of repeating stale audio.
        uint32_t at = g_last_position;
        uint32_t remaining = delta;
        while (remaining > 0) {
            uint32_t chunk = kRingBytes - at;
            if (chunk > remaining) {
                chunk = remaining;
            }
            memset(reinterpret_cast<void*>(g_ring + at), 0, chunk);
            at = (at + chunk) % kRingBytes;
            remaining -= chunk;
        }
    }
    g_played_total += delta;
    g_last_position = position;
}

// When the ring has drained (or before the first write), re-anchor the
// write position one buffer ahead of the DMA read position; the gap in
// between is silence and bounds the added latency.
void resyncIfStarved() {
    updatePlayedPosition(true);
    if (g_written_total > g_played_total) {
        return;
    }
    const uint32_t position = g_last_position;
    g_write_position = (position + kRingBufferBytes) % kRingBytes;
    uint32_t at = position;
    uint32_t remaining = kRingBufferBytes;
    while (remaining > 0) {
        uint32_t chunk = kRingBytes - at;
        if (chunk > remaining) {
            chunk = remaining;
        }
        memset(reinterpret_cast<void*>(g_ring + at), 0, chunk);
        at = (at + chunk) % kRingBytes;
        remaining -= chunk;
    }
    g_written_total = g_played_total + kRingBufferBytes;
}

struct ScanResult {
    bool found = false;
    PciDevice device {};
    uint32_t extra = 0;
};

void scanCallback(const PciDevice& device, void* context) {
    if (device.class_code != 0x04 || device.subclass != 0x03) {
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

} // namespace

bool initializeHda() {
    if (g_initialized) {
        return g_available;
    }
    g_initialized = true;

    ScanResult scan {};
    pciScan(scanCallback, &scan);
    if (!scan.found) {
        serialWrite("hda: no HD Audio controller found\n");
        return false;
    }
    if (scan.extra > 0) {
        serialWrite("hda: additional HDA controllers detected (not driven)\n");
    }

    // BAR0 is a memory BAR, 32- or 64-bit.
    const uint32_t bar0 = pciReadBar(scan.device, 0);
    if ((bar0 & 0x1u) != 0 || (bar0 & ~0xFu) == 0) {
        serialWrite("hda: BAR0 is not a valid memory BAR\n");
        return false;
    }
    uintptr_t mmio = bar0 & ~0xFu;
    if (((bar0 >> 1) & 0x3u) == 2) { // 64-bit BAR: BAR1 is the high half
        mmio |= static_cast<uintptr_t>(pciReadBar(scan.device, 1)) << 32;
    }
    addDeviceIdentityMapping(mmio, 0x4000);
    g_mmio = mmio;

    // Memory space + bus mastering on, INTx off (this driver polls).
    uint32_t command = pciReadConfig32(scan.device.bus, scan.device.slot,
                                       scan.device.function, 0x04);
    command |= (1u << 1) | (1u << 2) | (1u << 10);
    pciWriteConfig32(scan.device.bus, scan.device.slot, scan.device.function,
                     0x04, command);

    const uint16_t gcap = readReg16(kRegGcap);
    const uint32_t input_streams = (gcap >> 8) & 0xFu;
    const uint32_t output_streams = (gcap >> 12) & 0xFu;
    serialWrite("hda: streams in=");
    logDecimal(input_streams);
    serialWrite(" out=");
    logDecimal(output_streams);
    serialWrite("\n");
    if (output_streams == 0) {
        serialWrite("hda: controller has no output streams\n");
        return false;
    }

    // Controller reset: CRST low, wait, CRST high, wait, then give
    // codecs time to appear in STATESTS.
    writeReg32(kRegGctl, readReg32(kRegGctl) & ~kGctlReset);
    bool reset_cleared = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg32(kRegGctl) & kGctlReset) == 0) {
            reset_cleared = true;
            break;
        }
        ioWait();
    }
    if (!reset_cleared) {
        serialWrite("hda: controller reset did not assert\n");
        return false;
    }
    delayMs(1);
    writeReg32(kRegGctl, readReg32(kRegGctl) | kGctlReset);
    bool reset_released = false;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if ((readReg32(kRegGctl) & kGctlReset) != 0) {
            reset_released = true;
            break;
        }
        ioWait();
    }
    if (!reset_released) {
        serialWrite("hda: controller reset did not release\n");
        return false;
    }
    delayMs(1);

    uint16_t codec_mask = 0;
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        codec_mask = readReg16(kRegStatests) & 0x7FFFu;
        if (codec_mask != 0) {
            break;
        }
        ioWait();
    }
    writeReg16(kRegWakeen, 0);
    writeReg16(kRegStatests, codec_mask); // clear change bits
    writeReg32(kRegIntctl, 0);
    writeReg32(kRegIntsts, 0xFFFFFFFFu);
    if (codec_mask == 0) {
        serialWrite("hda: no codec on the link\n");
        return false;
    }

    if (!setupCorbRirb()) {
        return false;
    }

    bool configured = false;
    for (uint32_t codec = 0; codec < 15 && !configured; ++codec) {
        if ((codec_mask & (1u << codec)) != 0) {
            configured = probeCodec(static_cast<uint8_t>(codec));
        }
    }
    if (!configured) {
        return false;
    }

    if (!setupOutputStream(input_streams)) {
        return false;
    }
    g_write_position = 0;
    g_last_position = 0;
    g_written_total = 0;
    g_played_total = 0;
    g_paused = false;
    barrier();
    writeReg32(g_stream_offset + kSdCtl,
               (static_cast<uint32_t>(kStreamTag) << kSdCtlTagShift) |
                   kSdCtlRun);
    g_available = true;
    serialWrite("hda: output stream running (48 kHz s16 stereo)\n");
    return true;
}

bool hdaAvailable() {
    return g_available;
}

uint32_t hdaCodecCount() {
    return g_codec_count;
}

uint32_t hdaWritableBytes() {
    if (!g_available || g_paused) {
        return 0;
    }
    resyncIfStarved();
    const uint64_t queued = g_written_total - g_played_total;
    if (queued >= kRingBytes - kRingSafetyBytes) {
        return 0;
    }
    const uint32_t writable =
        static_cast<uint32_t>(kRingBytes - kRingSafetyBytes - queued);
    return writable & ~0x3u;
}

uint32_t hdaPlaySamples(const uint8_t* pcm, uint32_t bytes) {
    if (pcm == nullptr || bytes == 0) {
        return 0;
    }
    uint32_t accepted = hdaWritableBytes();
    if (accepted > (bytes & ~0x3u)) {
        accepted = bytes & ~0x3u;
    }
    uint32_t done = 0;
    while (done < accepted) {
        uint32_t chunk = kRingBytes - g_write_position;
        if (chunk > accepted - done) {
            chunk = accepted - done;
        }
        memcpy(reinterpret_cast<void*>(g_ring + g_write_position), pcm + done,
               chunk);
        g_write_position = (g_write_position + chunk) % kRingBytes;
        done += chunk;
    }
    barrier();
    g_written_total += accepted;
    return accepted;
}

void hdaPoll() {
    if (!g_available || g_paused) {
        return;
    }
    updatePlayedPosition(true);
}

void hdaSetPaused(bool paused) {
    if (!g_available || g_paused == paused) {
        return;
    }
    g_paused = paused;
    uint32_t control = (static_cast<uint32_t>(kStreamTag) << kSdCtlTagShift);
    if (!paused) {
        control |= kSdCtlRun;
        // The position did not move while paused; re-anchor so the
        // first update after resuming does not invent played bytes.
        g_last_position = readReg32(g_stream_offset + kSdLpos) % kRingBytes;
    }
    writeReg32(g_stream_offset + kSdCtl, control);
}

bool hdaPaused() {
    return g_paused;
}

} // namespace sagami::kernel
