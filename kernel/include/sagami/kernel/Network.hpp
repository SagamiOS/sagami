#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

struct NetworkStatus {
    bool initialized = false;
    bool link_up = false;
    bool e1000 = false;
    uint16_t vendor_id = 0;
    uint16_t device_id = 0;
    uint32_t mmio_base = 0;
    uint32_t rx_packets = 0;
    uint32_t tx_packets = 0;
    uint32_t rx_drops = 0;
    uint8_t mac[6] {};
};

void initializeNetwork();
NetworkStatus networkStatus();
uint32_t formatNetworkStatus(char* out, uint32_t capacity);

File* networkDeviceFile();
int32_t networkSendEthernetFrame(const uint8_t* data, uint32_t length);
int32_t networkReceiveEthernetFrame(uint8_t* out, uint32_t capacity);

} // namespace sagami::kernel
