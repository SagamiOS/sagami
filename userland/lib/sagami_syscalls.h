#pragma once

static inline int sagami_syscall3(int number, int arg0, int arg1, int arg2) {
    int result;
    __asm__ volatile(
        "int $0x80"
        : "=a"(result)
        : "a"(number), "b"(arg0), "c"(arg1), "d"(arg2)
        : "memory");
    return result;
}

static inline int sagami_write(int fd, const char* text, int length) {
    return sagami_syscall3(2, fd, (int)text, length);
}

static inline int sagami_mmap(void* address, int length, int fd) {
    return sagami_syscall3(3, (int)address, length, fd);
}

static inline int sagami_poll(int fd) {
    return sagami_syscall3(4, fd, 0, 0);
}

static inline int sagami_open(const char* path, int flags) {
    return sagami_syscall3(6, (int)path, flags, 0);
}

static inline int sagami_close(int fd) {
    return sagami_syscall3(7, fd, 0, 0);
}

static inline int sagami_read(int fd, char* buffer, int length) {
    return sagami_syscall3(9, fd, (int)buffer, length);
}

static inline int sagami_memfd_create(int size) {
    return sagami_syscall3(8, size, 0, 0);
}

static inline int sagami_ftruncate(int fd, int size) {
    return sagami_syscall3(13, fd, size, 0);
}

struct sagami_system_info {
    unsigned int uptime_seconds;
    unsigned int total_memory_kib;
    unsigned int used_memory_kib;
    unsigned short year;
    unsigned char month;
    unsigned char day;
    unsigned char hour;
    unsigned char minute;
    unsigned char second;
};

static inline int sagami_system_info(struct sagami_system_info* info) {
    return sagami_syscall3(14, (int)info, 0, 0);
}

static inline int sagami_reboot(void) {
    return sagami_syscall3(15, 0, 0, 0);
}

static inline int sagami_shutdown(void) {
    return sagami_syscall3(16, 0, 0, 0);
}
