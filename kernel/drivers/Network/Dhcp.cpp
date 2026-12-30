#include "NetInternal.hpp"

#include "sagami/kernel/Serial.hpp"

// DHCP client (RFC 2131): discover/offer/request/ack, retransmission
// with backoff, renewal at half the lease and expiry handling. Runs as
// a state machine driven by netStackPoll(); netDhcpAcquire() is the
// blocking wrapper used at boot.

namespace sagami::kernel {

namespace {

constexpr uint16_t kClientPort = 68;
constexpr uint16_t kServerPort = 67;
constexpr uint32_t kBootpSize = 236;

enum class State { Idle, Discovering, Requesting, Bound, Renewing };

State g_state = State::Idle;
bool g_wanted = false;
uint32_t g_xid = 0;
uint32_t g_xid_counter = 0;
Ipv4Address g_offered {};
Ipv4Address g_server {};
uint64_t g_obtained_ms = 0;
uint64_t g_next_retry_ms = 0;
uint32_t g_backoff_ms = 1000;

uint32_t appendOption(uint8_t* options, uint32_t index, uint8_t code,
                      const uint8_t* data, uint8_t length) {
    options[index++] = code;
    options[index++] = length;
    netdetail::copyBytes(options + index, data, length);
    return index + length;
}

void sendDhcp(uint8_t message_type, bool include_requested_ip) {
    uint8_t packet[kBootpSize + 64] {};
    packet[0] = 1; // BOOTREQUEST
    packet[1] = 1; // Ethernet
    packet[2] = 6; // MAC length
    netdetail::write32(packet + 4, g_xid);
    netdetail::write16(packet + 10, 0x8000); // broadcast flag
    if (g_state == State::Renewing) {
        netdetail::writeIp(packet + 12, netdetail::configRef().address);
    }
    netdetail::copyBytes(packet + 28, netdetail::macAddress(), 6);
    netdetail::write32(packet + kBootpSize, 0x63825363u); // magic cookie
    uint32_t index = kBootpSize + 4;
    index = appendOption(packet, index, 53, &message_type, 1);
    if (include_requested_ip && !ipv4IsZero(g_offered)) {
        index = appendOption(packet, index, 50, g_offered.octet, 4);
    }
    if (include_requested_ip && !ipv4IsZero(g_server)) {
        index = appendOption(packet, index, 54, g_server.octet, 4);
    }
    static constexpr uint8_t kParams[] = {1, 3, 6, 51, 54};
    index = appendOption(packet, index, 55, kParams, sizeof(kParams));
    packet[index++] = 255; // end

    const Ipv4Address source = g_state == State::Renewing
                                   ? netdetail::configRef().address
                                   : ipv4(0, 0, 0, 0);
    const Ipv4Address destination = g_state == State::Renewing && !ipv4IsZero(g_server)
                                        ? g_server
                                        : ipv4(255, 255, 255, 255);
    if (netdetail::udpSendFrom(source, destination, kClientPort, kServerPort,
                               packet, index) >= 0) {
        ++netdetail::statsRef().dhcp_tx;
    }
}

void startDiscover() {
    const uint8_t* mac = netdetail::macAddress();
    g_xid = 0x53470000u | (static_cast<uint32_t>(mac[4]) << 8) | mac[5];
    g_xid += ++g_xid_counter << 16;
    g_offered = {};
    g_server = {};
    g_state = State::Discovering;
    g_backoff_ms = 1000;
    g_next_retry_ms = netdetail::nowMs() + g_backoff_ms;
    sendDhcp(1, false); // DHCPDISCOVER
}

void logBound() {
    char buffer[160];
    netdetail::TextWriter writer {buffer, sizeof(buffer), 0};
    buffer[0] = '\0';
    const NetConfig& config = netdetail::configRef();
    writer.text("net: dhcp bound ");
    writer.ip(config.address);
    writer.text(" mask ");
    writer.ip(config.netmask);
    writer.text(" gw ");
    writer.ip(config.gateway);
    writer.text(" dns ");
    writer.ip(config.dns);
    writer.text(" lease ");
    writer.uint(config.lease_seconds);
    writer.text("s\n");
    serialWrite(buffer);
}

void onAck(Ipv4Address yiaddr, Ipv4Address netmask, Ipv4Address gateway,
           Ipv4Address dns, uint32_t lease_seconds) {
    NetConfig& config = netdetail::configRef();
    config = {};
    config.configured = true;
    config.dhcp = true;
    config.address = yiaddr;
    config.netmask = ipv4IsZero(netmask) ? ipv4(255, 255, 255, 0) : netmask;
    config.gateway = gateway;
    config.dns = dns;
    config.lease_seconds = lease_seconds;
    g_state = State::Bound;
    g_obtained_ms = netdetail::nowMs();
    logBound();
    // Announce ourselves and warm the gateway ARP entry so the first
    // off-link packet does not have to wait for resolution.
    netdetail::arpAnnounce();
    if (!ipv4IsZero(gateway)) {
        netdetail::arpSendRequest(gateway);
    }
}

void dhcpHandler(Ipv4Address, uint16_t, const uint8_t* data, uint32_t length, void*) {
    if (length < kBootpSize + 4 || data[0] != 2 ||
        netdetail::read32(data + 4) != g_xid ||
        netdetail::read32(data + kBootpSize) != 0x63825363u ||
        !netdetail::equalBytes(data + 28, netdetail::macAddress(), 6)) {
        return;
    }
    ++netdetail::statsRef().dhcp_rx;
    const Ipv4Address yiaddr = netdetail::readIp(data + 16);
    uint8_t message_type = 0;
    Ipv4Address netmask {}, gateway {}, dns {}, server {};
    uint32_t lease_seconds = 0;
    uint32_t index = kBootpSize + 4;
    while (index < length) {
        const uint8_t code = data[index++];
        if (code == 255) {
            break;
        }
        if (code == 0) {
            continue; // pad
        }
        if (index >= length) {
            break;
        }
        const uint8_t option_length = data[index++];
        if (index + option_length > length) {
            break;
        }
        const uint8_t* value = data + index;
        switch (code) {
        case 53:
            if (option_length >= 1) message_type = value[0];
            break;
        case 1:
            if (option_length >= 4) netmask = netdetail::readIp(value);
            break;
        case 3:
            if (option_length >= 4) gateway = netdetail::readIp(value);
            break;
        case 6:
            if (option_length >= 4) dns = netdetail::readIp(value);
            break;
        case 51:
            if (option_length >= 4) lease_seconds = netdetail::read32(value);
            break;
        case 54:
            if (option_length >= 4) server = netdetail::readIp(value);
            break;
        default:
            break;
        }
        index += option_length;
    }

    if (message_type == 2 && g_state == State::Discovering) { // OFFER
        g_offered = yiaddr;
        g_server = server;
        g_state = State::Requesting;
        g_backoff_ms = 1000;
        g_next_retry_ms = netdetail::nowMs() + g_backoff_ms;
        sendDhcp(3, true); // DHCPREQUEST
    } else if (message_type == 5 && // ACK
               (g_state == State::Requesting || g_state == State::Renewing)) {
        if (!ipv4IsZero(server)) {
            g_server = server;
        }
        onAck(yiaddr, netmask, gateway, dns, lease_seconds);
    } else if (message_type == 6) { // NAK: start over
        netdetail::configRef() = {};
        g_state = State::Idle;
        g_next_retry_ms = netdetail::nowMs() + 1000;
    }
}

bool bound(void*) {
    return g_state == State::Bound;
}

} // namespace

namespace netdetail {

void dhcpInitialize() {
    g_state = State::Idle;
    g_wanted = false;
    udpBind(kClientPort, dhcpHandler, nullptr);
}

void dhcpCancel() {
    g_wanted = false;
    if (g_state != State::Bound) {
        g_state = State::Idle;
    }
}

void dhcpTick() {
    const uint64_t now = nowMs();
    if (now == 0) {
        return; // timer not running yet; blocking acquire drives retries
    }
    switch (g_state) {
    case State::Idle:
        if (g_wanted && linkReady() && now >= g_next_retry_ms) {
            startDiscover();
        }
        break;
    case State::Discovering:
    case State::Requesting:
        if (now >= g_next_retry_ms) {
            if (g_state == State::Discovering) {
                sendDhcp(1, false);
            } else {
                sendDhcp(3, true);
            }
            g_backoff_ms = g_backoff_ms < 8000 ? g_backoff_ms * 2 : 8000;
            g_next_retry_ms = now + g_backoff_ms;
        }
        break;
    case State::Bound: {
        const uint32_t lease = configRef().lease_seconds;
        if (lease != 0 && now - g_obtained_ms >= static_cast<uint64_t>(lease) * 500) {
            g_state = State::Renewing;
            g_backoff_ms = 1000;
            g_next_retry_ms = now + g_backoff_ms;
            sendDhcp(3, false);
        }
        break;
    }
    case State::Renewing: {
        const uint32_t lease = configRef().lease_seconds;
        if (lease != 0 && now - g_obtained_ms >= static_cast<uint64_t>(lease) * 1000) {
            configRef() = {};
            g_state = State::Idle;
            g_next_retry_ms = now;
        } else if (now >= g_next_retry_ms) {
            sendDhcp(3, false);
            g_backoff_ms = g_backoff_ms < 8000 ? g_backoff_ms * 2 : 8000;
            g_next_retry_ms = now + g_backoff_ms;
        }
        break;
    }
    }
}

} // namespace netdetail

DhcpState dhcpState() {
    switch (g_state) {
    case State::Discovering:
        return DhcpState::Discovering;
    case State::Requesting:
        return DhcpState::Requesting;
    case State::Bound:
        return DhcpState::Bound;
    case State::Renewing:
        return DhcpState::Renewing;
    case State::Idle:
    default:
        return DhcpState::Idle;
    }
}

void netDhcpStart() {
    g_wanted = true;
    if (g_state == State::Idle) {
        startDiscover();
    }
}

int32_t netDhcpAcquire(uint32_t timeout_ms) {
    if (g_state == State::Bound) {
        return 0;
    }
    if (!netdetail::linkReady()) {
        return -100; // ENETDOWN
    }
    netDhcpStart();
    uint32_t remaining = timeout_ms;
    while (remaining > 0) {
        const uint32_t slice = remaining > 1000 ? 1000 : remaining;
        if (netdetail::waitFor(bound, nullptr, slice)) {
            return 0;
        }
        remaining -= slice;
        // Retransmit explicitly: the tick timer may not run yet at boot.
        if (g_state == State::Discovering) {
            sendDhcp(1, false);
        } else if (g_state == State::Requesting) {
            sendDhcp(3, true);
        } else if (g_state == State::Idle) {
            startDiscover();
        }
    }
    return g_state == State::Bound ? 0 : -110;
}

} // namespace sagami::kernel
