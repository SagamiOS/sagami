#pragma once

#include <stdint.h>

// Poll-driven IPv4 network stack on top of the raw Ethernet driver in
// Network.hpp. There is no receive interrupt and no background thread:
// received frames are processed when netStackPoll() runs, which every
// blocking call below (and formatNetConfig) does on behalf of its caller.

namespace sagami::kernel {

struct Ipv4Address {
    uint8_t octet[4] {};
};

constexpr Ipv4Address ipv4(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    return Ipv4Address{{a, b, c, d}};
}

bool ipv4Equal(Ipv4Address a, Ipv4Address b);
bool ipv4IsZero(Ipv4Address address);
bool ipv4IsBroadcast(Ipv4Address address);
bool parseIpv4(const char* text, Ipv4Address& out);
// Writes "a.b.c.d" plus a NUL terminator; returns the length without NUL.
uint32_t formatIpv4(Ipv4Address address, char* out, uint32_t capacity);
uint32_t formatMacAddress(const uint8_t mac[6], char* out, uint32_t capacity);

// Internet checksum (RFC 1071). Pass a running sum as `initial` to cover
// a pseudo-header plus payload; a valid header checksums to zero.
uint16_t netChecksum(const void* data, uint32_t length, uint32_t initial = 0);
uint32_t netChecksumPartial(const void* data, uint32_t length, uint32_t initial = 0);

struct NetConfig {
    bool configured = false;
    bool dhcp = false;
    Ipv4Address address {};
    Ipv4Address netmask {};
    Ipv4Address gateway {};
    Ipv4Address dns {};
    uint32_t lease_seconds = 0;
};

struct NetStats {
    uint32_t eth_rx = 0;
    uint32_t eth_tx = 0;
    uint32_t eth_unknown_type = 0;
    uint32_t arp_rx = 0;
    uint32_t arp_tx = 0;
    uint32_t ipv4_rx = 0;
    uint32_t ipv4_tx = 0;
    uint32_t ipv4_drops = 0;
    uint32_t icmp_rx = 0;
    uint32_t icmp_tx = 0;
    uint32_t udp_rx = 0;
    uint32_t udp_tx = 0;
    uint32_t udp_no_listener = 0;
    uint32_t tcp_rx = 0;
    uint32_t tcp_tx = 0;
    uint32_t tcp_retransmits = 0;
    uint32_t dhcp_tx = 0;
    uint32_t dhcp_rx = 0;
    uint32_t dns_queries = 0;
    uint32_t dns_failures = 0;
};

// Resets stack state. Call after the Ethernet driver is initialized.
void netStackInitialize();
// Drains the receive ring and dispatches frames; also drives DHCP
// retransmission/renewal timers.
void netStackPoll();

NetConfig netConfig();
NetStats netStats();
// Installs a static configuration (clears any DHCP lease state).
bool netSetStaticConfig(Ipv4Address address, Ipv4Address netmask,
                        Ipv4Address gateway, Ipv4Address dns);
// Routing decision: the next-hop IPv4 address for a destination
// (the destination itself on-link, the gateway off-link, or the
// broadcast address). Returns false when no route exists.
bool netRouteNextHop(Ipv4Address destination, Ipv4Address& next_hop);
// Human-readable configuration, routes, ARP cache and counters for
// /proc/net style display. Polls the stack first so the values are fresh.
uint32_t formatNetConfig(char* out, uint32_t capacity);

// ARP cache lookup without sending anything.
bool arpLookup(Ipv4Address ip, uint8_t mac_out[6]);
// Blocking ARP resolution; retransmits while polling for the reply.
bool arpResolve(Ipv4Address ip, uint8_t mac_out[6], uint32_t timeout_ms);
uint32_t formatArpCache(char* out, uint32_t capacity);

struct PingResult {
    bool reply = false;
    uint32_t rtt_ms = 0;
    uint16_t sequence = 0;
    uint8_t ttl = 0;
};

// Sends one ICMP echo request and waits for the reply.
// Returns 0, -101 (unreachable) or -110 (timeout).
int32_t icmpPing(Ipv4Address destination, uint16_t sequence,
                 uint32_t timeout_ms, PingResult& result);

// UDP receive callback, invoked from netStackPoll() context. The data
// pointer is only valid for the duration of the call.
using UdpHandler = void (*)(Ipv4Address source, uint16_t source_port,
                            const uint8_t* data, uint32_t length, void* context);
bool udpBind(uint16_t port, UdpHandler handler, void* context);
void udpUnbind(uint16_t port);
// Returns bytes sent, -22 (invalid) or -101 (no route/configuration).
int32_t udpSend(Ipv4Address destination, uint16_t source_port,
                uint16_t destination_port, const uint8_t* data, uint32_t length);

enum class DhcpState { Idle, Discovering, Requesting, Bound, Renewing };

DhcpState dhcpState();
// Starts DHCP in the background; progress is driven by netStackPoll().
void netDhcpStart();
// Blocking DHCP acquisition. Returns 0, -100 (link down) or -110
// (timeout); on timeout the state machine keeps retrying via poll.
int32_t netDhcpAcquire(uint32_t timeout_ms);

// Resolves a hostname to an IPv4 address (A record) using the
// configured DNS server; IP literals pass through. Returns 0, -2
// (no such name/record), -101 (no DNS configured) or -110 (timeout).
int32_t dnsResolve(const char* hostname, Ipv4Address& out, uint32_t timeout_ms);

// Minimal TCP client. Handles are small integers, not file descriptors.
// tcpConnect returns a handle or a negative errno (-110 timeout,
// -111 refused, -101 unreachable). tcpSend blocks while the peer
// window is full. tcpReceive returns bytes read, 0 on peer close,
// -11 on timeout and -104 on reset.
int32_t tcpConnect(Ipv4Address destination, uint16_t port, uint32_t timeout_ms);
bool tcpIsConnected(int32_t handle);
int32_t tcpSend(int32_t handle, const uint8_t* data, uint32_t length);
int32_t tcpReceive(int32_t handle, uint8_t* out, uint32_t capacity,
                   uint32_t timeout_ms);
int32_t tcpClose(int32_t handle);

} // namespace sagami::kernel
