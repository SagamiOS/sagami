#pragma once

#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Vfs.hpp"

#include <stdint.h>

namespace sagami::kernel {

// Writable in-memory filesystem mounted at /tmp. Contents are lost on
// reboot; that is stated in /proc/mounts as tmpfs.
File* ramfsOpen(const char* path, uint32_t flags);
bool ramfsStat(const char* path, VfsStat& out);
bool ramfsReadDir(const char* path, uint32_t index, VfsDirEntry& out);
int32_t ramfsMkdir(const char* path);
int32_t ramfsUnlink(const char* path);
int32_t ramfsRename(const char* old_path, const char* new_path);
uint32_t ramfsUsedBytes();
uint32_t ramfsNodeCount();

} // namespace sagami::kernel
