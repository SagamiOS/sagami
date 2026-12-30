#pragma once

#include "sagami/kernel/NetStack.hpp"

#include <stdint.h>

// Shared internals for the network stack translation units. Not part of
// the public kernel API.

namespace sagami::kernel::netdetail {

constexpr uint16_t kEtherTypeIpv4 = 0x0800;
constexpr uint16_t kEtherTypeArp = 0x0806;
constexpr uint8_t kProtoIcmp = 1;
constexpr uint8_t kProtoTcp = 6;
constexpr uint8_t kProtoUdp = 17;
constexpr uint32_t kMtu = 1500;

inline uint16_t read16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

inline uint32_t read32(const uint8_t* p) {
    return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

inline void write16(uint8_t* p, uint16_t value) {
    p[0] = static_cast<uint8_t>(value >> 8);
    p[1] = static_cast<uint8_t>(value);
}

inline void write32(uint8_t* p, uint32_t value) {
    p[0] = static_cast<uint8_t>(value >> 24);
    p[1] = static_cast<uint8_t>(value >> 16);
    p[2] = static_cast<uint8_t>(value >> 8);
    p[3] = static_cast<uint8_t>(value);
}

inline void copyBytes(uint8_t* dst, const uint8_t* src, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        dst[i] = src[i];
    }
}

inline void zeroBytes(uint8_t* dst, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        dst[i] = 0;
    }
}

inline bool equalBytes(const uint8_t* a, const uint8_t* b, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        if (a[i] != b[i]) {
            return false;
        }
    }
    return true;
}

inline Ipv4Address readIp(const uint8_t* p) {
    return ipv4(p[0], p[1], p[2], p[3]);
}

inline void writeIp(uint8_t* p, Ipv4Address address) {
    copyBytes(p, address.octet, 4);
}

// State owned by NetStack.cpp.
NetConfig& configRef();
NetStats& statsRef();
const uint8_t* macAddress();
bool linkReady();
bool inPollContext();
bool ethSend(const uint8_t destination_mac[6], uint16_t ether_type,
             const uint8_t* payload, uint32_t length);
// Milliseconds from the 120 Hz timer tick; stays 0 until the timer runs,
// so blocking waits also carry an iteration budget (see waitFor).
uint64_t nowMs();
bool waitFor(bool (*condition)(void*), void* context, uint32_t timeout_ms);

// Bounded text builder for the format* functions.
struct TextWriter {
    char* out = nullptr;
    uint32_t capacity = 0;
    uint32_t length = 0;

    void text(const char* value);
    void character(char value);
    void uint(uint32_t value);
    void ip(Ipv4Address address);
    void mac(const uint8_t address[6]);
};

// Arp.cpp
void arpReset();
void arpHandle(const uint8_t source_mac[6], const uint8_t* payload, uint32_t length);
void arpSendRequest(Ipv4Address target_ip);
// Route + ARP: MAC of the next hop toward a destination. With
// blocking=false (receive dispatch) a cache miss sends a request and
// returns false instead of waiting.
bool resolveDestinationMac(Ipv4Address destination, uint8_t mac[6], bool blocking);
void writeArpCache(TextWriter& writer);
void arpLearn(Ipv4Address ip, const uint8_t mac[6]);
void arpAnnounce();

// Ipv4.cpp
void ipv4Handle(const uint8_t source_mac[6], const uint8_t destination_mac[6],
                const uint8_t* payload, uint32_t length);
bool ipv4Send(Ipv4Address destination, uint8_t protocol,
              const uint8_t* payload, uint32_t length);
bool ipv4SendFrom(Ipv4Address source, Ipv4Address destination, uint8_t protocol,
                  const uint8_t* payload, uint32_t length);

// Icmp.cpp
void icmpHandle(Ipv4Address source, Ipv4Address destination, uint8_t ttl,
                const uint8_t* payload, uint32_t length);

// Udp.cpp
void udpReset();
void udpHandle(Ipv4Address source, Ipv4Address destination,
               const uint8_t* payload, uint32_t length);
int32_t udpSendFrom(Ipv4Address source, Ipv4Address destination,
                    uint16_t source_port, uint16_t destination_port,
                    const uint8_t* data, uint32_t length);
uint16_t udpBindEphemeral(UdpHandler handler, void* context);

// Dhcp.cpp
void dhcpInitialize();
void dhcpCancel();
void dhcpTick();

// Dns.cpp
void dnsReset();

// Tcp.cpp
void tcpReset();
void tcpTick();
void tcpHandle(Ipv4Address source, Ipv4Address destination,
               const uint8_t* payload, uint32_t length);

} // namespace sagami::kernel::netdetail
