#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

void initializeVfs();
void registerDevice(const char* path, File* device_file);
File* vfsOpen(const char* path, uint32_t flags);

} // namespace sagami::kernel
