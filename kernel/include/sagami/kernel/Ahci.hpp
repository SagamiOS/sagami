#pragma once

#include <stdint.h>

namespace sagami::kernel {

// AHCI (PCI class 0x01 subclass 0x06 prog-if 0x01) SATA driver.
//
// Scope, honestly: the first AHCI controller found is initialised by
// polling (no IRQ handler is installed, command slot 0 only). Ports with
// a SATA disk (signature 0x00000101) are IDENTIFYed and support
// READ/WRITE DMA EXT plus FLUSH CACHE EXT through a bounce buffer, so the
// caller's buffer needs no alignment or physical-contiguity guarantees.
// ATAPI devices are detected and reported but have no PACKET driver;
// port multipliers, NCQ and hot-plug after initialisation are not
// supported. Additional AHCI controllers are logged, not driven.
//
// initializeAhci() must be called after initializePhysicalMemory()
// (command lists, FIS areas and the bounce buffer come from
// allocateFrames()). All transfers are synchronous and must be called
// from normal kernel context.

struct AhciDiskInfo {
    bool present = false;
    bool atapi = false; // detected, but sector access is not implemented
    uint8_t port = 0;   // hardware port number, 0..31
    uint64_t sector_count = 0;
    uint32_t sector_size = 512;
    char model[41] = {};
    char serial[21] = {};
};

// Returns true when an AHCI controller was found and initialised,
// even if no disk is attached.
bool initializeAhci();
[[nodiscard]] bool ahciAvailable();
// Ports with a device present (SATA disks and ATAPI devices).
[[nodiscard]] uint32_t ahciDiskCount();
// Hardware port of the first usable SATA disk, or -1 when there is none.
[[nodiscard]] int32_t ahciFirstDiskPort();
[[nodiscard]] bool ahciDiskInfo(uint8_t port, AhciDiskInfo& out);

// Sector access on a SATA disk port. count may span multiple DMA
// commands internally. Buffers are count * sector_size bytes.
bool ahciReadSectors(uint8_t port, uint64_t lba, uint32_t count, uint8_t* buffer);
bool ahciWriteSectors(uint8_t port, uint64_t lba, uint32_t count, const uint8_t* buffer);
bool ahciReadSector(uint8_t port, uint64_t lba, uint8_t* buffer);
bool ahciWriteSector(uint8_t port, uint64_t lba, const uint8_t* buffer);
bool ahciFlush(uint8_t port);

} // namespace sagami::kernel
