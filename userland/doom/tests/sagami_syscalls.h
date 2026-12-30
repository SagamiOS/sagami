#pragma once
/* Host stub: console writes go to host stdout via write(2) number 1. */
static inline long sagami_syscall3(long n, long a, long b, long c) {
    (void)b; (void)c;
    if (n == 1) { /* exit: leave the host process with the status */
        long r; __asm__ volatile("syscall" : "=a"(r) : "a"(60L), "D"(a) : "rcx", "r11", "memory");
        (void)r;
    }
    return -38;
}
static inline int sagami_write(int fd, const char* text, int length) {
    (void)fd;
    long r; __asm__ volatile("syscall" : "=a"(r) : "a"(1L), "D"(1L), "S"(text), "d"((long)length) : "rcx", "r11", "memory");
    return (int)r;
}
static inline int sagami_sleep(int ms) { (void)ms; return 0; }
struct sagami_system_info { unsigned int uptime_seconds; unsigned int total_memory_kib; unsigned int used_memory_kib; unsigned short year; unsigned char month, day, hour, minute, second; unsigned int page_total, page_used, page_free, process_count; };
static inline int sagami_system_info(struct sagami_system_info* i) { (void)i; return -1; }
