#pragma once

#include <stdint.h>
#include <stddef.h>

namespace sagami::kernel {

void initializeFat32();
bool fat32Stat(const char* path, bool& out_exists, bool& out_is_dir, uint32_t& out_size);
bool fat32ReadDir(const char* path, uint32_t index, char* out_name, bool& out_is_dir, uint32_t& out_size);
bool fat32ReadFile(const char* path, char* buffer, uint32_t max_size, uint32_t& out_size);
// Streaming read at an offset, so files larger than any fixed
// kernel buffer (theme files, executables on /disk) can be read
// in chunks. Returns the number of bytes read in out_size.
bool fat32ReadFileAt(const char* path, uint32_t offset, char* buffer,
                     uint32_t max_size, uint32_t& out_size);

} // namespace sagami::kernel
