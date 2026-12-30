#include "NetInternal.hpp"

// UDP (RFC 768): port bindings with receive callbacks and
// pseudo-header checksums on both send and receive.

namespace sagami::kernel {

namespace {

constexpr uint32_t kMaxBindings = 8;

struct UdpBinding {
    bool used = false;
    uint16_t port = 0;
    UdpHandler handler = nullptr;
    void* context = nullptr;
};

UdpBinding g_bindings[kMaxBindings];
uint16_t g_next_ephemeral = 49152;

uint32_t pseudoHeaderPartial(Ipv4Address source, Ipv4Address destination,
                             uint32_t udp_length) {
    uint8_t pseudo[12] {};
    netdetail::writeIp(pseudo, source);
    netdetail::writeIp(pseudo + 4, destination);
    pseudo[8] = 0;
    pseudo[9] = netdetail::kProtoUdp;
    netdetail::write16(pseudo + 10, static_cast<uint16_t>(udp_length));
    return netChecksumPartial(pseudo, sizeof(pseudo));
}

} // namespace

namespace netdetail {

void udpReset() {
    for (uint32_t i = 0; i < kMaxBindings; ++i) {
        g_bindings[i] = {};
    }
}

int32_t udpSendFrom(Ipv4Address source, Ipv4Address destination,
                    uint16_t source_port, uint16_t destination_port,
                    const uint8_t* data, uint32_t length) {
    if (data == nullptr || length > kMtu - 20 - 8 || destination_port == 0) {
        return -22;
    }
    static uint8_t packet[kMtu - 20];
    write16(packet + 0, source_port);
    write16(packet + 2, destination_port);
    write16(packet + 4, static_cast<uint16_t>(8 + length));
    write16(packet + 6, 0);
    copyBytes(packet + 8, data, length);
    uint16_t checksum = netChecksum(packet, 8 + length,
                                    pseudoHeaderPartial(source, destination, 8 + length));
    if (checksum == 0) {
        checksum = 0xFFFF;
    }
    write16(packet + 6, checksum);
    if (!ipv4SendFrom(source, destination, kProtoUdp, packet, 8 + length)) {
        return -101;
    }
    ++statsRef().udp_tx;
    return static_cast<int32_t>(length);
}

void udpHandle(Ipv4Address source, Ipv4Address destination,
               const uint8_t* payload, uint32_t length) {
    if (length < 8) {
        return;
    }
    const uint32_t udp_length = read16(payload + 4);
    if (udp_length < 8 || udp_length > length) {
        return;
    }
    const uint16_t checksum = read16(payload + 6);
    if (checksum != 0 &&
        netChecksum(payload, udp_length,
                    pseudoHeaderPartial(source, destination, udp_length)) != 0) {
        return;
    }
    ++statsRef().udp_rx;
    const uint16_t source_port = read16(payload + 0);
    const uint16_t destination_port = read16(payload + 2);
    for (uint32_t i = 0; i < kMaxBindings; ++i) {
        if (g_bindings[i].used && g_bindings[i].port == destination_port) {
            g_bindings[i].handler(source, source_port, payload + 8,
                                  udp_length - 8, g_bindings[i].context);
            return;
        }
    }
    ++statsRef().udp_no_listener;
}

uint16_t udpBindEphemeral(UdpHandler handler, void* context) {
    for (uint32_t attempt = 0; attempt < 1024; ++attempt) {
        const uint16_t port = g_next_ephemeral;
        g_next_ephemeral = g_next_ephemeral >= 65535
                               ? 49152
                               : static_cast<uint16_t>(g_next_ephemeral + 1);
        if (udpBind(port, handler, context)) {
            return port;
        }
    }
    return 0;
}

} // namespace netdetail

bool udpBind(uint16_t port, UdpHandler handler, void* context) {
    if (port == 0 || handler == nullptr) {
        return false;
    }
    for (uint32_t i = 0; i < kMaxBindings; ++i) {
        if (g_bindings[i].used && g_bindings[i].port == port) {
            return false;
        }
    }
    for (uint32_t i = 0; i < kMaxBindings; ++i) {
        if (!g_bindings[i].used) {
            g_bindings[i] = {true, port, handler, context};
            return true;
        }
    }
    return false;
}

void udpUnbind(uint16_t port) {
    for (uint32_t i = 0; i < kMaxBindings; ++i) {
        if (g_bindings[i].used && g_bindings[i].port == port) {
            g_bindings[i] = {};
        }
    }
}

int32_t udpSend(Ipv4Address destination, uint16_t source_port,
                uint16_t destination_port, const uint8_t* data, uint32_t length) {
    if (!netdetail::configRef().configured) {
        return -101;
    }
    return netdetail::udpSendFrom(netdetail::configRef().address, destination,
                                  source_port, destination_port, data, length);
}

} // namespace sagami::kernel
