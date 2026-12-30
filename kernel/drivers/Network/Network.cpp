#include "sagami/kernel/Network.hpp"

#include "sagami/kernel/NetStack.hpp"

#include "sagami/kernel/Paging.hpp"
#include "sagami/kernel/Pci.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

constexpr uint32_t kE1000MmioSize = 128 * 1024;
constexpr uint32_t kRxDescCount = 32;
constexpr uint32_t kTxDescCount = 32;
constexpr uint32_t kPacketBufferSize = 2048;

constexpr uint32_t E1000_REG_CTRL = 0x0000;
constexpr uint32_t E1000_REG_STATUS = 0x0008;
constexpr uint32_t E1000_REG_EERD = 0x0014;
constexpr uint32_t E1000_REG_RCTL = 0x0100;
constexpr uint32_t E1000_REG_TCTL = 0x0400;
constexpr uint32_t E1000_REG_TIPG = 0x0410;
constexpr uint32_t E1000_REG_RDBAL = 0x2800;
constexpr uint32_t E1000_REG_RDBAH = 0x2804;
constexpr uint32_t E1000_REG_RDLEN = 0x2808;
constexpr uint32_t E1000_REG_RDH = 0x2810;
constexpr uint32_t E1000_REG_RDT = 0x2818;
constexpr uint32_t E1000_REG_TDBAL = 0x3800;
constexpr uint32_t E1000_REG_TDBAH = 0x3804;
constexpr uint32_t E1000_REG_TDLEN = 0x3808;
constexpr uint32_t E1000_REG_TDH = 0x3810;
constexpr uint32_t E1000_REG_TDT = 0x3818;
constexpr uint32_t E1000_REG_RAL = 0x5400;
constexpr uint32_t E1000_REG_RAH = 0x5404;

constexpr uint32_t E1000_STATUS_LU = 1 << 1;
constexpr uint32_t E1000_CTRL_SLU = 1 << 6;
constexpr uint32_t E1000_RCTL_EN = 1 << 1;
constexpr uint32_t E1000_RCTL_SBP = 1 << 2;
constexpr uint32_t E1000_RCTL_UPE = 1 << 3;
constexpr uint32_t E1000_RCTL_MPE = 1 << 4;
constexpr uint32_t E1000_RCTL_BAM = 1 << 15;
constexpr uint32_t E1000_RCTL_SECRC = 1 << 26;
constexpr uint32_t E1000_TCTL_EN = 1 << 1;
constexpr uint32_t E1000_TCTL_PSP = 1 << 3;

constexpr uint8_t E1000_TX_CMD_EOP = 1 << 0;
constexpr uint8_t E1000_TX_CMD_IFCS = 1 << 1;
constexpr uint8_t E1000_TX_CMD_RS = 1 << 3;
constexpr uint8_t E1000_TX_STATUS_DD = 1 << 0;
constexpr uint8_t E1000_RX_STATUS_DD = 1 << 0;

struct E1000RxDescriptor {
    uint64_t address = 0;
    uint16_t length = 0;
    uint16_t checksum = 0;
    uint8_t status = 0;
    uint8_t errors = 0;
    uint16_t special = 0;
} __attribute__((packed));

struct E1000TxDescriptor {
    uint64_t address = 0;
    uint16_t length = 0;
    uint8_t checksum_offset = 0;
    uint8_t command = 0;
    uint8_t status = 0;
    uint8_t checksum_start = 0;
    uint16_t special = 0;
} __attribute__((packed));

struct NetworkDeviceState {
    bool initialized = false;
    bool e1000 = false;
    PciDevice pci;
    volatile uint32_t* mmio = nullptr;
    uint32_t mmio_base = 0;
    uint32_t rx_tail = 0;
    uint32_t tx_tail = 0;
    uint32_t rx_packets = 0;
    uint32_t tx_packets = 0;
    uint32_t rx_drops = 0;
    uint8_t mac[6] {};
};

NetworkDeviceState g_net;
alignas(16) E1000RxDescriptor g_rx_desc[kRxDescCount];
alignas(16) E1000TxDescriptor g_tx_desc[kTxDescCount];
alignas(16) uint8_t g_rx_buffers[kRxDescCount][kPacketBufferSize];
alignas(16) uint8_t g_tx_buffers[kTxDescCount][kPacketBufferSize];

uint32_t stringLength(const char* value) {
    uint32_t length = 0;
    while (value != nullptr && value[length] != '\0') {
        ++length;
    }
    return length;
}

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text != nullptr && text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendUint(char* out, uint32_t& index, uint32_t capacity, uint32_t value) {
    char digits[10];
    uint32_t count = 0;
    if (value == 0) {
        appendText(out, index, capacity, "0");
        return;
    }
    while (value > 0 && count < sizeof(digits)) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0 && index + 1 < capacity) {
        out[index++] = digits[--count];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendHexNibble(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    if (index + 1 >= capacity) {
        return;
    }
    value &= 0x0F;
    out[index++] = static_cast<char>(value < 10 ? '0' + value : 'A' + value - 10);
    out[index] = '\0';
}

void appendHex8(char* out, uint32_t& index, uint32_t capacity, uint8_t value) {
    appendHexNibble(out, index, capacity, value >> 4);
    appendHexNibble(out, index, capacity, value);
}

void appendHex16(char* out, uint32_t& index, uint32_t capacity, uint16_t value) {
    appendHex8(out, index, capacity, static_cast<uint8_t>(value >> 8));
    appendHex8(out, index, capacity, static_cast<uint8_t>(value));
}

void appendHex32(char* out, uint32_t& index, uint32_t capacity, uint32_t value) {
    appendHex16(out, index, capacity, static_cast<uint16_t>(value >> 16));
    appendHex16(out, index, capacity, static_cast<uint16_t>(value));
}

uint32_t regRead(uint32_t offset) {
    if (g_net.mmio == nullptr) {
        return 0;
    }
    return g_net.mmio[offset / 4];
}

void regWrite(uint32_t offset, uint32_t value) {
    if (g_net.mmio == nullptr) {
        return;
    }
    g_net.mmio[offset / 4] = value;
}

bool isSupportedE1000(const PciDevice& device) {
    if (device.vendor_id != 0x8086 || device.class_code != 0x02 || device.subclass != 0x00) {
        return false;
    }

    switch (device.device_id) {
    case 0x1004:
    case 0x100E:
    case 0x100F:
    case 0x1010:
    case 0x1011:
    case 0x1012:
    case 0x1013:
    case 0x1015:
    case 0x1026:
    case 0x1027:
    case 0x1028:
        return true;
    default:
        return false;
    }
}

uint16_t readEepromWord(uint8_t address) {
    regWrite(E1000_REG_EERD, (static_cast<uint32_t>(address) << 8) | 1u);
    for (uint32_t i = 0; i < 100000; ++i) {
        const uint32_t value = regRead(E1000_REG_EERD);
        if (value & (1u << 4)) {
            return static_cast<uint16_t>(value >> 16);
        }
    }
    return 0;
}

void loadMacAddress() {
    const uint16_t word0 = readEepromWord(0);
    const uint16_t word1 = readEepromWord(1);
    const uint16_t word2 = readEepromWord(2);
    g_net.mac[0] = static_cast<uint8_t>(word0 & 0xFF);
    g_net.mac[1] = static_cast<uint8_t>(word0 >> 8);
    g_net.mac[2] = static_cast<uint8_t>(word1 & 0xFF);
    g_net.mac[3] = static_cast<uint8_t>(word1 >> 8);
    g_net.mac[4] = static_cast<uint8_t>(word2 & 0xFF);
    g_net.mac[5] = static_cast<uint8_t>(word2 >> 8);

    if ((word0 | word1 | word2) == 0) {
        const uint32_t ral = regRead(E1000_REG_RAL);
        const uint32_t rah = regRead(E1000_REG_RAH);
        g_net.mac[0] = static_cast<uint8_t>(ral);
        g_net.mac[1] = static_cast<uint8_t>(ral >> 8);
        g_net.mac[2] = static_cast<uint8_t>(ral >> 16);
        g_net.mac[3] = static_cast<uint8_t>(ral >> 24);
        g_net.mac[4] = static_cast<uint8_t>(rah);
        g_net.mac[5] = static_cast<uint8_t>(rah >> 8);
    }
}

void writeMacAddress() {
    const uint32_t ral = static_cast<uint32_t>(g_net.mac[0]) |
                         (static_cast<uint32_t>(g_net.mac[1]) << 8) |
                         (static_cast<uint32_t>(g_net.mac[2]) << 16) |
                         (static_cast<uint32_t>(g_net.mac[3]) << 24);
    const uint32_t rah = static_cast<uint32_t>(g_net.mac[4]) |
                         (static_cast<uint32_t>(g_net.mac[5]) << 8) |
                         (1u << 31);
    regWrite(E1000_REG_RAL, ral);
    regWrite(E1000_REG_RAH, rah);
}

void initializeRx() {
    for (uint32_t i = 0; i < kRxDescCount; ++i) {
        g_rx_desc[i] = {};
        g_rx_desc[i].address = reinterpret_cast<uintptr_t>(g_rx_buffers[i]);
    }
    g_net.rx_tail = kRxDescCount - 1;
    regWrite(E1000_REG_RDBAL, reinterpret_cast<uintptr_t>(g_rx_desc));
    regWrite(E1000_REG_RDBAH, 0);
    regWrite(E1000_REG_RDLEN, sizeof(g_rx_desc));
    regWrite(E1000_REG_RDH, 0);
    regWrite(E1000_REG_RDT, g_net.rx_tail);
    regWrite(E1000_REG_RCTL, E1000_RCTL_EN | E1000_RCTL_SBP | E1000_RCTL_UPE |
                              E1000_RCTL_MPE | E1000_RCTL_BAM | E1000_RCTL_SECRC);
}

void initializeTx() {
    for (uint32_t i = 0; i < kTxDescCount; ++i) {
        g_tx_desc[i] = {};
        g_tx_desc[i].address = reinterpret_cast<uintptr_t>(g_tx_buffers[i]);
        g_tx_desc[i].status = E1000_TX_STATUS_DD;
    }
    g_net.tx_tail = 0;
    regWrite(E1000_REG_TDBAL, reinterpret_cast<uintptr_t>(g_tx_desc));
    regWrite(E1000_REG_TDBAH, 0);
    regWrite(E1000_REG_TDLEN, sizeof(g_tx_desc));
    regWrite(E1000_REG_TDH, 0);
    regWrite(E1000_REG_TDT, 0);
    regWrite(E1000_REG_TCTL, E1000_TCTL_EN | E1000_TCTL_PSP | (0x10u << 4) | (0x40u << 12));
    regWrite(E1000_REG_TIPG, 10u | (8u << 10) | (6u << 20));
}

bool initializeE1000(const PciDevice& device) {
    const uint32_t bar0 = pciReadBar(device, 0);
    if ((bar0 & 0x1u) != 0) {
        serialWrite("net: e1000 I/O BAR is not supported yet\n");
        return false;
    }

    g_net = {};
    g_net.pci = device;
    g_net.e1000 = true;
    g_net.mmio_base = bar0 & ~0xFu;
    if (g_net.mmio_base == 0) {
        return false;
    }
    addDeviceIdentityMapping(g_net.mmio_base, kE1000MmioSize);
    g_net.mmio = reinterpret_cast<volatile uint32_t*>(g_net.mmio_base);

    uint32_t command_status = pciReadConfig32(device.bus, device.slot, device.function, 0x04);
    command_status |= 0x0007u;
    pciWriteConfig32(device.bus, device.slot, device.function, 0x04, command_status);

    // Disable all interrupts to prevent any spurious interrupts during initialization
    constexpr uint32_t E1000_REG_IMC = 0x00D8;
    regWrite(E1000_REG_IMC, 0xFFFFFFFF);

    // Perform software reset of the E1000 card to put it in a clean state
    constexpr uint32_t E1000_CTRL_RST = 1u << 26;
    regWrite(E1000_REG_CTRL, regRead(E1000_REG_CTRL) | E1000_CTRL_RST);

    // Wait for the reset to complete
    for (uint32_t i = 0; i < 20000; ++i) {
        if ((regRead(E1000_REG_CTRL) & E1000_CTRL_RST) == 0) {
            break;
        }
    }

    // Disable interrupts again after reset
    regWrite(E1000_REG_IMC, 0xFFFFFFFF);

    regWrite(E1000_REG_CTRL, regRead(E1000_REG_CTRL) | E1000_CTRL_SLU);
    loadMacAddress();
    writeMacAddress();
    initializeRx();
    initializeTx();

    g_net.initialized = true;
    serialWrite("net: e1000 initialized\n");
    return true;
}

void pciNetworkScanCallback(const PciDevice& device, void*) {
    if (g_net.initialized) {
        return;
    }
    if (isSupportedE1000(device)) {
        initializeE1000(device);
    }
}

int32_t netRead(File&, char* buffer, uint32_t length) {
    if (buffer == nullptr) {
        return -14;
    }
    return networkReceiveEthernetFrame(reinterpret_cast<uint8_t*>(buffer), length);
}

int32_t netWrite(File&, const char* buffer, uint32_t length) {
    if (buffer == nullptr) {
        return -14;
    }
    return networkSendEthernetFrame(reinterpret_cast<const uint8_t*>(buffer), length);
}

uint32_t netPoll(File&) {
    if (!g_net.initialized) {
        return 0;
    }
    const uint32_t next = (g_net.rx_tail + 1) % kRxDescCount;
    return (g_rx_desc[next].status & E1000_RX_STATUS_DD) ? 1 : 0;
}

const FileOps g_net_ops {
    .read = netRead,
    .write = netWrite,
    .poll = netPoll,
};

File g_net_file {
    .ops = &g_net_ops,
};

} // namespace

void initializeNetwork() {
    g_net = {};
    pciScan(pciNetworkScanCallback, nullptr);
    netStackInitialize();
    if (!g_net.initialized) {
        serialWrite("net: no supported e1000 device found\n");
        return;
    }
    // Bounded DHCP attempt so the desktop starts with an address when a
    // server answers; on timeout the stack keeps retrying from poll
    // (for example when /proc/net is read).
    const int32_t dhcp_result = netDhcpAcquire(3000);
    if (dhcp_result != 0) {
        serialWrite("net: dhcp not bound yet (will keep retrying)\n");
        return;
    }
    const NetConfig config = netConfig();
    if (!ipv4IsZero(config.gateway)) {
        PingResult ping {};
        char line[96];
        uint32_t index = 0;
        line[0] = '\0';
        appendText(line, index, sizeof(line), "net: gateway ");
        char ip_text[16];
        formatIpv4(config.gateway, ip_text, sizeof(ip_text));
        appendText(line, index, sizeof(line), ip_text);
        if (icmpPing(config.gateway, 1, 800, ping) == 0) {
            appendText(line, index, sizeof(line), " ping reply ttl=");
            appendUint(line, index, sizeof(line), ping.ttl);
            appendText(line, index, sizeof(line), "\n");
        } else {
            appendText(line, index, sizeof(line), " ping no reply\n");
        }
        serialWrite(line);
    }
}

NetworkStatus networkStatus() {
    NetworkStatus status {};
    status.initialized = g_net.initialized;
    status.e1000 = g_net.e1000;
    status.vendor_id = g_net.pci.vendor_id;
    status.device_id = g_net.pci.device_id;
    status.mmio_base = g_net.mmio_base;
    status.rx_packets = g_net.rx_packets;
    status.tx_packets = g_net.tx_packets;
    status.rx_drops = g_net.rx_drops;
    status.link_up = g_net.initialized && ((regRead(E1000_REG_STATUS) & E1000_STATUS_LU) != 0);
    for (uint32_t i = 0; i < 6; ++i) {
        status.mac[i] = g_net.mac[i];
    }
    return status;
}

uint32_t formatNetworkStatus(char* out, uint32_t capacity) {
    if (out == nullptr || capacity == 0) {
        return 0;
    }

    const NetworkStatus status = networkStatus();
    uint32_t index = 0;
    appendText(out, index, capacity, "NetworkSubsystem: ");
    appendText(out, index, capacity, status.initialized ? "ready\n" : "no-device\n");
    appendText(out, index, capacity, "Driver: ");
    appendText(out, index, capacity, status.e1000 ? "e1000\n" : "none\n");
    appendText(out, index, capacity, "Link: ");
    appendText(out, index, capacity, status.link_up ? "up\n" : "down\n");
    appendText(out, index, capacity, "PCI: ");
    appendHex16(out, index, capacity, status.vendor_id);
    appendText(out, index, capacity, ":");
    appendHex16(out, index, capacity, status.device_id);
    appendText(out, index, capacity, "\nMMIO: 0x");
    appendHex32(out, index, capacity, status.mmio_base);
    appendText(out, index, capacity, "\nMAC: ");
    for (uint32_t i = 0; i < 6; ++i) {
        if (i != 0) appendText(out, index, capacity, ":");
        appendHex8(out, index, capacity, status.mac[i]);
    }
    appendText(out, index, capacity, "\nRXPackets: ");
    appendUint(out, index, capacity, status.rx_packets);
    appendText(out, index, capacity, "\nTXPackets: ");
    appendUint(out, index, capacity, status.tx_packets);
    appendText(out, index, capacity, "\nRXDrops: ");
    appendUint(out, index, capacity, status.rx_drops);
    appendText(out, index, capacity, "\n");
    if (index + 1 < capacity) {
        index += formatNetConfig(out + index, capacity - index);
    }
    return stringLength(out);
}

File* networkDeviceFile() {
    return &g_net_file;
}

int32_t networkSendEthernetFrame(const uint8_t* data, uint32_t length) {
    if (!g_net.initialized || data == nullptr || length == 0 || length > kPacketBufferSize) {
        return -22;
    }

    E1000TxDescriptor& descriptor = g_tx_desc[g_net.tx_tail];
    if ((descriptor.status & E1000_TX_STATUS_DD) == 0) {
        return -11;
    }

    for (uint32_t i = 0; i < length; ++i) {
        g_tx_buffers[g_net.tx_tail][i] = data[i];
    }
    descriptor.length = static_cast<uint16_t>(length);
    descriptor.command = E1000_TX_CMD_EOP | E1000_TX_CMD_IFCS | E1000_TX_CMD_RS;
    descriptor.status = 0;
    g_net.tx_tail = (g_net.tx_tail + 1) % kTxDescCount;
    regWrite(E1000_REG_TDT, g_net.tx_tail);
    g_net.tx_packets++;
    return static_cast<int32_t>(length);
}

int32_t networkReceiveEthernetFrame(uint8_t* out, uint32_t capacity) {
    if (!g_net.initialized || out == nullptr || capacity == 0) {
        return -22;
    }

    const uint32_t next = (g_net.rx_tail + 1) % kRxDescCount;
    E1000RxDescriptor& descriptor = g_rx_desc[next];
    if ((descriptor.status & E1000_RX_STATUS_DD) == 0) {
        return 0;
    }

    uint32_t length = descriptor.length;
    if (length > capacity) {
        length = capacity;
        g_net.rx_drops++;
    }
    for (uint32_t i = 0; i < length; ++i) {
        out[i] = g_rx_buffers[next][i];
    }
    descriptor.status = 0;
    descriptor.errors = 0;
    descriptor.length = 0;
    g_net.rx_tail = next;
    regWrite(E1000_REG_RDT, g_net.rx_tail);
    g_net.rx_packets++;
    return static_cast<int32_t>(length);
}

} // namespace sagami::kernel
