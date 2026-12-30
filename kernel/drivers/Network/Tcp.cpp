#include "NetInternal.hpp"

// Minimal TCP client (RFC 9293 subset): active open, in-order data
// transfer with a single retransmission timer, peer-window flow
// control and orderly close. Listening/accept and out-of-order
// reassembly are not implemented; out-of-order segments are dropped
// and recovered by the peer's retransmission.

namespace sagami::kernel {

namespace {

constexpr uint32_t kMaxConnections = 4;
constexpr uint32_t kTxBufferSize = 2048;
constexpr uint32_t kRxBufferSize = 4096;
constexpr uint16_t kDefaultMss = 536;
constexpr uint16_t kOurMss = 1460;

constexpr uint8_t kFlagFin = 0x01;
constexpr uint8_t kFlagSyn = 0x02;
constexpr uint8_t kFlagRst = 0x04;
constexpr uint8_t kFlagPsh = 0x08;
constexpr uint8_t kFlagAck = 0x10;

enum class State { Closed, SynSent, Established, CloseWait, FinWait };

struct Connection {
    bool used = false;
    State state = State::Closed;
    bool error = false;
    bool peer_fin = false;
    bool fin_sent = false;
    bool fin_acked = false;
    uint16_t local_port = 0;
    Ipv4Address remote {};
    uint16_t remote_port = 0;
    uint32_t snd_una = 0;
    uint32_t snd_nxt = 0;
    uint32_t rcv_nxt = 0;
    uint32_t peer_window = 0;
    uint16_t mss = kDefaultMss;
    uint8_t tx_buffer[kTxBufferSize] {};
    uint32_t tx_length = 0; // bytes from snd_una held for retransmission
    uint8_t rx_buffer[kRxBufferSize] {};
    uint32_t rx_length = 0;
    uint64_t last_send_ms = 0;
};

Connection g_connections[kMaxConnections];
uint16_t g_next_local_port = 49152;
uint32_t g_isn_counter = 0;

bool seqBefore(uint32_t a, uint32_t b) {
    return static_cast<int32_t>(a - b) < 0;
}

uint32_t pseudoHeaderPartial(Ipv4Address source, Ipv4Address destination,
                             uint32_t tcp_length) {
    uint8_t pseudo[12] {};
    netdetail::writeIp(pseudo, source);
    netdetail::writeIp(pseudo + 4, destination);
    pseudo[9] = netdetail::kProtoTcp;
    netdetail::write16(pseudo + 10, static_cast<uint16_t>(tcp_length));
    return netChecksumPartial(pseudo, sizeof(pseudo));
}

bool sendSegment(Connection& connection, uint8_t flags, uint32_t sequence,
                 const uint8_t* data, uint32_t length) {
    const bool with_mss = (flags & kFlagSyn) != 0;
    const uint32_t header_length = with_mss ? 24 : 20;
    static uint8_t packet[24 + kOurMss];
    if (length > kOurMss) {
        return false;
    }
    netdetail::zeroBytes(packet, header_length);
    netdetail::write16(packet + 0, connection.local_port);
    netdetail::write16(packet + 2, connection.remote_port);
    netdetail::write32(packet + 4, sequence);
    netdetail::write32(packet + 8, (flags & kFlagAck) != 0 ? connection.rcv_nxt : 0);
    packet[12] = static_cast<uint8_t>((header_length / 4) << 4);
    packet[13] = flags;
    const uint32_t window = kRxBufferSize - connection.rx_length;
    netdetail::write16(packet + 14, static_cast<uint16_t>(window > 65535 ? 65535 : window));
    if (with_mss) {
        packet[20] = 2; // MSS option
        packet[21] = 4;
        netdetail::write16(packet + 22, kOurMss);
    }
    if (length > 0) {
        netdetail::copyBytes(packet + header_length, data, length);
    }
    const Ipv4Address source = netdetail::configRef().address;
    netdetail::write16(packet + 16,
                       netChecksum(packet, header_length + length,
                                   pseudoHeaderPartial(source, connection.remote,
                                                       header_length + length)));
    if (!netdetail::ipv4Send(connection.remote, netdetail::kProtoTcp,
                             packet, header_length + length)) {
        return false;
    }
    ++netdetail::statsRef().tcp_tx;
    connection.last_send_ms = netdetail::nowMs();
    return true;
}

void sendAck(Connection& connection) {
    sendSegment(connection, kFlagAck, connection.snd_nxt, nullptr, 0);
}

// Sends buffered-but-unsent data while the peer window allows.
void pump(Connection& connection) {
    while (connection.state == State::Established ||
           connection.state == State::CloseWait) {
        const uint32_t buffered_end = connection.snd_una + connection.tx_length;
        if (!seqBefore(connection.snd_nxt, buffered_end)) {
            return;
        }
        const uint32_t in_flight = connection.snd_nxt - connection.snd_una;
        if (in_flight >= connection.peer_window) {
            return;
        }
        uint32_t chunk = buffered_end - connection.snd_nxt;
        const uint32_t window_left = connection.peer_window - in_flight;
        if (chunk > window_left) {
            chunk = window_left;
        }
        if (chunk > connection.mss) {
            chunk = connection.mss;
        }
        const uint32_t offset = connection.snd_nxt - connection.snd_una;
        if (!sendSegment(connection, kFlagAck | kFlagPsh, connection.snd_nxt,
                         connection.tx_buffer + offset, chunk)) {
            return;
        }
        connection.snd_nxt += chunk;
    }
}

Connection* findConnection(Ipv4Address remote, uint16_t remote_port,
                           uint16_t local_port) {
    for (uint32_t i = 0; i < kMaxConnections; ++i) {
        Connection& connection = g_connections[i];
        if (connection.used && connection.local_port == local_port &&
            connection.remote_port == remote_port &&
            ipv4Equal(connection.remote, remote)) {
            return &connection;
        }
    }
    return nullptr;
}

void acknowledge(Connection& connection, uint32_t ack) {
    if (seqBefore(connection.snd_una, ack) &&
        !seqBefore(connection.snd_nxt, ack)) {
        const uint32_t acked = ack - connection.snd_una;
        if (acked <= connection.tx_length) {
            for (uint32_t i = acked; i < connection.tx_length; ++i) {
                connection.tx_buffer[i - acked] = connection.tx_buffer[i];
            }
            connection.tx_length -= acked;
        } else {
            connection.tx_length = 0;
        }
        connection.snd_una = ack;
        if (connection.fin_sent && ack == connection.snd_nxt) {
            connection.fin_acked = true;
        }
    }
    if (connection.fin_acked && connection.peer_fin) {
        connection.state = State::Closed;
    }
}

} // namespace

namespace netdetail {

void tcpReset() {
    for (uint32_t i = 0; i < kMaxConnections; ++i) {
        g_connections[i] = {};
    }
}

void tcpTick() {
    const uint64_t now = nowMs();
    if (now == 0) {
        return;
    }
    for (uint32_t i = 0; i < kMaxConnections; ++i) {
        Connection& connection = g_connections[i];
        if (!connection.used || connection.state == State::Closed) {
            continue;
        }
        pump(connection);
        const bool unacked = seqBefore(connection.snd_una, connection.snd_nxt) &&
                             connection.tx_length > 0;
        if (unacked && now - connection.last_send_ms >= 1000) {
            uint32_t chunk = connection.tx_length;
            if (chunk > connection.mss) {
                chunk = connection.mss;
            }
            if (sendSegment(connection, kFlagAck | kFlagPsh, connection.snd_una,
                            connection.tx_buffer, chunk)) {
                ++statsRef().tcp_retransmits;
            }
        }
    }
}

void tcpHandle(Ipv4Address source, Ipv4Address destination,
               const uint8_t* payload, uint32_t length) {
    if (length < 20) {
        return;
    }
    const uint32_t header_length = (payload[12] >> 4) * 4u;
    if (header_length < 20 || header_length > length ||
        netChecksum(payload, length,
                    pseudoHeaderPartial(source, destination, length)) != 0) {
        return;
    }
    ++statsRef().tcp_rx;
    const uint16_t remote_port = read16(payload + 0);
    const uint16_t local_port = read16(payload + 2);
    const uint32_t sequence = read32(payload + 4);
    const uint32_t ack = read32(payload + 8);
    const uint8_t flags = payload[13];
    const uint32_t window = read16(payload + 14);
    const uint8_t* data = payload + header_length;
    const uint32_t data_length = length - header_length;

    Connection* found = findConnection(source, remote_port, local_port);
    if (found == nullptr) {
        // No listener: refuse SYN (and stray segments) with RST, as a
        // closed port would, unless the segment is itself a RST.
        if ((flags & kFlagRst) == 0 && configRef().configured) {
            Connection refusal {};
            refusal.local_port = local_port;
            refusal.remote = source;
            refusal.remote_port = remote_port;
            refusal.rcv_nxt = sequence + data_length +
                              ((flags & (kFlagSyn | kFlagFin)) != 0 ? 1 : 0);
            sendSegment(refusal, kFlagRst | kFlagAck, 0, nullptr, 0);
        }
        return;
    }
    Connection& connection = *found;

    if ((flags & kFlagRst) != 0) {
        connection.state = State::Closed;
        connection.error = true;
        return;
    }

    if (connection.state == State::SynSent) {
        if ((flags & (kFlagSyn | kFlagAck)) == (kFlagSyn | kFlagAck) &&
            ack == connection.snd_nxt) {
            // Parse MSS option if present.
            uint32_t offset = 20;
            while (offset + 1 < header_length) {
                const uint8_t kind = payload[offset];
                if (kind == 0) {
                    break;
                }
                if (kind == 1) {
                    ++offset;
                    continue;
                }
                const uint8_t option_length = payload[offset + 1];
                if (option_length < 2 || offset + option_length > header_length) {
                    break;
                }
                if (kind == 2 && option_length == 4) {
                    const uint16_t mss = read16(payload + offset + 2);
                    if (mss >= 128 && mss <= kOurMss) {
                        connection.mss = mss;
                    }
                }
                offset += option_length;
            }
            connection.rcv_nxt = sequence + 1;
            connection.snd_una = ack;
            connection.peer_window = window;
            connection.state = State::Established;
            sendAck(connection);
        }
        return;
    }

    if (connection.state == State::Closed) {
        return;
    }
    connection.peer_window = window;
    if ((flags & kFlagAck) != 0) {
        acknowledge(connection, ack);
    }
    bool need_ack = false;
    if (data_length > 0 &&
        (connection.state == State::Established ||
         connection.state == State::CloseWait ||
         connection.state == State::FinWait)) {
        if (sequence == connection.rcv_nxt) {
            const uint32_t space = kRxBufferSize - connection.rx_length;
            const uint32_t take = data_length < space ? data_length : space;
            copyBytes(connection.rx_buffer + connection.rx_length, data, take);
            connection.rx_length += take;
            connection.rcv_nxt += take;
        }
        need_ack = true;
    }
    if ((flags & kFlagFin) != 0 &&
        sequence + data_length == connection.rcv_nxt) {
        connection.rcv_nxt += 1;
        connection.peer_fin = true;
        need_ack = true;
        if (connection.state == State::Established) {
            connection.state = State::CloseWait;
        } else if (connection.fin_acked) {
            connection.state = State::Closed;
        }
    }
    if (need_ack && connection.state != State::Closed) {
        sendAck(connection);
    }
    pump(connection);
}

} // namespace netdetail

namespace {

Connection* connectionByHandle(int32_t handle) {
    if (handle < 0 || handle >= static_cast<int32_t>(kMaxConnections)) {
        return nullptr;
    }
    Connection& connection = g_connections[handle];
    return connection.used ? &connection : nullptr;
}

bool connectDone(void* context) {
    auto* connection = static_cast<Connection*>(context);
    return connection->state == State::Established || connection->error ||
           connection->state == State::Closed;
}

bool sendSpaceDone(void* context) {
    auto* connection = static_cast<Connection*>(context);
    return connection->tx_length < kTxBufferSize || connection->error ||
           connection->state == State::Closed;
}

bool receiveDone(void* context) {
    auto* connection = static_cast<Connection*>(context);
    return connection->rx_length > 0 || connection->peer_fin ||
           connection->error || connection->state == State::Closed;
}

bool txDrained(void* context) {
    auto* connection = static_cast<Connection*>(context);
    return connection->tx_length == 0 || connection->error ||
           connection->state == State::Closed;
}

bool closeDone(void* context) {
    auto* connection = static_cast<Connection*>(context);
    return connection->state == State::Closed ||
           (connection->fin_acked && connection->peer_fin);
}

} // namespace

int32_t tcpConnect(Ipv4Address destination, uint16_t port, uint32_t timeout_ms) {
    if (!netdetail::configRef().configured || ipv4IsZero(destination) || port == 0) {
        return -22;
    }
    int32_t handle = -1;
    for (uint32_t i = 0; i < kMaxConnections; ++i) {
        if (!g_connections[i].used) {
            handle = static_cast<int32_t>(i);
            break;
        }
    }
    if (handle < 0) {
        return -24;
    }
    Connection& connection = g_connections[handle];
    connection = {};
    connection.used = true;
    connection.state = State::SynSent;
    connection.local_port = g_next_local_port;
    g_next_local_port = g_next_local_port >= 65535
                            ? 49152
                            : static_cast<uint16_t>(g_next_local_port + 1);
    connection.remote = destination;
    connection.remote_port = port;
    const uint32_t isn = static_cast<uint32_t>(netdetail::nowMs()) * 2654435761u +
                         (++g_isn_counter << 16) + connection.local_port;
    connection.snd_una = isn;
    connection.snd_nxt = isn + 1; // SYN consumes one sequence number
    connection.peer_window = kRxBufferSize;

    uint32_t remaining = timeout_ms;
    for (;;) {
        if (!sendSegment(connection, kFlagSyn, isn, nullptr, 0)) {
            connection = {};
            return -101;
        }
        const uint32_t slice = remaining > 1000 ? 1000 : remaining;
        if (netdetail::waitFor(connectDone, &connection, slice)) {
            break;
        }
        remaining -= slice;
        if (remaining == 0) {
            connection = {};
            return -110;
        }
    }
    if (connection.state != State::Established) {
        connection = {};
        return -111; // ECONNREFUSED
    }
    return handle;
}

bool tcpIsConnected(int32_t handle) {
    Connection* connection = connectionByHandle(handle);
    return connection != nullptr &&
           (connection->state == State::Established ||
            connection->state == State::CloseWait);
}

int32_t tcpSend(int32_t handle, const uint8_t* data, uint32_t length) {
    Connection* found = connectionByHandle(handle);
    if (found == nullptr || data == nullptr) {
        return -22;
    }
    Connection& connection = *found;
    if (connection.state != State::Established &&
        connection.state != State::CloseWait) {
        return -107;
    }
    uint32_t copied = 0;
    while (copied < length) {
        const uint32_t space = kTxBufferSize - connection.tx_length;
        if (space == 0) {
            if (!netdetail::waitFor(sendSpaceDone, &connection, 5000) ||
                connection.error || connection.state == State::Closed) {
                return copied > 0 ? static_cast<int32_t>(copied) : -32;
            }
            continue;
        }
        const uint32_t chunk = length - copied < space ? length - copied : space;
        netdetail::copyBytes(connection.tx_buffer + connection.tx_length,
                             data + copied, chunk);
        connection.tx_length += chunk;
        copied += chunk;
        pump(connection);
    }
    return static_cast<int32_t>(copied);
}

int32_t tcpReceive(int32_t handle, uint8_t* out, uint32_t capacity,
                   uint32_t timeout_ms) {
    Connection* found = connectionByHandle(handle);
    if (found == nullptr || out == nullptr || capacity == 0) {
        return -22;
    }
    Connection& connection = *found;
    if (connection.rx_length == 0 && !connection.peer_fin && !connection.error &&
        connection.state != State::Closed) {
        if (!netdetail::waitFor(receiveDone, &connection, timeout_ms)) {
            return -11; // EAGAIN: timed out with no data
        }
    }
    if (connection.rx_length > 0) {
        const uint32_t take = connection.rx_length < capacity
                                  ? connection.rx_length
                                  : capacity;
        netdetail::copyBytes(out, connection.rx_buffer, take);
        for (uint32_t i = take; i < connection.rx_length; ++i) {
            connection.rx_buffer[i - take] = connection.rx_buffer[i];
        }
        connection.rx_length -= take;
        // Reopen the window promptly.
        if (connection.state == State::Established ||
            connection.state == State::CloseWait) {
            sendAck(connection);
        }
        return static_cast<int32_t>(take);
    }
    if (connection.error) {
        return -104; // ECONNRESET
    }
    return 0; // peer closed
}

int32_t tcpClose(int32_t handle) {
    Connection* found = connectionByHandle(handle);
    if (found == nullptr) {
        return -22;
    }
    Connection& connection = *found;
    if (connection.state == State::Established ||
        connection.state == State::CloseWait) {
        // Flush unsent data first, then FIN after it.
        pump(connection);
        netdetail::waitFor(txDrained, &connection, 2000);
        if (connection.state == State::Closed) {
            connection = {};
            return 0;
        }
        connection.fin_sent = true;
        connection.state = State::FinWait;
        sendSegment(connection, kFlagFin | kFlagAck, connection.snd_nxt,
                    nullptr, 0);
        connection.snd_nxt += 1;
        netdetail::waitFor(closeDone, &connection, 2000);
    }
    connection = {};
    return 0;
}

} // namespace sagami::kernel
