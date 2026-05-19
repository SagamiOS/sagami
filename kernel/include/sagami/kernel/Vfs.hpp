#pragma once

#include "sagami/kernel/File.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class VfsNodeType : uint32_t {
    Missing = 0,
    File = 1,
    Directory = 2,
    Device = 3,
};

struct VfsStat {
    VfsNodeType type = VfsNodeType::Missing;
    uint32_t size = 0;
    uint32_t mode = 0;
};

struct VfsDirEntry {
    char name[32] {};
    VfsNodeType type = VfsNodeType::Missing;
    uint32_t size = 0;
};

void initializeVfs();
void registerDevice(const char* path, File* device_file);
File* vfsOpen(const char* path, uint32_t flags);
bool vfsStat(const char* path, VfsStat& out);
bool vfsReadDir(const char* path, uint32_t index, VfsDirEntry& out);

} // namespace sagami::kernel
