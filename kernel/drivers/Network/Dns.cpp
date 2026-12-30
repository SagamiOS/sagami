#include "NetInternal.hpp"

// DNS resolver (RFC 1035): A-record queries over UDP with response
// parsing including name compression, plus a small TTL cache.

namespace sagami::kernel {

namespace {

constexpr uint32_t kCacheSize = 8;
constexpr uint32_t kMaxName = 64;

struct DnsCacheEntry {
    bool valid = false;
    char name[kMaxName] {};
    Ipv4Address address {};
    uint64_t expires_ms = 0;
};

DnsCacheEntry g_cache[kCacheSize];
uint32_t g_next_slot = 0;
uint16_t g_next_id = 0x1000;

uint32_t nameLength(const char* name) {
    uint32_t length = 0;
    while (name[length] != '\0') {
        ++length;
    }
    return length;
}

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

bool nameEqual(const char* a, const char* b) {
    uint32_t i = 0;
    while (a[i] != '\0' && b[i] != '\0') {
        if (lower(a[i]) != lower(b[i])) {
            return false;
        }
        ++i;
    }
    return a[i] == b[i];
}

void cacheStore(const char* name, Ipv4Address address, uint32_t ttl_seconds) {
    if (nameLength(name) >= kMaxName || ttl_seconds == 0) {
        return;
    }
    DnsCacheEntry* slot = nullptr;
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        if (g_cache[i].valid && nameEqual(g_cache[i].name, name)) {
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
    uint32_t i = 0;
    while (name[i] != '\0' && i + 1 < kMaxName) {
        slot->name[i] = lower(name[i]);
        ++i;
    }
    slot->name[i] = '\0';
    slot->address = address;
    slot->expires_ms = netdetail::nowMs() + static_cast<uint64_t>(ttl_seconds) * 1000;
}

// Skips a possibly compressed domain name; returns offset past it or 0
// on malformed input.
uint32_t skipName(const uint8_t* packet, uint32_t length, uint32_t offset) {
    uint32_t jumps = 0;
    uint32_t resume = 0;
    for (;;) {
        if (offset >= length) {
            return 0;
        }
        const uint8_t label = packet[offset];
        if (label == 0) {
            return resume != 0 ? resume : offset + 1;
        }
        if ((label & 0xC0) == 0xC0) {
            if (offset + 1 >= length || ++jumps > 8) {
                return 0;
            }
            if (resume == 0) {
                resume = offset + 2;
            }
            offset = ((label & 0x3F) << 8) | packet[offset + 1];
            continue;
        }
        if ((label & 0xC0) != 0) {
            return 0;
        }
        offset += 1u + label;
    }
}

struct QueryContext {
    uint16_t id = 0;
    Ipv4Address server {};
    bool done = false;
    bool found = false;
    Ipv4Address address {};
    uint32_t ttl_seconds = 0;
};

void dnsHandler(Ipv4Address source, uint16_t source_port,
                const uint8_t* data, uint32_t length, void* context) {
    auto* query = static_cast<QueryContext*>(context);
    if (query->done || length < 12 || source_port != 53 ||
        !ipv4Equal(source, query->server) ||
        netdetail::read16(data + 0) != query->id) {
        return;
    }
    const uint16_t flags = netdetail::read16(data + 2);
    if ((flags & 0x8000u) == 0) {
        return; // not a response
    }
    query->done = true;
    if ((flags & 0x000Fu) != 0) {
        return; // error rcode (NXDOMAIN etc.)
    }
    const uint32_t questions = netdetail::read16(data + 4);
    const uint32_t answers = netdetail::read16(data + 6);
    uint32_t offset = 12;
    for (uint32_t i = 0; i < questions; ++i) {
        offset = skipName(data, length, offset);
        if (offset == 0 || offset + 4 > length) {
            return;
        }
        offset += 4;
    }
    for (uint32_t i = 0; i < answers; ++i) {
        offset = skipName(data, length, offset);
        if (offset == 0 || offset + 10 > length) {
            return;
        }
        const uint16_t type = netdetail::read16(data + offset);
        const uint16_t record_class = netdetail::read16(data + offset + 2);
        const uint32_t ttl = netdetail::read32(data + offset + 4);
        const uint32_t data_length = netdetail::read16(data + offset + 8);
        offset += 10;
        if (offset + data_length > length) {
            return;
        }
        if (type == 1 && record_class == 1 && data_length == 4) {
            query->address = netdetail::readIp(data + offset);
            query->ttl_seconds = ttl;
            query->found = true;
            return;
        }
        offset += data_length;
    }
}

bool queryDone(void* context) {
    return static_cast<QueryContext*>(context)->done;
}

// Encodes "www.example.com" as length-prefixed labels; returns total
// query length or 0 for an invalid name.
uint32_t buildQuery(uint8_t* packet, uint32_t capacity, uint16_t id, const char* name) {
    if (capacity < 12 + 1 + 4) {
        return 0;
    }
    netdetail::zeroBytes(packet, 12);
    netdetail::write16(packet + 0, id);
    netdetail::write16(packet + 2, 0x0100); // recursion desired
    netdetail::write16(packet + 4, 1);      // one question
    uint32_t offset = 12;
    uint32_t label_start = 0;
    const uint32_t length = nameLength(name);
    if (length == 0 || length > 253) {
        return 0;
    }
    for (uint32_t i = 0; i <= length; ++i) {
        if (i == length || name[i] == '.') {
            const uint32_t label_length = i - label_start;
            if (label_length == 0 || label_length > 63 ||
                offset + 1 + label_length + 5 > capacity) {
                return 0;
            }
            packet[offset++] = static_cast<uint8_t>(label_length);
            for (uint32_t j = 0; j < label_length; ++j) {
                const char c = name[label_start + j];
                const bool valid = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                   (c >= '0' && c <= '9') || c == '-' || c == '_';
                if (!valid) {
                    return 0;
                }
                packet[offset++] = static_cast<uint8_t>(c);
            }
            label_start = i + 1;
        }
    }
    packet[offset++] = 0;
    netdetail::write16(packet + offset, 1); // A
    netdetail::write16(packet + offset + 2, 1); // IN
    return offset + 4;
}

} // namespace

namespace netdetail {

void dnsReset() {
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        g_cache[i] = {};
    }
    g_next_slot = 0;
}

} // namespace netdetail

int32_t dnsResolve(const char* hostname, Ipv4Address& out, uint32_t timeout_ms) {
    if (hostname == nullptr) {
        return -22;
    }
    if (parseIpv4(hostname, out)) {
        return 0;
    }
    const uint64_t now = netdetail::nowMs();
    for (uint32_t i = 0; i < kCacheSize; ++i) {
        if (g_cache[i].valid && nameEqual(g_cache[i].name, hostname) &&
            (now == 0 || now < g_cache[i].expires_ms)) {
            out = g_cache[i].address;
            return 0;
        }
    }
    const NetConfig config = netConfig();
    if (!config.configured || ipv4IsZero(config.dns)) {
        return -101;
    }
    QueryContext query {};
    query.id = g_next_id++;
    query.server = config.dns;
    const uint16_t port = netdetail::udpBindEphemeral(dnsHandler, &query);
    if (port == 0) {
        return -24;
    }
    uint8_t packet[512];
    const uint32_t query_length = buildQuery(packet, sizeof(packet), query.id, hostname);
    int32_t result = -22;
    if (query_length != 0) {
        result = -110;
        uint32_t remaining = timeout_ms;
        for (uint32_t attempt = 0; attempt < 2 && remaining > 0 && !query.done; ++attempt) {
            ++netdetail::statsRef().dns_queries;
            if (udpSend(config.dns, port, 53, packet, query_length) < 0) {
                result = -101;
                break;
            }
            const uint32_t slice = attempt == 0 && remaining > 1 ? remaining / 2 : remaining;
            netdetail::waitFor(queryDone, &query, slice);
            remaining -= slice;
        }
        if (query.done && query.found) {
            out = query.address;
            cacheStore(hostname, query.address, query.ttl_seconds);
            result = 0;
        } else if (query.done) {
            result = -2; // NXDOMAIN / no A record
        }
    }
    udpUnbind(port);
    if (result != 0) {
        ++netdetail::statsRef().dns_failures;
    }
    return result;
}

} // namespace sagami::kernel
