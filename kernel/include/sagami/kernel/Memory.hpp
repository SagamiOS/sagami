#pragma once

#include <stddef.h>
#include <stdint.h>

namespace sagami::kernel {

void* kmalloc(size_t size);
void kfree(void* ptr);

} // namespace sagami::kernel

extern "C" {
void* memcpy(void* dest, const void* src, size_t n);
void* memset(void* s, int c, size_t n);
void memset32(uint32_t* dest, uint32_t value, size_t count);
}
