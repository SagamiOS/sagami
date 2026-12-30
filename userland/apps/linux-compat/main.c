// Raw Linux-ABI test program for the SagamiOS Linux personality.
//
// Built with the host compiler as a static Linux ELF (ET_DYN PIE by
// default, or ET_EXEC linked into the user window) and embedded as
// the init program by run-qemu.sh. It uses no libc: every check goes
// through linux_syscall.h so a failure points at one syscall.
//
// Each check prints "linux-compat: PASS <name>" or FAIL; the last
// line is "linux-compat: ALL PASS" when everything passed, and the
// exit code is the number of failures.

#include "../../lib/linux_syscall.h"

typedef unsigned long size_t;

void* memcpy(void* destination, const void* source, size_t length) {
    char* out = (char*)destination;
    const char* in = (const char*)source;
    for (size_t i = 0; i < length; ++i) {
        out[i] = in[i];
    }
    return destination;
}

size_t strlen(const char* text) {
    size_t length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length;
}

void* memset(void* destination, int value, size_t length) {
    char* out = (char*)destination;
    for (size_t i = 0; i < length; ++i) {
        out[i] = (char)value;
    }
    return destination;
}

static int failures;

static long sys_write(int fd, const char* text, long length) {
    return linux_syscall3(LINUX_SYS_write, fd, (long)text, length);
}

static long text_length(const char* text) {
    long length = 0;
    while (text[length] != '\0') {
        ++length;
    }
    return length;
}

static void print(const char* text) {
    sys_write(1, text, text_length(text));
}

static void check(const char* name, int condition) {
    print(condition ? "linux-compat: PASS " : "linux-compat: FAIL ");
    print(name);
    print("\n");
    if (!condition) {
        ++failures;
    }
}

static int text_equal(const char* lhs, const char* rhs) {
    for (long i = 0;; ++i) {
        if (lhs[i] != rhs[i]) {
            return 0;
        }
        if (lhs[i] == '\0') {
            return 1;
        }
    }
}

static int contains(const char* haystack, long haystack_length,
                    const char* needle) {
    const long needle_length = text_length(needle);
    for (long i = 0; i + needle_length <= haystack_length; ++i) {
        long j = 0;
        while (j < needle_length && haystack[i + j] == needle[j]) {
            ++j;
        }
        if (j == needle_length) {
            return 1;
        }
    }
    return 0;
}

struct linux_stat {
    unsigned long dev;
    unsigned long ino;
    unsigned long nlink;
    unsigned int mode;
    unsigned int uid;
    unsigned int gid;
    unsigned int pad0;
    unsigned long rdev;
    long size;
    long blksize;
    long blocks;
    long atime;
    unsigned long atime_nsec;
    long mtime;
    unsigned long mtime_nsec;
    long ctime;
    unsigned long ctime_nsec;
    long reserved[3];
};

static char buffer[4096];
static char buffer2[4096];

long linux_test_main(long* stack) {
    failures = 0;
    print("linux-compat: start\n");

    // Initial stack: argc, argv, envp, auxv.
    const long argc = stack[0];
    char** argv = (char**)(stack + 1);
    char** envp = argv + argc + 1;
    long* auxv = (long*)envp;
    while (*auxv != 0) {
        ++auxv;
    }
    ++auxv; // first auxv pair
    long at_pagesz = 0;
    long at_phdr = 0;
    long at_entry = 0;
    long at_random = 0;
    long at_uid = -1;
    for (long i = 0; auxv[i] != 0; i += 2) {
        if (auxv[i] == 6) at_pagesz = auxv[i + 1];
        if (auxv[i] == 3) at_phdr = auxv[i + 1];
        if (auxv[i] == 9) at_entry = auxv[i + 1];
        if (auxv[i] == 25) at_random = auxv[i + 1];
        if (auxv[i] == 11) at_uid = auxv[i + 1];
    }
    int has_path = 0;
    for (long i = 0; envp[i] != 0; ++i) {
        if (contains(envp[i], text_length(envp[i]), "PATH=")) {
            has_path = 1;
        }
    }
    check("argc-argv", argc >= 1 && argv[0] != 0 && argv[0][0] != '\0');
    check("envp", has_path);
    check("auxv", at_pagesz == 4096 && at_phdr != 0 && at_entry != 0 &&
                      at_random != 0 && at_uid == 0);

    // Identity.
    const long pid = linux_syscall1(LINUX_SYS_getpid, 0);
    check("getpid", pid > 0);
    check("getuid-gid",
          linux_syscall1(LINUX_SYS_getuid, 0) == 0 &&
              linux_syscall1(LINUX_SYS_getgid, 0) == 0 &&
              linux_syscall1(LINUX_SYS_geteuid, 0) == 0 &&
              linux_syscall1(LINUX_SYS_gettid, 0) == pid &&
              linux_syscall1(LINUX_SYS_getppid, 0) == 1);

    // uname: six 65-byte fields.
    char utsname[6 * 65];
    memset(utsname, 0, sizeof(utsname));
    check("uname", linux_syscall1(LINUX_SYS_uname, (long)utsname) == 0 &&
                       text_equal(utsname, "Linux") &&
                       text_equal(utsname + 4 * 65, "x86_64"));

    // brk heap.
    const long brk0 = linux_syscall1(LINUX_SYS_brk, 0);
    const long brk1 = linux_syscall1(LINUX_SYS_brk, brk0 + 8192);
    int brk_ok = brk0 != 0 && brk1 == brk0 + 8192;
    if (brk_ok) {
        char* heap = (char*)brk0;
        heap[0] = 'x';
        heap[8191] = 'y';
        brk_ok = heap[0] == 'x' && heap[8191] == 'y';
        linux_syscall1(LINUX_SYS_brk, brk0);
    }
    check("brk", brk_ok);

    // Anonymous mmap + mprotect + munmap.
    const long mapping = linux_syscall6(LINUX_SYS_mmap, 0, 8192, 3 /*RW*/,
                                        0x22 /*PRIVATE|ANON*/, -1, 0);
    int mmap_ok = mapping > 0;
    if (mmap_ok) {
        char* memory = (char*)mapping;
        memory[0] = 'a';
        memory[8191] = 'b';
        mmap_ok = memory[0] == 'a' && memory[8191] == 'b' && memory[100] == 0;
        mmap_ok = mmap_ok &&
                  linux_syscall3(LINUX_SYS_mprotect, mapping, 8192, 1) == 0 &&
                  linux_syscall3(LINUX_SYS_mprotect, mapping, 8192, 3) == 0;
        memory[0] = 'c';
        mmap_ok = mmap_ok && memory[0] == 'c' &&
                  linux_syscall2(LINUX_SYS_munmap, mapping, 8192) == 0;
    }
    check("mmap-mprotect-munmap", mmap_ok);

    // openat + read + fstat + lseek on a VFS file.
    const long fd = linux_syscall4(LINUX_SYS_openat, -100,
                                   (long)"/etc/os-release", 0, 0);
    int file_ok = fd >= 0;
    if (file_ok) {
        const long count = linux_syscall3(LINUX_SYS_read, fd, (long)buffer,
                                          sizeof(buffer));
        file_ok = count > 0 && contains(buffer, count, "SagamiOS");
        struct linux_stat stat;
        memset(&stat, 0, sizeof(stat));
        file_ok = file_ok &&
                  linux_syscall2(LINUX_SYS_fstat, fd, (long)&stat) == 0 &&
                  (stat.mode & 0170000) == 0100000 && stat.size > 0;
        file_ok = file_ok &&
                  linux_syscall3(LINUX_SYS_lseek, fd, 0, 0) == 0 &&
                  linux_syscall3(LINUX_SYS_read, fd, (long)buffer2, 4) == 4;
        file_ok = file_ok && linux_syscall1(LINUX_SYS_close, fd) == 0;
    }
    check("openat-read-fstat-lseek", file_ok);

    // newfstatat on a directory and on stdout (character device).
    struct linux_stat stat;
    memset(&stat, 0, sizeof(stat));
    check("newfstatat-dir",
          linux_syscall4(LINUX_SYS_newfstatat, -100, (long)"/etc",
                         (long)&stat, 0) == 0 &&
              (stat.mode & 0170000) == 0040000);
    memset(&stat, 0, sizeof(stat));
    check("fstat-stdout",
          linux_syscall2(LINUX_SYS_fstat, 1, (long)&stat) == 0 &&
              (stat.mode & 0170000) == 0020000);

    // Writable /tmp file: create, write, seek, read back, unlink.
    const long tmp_fd = linux_syscall4(
        LINUX_SYS_openat, -100, (long)"/tmp/linux-compat.txt",
        0100 | 01000 | 02 /*CREAT|TRUNC|RDWR*/, 0644);
    int tmp_ok = tmp_fd >= 0;
    if (tmp_ok) {
        tmp_ok = linux_syscall3(LINUX_SYS_write, tmp_fd, (long)"hello-linux",
                                11) == 11 &&
                 linux_syscall3(LINUX_SYS_lseek, tmp_fd, 0, 0) == 0 &&
                 linux_syscall3(LINUX_SYS_read, tmp_fd, (long)buffer,
                                sizeof(buffer)) == 11 &&
                 contains(buffer, 11, "hello-linux");
        tmp_ok = tmp_ok && linux_syscall1(LINUX_SYS_close, tmp_fd) == 0 &&
                 linux_syscall3(LINUX_SYS_unlinkat, -100,
                                (long)"/tmp/linux-compat.txt", 0) == 0;
    }
    check("tmp-create-write-read-unlink", tmp_ok);

    // getcwd / chdir / relative open.
    char cwd[128];
    memset(cwd, 0, sizeof(cwd));
    int cwd_ok = linux_syscall2(LINUX_SYS_getcwd, (long)cwd, sizeof(cwd)) > 0 &&
                 text_equal(cwd, "/") &&
                 linux_syscall1(LINUX_SYS_chdir, (long)"/tmp") == 0;
    if (cwd_ok) {
        memset(cwd, 0, sizeof(cwd));
        cwd_ok = linux_syscall2(LINUX_SYS_getcwd, (long)cwd, sizeof(cwd)) > 0 &&
                 text_equal(cwd, "/tmp");
        const long rel_fd = linux_syscall4(LINUX_SYS_openat, -100,
                                           (long)"relative.txt",
                                           0100 | 01000 | 02, 0644);
        cwd_ok = cwd_ok && rel_fd >= 0;
        if (rel_fd >= 0) {
            linux_syscall1(LINUX_SYS_close, rel_fd);
            linux_syscall3(LINUX_SYS_unlinkat, -100, (long)"relative.txt", 0);
        }
        cwd_ok = cwd_ok && linux_syscall1(LINUX_SYS_chdir, (long)"/") == 0;
    }
    check("getcwd-chdir-relative", cwd_ok);

    // Directory reading.
    const long dir_fd = linux_syscall4(LINUX_SYS_openat, -100, (long)"/etc",
                                       0200000 /*DIRECTORY*/, 0);
    int dir_ok = dir_fd >= 0;
    if (dir_ok) {
        const long count = linux_syscall3(LINUX_SYS_getdents64, dir_fd,
                                          (long)buffer, sizeof(buffer));
        dir_ok = count > 0 && contains(buffer, count, "os-release") &&
                 contains(buffer, count, ".");
        linux_syscall1(LINUX_SYS_close, dir_fd);
    }
    check("getdents64", dir_ok);

    // pipe2 + poll + dup2.
    int pipe_fds[2] = {-1, -1};
    int pipe_ok = linux_syscall2(LINUX_SYS_pipe2, (long)pipe_fds, 0) == 0;
    if (pipe_ok) {
        pipe_ok = linux_syscall3(LINUX_SYS_write, pipe_fds[1], (long)"ping",
                                 4) == 4;
        struct {
            int fd;
            short events;
            short revents;
        } poll_fd = {pipe_fds[0], 1 /*POLLIN*/, 0};
        pipe_ok = pipe_ok &&
                  linux_syscall3(LINUX_SYS_poll, (long)&poll_fd, 1, 0) == 1 &&
                  (poll_fd.revents & 1) != 0;
        const long dup_fd =
            linux_syscall2(LINUX_SYS_dup2, pipe_fds[0], 9);
        pipe_ok = pipe_ok && dup_fd == 9 &&
                  linux_syscall3(LINUX_SYS_read, 9, (long)buffer,
                                 sizeof(buffer)) == 4 &&
                  contains(buffer, 4, "ping");
        linux_syscall1(LINUX_SYS_close, 9);
        linux_syscall1(LINUX_SYS_close, pipe_fds[0]);
        linux_syscall1(LINUX_SYS_close, pipe_fds[1]);
    }
    check("pipe2-poll-dup2", pipe_ok);

    // writev.
    struct {
        const char* base;
        long length;
    } iov[2] = {{"writev-", 7}, {"ok\n", 3}};
    check("writev", linux_syscall3(LINUX_SYS_writev, 1, (long)iov, 2) == 10);

    // fcntl F_GETFL / F_SETFL.
    const long fl = linux_syscall3(LINUX_SYS_fcntl, 1, 3 /*F_GETFL*/, 0);
    check("fcntl", fl >= 0 &&
                       linux_syscall3(LINUX_SYS_fcntl, 1, 4 /*F_SETFL*/,
                                      fl | 04000 /*O_NONBLOCK*/) == 0);

    // ioctl on a non-terminal reports ENOTTY.
    check("ioctl-enotty",
          linux_syscall3(LINUX_SYS_ioctl, 1, 0x5401 /*TCGETS*/,
                         (long)buffer) == -25);

    // arch_prctl FS base (TLS) round-trip.
    static char fs_block[64] __attribute__((aligned(16)));
    long fs_value = 0;
    int fs_ok = linux_syscall2(LINUX_SYS_arch_prctl, 0x1002 /*SET_FS*/,
                               (long)fs_block) == 0 &&
                linux_syscall2(LINUX_SYS_arch_prctl, 0x1003 /*GET_FS*/,
                               (long)&fs_value) == 0 &&
                fs_value == (long)fs_block;
    if (fs_ok) {
        *(long*)fs_block = 0x1234;
        long via_fs = 0;
        __asm__ volatile("mov %%fs:0, %0" : "=r"(via_fs));
        fs_ok = via_fs == 0x1234;
        linux_syscall2(LINUX_SYS_arch_prctl, 0x1002, 0);
    }
    check("arch-prctl-fs", fs_ok);

    // Signal bookkeeping calls libc startup makes.
    struct {
        unsigned long handler;
        unsigned long flags;
        unsigned long restorer;
        unsigned long mask;
    } action = {1 /*SIG_IGN*/, 0, 0, 0};
    struct {
        unsigned long handler;
        unsigned long flags;
        unsigned long restorer;
        unsigned long mask;
    } old_action;
    memset(&old_action, 0, sizeof(old_action));
    unsigned long mask = 0;
    unsigned long old_mask = 0;
    check("rt-sigaction-procmask",
          linux_syscall4(LINUX_SYS_rt_sigaction, 10 /*SIGUSR1*/,
                         (long)&action, (long)&old_action, 8) == 0 &&
              linux_syscall4(LINUX_SYS_rt_sigprocmask, 0 /*SIG_BLOCK*/,
                             (long)&mask, (long)&old_mask, 8) == 0);

    // Thread bookkeeping stubs.
    static int tid_slot;
    static char robust_head[24];
    check("set-tid-robust",
          linux_syscall1(LINUX_SYS_set_tid_address, (long)&tid_slot) == pid &&
              linux_syscall2(LINUX_SYS_set_robust_list, (long)robust_head,
                             24) == 0);

    // prlimit64: NOFILE matches the descriptor table.
    unsigned long rlimit[2] = {0, 0};
    check("prlimit64",
          linux_syscall4(LINUX_SYS_prlimit64, 0, 7 /*RLIMIT_NOFILE*/, 0,
                         (long)rlimit) == 0 &&
              rlimit[0] == 32);

    // readlinkat /proc/self/exe.
    memset(buffer, 0, sizeof(buffer));
    const long link_length = linux_syscall4(
        LINUX_SYS_readlinkat, -100, (long)"/proc/self/exe", (long)buffer,
        sizeof(buffer) - 1);
    check("readlinkat-proc-self-exe",
          link_length > 1 && buffer[0] == '/');

    // clock_gettime + nanosleep + getrandom + time.
    long timespec[2] = {0, 0};
    long sleep_request[2] = {0, 1000000};
    check("clock-nanosleep-random",
          linux_syscall2(LINUX_SYS_clock_gettime, 1 /*MONOTONIC*/,
                         (long)timespec) == 0 &&
              linux_syscall2(LINUX_SYS_nanosleep, (long)sleep_request, 0) ==
                  0 &&
              linux_syscall3(LINUX_SYS_getrandom, (long)buffer, 16, 0) ==
                  16 &&
              linux_syscall1(LINUX_SYS_time, 0) > 1700000000);

    // memfd + ftruncate + shared mmap.
    const long memfd = linux_syscall2(LINUX_SYS_memfd_create, (long)"test", 0);
    int memfd_ok = memfd >= 0;
    if (memfd_ok) {
        memfd_ok = linux_syscall2(LINUX_SYS_ftruncate, memfd, 4096) == 0;
        const long shared = linux_syscall6(LINUX_SYS_mmap, 0, 4096, 3,
                                           1 /*MAP_SHARED*/, memfd, 0);
        memfd_ok = memfd_ok && shared > 0;
        if (shared > 0) {
            ((char*)shared)[0] = 'm';
            memfd_ok = memfd_ok && ((char*)shared)[0] == 'm' &&
                       linux_syscall2(LINUX_SYS_munmap, shared, 4096) == 0;
        }
        linux_syscall1(LINUX_SYS_close, memfd);
    }
    check("memfd-mmap-shared", memfd_ok);

    // statx.
    char statx_buffer[256];
    memset(statx_buffer, 0, sizeof(statx_buffer));
    check("statx",
          linux_syscall5(LINUX_SYS_statx, -100, (long)"/etc/os-release", 0,
                         0x7FF, (long)statx_buffer) == 0 &&
              *(unsigned int*)statx_buffer == 0x7FF);

    // Unsupported calls say so honestly.
    check("enosys-fork", linux_syscall1(57 /*fork*/, 0) == -38);
    check("enosys-unknown", linux_syscall1(9999, 0) == -38);
    check("enoent", linux_syscall4(LINUX_SYS_openat, -100,
                                   (long)"/etc/does-not-exist", 0, 0) == -2);

    if (failures == 0) {
        print("linux-compat: ALL PASS\n");
    } else {
        print("linux-compat: FAILURES\n");
    }
    return failures;
}

__attribute__((naked)) void _start(void) {
    __asm__ volatile(
        "mov %%rsp, %%rdi\n"
        "call linux_test_main\n"
        "mov %%rax, %%rdi\n"
        "mov $231, %%rax\n" // exit_group
        "syscall\n"
        "hlt\n" ::: "memory");
}
