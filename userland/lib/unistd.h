#pragma once

// Minimal POSIX-flavoured declarations for native SagamiOS programs,
// layered on the native syscall ABI (sagami_syscalls.h). This is not
// a full libc: there is no errno variable (wrappers return the
// negative errno, like the kernel), no stdio, and only the calls the
// kernel actually implements are declared.
//
// Programs built for the Linux personality should not include this
// header; they use a real Linux libc, or linux_syscall.h for raw
// syscalls. See docs/linux-compatibility.md.

#include <stddef.h>

#include "sagami_syscalls.h"

typedef long ssize_t;
typedef int pid_t;
typedef unsigned int uid_t;
typedef unsigned int gid_t;
typedef long off_t;
typedef unsigned int mode_t;

#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

// open() flags; the create/trunc/append bits match the kernel's.
#define O_RDONLY 00000000
#define O_WRONLY 00000001
#define O_RDWR 00000002
#define O_CREAT 00000100
#define O_EXCL 00000200
#define O_TRUNC 00001000
#define O_APPEND 00002000
#define O_NONBLOCK 00004000
#define O_DIRECTORY 00200000
#define O_CLOEXEC 02000000

static inline ssize_t read(int fd, void* buffer, size_t count) {
    return sagami_read(fd, (char*)buffer, (int)count);
}

static inline ssize_t write(int fd, const void* buffer, size_t count) {
    return sagami_write(fd, (const char*)buffer, (int)count);
}

static inline int open(const char* path, int flags, ...) {
    return sagami_open(path, flags);
}

static inline int close(int fd) {
    return sagami_close(fd);
}

static inline off_t lseek(int fd, off_t offset, int whence) {
    return sagami_lseek(fd, (int)offset, whence);
}

static inline int dup(int fd) {
    return sagami_dup(fd);
}

static inline int pipe(int fds[2]) {
    return sagami_pipe(fds);
}

static inline pid_t getpid(void) {
    return sagami_getpid();
}

static inline uid_t getuid(void) {
    return (uid_t)sagami_getuid();
}

static inline uid_t geteuid(void) {
    return (uid_t)sagami_getuid();
}

static inline gid_t getgid(void) {
    return (gid_t)sagami_getgid();
}

static inline gid_t getegid(void) {
    return (gid_t)sagami_getgid();
}

static inline int access(const char* path, int mode) {
    return sagami_access(path, mode);
}

static inline int mkdir(const char* path, mode_t mode) {
    (void)mode;
    return sagami_mkdir(path);
}

static inline int unlink(const char* path) {
    return sagami_unlink(path);
}

static inline int rmdir(const char* path) {
    return sagami_unlink(path);
}

static inline int rename(const char* old_path, const char* new_path) {
    return sagami_rename(old_path, new_path);
}

static inline mode_t umask(mode_t mask) {
    return (mode_t)sagami_umask((int)mask);
}

static inline unsigned int sleep(unsigned int seconds) {
    sagami_sleep((int)seconds * 1000);
    return 0;
}

static inline int usleep(unsigned int microseconds) {
    return sagami_sleep((int)(microseconds / 1000));
}

static inline int sched_yield(void) {
    return sagami_yield();
}

static inline _Noreturn void _exit(int status) {
    sagami_syscall3(1, status, 0, 0);
    for (;;) {
    }
}
