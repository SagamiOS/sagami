#pragma once

// Raw Linux x86-64 syscall wrappers for building programs that run
// under SagamiOS's Linux personality (see
// docs/linux-compatibility.md). Do not use these in native SagamiOS
// programs: the native ABI uses different numbers and registers
// (sagami_syscalls.h / unistd.h).
//
// Every wrapper returns the kernel value directly: a negative errno
// on failure, as on Linux.

static inline long linux_syscall1(long number, long arg0) {
    long result;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long linux_syscall2(long number, long arg0, long arg1) {
    long result;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0), "S"(arg1)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long linux_syscall3(long number, long arg0, long arg1, long arg2) {
    long result;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0), "S"(arg1), "d"(arg2)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long linux_syscall4(long number, long arg0, long arg1, long arg2,
                                  long arg3) {
    long result;
    register long r10 __asm__("r10") = arg3;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0), "S"(arg1), "d"(arg2), "r"(r10)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long linux_syscall5(long number, long arg0, long arg1, long arg2,
                                  long arg3, long arg4) {
    long result;
    register long r10 __asm__("r10") = arg3;
    register long r8 __asm__("r8") = arg4;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0), "S"(arg1), "d"(arg2), "r"(r10),
                       "r"(r8)
                     : "rcx", "r11", "memory");
    return result;
}

static inline long linux_syscall6(long number, long arg0, long arg1, long arg2,
                                  long arg3, long arg4, long arg5) {
    long result;
    register long r10 __asm__("r10") = arg3;
    register long r8 __asm__("r8") = arg4;
    register long r9 __asm__("r9") = arg5;
    __asm__ volatile("syscall"
                     : "=a"(result)
                     : "a"(number), "D"(arg0), "S"(arg1), "d"(arg2), "r"(r10),
                       "r"(r8), "r"(r9)
                     : "rcx", "r11", "memory");
    return result;
}

// Syscall numbers (x86-64) for the subset SagamiOS implements.
#define LINUX_SYS_read 0
#define LINUX_SYS_write 1
#define LINUX_SYS_open 2
#define LINUX_SYS_close 3
#define LINUX_SYS_stat 4
#define LINUX_SYS_fstat 5
#define LINUX_SYS_lstat 6
#define LINUX_SYS_poll 7
#define LINUX_SYS_lseek 8
#define LINUX_SYS_mmap 9
#define LINUX_SYS_mprotect 10
#define LINUX_SYS_munmap 11
#define LINUX_SYS_brk 12
#define LINUX_SYS_rt_sigaction 13
#define LINUX_SYS_rt_sigprocmask 14
#define LINUX_SYS_ioctl 16
#define LINUX_SYS_pread64 17
#define LINUX_SYS_pwrite64 18
#define LINUX_SYS_readv 19
#define LINUX_SYS_writev 20
#define LINUX_SYS_access 21
#define LINUX_SYS_pipe 22
#define LINUX_SYS_sched_yield 24
#define LINUX_SYS_dup 32
#define LINUX_SYS_dup2 33
#define LINUX_SYS_nanosleep 35
#define LINUX_SYS_getpid 39
#define LINUX_SYS_exit 60
#define LINUX_SYS_kill 62
#define LINUX_SYS_uname 63
#define LINUX_SYS_fcntl 72
#define LINUX_SYS_ftruncate 77
#define LINUX_SYS_getcwd 79
#define LINUX_SYS_chdir 80
#define LINUX_SYS_rename 82
#define LINUX_SYS_mkdir 83
#define LINUX_SYS_unlink 87
#define LINUX_SYS_readlink 89
#define LINUX_SYS_umask 95
#define LINUX_SYS_getuid 102
#define LINUX_SYS_getgid 104
#define LINUX_SYS_geteuid 107
#define LINUX_SYS_getegid 108
#define LINUX_SYS_getppid 110
#define LINUX_SYS_arch_prctl 158
#define LINUX_SYS_gettid 186
#define LINUX_SYS_time 201
#define LINUX_SYS_futex 202
#define LINUX_SYS_getdents64 217
#define LINUX_SYS_set_tid_address 218
#define LINUX_SYS_clock_gettime 228
#define LINUX_SYS_exit_group 231
#define LINUX_SYS_openat 257
#define LINUX_SYS_newfstatat 262
#define LINUX_SYS_unlinkat 263
#define LINUX_SYS_readlinkat 267
#define LINUX_SYS_faccessat 269
#define LINUX_SYS_set_robust_list 273
#define LINUX_SYS_dup3 292
#define LINUX_SYS_pipe2 293
#define LINUX_SYS_prlimit64 302
#define LINUX_SYS_getrandom 318
#define LINUX_SYS_memfd_create 319
#define LINUX_SYS_statx 332
