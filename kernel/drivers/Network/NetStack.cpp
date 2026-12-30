#include "NetInternal.hpp"

#include "sagami/kernel/Apic.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Network.hpp"
#include "sagami/kernel/Pit.hpp"

// Core of the stack: interface state, Ethernet framing, receive
// dispatch, routing decision and the /proc/net style report. Protocol
// handlers live in Arp.cpp, Ipv4.cpp, Icmp.cpp, Udp.cpp, Dhcp.cpp,
// Dns.cpp and Tcp.cpp.

namespace sagami::kernel {

namespace {

NetConfig g_config;
NetStats g_stats;
bool g_polling = false;
uint8_t g_rx_frame[2048];

uint32_t prefixLength(Ipv4Address netmask) {
    uint32_t bits = 0;
    for (uint32_t i = 0; i < 4; ++i) {
        uint8_t octet = netmask.octet[i];
        while (octet != 0) {
            bits += octet & 1u;
            octet = static_cast<uint8_t>(octet >> 1);
        }
    }
    return bits;
}

void dispatchFrame(const uint8_t* frame, uint32_t length) {
    if (length < 14) {
        return;
    }
    const uint16_t ether_type = netdetail::read16(frame + 12);
    const uint8_t* payload = frame + 14;
    const uint32_t payload_length = length - 14;
    switch (ether_type) {
    case netdetail::kEtherTypeIpv4:
        netdetail::ipv4Handle(frame + 6, frame, payload, payload_length);
        break;
    case netdetail::kEtherTypeArp:
        netdetail::arpHandle(frame + 6, payload, payload_length);
        break;
    default:
        ++g_stats.eth_unknown_type;
        break;
    }
}

} // namespace

namespace netdetail {

NetConfig& configRef() {
    return g_config;
}

NetStats& statsRef() {
    return g_stats;
}

const uint8_t* macAddress() {
    // networkStatus() copies the MAC out of the driver state; cache it
    // here because ethSend needs it for every frame.
    static uint8_t mac[6] {};
    static bool loaded = false;
    if (!loaded) {
        const NetworkStatus status = networkStatus();
        if (status.initialized) {
            copyBytes(mac, status.mac, 6);
            loaded = true;
        }
    }
    return mac;
}

bool linkReady() {
    const NetworkStatus status = networkStatus();
    return status.initialized && status.link_up;
}

bool inPollContext() {
    return g_polling;
}

bool ethSend(const uint8_t destination_mac[6], uint16_t ether_type,
             const uint8_t* payload, uint32_t length) {
    if (destination_mac == nullptr || payload == nullptr || length > kMtu) {
        return false;
    }
    static uint8_t frame[14 + kMtu];
    copyBytes(frame, destination_mac, 6);
    copyBytes(frame + 6, macAddress(), 6);
    write16(frame + 12, ether_type);
    copyBytes(frame + 14, payload, length);
    uint32_t frame_length = 14 + length;
    if (frame_length < 60) {
        zeroBytes(frame + frame_length, 60 - frame_length);
        frame_length = 60;
    }
    const int32_t sent = networkSendEthernetFrame(frame, frame_length);
    if (sent < 0) {
        return false;
    }
    ++g_stats.eth_tx;
    return true;
}

uint64_t nowMs() {
    // timerTicks() runs at 120 Hz once the desktop loop starts it.
    return timerTicks() * 1000 / 120;
}

uint64_t readTsc() {
    uint32_t low = 0;
    uint32_t high = 0;
    asm volatile("rdtsc" : "=a"(low), "=d"(high));
    return (static_cast<uint64_t>(high) << 32) | low;
}

// TSC cycles per millisecond, calibrated once against PIT channel 2
// (10 ms one-shot) because the tick timer only starts with the
// desktop loop, after early-boot DHCP already needs real timeouts.
uint64_t cyclesPerMs() {
    static uint64_t cached = 0;
    if (cached != 0) {
        return cached;
    }
    cached = 2000000; // fallback if calibration cannot run
    // HPET first: PIT channel 2 may not exist on modern chipsets,
    // and waiting for its output bit there would spin for a very
    // long time before falling back.
    if (monotonicMicroseconds() != 0) {
        const uint64_t start = readTsc();
        delayMicroseconds(10000);
        const uint64_t elapsed = readTsc() - start;
        if (elapsed > 100000) {
            cached = elapsed / 10;
        }
        return cached;
    }
    const uint8_t port61 = in8(0x61);
    out8(0x61, static_cast<uint8_t>((port61 & 0xFCu) | 0x01u)); // gate on
    out8(0x43, 0xB0); // channel 2, lo/hi byte, mode 0
    constexpr uint16_t kCount = 11932; // 10 ms at 1.193182 MHz
    out8(0x42, static_cast<uint8_t>(kCount & 0xFF));
    out8(0x42, static_cast<uint8_t>(kCount >> 8));
    const uint64_t start = readTsc();
    bool finished = false;
    for (uint32_t i = 0; i < 5000000u; ++i) {
        if ((in8(0x61) & 0x20u) != 0) {
            finished = true;
            break;
        }
    }
    const uint64_t elapsed = readTsc() - start;
    out8(0x61, port61);
    if (finished && elapsed > 100000) {
        cached = elapsed / 10;
    }
    return cached;
}

bool waitFor(bool (*condition)(void*), void* context, uint32_t timeout_ms) {
    const uint64_t tick_deadline = nowMs() + timeout_ms;
    const uint64_t tsc_deadline =
        readTsc() + static_cast<uint64_t>(timeout_ms) * cyclesPerMs();
    for (;;) {
        netStackPoll();
        if (condition(context)) {
            return true;
        }
        if (timerTicks() != 0 && nowMs() >= tick_deadline) {
            return condition(context);
        }
        if (readTsc() >= tsc_deadline) {
            return condition(context);
        }
        asm volatile("pause");
    }
}

} // namespace netdetail

void netStackInitialize() {
    g_config = {};
    g_stats = {};
    g_polling = false;
    netdetail::arpReset();
    netdetail::udpReset();
    netdetail::dhcpInitialize();
    netdetail::dnsReset();
    netdetail::tcpReset();
}

void netStackPoll() {
    if (g_polling) {
        return;
    }
    g_polling = true;
    // Bound one poll so a frame flood cannot starve the caller.
    for (uint32_t i = 0; i < 64; ++i) {
        const int32_t length = networkReceiveEthernetFrame(g_rx_frame, sizeof(g_rx_frame));
        if (length <= 0) {
            break;
        }
        ++g_stats.eth_rx;
        dispatchFrame(g_rx_frame, static_cast<uint32_t>(length));
    }
    netdetail::dhcpTick();
    netdetail::tcpTick();
    g_polling = false;
}

NetConfig netConfig() {
    return g_config;
}

NetStats netStats() {
    return g_stats;
}

bool netSetStaticConfig(Ipv4Address address, Ipv4Address netmask,
                        Ipv4Address gateway, Ipv4Address dns) {
    if (ipv4IsZero(address) || ipv4IsZero(netmask)) {
        return false;
    }
    g_config = {};
    g_config.configured = true;
    g_config.dhcp = false;
    g_config.address = address;
    g_config.netmask = netmask;
    g_config.gateway = gateway;
    g_config.dns = dns;
    netdetail::dhcpCancel();
    netdetail::arpAnnounce();
    return true;
}

bool netRouteNextHop(Ipv4Address destination, Ipv4Address& next_hop) {
    if (ipv4IsBroadcast(destination)) {
        next_hop = destination;
        return true;
    }
    if (!g_config.configured) {
        return false;
    }
    const Ipv4Address directed_broadcast = ipv4(
        static_cast<uint8_t>(g_config.address.octet[0] | ~g_config.netmask.octet[0]),
        static_cast<uint8_t>(g_config.address.octet[1] | ~g_config.netmask.octet[1]),
        static_cast<uint8_t>(g_config.address.octet[2] | ~g_config.netmask.octet[2]),
        static_cast<uint8_t>(g_config.address.octet[3] | ~g_config.netmask.octet[3]));
    if (ipv4Equal(destination, directed_broadcast)) {
        next_hop = ipv4(255, 255, 255, 255);
        return true;
    }
    for (uint32_t i = 0; i < 4; ++i) {
        if ((destination.octet[i] & g_config.netmask.octet[i]) !=
            (g_config.address.octet[i] & g_config.netmask.octet[i])) {
            if (ipv4IsZero(g_config.gateway)) {
                return false;
            }
            next_hop = g_config.gateway;
            return true;
        }
    }
    next_hop = destination;
    return true;
}

uint32_t formatNetConfig(char* out, uint32_t capacity) {
    if (out == nullptr || capacity == 0) {
        return 0;
    }
    netStackPoll();
    netdetail::TextWriter writer {out, capacity, 0};
    out[0] = '\0';
    if (!g_config.configured) {
        writer.text("IPv4: unconfigured\n");
        writer.text("DHCP: ");
        switch (dhcpState()) {
        case DhcpState::Discovering:
            writer.text("discovering\n");
            break;
        case DhcpState::Requesting:
            writer.text("requesting\n");
            break;
        case DhcpState::Renewing:
            writer.text("renewing\n");
            break;
        case DhcpState::Bound:
            writer.text("bound\n");
            break;
        case DhcpState::Idle:
        default:
            writer.text("idle\n");
            break;
        }
    } else {
        writer.text("IPv4: ");
        writer.ip(g_config.address);
        writer.character('/');
        writer.uint(prefixLength(g_config.netmask));
        writer.text(g_config.dhcp ? " (dhcp" : " (static");
        if (g_config.dhcp && g_config.lease_seconds != 0) {
            writer.text(", lease ");
            writer.uint(g_config.lease_seconds);
            writer.character('s');
        }
        writer.text(")\nNetmask: ");
        writer.ip(g_config.netmask);
        writer.text("\nGateway: ");
        if (ipv4IsZero(g_config.gateway)) {
            writer.text("none");
        } else {
            writer.ip(g_config.gateway);
        }
        writer.text("\nDNS: ");
        if (ipv4IsZero(g_config.dns)) {
            writer.text("none");
        } else {
            writer.ip(g_config.dns);
        }
        writer.text("\nRoutes:\n  ");
        const Ipv4Address network = ipv4(
            static_cast<uint8_t>(g_config.address.octet[0] & g_config.netmask.octet[0]),
            static_cast<uint8_t>(g_config.address.octet[1] & g_config.netmask.octet[1]),
            static_cast<uint8_t>(g_config.address.octet[2] & g_config.netmask.octet[2]),
            static_cast<uint8_t>(g_config.address.octet[3] & g_config.netmask.octet[3]));
        writer.ip(network);
        writer.character('/');
        writer.uint(prefixLength(g_config.netmask));
        writer.text(" dev eth0 scope link\n");
        if (!ipv4IsZero(g_config.gateway)) {
            writer.text("  default via ");
            writer.ip(g_config.gateway);
            writer.text(" dev eth0\n");
        }
    }
    netdetail::writeArpCache(writer);
    writer.text("Counters: eth rx ");
    writer.uint(g_stats.eth_rx);
    writer.text(" tx ");
    writer.uint(g_stats.eth_tx);
    writer.text(", arp rx ");
    writer.uint(g_stats.arp_rx);
    writer.text(" tx ");
    writer.uint(g_stats.arp_tx);
    writer.text(", ipv4 rx ");
    writer.uint(g_stats.ipv4_rx);
    writer.text(" tx ");
    writer.uint(g_stats.ipv4_tx);
    writer.text(" drops ");
    writer.uint(g_stats.ipv4_drops);
    writer.text("\n  icmp rx ");
    writer.uint(g_stats.icmp_rx);
    writer.text(" tx ");
    writer.uint(g_stats.icmp_tx);
    writer.text(", udp rx ");
    writer.uint(g_stats.udp_rx);
    writer.text(" tx ");
    writer.uint(g_stats.udp_tx);
    writer.text(", tcp rx ");
    writer.uint(g_stats.tcp_rx);
    writer.text(" tx ");
    writer.uint(g_stats.tcp_tx);
    writer.text(" retrans ");
    writer.uint(g_stats.tcp_retransmits);
    writer.text(", dhcp tx ");
    writer.uint(g_stats.dhcp_tx);
    writer.text(" rx ");
    writer.uint(g_stats.dhcp_rx);
    writer.text(", dns q ");
    writer.uint(g_stats.dns_queries);
    writer.text(" fail ");
    writer.uint(g_stats.dns_failures);
    writer.character('\n');
    return writer.length;
}

} // namespace sagami::kernel
