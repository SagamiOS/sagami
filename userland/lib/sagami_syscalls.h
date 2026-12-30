#pragma once

// Syscall ABI: number in rax, arguments in rbx, r10, rdx. The second
// argument uses r10 because SYSCALL overwrites rcx with the return
// address. SYSCALL also clobbers r11.
static inline long sagami_syscall3(long number, long arg0, long arg1, long arg2) {
    long result;
    register long r10 __asm__("r10") = arg1;
    __asm__ volatile(
        "syscall"
        : "=a"(result)
        : "a"(number), "b"(arg0), "r"(r10), "d"(arg2)
        : "rcx", "r11", "memory");
    return result;
}

static inline int sagami_write(int fd, const char* text, int length) {
    return (int)sagami_syscall3(2, fd, (long)text, length);
}

static inline int sagami_mmap(void* address, int length, int fd) {
    return (int)sagami_syscall3(3, (long)address, length, fd);
}

static inline int sagami_poll(int fd) {
    return (int)sagami_syscall3(4, fd, 0, 0);
}

static inline int sagami_open(const char* path, int flags) {
    return (int)sagami_syscall3(6, (long)path, flags, 0);
}

static inline int sagami_close(int fd) {
    return (int)sagami_syscall3(7, fd, 0, 0);
}

static inline int sagami_read(int fd, char* buffer, int length) {
    return (int)sagami_syscall3(9, fd, (long)buffer, length);
}

static inline int sagami_memfd_create(int size) {
    return (int)sagami_syscall3(8, size, 0, 0);
}

static inline int sagami_ftruncate(int fd, int size) {
    return (int)sagami_syscall3(13, fd, size, 0);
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
    unsigned int page_total;
    unsigned int page_used;
    unsigned int page_free;
    unsigned int process_count;
};

static inline int sagami_system_info(struct sagami_system_info* info) {
    return (int)sagami_syscall3(14, (long)info, 0, 0);
}

static inline int sagami_reboot(void) {
    return (int)sagami_syscall3(15, 0, 0, 0);
}

static inline int sagami_shutdown(void) {
    return (int)sagami_syscall3(16, 0, 0, 0);
}

struct sagami_process_info {
    unsigned int index;
    unsigned int pid;
    unsigned int memory_kib;
    unsigned int priority;
    char name[24];
    char state[16];
};

static inline int sagami_process_info(struct sagami_process_info* info) {
    return (int)sagami_syscall3(17, (long)info, 0, 0);
}

static inline int sagami_sleep(int milliseconds) {
    return (int)sagami_syscall3(18, milliseconds, 0, 0);
}

static inline int sagami_kill(int pid) {
    return (int)sagami_syscall3(19, pid, 0, 0);
}

static inline int sagami_waitpid(int pid) {
    return (int)sagami_syscall3(20, pid, 0, 0);
}

struct sagami_stat {
    unsigned int type;
    unsigned int size;
    unsigned int mode;
};

struct sagami_dir_entry {
    char name[32];
    unsigned int type;
    unsigned int size;
};

static inline int sagami_stat(const char* path, struct sagami_stat* out) {
    return (int)sagami_syscall3(21, (long)path, (long)out, 0);
}

static inline int sagami_readdir(const char* path, int index, struct sagami_dir_entry* out) {
    return (int)sagami_syscall3(22, (long)path, index, (long)out);
}

static inline int sagami_mkdir(const char* path) {
    return (int)sagami_syscall3(24, (long)path, 0, 0);
}

static inline int sagami_unlink(const char* path) {
    return (int)sagami_syscall3(25, (long)path, 0, 0);
}

static inline int sagami_rename(const char* old_path, const char* new_path) {
    return (int)sagami_syscall3(26, (long)old_path, (long)new_path, 0);
}

static inline int sagami_getpid(void) {
    return (int)sagami_syscall3(27, 0, 0, 0);
}

static inline int sagami_dup(int fd) {
    return (int)sagami_syscall3(28, fd, 0, 0);
}

static inline int sagami_access(const char* path, int mode) {
    return (int)sagami_syscall3(29, (long)path, mode, 0);
}

static inline int sagami_getuid(void) {
    return (int)sagami_syscall3(30, 0, 0, 0);
}

static inline int sagami_getgid(void) {
    return (int)sagami_syscall3(31, 0, 0, 0);
}

static inline int sagami_yield(void) {
    return (int)sagami_syscall3(32, 0, 0, 0);
}

static inline int sagami_getrandom(void* buffer, int length) {
    return (int)sagami_syscall3(33, (long)buffer, length, 0);
}

static inline int sagami_umask(int mask) {
    return (int)sagami_syscall3(34, mask, 0, 0);
}

static inline int sagami_lseek(int fd, int offset, int whence) {
    return (int)sagami_syscall3(35, fd, offset, whence);
}

static inline int sagami_pipe(int fds[2]) {
    return (int)sagami_syscall3(36, (long)fds, 0, 0);
}

static inline long sagami_clock_ms(void) {
    return sagami_syscall3(23, 0, 0, 0);
}

// Pending desktop launch of a bundled Python app: app index or -1.
static inline int sagami_python_app_launch(void) {
    return (int)sagami_syscall3(37, 0, 0, 0);
}

// Page permissions: prot 1 read, 2 write, 4 exec (writable pages
// stay non-executable). Used by the Win32 PE loader.
static inline int sagami_mprotect(void* address, int length, int prot) {
    return (int)sagami_syscall3(38, (long)address, length, prot);
}

// Set this process's user GS base (0 clears it). The Win32 runtime
// points GS at a TEB block while a PE program runs.
static inline int sagami_set_user_gs_base(void* address) {
    return (int)sagami_syscall3(39, (long)address, 0, 0);
}
