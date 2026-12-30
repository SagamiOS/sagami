# Linux Compatibility

SagamiOS can run statically linked Linux x86-64 programs alongside
native programs. A Linux program runs with the Linux syscall ABI
(number in `rax`, arguments in `rdi`/`rsi`/`rdx`/`r10`/`r8`/`r9`,
negative errno returns); a native program keeps the original SagamiOS
ABI. The two number spaces overlap (Linux `write` is 1, native `exit`
is 1), so the personality is per-process and decided when the ELF
image is loaded.

This is a compatibility layer, not a Linux kernel: one address space,
no `fork`/`execve`/threads yet, no signal delivery, and no dynamic
linking. Unsupported syscalls return `-ENOSYS` (and are logged to the
serial console, capped) instead of pretending to work.

## Which images run

| Image | Runs? | Notes |
| --- | --- | --- |
| `ET_DYN` static PIE, no `PT_INTERP` | Yes | Relocated to load bias `0x40000000`. Always Linux personality. |
| `ET_EXEC` static, linked in the user window | Yes | Link with e.g. `-Wl,-Ttext-segment=0x40000000`. Linux personality when the image carries `PT_NOTE`, `PT_TLS` or `PT_GNU_RELRO` (host linkers emit these; the native linker scripts do not). |
| `ET_EXEC` at the classic Linux address `0x400000` | No | Below the user window; mapping it would replace kernel identity pages. Rejected at load. |
| Dynamic (`PT_INTERP` present) | No | Rejected at load with `UnsupportedInterpreter`; there is no runtime linker yet. |
| Native SagamiOS ELF | Yes | Unchanged native ABI. |

Verified in QEMU with the host compiler:

- a raw-syscall test program (`userland/apps/linux-compat/main.c`,
  ~30 checks) as both static PIE and `ET_EXEC` — all checks pass;
- a glibc static-PIE program (`gcc -static-pie`, printf/malloc/fopen)
  — runs, including libc startup, TLS setup and stdio.

```sh
./userland/apps/linux-compat/run-qemu.sh pie    # raw syscalls, ET_DYN
./userland/apps/linux-compat/run-qemu.sh exec   # raw syscalls, ET_EXEC
./userland/apps/linux-compat/run-qemu.sh hello  # glibc static PIE
```

The script builds the test ELF, swaps it in for the terminal ELF the
Makefile embeds as the init program, boots the ISO headless, checks
the serial log, and restores the terminal ELF afterwards. Test
binaries are build artifacts and are not committed.

## Initial stack

Linux programs get the standard initial stack: `argc`, `argv`,
`envp` (`PATH`, `HOME`, `USER`, `TERM`, `LANG`) and an auxiliary
vector with `AT_PAGESZ`, `AT_PHDR`/`AT_PHENT`/`AT_PHNUM` (when a load
segment covers the program headers), `AT_ENTRY`, `AT_BASE` (0, no
interpreter), `AT_UID`/`AT_EUID`/`AT_GID`/`AT_EGID` (0), `AT_CLKTCK`,
`AT_SECURE`, `AT_RANDOM`, `AT_PLATFORM` (`x86_64`), `AT_EXECFN` and
`AT_HWCAP` (CPUID leaf 1 EDX). The user stack is 256 KiB with a guard
page below it. Native programs see the same stack layout and read
only `argc`/`argv`.

## Memory layout

User mappings live in the 1 GiB window `0x40000000`–`0x48000000`
(128 MiB) plus the stack window below `0xBFFF0000`:

- image at `0x40000000` (load bias for PIE);
- `brk` heap directly after the image;
- anonymous `mmap` bump arena from `0x43000000` (or after a large
  image);
- stack at the top of the stack window.

Segments that share a page (the usual RELRO/writable split) are
merged into one frame with combined permissions. Writable pages are
never executable (W^X), including after `mprotect`.

## Supported syscalls

Implemented (Linux x86-64 numbers):

- I/O: `read`, `write`, `readv`, `writev`, `pread64`, `pwrite64`,
  `lseek`, `poll`, `ioctl` (non-terminal: `TCGETS`/`TIOCGWINSZ`
  return `-ENOTTY`, `FIONREAD` returns 0), `fcntl`
  (`F_DUPFD`/`F_GETFD`/`F_SETFD`/`F_GETFL`/`F_SETFL`), `flock`,
  `fsync`/`fdatasync`/`sync`/`syncfs` (no-ops; ramfs has no disk
  write-back), `fadvise64`, `madvise`, `msync`, `mlock` family
  (pages are always resident).
- Files: `open`, `openat`, `close`, `stat`, `lstat`, `fstat`,
  `newfstatat`, `statx`, `statfs`, `fstatfs`, `access`, `faccessat`,
  `readlink`, `readlinkat` (`/proc/self/exe`, `/proc/self/fd/N`,
  `/dev/fd/N`), `getdents64`, `mkdir`, `mkdirat`, `unlink`,
  `unlinkat`, `rmdir`, `rename`, `renameat`, `renameat2` (flags 0),
  `creat`, `truncate`, `ftruncate`, `chmod`/`chown`/`utime` family
  (existence-checked no-ops; permissions and timestamps are not
  stored), `getcwd`, `chdir`, `dup`, `dup2`, `dup3`, `pipe`, `pipe2`,
  `memfd_create`. Relative paths resolve against the process cwd or
  the `*at` dirfd, with `.`/`..` normalisation. `/proc/self/cmdline`,
  `/proc/self/status` and `/proc/self/maps` are generated.
- Memory: `mmap` (anonymous, memfd shared, regular-file private
  copy), `munmap`, `mprotect` (including materialising `PROT_NONE`
  reservations), `brk`.
- Process/misc: `exit`, `exit_group`, `getpid`, `gettid`, `getppid`,
  `getuid`/`geteuid`/`getgid`/`getegid` (0), `setuid` family (root
  only), `getgroups`/`setgroups`, `getresuid`/`getresgid`,
  `setpgid`/`getpgrp`/`setsid`/`getpgid`/`getsid`, `uname`
  (`sysname` is `Linux`, release `5.15.0-sagamios`), `arch_prctl`
  (`ARCH_SET_FS`/`ARCH_GET_FS`/`ARCH_GET_GS`; `ARCH_SET_GS` is
  refused because GS holds the kernel per-CPU block), `set_tid_address`,
  `set_robust_list`/`get_robust_list`, `rt_sigaction`,
  `rt_sigprocmask`, `sigaltstack`, `kill`/`tgkill`/`tkill`,
  `prlimit64`, `getrlimit`, `setrlimit`, `umask`, `gettimeofday`,
  `time`, `clock_gettime`, `clock_getres`, `nanosleep`,
  `clock_nanosleep`, `getrandom`, `sysinfo`, `times`, `sched_yield`,
  `sched_getaffinity`/`sched_setaffinity`, `sched_getscheduler`,
  `sched_getparam`, `getcpu`, `prctl` (`PR_SET_NAME`/`PR_GET_NAME`),
  `personality`, `membarrier`, `futex` (`FUTEX_WAKE` returns 0;
  `FUTEX_WAIT` returns `-EAGAIN` on value mismatch and `-ETIMEDOUT`
  otherwise, since no other thread can wake it).

Not implemented (`-ENOSYS` unless noted): `fork`, `vfork`, `clone`,
`clone3`, `execve`, `execveat`, `wait4` (`-ECHILD`; there are no
child processes), threads, signal delivery (handlers and masks are
recorded; a fatal signal with the default disposition terminates the
process, an installed handler is never invoked), the socket family
(the native network stack is not exposed through the Linux socket
ABI yet), `select`/`pselect6`/`ppoll`, `epoll` family, `eventfd`,
`signalfd`, `timerfd`, `inotify`, `mremap`, `rseq`, System V IPC,
POSIX message queues, `ptrace`, `seccomp`, `mount`, `mknod`,
`symlink`/`link` (the VFS has no links), shared writable file
mappings (`-ENODEV`; memfd shared mappings work).

Other limits worth knowing:

- One user process at a time (the embedded init program); the
  descriptor table holds 32 files, which `prlimit64` reports as
  `RLIMIT_NOFILE`. `RLIMIT_STACK` reports the mapped 256 KiB.
- The only writable filesystem is ramfs at `/tmp` (4 KiB per file).
  Creating files elsewhere fails with `-EACCES`.
- `getrandom` and `AT_RANDOM` are seeded from the RTC and tick
  counter; they are not cryptographic.
- Timestamps in `stat` are the current RTC time for every file.

## Headers for userland

- `userland/lib/unistd.h` + `userland/lib/errno.h` — minimal
  POSIX-flavoured wrappers for **native** programs over the native
  ABI. No errno variable; wrappers return the negative errno.
- `userland/lib/linux_syscall.h` — raw Linux syscall wrappers and
  numbers for building Linux-personality programs without a libc.

## Implementation notes

- `kernel/src/LinuxSyscall.cpp` (dispatch, I/O, memory, process) and
  `kernel/src/LinuxSyscallFs.cpp` (filesystem) implement the layer;
  `kernel/include/sagami/kernel/LinuxAbi.hpp` holds the ABI structs
  and constants, and `LinuxSyscallInternal.hpp` the shared helpers.
  Both `.cpp` files are currently included by `kernel/src/Syscall.cpp`
  because the Makefile source list is maintained separately; add them
  to `KERNEL_CXX_SOURCES` and drop the includes when that list is
  next edited.
- FS base is per-process state: the scheduler saves/restores it on
  task switches, and the kernel runs with FS base 0.
- Physical frames inside the user virtual windows are reserved in
  the frame allocator, since those ranges no longer have an identity
  mapping the kernel could use to clear or fill allocated pages.
