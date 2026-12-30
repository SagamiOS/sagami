#include "NetInternal.hpp"

namespace sagami::kernel {

bool ipv4Equal(Ipv4Address a, Ipv4Address b) {
    return netdetail::equalBytes(a.octet, b.octet, 4);
}

bool ipv4IsZero(Ipv4Address address) {
    return ipv4Equal(address, ipv4(0, 0, 0, 0));
}

bool ipv4IsBroadcast(Ipv4Address address) {
    return ipv4Equal(address, ipv4(255, 255, 255, 255));
}

bool parseIpv4(const char* text, Ipv4Address& out) {
    if (text == nullptr) {
        return false;
    }
    Ipv4Address result {};
    uint32_t index = 0;
    for (uint32_t part = 0; part < 4; ++part) {
        if (text[index] < '0' || text[index] > '9') {
            return false;
        }
        uint32_t value = 0;
        uint32_t digits = 0;
        while (text[index] >= '0' && text[index] <= '9') {
            value = value * 10 + static_cast<uint32_t>(text[index] - '0');
            ++index;
            ++digits;
            if (digits > 3 || value > 255) {
                return false;
            }
        }
        result.octet[part] = static_cast<uint8_t>(value);
        if (part < 3) {
            if (text[index] != '.') {
                return false;
            }
            ++index;
        }
    }
    if (text[index] != '\0') {
        return false;
    }
    out = result;
    return true;
}

namespace {

uint32_t appendDecimal(char* out, uint32_t index, uint32_t capacity, uint32_t value) {
    char digits[10];
    uint32_t count = 0;
    if (value == 0) {
        digits[count++] = '0';
    }
    while (value > 0) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0 && index + 1 < capacity) {
        out[index++] = digits[--count];
    }
    return index;
}

} // namespace

uint32_t formatIpv4(Ipv4Address address, char* out, uint32_t capacity) {
    if (out == nullptr || capacity == 0) {
        return 0;
    }
    uint32_t index = 0;
    for (uint32_t part = 0; part < 4; ++part) {
        if (part != 0 && index + 1 < capacity) {
            out[index++] = '.';
        }
        index = appendDecimal(out, index, capacity, address.octet[part]);
    }
    out[index] = '\0';
    return index;
}

uint32_t formatMacAddress(const uint8_t mac[6], char* out, uint32_t capacity) {
    if (mac == nullptr || out == nullptr || capacity == 0) {
        return 0;
    }
    constexpr char kHex[] = "0123456789abcdef";
    uint32_t index = 0;
    for (uint32_t i = 0; i < 6; ++i) {
        if (i != 0 && index + 1 < capacity) {
            out[index++] = ':';
        }
        if (index + 1 < capacity) {
            out[index++] = kHex[mac[i] >> 4];
        }
        if (index + 1 < capacity) {
            out[index++] = kHex[mac[i] & 0x0F];
        }
    }
    out[index] = '\0';
    return index;
}

uint32_t netChecksumPartial(const void* data, uint32_t length, uint32_t initial) {
    const auto* bytes = static_cast<const uint8_t*>(data);
    uint32_t sum = initial;
    uint32_t index = 0;
    while (index + 1 < length) {
        sum += (static_cast<uint32_t>(bytes[index]) << 8) | bytes[index + 1];
        index += 2;
        // Fold carries periodically so long buffers cannot overflow.
        if (sum & 0x80000000u) {
            sum = (sum & 0xFFFFu) + (sum >> 16);
        }
    }
    if (index < length) {
        sum += static_cast<uint32_t>(bytes[index]) << 8;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFFu) + (sum >> 16);
    }
    return sum;
}

uint16_t netChecksum(const void* data, uint32_t length, uint32_t initial) {
    return static_cast<uint16_t>(~netChecksumPartial(data, length, initial));
}

namespace netdetail {

void TextWriter::character(char value) {
    if (out == nullptr || length + 1 >= capacity) {
        return;
    }
    out[length++] = value;
    out[length] = '\0';
}

void TextWriter::text(const char* value) {
    for (uint32_t i = 0; value != nullptr && value[i] != '\0'; ++i) {
        character(value[i]);
    }
}

void TextWriter::uint(uint32_t value) {
    char buffer[12];
    const uint32_t written = appendDecimal(buffer, 0, sizeof(buffer), value);
    buffer[written] = '\0';
    text(buffer);
}

void TextWriter::ip(Ipv4Address address) {
    char buffer[16];
    formatIpv4(address, buffer, sizeof(buffer));
    text(buffer);
}

void TextWriter::mac(const uint8_t address[6]) {
    char buffer[18];
    formatMacAddress(address, buffer, sizeof(buffer));
    text(buffer);
}

} // namespace netdetail

} // namespace sagami::kernel
