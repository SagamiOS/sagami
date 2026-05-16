#pragma once
#include <stdint.h>

namespace sagami::kernel {

struct InterruptFrame {
    uint32_t gs;
    uint32_t fs;
    uint32_t es;
    uint32_t ds;
    uint32_t edi;
    uint32_t esi;
    uint32_t ebp;
    uint32_t esp_ignored; // Pushed by pusha
    uint32_t ebx;
    uint32_t edx;
    uint32_t ecx;
    uint32_t eax;
    uint32_t vector;
    uint32_t error;
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
    // These are only present when switching from ring 3 to ring 0
    uint32_t user_esp;
    uint32_t user_ss;
} __attribute__((packed));

} // namespace sagami::kernel
