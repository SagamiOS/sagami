#include "NetInternal.hpp"

// IPv4 (RFC 791) send/receive. Fragmentation is not supported: outgoing
// datagrams are capped at the Ethernet MTU and incoming fragments are
// dropped and counted rather than reassembled.

namespace sagami::kernel::netdetail {

namespace {

uint16_t g_next_id = 1;

bool destinationAccepted(Ipv4Address destination, uint8_t protocol,
                         const uint8_t destination_mac[6]) {
    if (ipv4IsBroadcast(destination)) {
        return true;
    }
    const NetConfig& config = configRef();
    if (config.configured) {
        if (ipv4Equal(destination, config.address)) {
            return true;
        }
        const Ipv4Address directed_broadcast = ipv4(
            static_cast<uint8_t>(config.address.octet[0] | ~config.netmask.octet[0]),
            static_cast<uint8_t>(config.address.octet[1] | ~config.netmask.octet[1]),
            static_cast<uint8_t>(config.address.octet[2] | ~config.netmask.octet[2]),
            static_cast<uint8_t>(config.address.octet[3] | ~config.netmask.octet[3]));
        return ipv4Equal(destination, directed_broadcast);
    }
    // Before DHCP completes the only unicast we can receive is the DHCP
    // reply addressed to the offered address at our MAC.
    return protocol == kProtoUdp && equalBytes(destination_mac, macAddress(), 6);
}

} // namespace

bool ipv4SendFrom(Ipv4Address source, Ipv4Address destination, uint8_t protocol,
                  const uint8_t* payload, uint32_t length) {
    if (payload == nullptr || length > kMtu - 20) {
        return false;
    }
    uint8_t mac[6] {};
    if (!resolveDestinationMac(destination, mac, true)) {
        ++statsRef().ipv4_drops;
        return false;
    }
    static uint8_t packet[kMtu];
    zeroBytes(packet, 20);
    packet[0] = 0x45; // version 4, header length 5 words
    packet[1] = 0;    // DSCP/ECN
    write16(packet + 2, static_cast<uint16_t>(20 + length));
    write16(packet + 4, g_next_id++);
    write16(packet + 6, 0); // flags/fragment offset
    packet[8] = 64;         // TTL
    packet[9] = protocol;
    writeIp(packet + 12, source);
    writeIp(packet + 16, destination);
    write16(packet + 10, netChecksum(packet, 20));
    copyBytes(packet + 20, payload, length);
    if (!ethSend(mac, kEtherTypeIpv4, packet, 20 + length)) {
        return false;
    }
    ++statsRef().ipv4_tx;
    return true;
}

bool ipv4Send(Ipv4Address destination, uint8_t protocol,
              const uint8_t* payload, uint32_t length) {
    return ipv4SendFrom(configRef().address, destination, protocol, payload, length);
}

void ipv4Handle(const uint8_t source_mac[6], const uint8_t destination_mac[6],
                const uint8_t* payload, uint32_t length) {
    if (length < 20 || (payload[0] >> 4) != 4) {
        ++statsRef().ipv4_drops;
        return;
    }
    const uint32_t header_length = (payload[0] & 0x0F) * 4u;
    const uint32_t total_length = read16(payload + 2);
    if (header_length < 20 || header_length > length ||
        total_length < header_length || total_length > length ||
        netChecksum(payload, header_length) != 0) {
        ++statsRef().ipv4_drops;
        return;
    }
    const uint16_t flags_offset = read16(payload + 6);
    if ((flags_offset & 0x2000u) != 0 || (flags_offset & 0x1FFFu) != 0) {
        // Fragmented datagram; reassembly is not implemented.
        ++statsRef().ipv4_drops;
        return;
    }
    const uint8_t protocol = payload[9];
    const Ipv4Address source = readIp(payload + 12);
    const Ipv4Address destination = readIp(payload + 16);
    if (!destinationAccepted(destination, protocol, destination_mac)) {
        ++statsRef().ipv4_drops;
        return;
    }
    ++statsRef().ipv4_rx;
    arpLearn(source, source_mac);
    const uint8_t* body = payload + header_length;
    const uint32_t body_length = total_length - header_length;
    switch (protocol) {
    case kProtoTcp:
        tcpHandle(source, destination, body, body_length);
        break;
    case kProtoUdp:
        udpHandle(source, destination, body, body_length);
        break;
    case kProtoIcmp:
        icmpHandle(source, destination, payload[8], body, body_length);
        break;
    default:
        ++statsRef().ipv4_drops;
        break;
    }
}

} // namespace sagami::kernel::netdetail
