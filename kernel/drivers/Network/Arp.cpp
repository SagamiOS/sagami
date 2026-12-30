#include "NetInternal.hpp"

// ARP (RFC 826): cache, request/reply handling and blocking resolution.

namespace sagami::kernel {

namespace {

constexpr uint32_t kCacheSize = 16;
constexpr uint64_t kCacheLifetimeMs = 120000;

struct ArpEntry {
    bool valid = false;
    Ipv4Address ip {};
    uint8_t mac[6] {};
    uint64_t last_seen_ms = 0;
};

ArpEntry g_cache[kCacheSize];
uint32_t g_next_slot = 0;

bool entryFresh(const ArpEntry& entry) {
    if (!entry.valid) {
        return false;
    }
    const uint64_t now = netdetail::nowMs();
    return now == 0 || now - entry.last_seen_ms < kCacheLifetimeMs;
}

void learn(Ipv4Address ip, const uint8_t mac[6]) {
    if (ipv4IsZero(ip) || ipv4IsBroadcast(ip)) {
        return;
    }
    ArpEntry* slot = nullptr;
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        if (g_cache[i].valid && ipv4Equal(g_cache[i].ip, ip)) {
            slot = &g_cache[i];
            break;
        }
        if (!g_cache[i].valid && slot == nullptr) {
            slot = &g_cache[i];
        }
    }
    if (slot == nullptr) {
        slot = &g_cache[g_next_slot];
        g_next_slot = (g_next_slot + 1) % kCacheSize;
    }
    slot->valid = true;
    slot->ip = ip;
    netdetail::copyBytes(slot->mac, mac, 6);
    slot->last_seen_ms = netdetail::nowMs();
}

void sendArp(uint16_t opcode, const uint8_t destination_mac[6],
             Ipv4Address sender_ip, const uint8_t target_mac[6],
             Ipv4Address target_ip) {
    uint8_t packet[28] {};
    netdetail::write16(packet + 0, 1);      // Ethernet
    netdetail::write16(packet + 2, netdetail::kEtherTypeIpv4);
    packet[4] = 6;
    packet[5] = 4;
    netdetail::write16(packet + 6, opcode);
    netdetail::copyBytes(packet + 8, netdetail::macAddress(), 6);
    netdetail::writeIp(packet + 14, sender_ip);
    netdetail::copyBytes(packet + 18, target_mac, 6);
    netdetail::writeIp(packet + 24, target_ip);
    if (netdetail::ethSend(destination_mac, netdetail::kEtherTypeArp, packet, sizeof(packet))) {
        ++netdetail::statsRef().arp_tx;
    }
}

struct ResolveContext {
    Ipv4Address ip;
    uint8_t mac[6];
};

bool resolveDone(void* context) {
    auto* resolve = static_cast<ResolveContext*>(context);
    return arpLookup(resolve->ip, resolve->mac);
}

} // namespace

namespace netdetail {

void arpReset() {
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        g_cache[i] = {};
    }
    g_next_slot = 0;
}

void arpLearn(Ipv4Address ip, const uint8_t mac[6]) {
    learn(ip, mac);
}

void arpAnnounce() {
    static constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    const Ipv4Address address = configRef().address;
    if (!ipv4IsZero(address)) {
        sendArp(1, kBroadcastMac, address, macAddress(), address);
    }
}

void arpSendRequest(Ipv4Address target_ip) {
    static constexpr uint8_t kBroadcastMac[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    static constexpr uint8_t kZeroMac[6] = {};
    sendArp(1, kBroadcastMac, configRef().address, kZeroMac, target_ip);
}

void arpHandle(const uint8_t source_mac[6], const uint8_t* payload, uint32_t length) {
    if (length < 28 || read16(payload + 0) != 1 ||
        read16(payload + 2) != kEtherTypeIpv4 || payload[4] != 6 || payload[5] != 4) {
        return;
    }
    const uint16_t opcode = read16(payload + 6);
    if (opcode != 1 && opcode != 2) {
        return;
    }
    ++statsRef().arp_rx;
    const Ipv4Address sender_ip = readIp(payload + 14);
    const Ipv4Address target_ip = readIp(payload + 24);
    learn(sender_ip, payload + 8);
    // Answer requests for our own address once configured.
    if (opcode == 1 && configRef().configured &&
        ipv4Equal(target_ip, configRef().address)) {
        sendArp(2, source_mac, configRef().address, payload + 8, sender_ip);
    }
}

bool resolveDestinationMac(Ipv4Address destination, uint8_t mac[6], bool blocking) {
    if (ipv4IsBroadcast(destination)) {
        for (uint32_t i = 0; i < 6; ++i) {
            mac[i] = 0xFF;
        }
        return true;
    }
    Ipv4Address next_hop {};
    if (!netRouteNextHop(destination, next_hop)) {
        return false;
    }
    if (ipv4IsBroadcast(next_hop)) {
        for (uint32_t i = 0; i < 6; ++i) {
            mac[i] = 0xFF;
        }
        return true;
    }
    if (arpLookup(next_hop, mac)) {
        return true;
    }
    if (blocking && !inPollContext()) {
        return arpResolve(next_hop, mac, 1000);
    }
    // Inside receive dispatch we must not wait; ask and drop this packet,
    // the next one will find the cache warm.
    arpSendRequest(next_hop);
    return false;
}

void writeArpCache(TextWriter& writer) {
    writer.text("ARP cache:\n");
    bool any = false;
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        if (!entryFresh(g_cache[i])) {
            continue;
        }
        any = true;
        writer.text("  ");
        writer.ip(g_cache[i].ip);
        writer.text(" -> ");
        writer.mac(g_cache[i].mac);
        writer.character('\n');
    }
    if (!any) {
        writer.text("  (empty)\n");
    }
}

} // namespace netdetail

bool arpLookup(Ipv4Address ip, uint8_t mac_out[6]) {
    if (mac_out == nullptr) {
        return false;
    }
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        if (entryFresh(g_cache[i]) && ipv4Equal(g_cache[i].ip, ip)) {
            netdetail::copyBytes(mac_out, g_cache[i].mac, 6);
            return true;
        }
    }
    return false;
}

bool arpResolve(Ipv4Address ip, uint8_t mac_out[6], uint32_t timeout_ms) {
    if (arpLookup(ip, mac_out)) {
        return true;
    }
    ResolveContext context {ip, {}};
    uint32_t remaining = timeout_ms;
    while (remaining > 0) {
        netdetail::arpSendRequest(ip);
        const uint32_t slice = remaining > 250 ? 250 : remaining;
        if (netdetail::waitFor(resolveDone, &context, slice)) {
            netdetail::copyBytes(mac_out, context.mac, 6);
            return true;
        }
        remaining -= slice;
    }
    return arpLookup(ip, mac_out);
}

uint32_t formatArpCache(char* out, uint32_t capacity) {
    if (out == nullptr || capacity == 0) {
        return 0;
    }
    netdetail::TextWriter writer {out, capacity, 0};
    out[0] = '\0';
    netdetail::writeArpCache(writer);
    return writer.length;
}

} // namespace sagami::kernel
