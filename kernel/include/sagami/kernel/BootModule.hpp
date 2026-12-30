#pragma once
#include "sagami/kernel/Multiboot.hpp"
#include <stdint.h>
namespace sagami::kernel {
// Multiboot2 boot modules (GRUB module2). The first module whose
// command line contains "doom.wad" (or the first module at all) is
// exposed read-only as /doom.wad by the VFS.
void initializeBootModules(const Multiboot2Info* info);
bool bootModuleWad(uintptr_t& start, uint32_t& size);
} // namespace sagami::kernel
