#include "NetInternal.hpp"

// ICMP (RFC 792): echo responder and a blocking echo-request client.

namespace sagami::kernel {

namespace {

struct PendingPing {
    bool active = false;
    bool replied = false;
    Ipv4Address destination {};
    uint16_t identifier = 0;
    uint16_t sequence = 0;
    uint64_t sent_ms = 0;
    uint32_t rtt_ms = 0;
    uint8_t ttl = 0;
};

PendingPing g_pending;
uint16_t g_next_identifier = 0x5347;

bool pingDone(void*) {
    return g_pending.replied;
}

} // namespace

namespace netdetail {

void icmpHandle(Ipv4Address source, Ipv4Address destination, uint8_t ttl,
                const uint8_t* payload, uint32_t length) {
    if (length < 8 || netChecksum(payload, length) != 0) {
        return;
    }
    ++statsRef().icmp_rx;
    const uint8_t type = payload[0];
    const uint8_t code = payload[1];
    if (type == 8 && code == 0) {
        // Echo request: answer only when addressed to us directly.
        if (!configRef().configured || !ipv4Equal(destination, configRef().address)) {
            return;
        }
        static uint8_t reply[kMtu - 20];
        if (length > sizeof(reply)) {
            return;
        }
        copyBytes(reply, payload, length);
        reply[0] = 0; // echo reply
        reply[1] = 0;
        write16(reply + 2, 0);
        write16(reply + 2, netChecksum(reply, length));
        if (ipv4Send(source, kProtoIcmp, reply, length)) {
            ++statsRef().icmp_tx;
        }
        return;
    }
    if (type == 0 && code == 0 && g_pending.active && !g_pending.replied &&
        ipv4Equal(source, g_pending.destination) &&
        read16(payload + 4) == g_pending.identifier &&
        read16(payload + 6) == g_pending.sequence) {
        g_pending.replied = true;
        g_pending.ttl = ttl;
        const uint64_t now = nowMs();
        g_pending.rtt_ms = now > g_pending.sent_ms
                               ? static_cast<uint32_t>(now - g_pending.sent_ms)
                               : 0;
    }
}

} // namespace netdetail

int32_t icmpPing(Ipv4Address destination, uint16_t sequence,
                 uint32_t timeout_ms, PingResult& result) {
    result = {};
    if (!netdetail::configRef().configured || ipv4IsZero(destination)) {
        return -22;
    }
    uint8_t packet[8 + 32] {};
    packet[0] = 8; // echo request
    packet[1] = 0;
    const uint16_t identifier = g_next_identifier++;
    netdetail::write16(packet + 4, identifier);
    netdetail::write16(packet + 6, sequence);
    for (uint32_t i = 0; i < 32; ++i) {
        packet[8 + i] = static_cast<uint8_t>(i);
    }
    netdetail::write16(packet + 2, netChecksum(packet, sizeof(packet)));

    g_pending = {};
    g_pending.active = true;
    g_pending.destination = destination;
    g_pending.identifier = identifier;
    g_pending.sequence = sequence;
    g_pending.sent_ms = netdetail::nowMs();
    if (!netdetail::ipv4Send(destination, netdetail::kProtoIcmp, packet, sizeof(packet))) {
        g_pending.active = false;
        return -101; // ENETUNREACH: no route or ARP resolution failed
    }
    ++netdetail::statsRef().icmp_tx;
    const bool replied = netdetail::waitFor(pingDone, nullptr, timeout_ms);
    g_pending.active = false;
    if (!replied) {
        return -110; // ETIMEDOUT
    }
    result.reply = true;
    result.rtt_ms = g_pending.rtt_ms;
    result.sequence = sequence;
    result.ttl = g_pending.ttl;
    return 0;
}

} // namespace sagami::kernel
