#pragma once

#include <stdint.h>
#include <stddef.h>

namespace sagami::kernel {

void initializeAta();
bool ataReadSector(uint32_t lba, uint8_t* buffer);
bool ataWriteSector(uint32_t lba, const uint8_t* buffer);
bool ataHasRealDisk();

} // namespace sagami::kernel
