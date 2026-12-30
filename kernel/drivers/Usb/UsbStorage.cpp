#include "UsbInternal.hpp"

#include "sagami/kernel/Memory.hpp"

// USB mass storage: Bulk-Only Transport (BOT) carrying SCSI commands.
// INQUIRY, TEST UNIT READY, REQUEST SENSE, READ CAPACITY(10)/(16),
// READ/WRITE(10) and READ/WRITE(16) for large LBAs, and SYNCHRONIZE
// CACHE are implemented; the claimed device is probed
// read-only at enumeration (inquiry + capacity + LBA0) and the result
// is logged. UAS and CBI/CB transports are not implemented and are
// reported as having no driver by the core classifier. This driver is
// not yet wired into the VFS; usbStorageRead/WriteSectors() is the
// interface for that integration.

namespace sagami::kernel {
namespace {

constexpr uint32_t kCbwSignature = 0x43425355; // "USBC"
constexpr uint32_t kCswSignature = 0x53425355; // "USBS"

void storeLe32(uint8_t* bytes, uint32_t value) {
    bytes[0] = static_cast<uint8_t>(value);
    bytes[1] = static_cast<uint8_t>(value >> 8);
    bytes[2] = static_cast<uint8_t>(value >> 16);
    bytes[3] = static_cast<uint8_t>(value >> 24);
}

void storeBe32(uint8_t* bytes, uint32_t value) {
    bytes[0] = static_cast<uint8_t>(value >> 24);
    bytes[1] = static_cast<uint8_t>(value >> 16);
    bytes[2] = static_cast<uint8_t>(value >> 8);
    bytes[3] = static_cast<uint8_t>(value);
}

uint32_t readBe32(const uint8_t* bytes) {
    return (static_cast<uint32_t>(bytes[0]) << 24) |
           (static_cast<uint32_t>(bytes[1]) << 16) |
           (static_cast<uint32_t>(bytes[2]) << 8) |
           static_cast<uint32_t>(bytes[3]);
}

// BOT reset recovery: mass-storage reset + clear halt on both bulk
// endpoints. Used after a failed command before retrying.
void botReset(UsbDevice& device) {
    const uint8_t interface_number =
        device.claim_interface >= 0
            ? device.interfaces[device.claim_interface].number
            : 0;
    usbControl(device, 0x21, 0xFF, 0, interface_number, nullptr, 0, nullptr);
    usbClearHalt(device, device.bulk_in);
    usbClearHalt(device, device.bulk_out);
}

// One BOT command: CBW out, optional data stage, CSW in. Returns the
// CSW status (0 = passed) or -1 on transport failure.
int botCommand(UsbDevice& device, const uint8_t* command,
               uint8_t command_length, uint8_t* data, uint32_t data_length,
               bool data_in, uint32_t* residue) {
    uint8_t cbw[31] = {};
    storeLe32(cbw, kCbwSignature);
    storeLe32(cbw + 4, ++device.storage_tag);
    storeLe32(cbw + 8, data_length);
    cbw[12] = data_in ? 0x80 : 0x00;
    cbw[13] = device.storage_lun;
    cbw[14] = command_length;
    memcpy(cbw + 15, command, command_length);

    uint32_t actual = 0;
    if (!usbBulk(device, device.bulk_out, cbw, sizeof(cbw), &actual, 0) ||
        actual != sizeof(cbw)) {
        usbLogDevice(device, "BOT CBW transfer failed\n");
        return -1;
    }
    if (data_length > 0) {
        UsbEndpoint& endpoint = data_in ? device.bulk_in : device.bulk_out;
        if (!usbBulk(device, endpoint, data, data_length, &actual, 0)) {
            // A stall on the data stage is recovered by clearing the
            // halt and still reading the CSW, per the BOT spec.
            usbClearHalt(device, endpoint);
            if (!data_in) {
                usbLogDevice(device, "BOT data-out transfer failed\n");
                return -1;
            }
        }
    }
    uint8_t csw[13] = {};
    if (!usbBulk(device, device.bulk_in, csw, sizeof(csw), &actual, 0) ||
        actual != sizeof(csw)) {
        // One retry after clearing a possible stall on bulk-IN.
        usbClearHalt(device, device.bulk_in);
        if (!usbBulk(device, device.bulk_in, csw, sizeof(csw), &actual, 0) ||
            actual != sizeof(csw)) {
            usbLogDevice(device, "BOT CSW transfer failed\n");
            return -1;
        }
    }
    if (usbReadLe32(csw) != kCswSignature ||
        usbReadLe32(csw + 4) != device.storage_tag) {
        usbLogDevice(device, "BOT CSW signature/tag mismatch\n");
        return -1;
    }
    if (residue != nullptr) {
        *residue = usbReadLe32(csw + 8);
    }
    return csw[12];
}

bool scsiInquiry(UsbDevice& device, uint8_t* buffer, uint32_t length) {
    const uint8_t command[6] = {0x12, 0, 0, 0,
                                static_cast<uint8_t>(length), 0};
    return botCommand(device, command, sizeof(command), buffer, length,
                      true, nullptr) == 0;
}

bool scsiTestUnitReady(UsbDevice& device) {
    const uint8_t command[6] = {0x00, 0, 0, 0, 0, 0};
    return botCommand(device, command, sizeof(command), nullptr, 0, true,
                      nullptr) == 0;
}

void scsiRequestSense(UsbDevice& device) {
    uint8_t sense[18] = {};
    const uint8_t command[6] = {0x03, 0, 0, 0, sizeof(sense), 0};
    if (botCommand(device, command, sizeof(command), sense, sizeof(sense),
                   true, nullptr) == 0) {
        usbLogDevice(device, "SCSI sense key=");
        usbLogHex(sense[2] & 0x0Fu, 1);
        usbLog(" asc=");
        usbLogHex(sense[12], 2);
        usbLog(" ascq=");
        usbLogHex(sense[13], 2);
        usbLog("\n");
    }
}

bool scsiReadCapacity(UsbDevice& device) {
    uint8_t buffer[8] = {};
    const uint8_t command[10] = {0x25, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    if (botCommand(device, command, sizeof(command), buffer, sizeof(buffer),
                   true, nullptr) != 0) {
        return false;
    }
    const uint32_t last_lba = readBe32(buffer);
    device.storage_block_size = readBe32(buffer + 4);
    if (last_lba == 0xFFFFFFFFu) {
        uint8_t buffer16[32] = {};
        uint8_t command16[16] = {};
        command16[0] = 0x9E; // READ CAPACITY(16)
        command16[1] = 0x10; // service action
        command16[13] = sizeof(buffer16);
        if (botCommand(device, command16, sizeof(command16), buffer16,
                       sizeof(buffer16), true, nullptr) != 0) {
            usbLogDevice(device, "SCSI READ CAPACITY(16) failed\n");
            device.storage_block_count = 0;
            return device.storage_block_size != 0;
        }
        uint64_t last_lba16 = 0;
        for (uint32_t i = 0; i < 8; ++i) {
            last_lba16 = (last_lba16 << 8) | buffer16[i];
        }
        device.storage_block_size = readBe32(buffer16 + 8);
        device.storage_block_count = last_lba16 + 1;
        return device.storage_block_size != 0;
    }
    device.storage_block_count = static_cast<uint64_t>(last_lba) + 1;
    return device.storage_block_size != 0;
}

bool scsiReadWrite10(UsbDevice& device, uint64_t lba, uint32_t count,
                     uint8_t* buffer, bool write) {
    if (device.storage_block_size == 0 || count == 0) {
        return false;
    }
    uint8_t command[16] = {};
    uint8_t command_length = 10;
    if (lba > 0xFFFFFFFFull || count > 0xFFFFu) {
        command[0] = write ? 0x8A : 0x88; // WRITE(16) / READ(16)
        for (uint32_t i = 0; i < 8; ++i) {
            command[2 + i] =
                static_cast<uint8_t>(lba >> (56 - i * 8));
        }
        storeBe32(command + 10, count);
        command_length = 16;
    } else {
        command[0] = write ? 0x2A : 0x28; // WRITE(10) / READ(10)
        storeBe32(command + 2, static_cast<uint32_t>(lba));
        command[7] = static_cast<uint8_t>(count >> 8);
        command[8] = static_cast<uint8_t>(count);
    }
    const uint32_t bytes = count * device.storage_block_size;
    uint32_t residue = 0;
    const int status = botCommand(device, command, command_length, buffer,
                                  bytes, !write, &residue);
    if (status != 0) {
        if (status > 0) {
            scsiRequestSense(device);
        } else {
            botReset(device);
        }
        return false;
    }
    return residue == 0;
}

UsbDevice* storageDeviceAt(uint32_t index) {
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device == nullptr || device->claim != UsbClaim::MassStorage) {
            continue;
        }
        if (index == 0) {
            return device;
        }
        --index;
    }
    return nullptr;
}

void logTrimmed(const uint8_t* text, uint32_t length) {
    uint32_t end = length;
    while (end > 0 && text[end - 1] == ' ') {
        --end;
    }
    for (uint32_t i = 0; i < end; ++i) {
        char ch[2] = {text[i] >= 0x20 && text[i] < 0x7F
                          ? static_cast<char>(text[i])
                          : '?',
                      '\0'};
        usbLog(ch);
    }
}

} // namespace

bool usbStorageClaim(UsbDevice& device) {
    if (device.claim_interface < 0) {
        return false;
    }
    UsbInterface& iface = device.interfaces[device.claim_interface];
    for (uint32_t i = 0; i < iface.endpoint_count; ++i) {
        const UsbEndpoint& endpoint = iface.endpoints[i];
        if (endpoint.type != 2 || endpoint.max_packet == 0) {
            continue;
        }
        if ((endpoint.address & 0x80u) != 0) {
            device.bulk_in = endpoint;
        } else {
            device.bulk_out = endpoint;
        }
    }
    if (!device.bulk_in.present || !device.bulk_out.present) {
        usbLogDevice(device, "mass storage without bulk IN/OUT endpoints\n");
        return false;
    }

    // Get Max LUN; a stall means LUN 0 only. Only LUN 0 is driven.
    uint8_t max_lun = 0;
    uint32_t actual = 0;
    if (usbControl(device, 0xA1, 0xFE, 0, iface.number, &max_lun, 1,
                   &actual) &&
        actual == 1 && max_lun > 0) {
        usbLogDevice(device, "device has additional LUNs (only LUN 0 is driven)\n");
    }
    device.storage_lun = 0;
    device.storage_tag = 0;

    uint8_t inquiry[36] = {};
    if (!scsiInquiry(device, inquiry, sizeof(inquiry))) {
        usbLogDevice(device, "SCSI INQUIRY failed\n");
        botReset(device);
        if (!scsiInquiry(device, inquiry, sizeof(inquiry))) {
            return false;
        }
    }
    usbLogDevice(device, "mass storage claimed: \"");
    logTrimmed(inquiry + 8, 8);   // vendor
    usbLog(" ");
    logTrimmed(inquiry + 16, 16); // product
    usbLog(" ");
    logTrimmed(inquiry + 32, 4);  // revision
    usbLog("\" type=");
    usbLogHex(inquiry[0] & 0x1Fu, 2);
    usbLog("\n");

    for (uint32_t attempt = 0; attempt < 5; ++attempt) {
        if (scsiTestUnitReady(device)) {
            break;
        }
        scsiRequestSense(device);
        usbDelayMs(100);
        if (attempt == 4) {
            usbLogDevice(device, "unit not ready (no media?)\n");
        }
    }

    if (!scsiReadCapacity(device)) {
        usbLogDevice(device, "SCSI READ CAPACITY failed\n");
        return false;
    }
    const uint64_t capacity_mib =
        device.storage_block_count * device.storage_block_size / (1024 * 1024);
    usbLogDevice(device, "capacity blocks=");
    usbLogDec(static_cast<uint32_t>(device.storage_block_count));
    usbLog(" block-size=");
    usbLogDec(device.storage_block_size);
    usbLog(" (");
    usbLogDec(static_cast<uint32_t>(capacity_mib));
    usbLog(" MiB)\n");

    // Read-only probe of LBA0 so a working data path is visible in the
    // log without ever writing to the medium.
    if (device.storage_block_count > 0 &&
        device.storage_block_size <= 4096) {
        static uint8_t probe[4096];
        if (scsiReadWrite10(device, 0, 1, probe, false)) {
            usbLogDevice(device, "LBA0 read ok, first bytes:");
            for (uint32_t i = 0; i < 16; ++i) {
                usbLog(" ");
                usbLogHex(probe[i], 2);
            }
            if (device.storage_block_size >= 512 && probe[510] == 0x55 &&
                probe[511] == 0xAA) {
                usbLog(" [55AA signature]");
            }
            usbLog("\n");
        } else {
            usbLogDevice(device, "LBA0 read failed\n");
        }
    }
    return true;
}

uint32_t usbStorageCount() {
    uint32_t count = 0;
    for (uint32_t i = 0; i < kUsbMaxDevices; ++i) {
        UsbDevice* device = usbDeviceSlot(static_cast<int32_t>(i));
        if (device != nullptr && device->claim == UsbClaim::MassStorage) {
            ++count;
        }
    }
    return count;
}

bool usbStorageInfo(uint32_t index, uint32_t& block_size,
                    uint64_t& block_count) {
    UsbDevice* device = storageDeviceAt(index);
    if (device == nullptr) {
        return false;
    }
    block_size = device->storage_block_size;
    block_count = device->storage_block_count;
    return true;
}

bool usbStorageReadSectors(uint32_t index, uint64_t lba, uint32_t count,
                           uint8_t* buffer) {
    UsbDevice* device = storageDeviceAt(index);
    if (device == nullptr || buffer == nullptr || count == 0 ||
        (device->storage_block_count != 0 &&
         lba + count > device->storage_block_count)) {
        return false;
    }
    // Chunk so one BOT data stage stays bounded.
    uint32_t done = 0;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > 128) {
            chunk = 128;
        }
        if (!scsiReadWrite10(*device, lba + done, chunk,
                             buffer + done * device->storage_block_size,
                             false)) {
            return false;
        }
        done += chunk;
    }
    return true;
}

bool usbStorageWriteSectors(uint32_t index, uint64_t lba, uint32_t count,
                            const uint8_t* buffer) {
    UsbDevice* device = storageDeviceAt(index);
    if (device == nullptr || buffer == nullptr || count == 0 ||
        (device->storage_block_count != 0 &&
         lba + count > device->storage_block_count)) {
        return false;
    }
    uint32_t done = 0;
    while (done < count) {
        uint32_t chunk = count - done;
        if (chunk > 128) {
            chunk = 128;
        }
        if (!scsiReadWrite10(
                *device, lba + done, chunk,
                const_cast<uint8_t*>(buffer) +
                    done * device->storage_block_size,
                true)) {
            return false;
        }
        done += chunk;
    }
    return true;
}

bool usbStorageFlush(uint32_t index) {
    UsbDevice* device = storageDeviceAt(index);
    if (device == nullptr) {
        return false;
    }
    const uint8_t command[10] = {0x35, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    return botCommand(*device, command, sizeof(command), nullptr, 0, true,
                      nullptr) == 0;
}

} // namespace sagami::kernel
