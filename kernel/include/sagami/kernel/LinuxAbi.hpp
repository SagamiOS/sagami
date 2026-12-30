#pragma once

// Linux x86-64 user ABI definitions used by the Linux-personality
// syscall layer (LinuxSyscall.cpp). Values follow the Linux kernel
// uapi headers for x86_64; only the parts SagamiOS implements or
// reports are listed. See docs/linux-compatibility.md for the
// supported/unsupported matrix.

#include <stdint.h>

namespace sagami::kernel::linux_abi {

// Errno values (returned negated, as Linux does).
constexpr int64_t kEPERM = 1;
constexpr int64_t kENOENT = 2;
constexpr int64_t kESRCH = 3;
constexpr int64_t kEINTR = 4;
constexpr int64_t kEIO = 5;
constexpr int64_t kEBADF = 9;
constexpr int64_t kECHILD = 10;
constexpr int64_t kEAGAIN = 11;
constexpr int64_t kENOMEM = 12;
constexpr int64_t kEACCES = 13;
constexpr int64_t kEFAULT = 14;
constexpr int64_t kEBUSY = 16;
constexpr int64_t kEEXIST = 17;
constexpr int64_t kENODEV = 19;
constexpr int64_t kENOTDIR = 20;
constexpr int64_t kEISDIR = 21;
constexpr int64_t kEINVAL = 22;
constexpr int64_t kEMFILE = 24;
constexpr int64_t kENOTTY = 25;
constexpr int64_t kEFBIG = 27;
constexpr int64_t kENOSPC = 28;
constexpr int64_t kESPIPE = 29;
constexpr int64_t kEPIPE = 32;
constexpr int64_t kENAMETOOLONG = 36;
constexpr int64_t kENOSYS = 38;
constexpr int64_t kENOTEMPTY = 39;
constexpr int64_t kETIMEDOUT = 110;

inline uintptr_t error(int64_t errno_value) {
    return static_cast<uintptr_t>(-errno_value);
}

// open(2) flags.
constexpr uint32_t kOAccMode = 00000003;
constexpr uint32_t kOWrOnly = 00000001;
constexpr uint32_t kORdWr = 00000002;
constexpr uint32_t kOCreat = 00000100;
constexpr uint32_t kOExcl = 00000200;
constexpr uint32_t kONoCtty = 00000400;
constexpr uint32_t kOTrunc = 00001000;
constexpr uint32_t kOAppend = 00002000;
constexpr uint32_t kONonBlock = 00004000;
constexpr uint32_t kODirectory = 00200000;
constexpr uint32_t kONoFollow = 00400000;
constexpr uint32_t kOCloExec = 02000000;
constexpr int32_t kAtFdcwd = -100;
constexpr uint32_t kAtSymlinkNoFollow = 0x100;
constexpr uint32_t kAtRemoveDir = 0x200;
constexpr uint32_t kAtEmptyPath = 0x1000;

// mmap(2) protection and flags.
constexpr uint32_t kProtRead = 0x1;
constexpr uint32_t kProtWrite = 0x2;
constexpr uint32_t kProtExec = 0x4;
constexpr uint32_t kMapShared = 0x01;
constexpr uint32_t kMapPrivate = 0x02;
constexpr uint32_t kMapFixed = 0x10;
constexpr uint32_t kMapAnonymous = 0x20;

// access(2) modes.
constexpr uint32_t kF_OK = 0;
constexpr uint32_t kX_OK = 1;
constexpr uint32_t kW_OK = 2;
constexpr uint32_t kR_OK = 4;

// struct stat for x86_64 (144 bytes).
struct Stat {
    uint64_t dev = 0;
    uint64_t ino = 0;
    uint64_t nlink = 1;
    uint32_t mode = 0;
    uint32_t uid = 0;
    uint32_t gid = 0;
    uint32_t pad0 = 0;
    uint64_t rdev = 0;
    int64_t size = 0;
    int64_t blksize = 4096;
    int64_t blocks = 0;
    int64_t atime = 0;
    uint64_t atime_nsec = 0;
    int64_t mtime = 0;
    uint64_t mtime_nsec = 0;
    int64_t ctime = 0;
    uint64_t ctime_nsec = 0;
    int64_t reserved[3] {};
};
static_assert(sizeof(Stat) == 144, "Linux x86_64 struct stat is 144 bytes");

constexpr uint32_t kSIfFifo = 0010000;
constexpr uint32_t kSIfChr = 0020000;
constexpr uint32_t kSIfDir = 0040000;
constexpr uint32_t kSIfBlk = 0060000;
constexpr uint32_t kSIfReg = 0100000;
constexpr uint32_t kSIfLnk = 0120000;
constexpr uint32_t kSIfSock = 0140000;

// struct utsname: six 65-byte fields.
struct UtsName {
    char sysname[65] {};
    char nodename[65] {};
    char release[65] {};
    char version[65] {};
    char machine[65] {};
    char domainname[65] {};
};

struct Timespec {
    int64_t sec = 0;
    int64_t nsec = 0;
};

struct Timeval {
    int64_t sec = 0;
    int64_t usec = 0;
};

struct Rlimit {
    uint64_t cur = 0;
    uint64_t max = 0;
};
constexpr uint64_t kRlimInfinity = ~static_cast<uint64_t>(0);

struct PollFd {
    int32_t fd = -1;
    int16_t events = 0;
    int16_t revents = 0;
};
constexpr int16_t kPollInFlag = 0x1;
constexpr int16_t kPollPriFlag = 0x2;
constexpr int16_t kPollOutFlag = 0x4;
constexpr int16_t kPollErrFlag = 0x8;
constexpr int16_t kPollHupFlag = 0x10;
constexpr int16_t kPollNvalFlag = 0x20;

// Kernel struct sigaction for x86_64 (the one rt_sigaction uses).
struct SigAction {
    uint64_t handler = 0;
    uint64_t flags = 0;
    uint64_t restorer = 0;
    uint64_t mask = 0;
};

// arch_prctl(2) codes.
constexpr uint64_t kArchSetGs = 0x1001;
constexpr uint64_t kArchSetFs = 0x1002;
constexpr uint64_t kArchGetFs = 0x1003;
constexpr uint64_t kArchGetGs = 0x1004;

// ioctl(2) requests handled (by refusing them as a non-terminal).
constexpr uint64_t kTcGets = 0x5401;
constexpr uint64_t kTioCGWinsz = 0x5413;
constexpr uint64_t kFionRead = 0x541B;

// fcntl(2) commands.
constexpr uint64_t kFCmdDupFd = 0;
constexpr uint64_t kFCmdGetFd = 1;
constexpr uint64_t kFCmdSetFd = 2;
constexpr uint64_t kFCmdGetFl = 3;
constexpr uint64_t kFCmdSetFl = 4;
constexpr uint64_t kFCmdDupFdCloExec = 1030;
constexpr uint32_t kFdCloExec = 1;

// prctl(2) options handled.
constexpr uint64_t kPrSetName = 15;
constexpr uint64_t kPrGetName = 16;

// futex(2) operations handled.
constexpr uint32_t kFutexWait = 0;
constexpr uint32_t kFutexWake = 1;
constexpr uint32_t kFutexPrivateFlag = 128;

} // namespace sagami::kernel::linux_abi
