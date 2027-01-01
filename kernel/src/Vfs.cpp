#include "sagami/kernel/Vfs.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Audio.hpp"
#include "sagami/kernel/BootModule.hpp"
#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/Hardware.hpp"
#include "sagami/kernel/InputDevice.hpp"
#include "sagami/kernel/Network.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/Rtc.hpp"
#include "sagami/kernel/Serial.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Fat32.hpp"

namespace sagami::kernel {

namespace {

int32_t consoleRead(File&, char*, uint32_t) {
    // Console reading is not implemented - return 0 to indicate no data available
    // A proper implementation would need to queue keyboard input
    return 0;
}

int32_t consoleWrite(File&, const char* buffer, uint32_t length) {
    if (g_desktop) {
        g_desktop->writeTerminal(buffer, length);
    }
    for (uint32_t i = 0; i < length; ++i) {
        char chunk[2] {buffer[i], '\0'};
        serialWrite(chunk);
    }
    return static_cast<int32_t>(length);
}

int32_t consoleClose(File&) {
    return 0;
}

const FileOps g_console_ops {
    .read = consoleRead,
    .write = consoleWrite,
    .close = consoleClose,
};

File g_dev_console {
    .ops = &g_console_ops,
};

int32_t nullRead(File&, char*, uint32_t) { return 0; }
int32_t nullWrite(File&, const char*, uint32_t length) {
    return static_cast<int32_t>(length);
}
const FileOps g_null_ops {.read = nullRead, .write = nullWrite, .close = consoleClose};
File g_dev_null {.ops = &g_null_ops};

int32_t zeroRead(File&, char* buffer, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) buffer[i] = '\0';
    return static_cast<int32_t>(length);
}
const FileOps g_zero_ops {.read = zeroRead, .write = nullWrite, .close = consoleClose};
File g_dev_zero {.ops = &g_zero_ops};

int32_t fullWrite(File&, const char*, uint32_t) { return -28; } // ENOSPC
const FileOps g_full_ops {.read = zeroRead, .write = fullWrite, .close = consoleClose};
File g_dev_full {.ops = &g_full_ops};

uint64_t g_random_state = 0;
uint64_t nextRandom() {
    if (g_random_state == 0) {
        const DateTime now = readRtcDateTime();
        g_random_state = (static_cast<uint64_t>(now.year) << 40) ^
            (static_cast<uint64_t>(now.month) << 32) ^ (static_cast<uint64_t>(now.day) << 24) ^
            (static_cast<uint64_t>(now.hour) << 16) ^ (static_cast<uint64_t>(now.minute) << 8) ^
            now.second ^ (timerTicks() + 0x9E3779B97F4A7C15ull);
        if (g_random_state == 0) g_random_state = 0x2545F4914F6CDD1Dull;
    }
    uint64_t x = g_random_state;
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    g_random_state = x;
    return x;
}
int32_t randomRead(File&, char* buffer, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        if ((i & 7) == 0) { uint64_t v = nextRandom(); (void)v; }
        buffer[i] = static_cast<char>(nextRandom() >> 32);
    }
    return static_cast<int32_t>(length);
}
int32_t randomWrite(File&, const char* buffer, uint32_t length) {
    for (uint32_t i = 0; i < length; ++i) {
        g_random_state ^= static_cast<uint64_t>(static_cast<uint8_t>(buffer[i])) << ((i & 7) * 8);
        (void)nextRandom();
    }
    return static_cast<int32_t>(length);
}
uint32_t randomPoll(File&) { return 1; } // POLLIN: always readable
const FileOps g_random_ops {.read = randomRead, .write = randomWrite, .poll = randomPoll, .close = consoleClose};
File g_dev_random {.ops = &g_random_ops};
File g_dev_urandom {.ops = &g_random_ops};

struct RtcSlot { File file; char text[32]; uint32_t length = 0; uint32_t offset = 0; bool used = false; };
RtcSlot g_rtc_slots[4];
int32_t rtcRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<RtcSlot*>(file.private_data);
    if (slot == nullptr) return -14;
    uint32_t count = 0;
    while (count < length && slot->offset < slot->length) buffer[count++] = slot->text[slot->offset++];
    return static_cast<int32_t>(count);
}
int32_t rtcClose(File& file) {
    auto* slot = static_cast<RtcSlot*>(file.private_data);
    if (slot != nullptr) slot->used = false;
    return 0;
}
int32_t rtcSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<RtcSlot*>(file.private_data);
    if (slot == nullptr) return -14;
    int64_t base = whence == 1 ? slot->offset : whence == 2 ? slot->length : 0;
    if (whence > 2) return -22;
    const int64_t target = base + offset;
    if (target < 0) return -22;
    slot->offset = target > slot->length ? slot->length
                                         : static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}
const FileOps g_rtc_ops {.read = rtcRead, .close = rtcClose, .seek = rtcSeek};
File* openRtcFile() {
    for (auto& slot : g_rtc_slots) {
        if (!slot.used) {
            slot = {};
            slot.used = true;
            formatDateTime(readRtcDateTime(), slot.text, sizeof(slot.text) - 2);
            uint32_t len = 0;
            while (slot.text[len] != '\0') ++len;
            slot.text[len++] = '\n';
            slot.text[len] = '\0';
            slot.length = len;
            slot.file.ops = &g_rtc_ops;
            slot.file.private_data = &slot;
            slot.file.close_on_close = true;
            return &slot.file;
        }
    }
    return nullptr;
}



struct RegisteredDevice {
    const char* path = nullptr;
    File* file = nullptr;
};

constexpr uint32_t kMaxDevices = 32;
RegisteredDevice g_devices[kMaxDevices];
uint32_t g_device_count = 0;

struct VirtualFileSlot {
    File file;
    char content[2048];
    uint32_t length = 0;
    uint32_t offset = 0;
    bool used = false;
};

constexpr uint32_t kMaxVirtualFileSlots = 8;
VirtualFileSlot g_virtual_files[kMaxVirtualFileSlots];

bool startsWith(const char* str, const char* prefix) {
    if (str == nullptr || prefix == nullptr) return false;
    for (uint32_t i = 0; prefix[i] != '\0'; ++i) {
        if (str[i] != prefix[i]) return false;
    }
    return true;
}

bool stringEquals(const char* lhs, const char* rhs) {
    if (lhs == nullptr || rhs == nullptr) return false;
    for (uint32_t i = 0;; ++i) {
        if (lhs[i] != rhs[i]) {
            return false;
        }
        if (lhs[i] == '\0') {
            return true;
        }
    }
}

void copyString(char* out, uint32_t capacity, const char* input) {
    if (capacity == 0) {
        return;
    }

    uint32_t i = 0;
    for (; i + 1 < capacity && input != nullptr && input[i] != '\0'; ++i) {
        out[i] = input[i];
    }
    out[i] = '\0';
}

uint32_t stringLength(const char* value) {
    uint32_t length = 0;
    while (value != nullptr && value[length] != '\0') {
        ++length;
    }
    return length;
}

void appendText(char* out, uint32_t& index, uint32_t capacity, const char* text) {
    for (uint32_t i = 0; text != nullptr && text[i] != '\0' && index + 1 < capacity; ++i) {
        out[index++] = text[i];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

void appendUint(char* out, uint32_t& index, uint32_t capacity, uint32_t value) {
    char digits[10];
    uint32_t count = 0;
    if (value == 0) {
        appendText(out, index, capacity, "0");
        return;
    }
    while (value > 0 && count < sizeof(digits)) {
        digits[count++] = static_cast<char>('0' + value % 10);
        value /= 10;
    }
    while (count > 0 && index + 1 < capacity) {
        out[index++] = digits[--count];
    }
    if (capacity > 0) {
        out[index] = '\0';
    }
}

int32_t virtualFileRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<VirtualFileSlot*>(file.private_data);
    if (slot == nullptr || buffer == nullptr) {
        return -14;
    }

    uint32_t count = 0;
    while (count < length && slot->offset < slot->length) {
        buffer[count++] = slot->content[slot->offset++];
    }
    return static_cast<int32_t>(count);
}

int32_t virtualFileClose(File& file) {
    auto* slot = static_cast<VirtualFileSlot*>(file.private_data);
    if (slot != nullptr) {
        slot->used = false;
        slot->length = 0;
        slot->offset = 0;
    }
    return 0;
}

int32_t virtualFileSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<VirtualFileSlot*>(file.private_data);
    if (slot == nullptr) return -14;
    int64_t base = whence == 1 ? slot->offset : whence == 2 ? slot->length : 0;
    if (whence > 2) return -22;
    const int64_t target = base + offset;
    if (target < 0) return -22;
    slot->offset = target > slot->length ? slot->length
                                         : static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}

const FileOps g_virtual_file_ops {
    .read = virtualFileRead,
    .close = virtualFileClose,
    .seek = virtualFileSeek,
};

struct WadFileSlot {
    File file;
    uint32_t offset = 0;
    bool used = false;
};
constexpr uint32_t kMaxWadFileSlots = 4;
WadFileSlot g_wad_files[kMaxWadFileSlots];

int32_t wadFileRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<WadFileSlot*>(file.private_data);
    uintptr_t start = 0;
    uint32_t size = 0;
    if (slot == nullptr || buffer == nullptr || !bootModuleWad(start, size)) {
        return -14;
    }
    if (slot->offset >= size) {
        return 0;
    }
    uint32_t count = length;
    if (count > size - slot->offset) {
        count = size - slot->offset;
    }
    const auto* source = reinterpret_cast<const char*>(start + slot->offset);
    for (uint32_t i = 0; i < count; ++i) {
        buffer[i] = source[i];
    }
    slot->offset += count;
    return static_cast<int32_t>(count);
}

int32_t wadFileClose(File& file) {
    auto* slot = static_cast<WadFileSlot*>(file.private_data);
    if (slot != nullptr) {
        slot->used = false;
        slot->offset = 0;
    }
    return 0;
}

int32_t wadFileSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<WadFileSlot*>(file.private_data);
    uintptr_t start = 0;
    uint32_t size = 0;
    if (slot == nullptr || !bootModuleWad(start, size)) return -14;
    int64_t base = whence == 1 ? slot->offset : whence == 2 ? size : 0;
    if (whence > 2) return -22;
    const int64_t target = base + offset;
    if (target < 0) return -22;
    slot->offset = target > size ? size : static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}

const FileOps g_wad_file_ops {
    .read = wadFileRead,
    .close = wadFileClose,
    .seek = wadFileSeek,
};

File* openWadFile() {
    uintptr_t start = 0;
    uint32_t size = 0;
    if (!bootModuleWad(start, size)) {
        return nullptr;
    }
    for (uint32_t i = 0; i < kMaxWadFileSlots; ++i) {
        if (!g_wad_files[i].used) {
            g_wad_files[i] = {};
            g_wad_files[i].used = true;
            g_wad_files[i].file.ops = &g_wad_file_ops;
            g_wad_files[i].file.private_data = &g_wad_files[i];
            g_wad_files[i].file.close_on_close = true;
            return &g_wad_files[i].file;
        }
    }
    return nullptr;
}

// /disk files are streamed from the FAT32 volume at their
// current offset instead of being copied into a fixed 2 KiB
// slot, so large files (theme files, executables) read whole.
struct DiskFileSlot {
    File file;
    char path[128] {};
    uint32_t size = 0;
    uint32_t offset = 0;
    bool used = false;
};
constexpr uint32_t kMaxDiskFileSlots = 4;
DiskFileSlot g_disk_files[kMaxDiskFileSlots];

int32_t diskFileRead(File& file, char* buffer, uint32_t length) {
    auto* slot = static_cast<DiskFileSlot*>(file.private_data);
    if (slot == nullptr || buffer == nullptr) return -14;
    uint32_t count = 0;
    if (!fat32ReadFileAt(slot->path, slot->offset, buffer, length,
                         count)) {
        return -5; // EIO
    }
    slot->offset += count;
    return static_cast<int32_t>(count);
}
int32_t diskFileClose(File& file) {
    auto* slot = static_cast<DiskFileSlot*>(file.private_data);
    if (slot != nullptr) {
        slot->used = false;
        slot->offset = 0;
        slot->size = 0;
        slot->path[0] = '\0';
    }
    return 0;
}
int32_t diskFileSeek(File& file, int32_t offset, uint32_t whence) {
    auto* slot = static_cast<DiskFileSlot*>(file.private_data);
    if (slot == nullptr) return -14;
    int64_t base = whence == 1 ? slot->offset
                   : whence == 2 ? slot->size
                                 : 0;
    if (whence > 2) return -22;
    const int64_t target = base + offset;
    if (target < 0) return -22;
    slot->offset = target > slot->size
                       ? slot->size
                       : static_cast<uint32_t>(target);
    return static_cast<int32_t>(slot->offset);
}
const FileOps g_disk_file_ops {
    .read = diskFileRead,
    .close = diskFileClose,
    .seek = diskFileSeek,
};

File* openDiskFile(const char* subpath, uint32_t size) {
    for (uint32_t i = 0; i < kMaxDiskFileSlots; ++i) {
        if (!g_disk_files[i].used) {
            g_disk_files[i] = {};
            g_disk_files[i].used = true;
            g_disk_files[i].size = size;
            copyString(g_disk_files[i].path,
                       sizeof(g_disk_files[i].path), subpath);
            g_disk_files[i].file.ops = &g_disk_file_ops;
            g_disk_files[i].file.private_data = &g_disk_files[i];
            g_disk_files[i].file.close_on_close = true;
            return &g_disk_files[i].file;
        }
    }
    return nullptr;
}

VirtualFileSlot* allocateVirtualFileSlot() {
    for (uint32_t i = 0; i < kMaxVirtualFileSlots; ++i) {
        if (!g_virtual_files[i].used) {
            g_virtual_files[i] = {};
            g_virtual_files[i].used = true;
            g_virtual_files[i].file.ops = &g_virtual_file_ops;
            g_virtual_files[i].file.private_data = &g_virtual_files[i];
            g_virtual_files[i].file.close_on_close = true;
            return &g_virtual_files[i];
        }
    }
    return nullptr;
}

File* createStaticVirtualFile(const char* text) {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }
    slot->length = stringLength(text);
    if (slot->length >= sizeof(slot->content)) {
        slot->length = sizeof(slot->content) - 1;
    }
    for (uint32_t i = 0; i < slot->length; ++i) {
        slot->content[i] = text[i];
    }
    slot->content[slot->length] = '\0';
    return &slot->file;
}

File* createUptimeFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) return nullptr;
    uint32_t index = 0;
    const uint64_t ticks = timerTicks();
    appendUint(slot->content, index, sizeof(slot->content), static_cast<uint32_t>(ticks / 120));
    appendText(slot->content, index, sizeof(slot->content), ".");
    appendUint(slot->content, index, sizeof(slot->content), static_cast<uint32_t>((ticks % 120) * 100 / 120));
    appendText(slot->content, index, sizeof(slot->content), " ");
    appendUint(slot->content, index, sizeof(slot->content), static_cast<uint32_t>(ticks / 120));
    appendText(slot->content, index, sizeof(slot->content), ".00\n");
    slot->length = index;
    return &slot->file;
}

File* createCpuinfoFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) return nullptr;
    char brand[49] {};
    uint32_t eax = 0, ebx = 0, ecx = 0, edx = 0;
    auto cpuid = [&](uint32_t leaf, uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d) {
        asm volatile("cpuid" : "=a"(a), "=b"(b), "=c"(c), "=d"(d) : "a"(leaf), "c"(0u));
    };
    cpuid(0x80000000u, eax, ebx, ecx, edx);
    if (eax >= 0x80000004u) {
        uint32_t* words = reinterpret_cast<uint32_t*>(brand);
        for (uint32_t leaf = 0; leaf < 3; ++leaf) {
            cpuid(0x80000002u + leaf, words[leaf*4], words[leaf*4+1], words[leaf*4+2], words[leaf*4+3]);
        }
    } else {
        cpuid(0, eax, ebx, ecx, edx);
        uint32_t* words = reinterpret_cast<uint32_t*>(brand);
        words[0] = ebx; words[1] = edx; words[2] = ecx;
    }
    for (uint32_t i = 0; i < 48; ++i) {
        if (brand[i] != '\0' && (brand[i] < 32 || brand[i] > 126)) brand[i] = ' ';
    }
    cpuid(1, eax, ebx, ecx, edx);
    uint32_t index = 0;
    appendText(slot->content, index, sizeof(slot->content), "processor\t: 0\nmodel name\t: ");
    appendText(slot->content, index, sizeof(slot->content), brand);
    appendText(slot->content, index, sizeof(slot->content), "\ncpu family\t: ");
    appendUint(slot->content, index, sizeof(slot->content), (eax >> 8) & 0xF);
    appendText(slot->content, index, sizeof(slot->content), "\nmodel\t\t: ");
    appendUint(slot->content, index, sizeof(slot->content), (eax >> 4) & 0xF);
    appendText(slot->content, index, sizeof(slot->content), "\nstepping\t: ");
    appendUint(slot->content, index, sizeof(slot->content), eax & 0xF);
    appendText(slot->content, index, sizeof(slot->content), "\nflags\t\t:");
    if (edx & (1u << 0)) appendText(slot->content, index, sizeof(slot->content), " fpu");
    if (edx & (1u << 4)) appendText(slot->content, index, sizeof(slot->content), " tsc");
    if (edx & (1u << 5)) appendText(slot->content, index, sizeof(slot->content), " msr");
    if (edx & (1u << 6)) appendText(slot->content, index, sizeof(slot->content), " pae");
    if (edx & (1u << 9)) appendText(slot->content, index, sizeof(slot->content), " apic");
    if (edx & (1u << 25)) appendText(slot->content, index, sizeof(slot->content), " sse");
    if (edx & (1u << 26)) appendText(slot->content, index, sizeof(slot->content), " sse2");
    if (ecx & (1u << 0)) appendText(slot->content, index, sizeof(slot->content), " sse3");
    if (ecx & (1u << 28)) appendText(slot->content, index, sizeof(slot->content), " avx");
    if (ecx & (1u << 31)) appendText(slot->content, index, sizeof(slot->content), " hypervisor");
    appendText(slot->content, index, sizeof(slot->content), "\n");
    slot->length = index;
    return &slot->file;
}

File* createLoadavgFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) return nullptr;
    uint32_t running = 0;
    for (uint32_t i = 0; i < processCount(); ++i) {
        ProcessSnapshot p;
        if (processSnapshotAt(i, p) && stringEquals(p.state, "running")) ++running;
    }
    uint32_t index = 0;
    // No exponential averages are tracked yet; report the current
    // runnable count in the 1/5/15-minute fields rather than inventing
    // history, plus running/total and the last pid field as processCount.
    for (int field = 0; field < 3; ++field) {
        appendUint(slot->content, index, sizeof(slot->content), running);
        appendText(slot->content, index, sizeof(slot->content), ".00 ");
    }
    appendUint(slot->content, index, sizeof(slot->content), running);
    appendText(slot->content, index, sizeof(slot->content), "/");
    appendUint(slot->content, index, sizeof(slot->content), processCount());
    appendText(slot->content, index, sizeof(slot->content), " ");
    appendUint(slot->content, index, sizeof(slot->content), processCount());
    appendText(slot->content, index, sizeof(slot->content), "\n");
    slot->length = index;
    return &slot->file;
}

File* createInterruptsFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) return nullptr;
    uint32_t index = 0;
    appendText(slot->content, index, sizeof(slot->content), "           CPU0\n 32: ");
    appendUint(slot->content, index, sizeof(slot->content), static_cast<uint32_t>(timerTicks()));
    appendText(slot->content, index, sizeof(slot->content), "  timer\n");
    slot->length = index;
    return &slot->file;
}

File* createMeminfoFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }

    uint32_t index = 0;
    appendText(slot->content, index, sizeof(slot->content), "MemTotalFrames: ");
    appendUint(slot->content, index, sizeof(slot->content), physicalMemoryTotalFrames());
    appendText(slot->content, index, sizeof(slot->content), "\nMemUsedFrames:  ");
    appendUint(slot->content, index, sizeof(slot->content), physicalMemoryUsedFrames());
    appendText(slot->content, index, sizeof(slot->content), "\nMemFreeFrames:  ");
    appendUint(slot->content, index, sizeof(slot->content), physicalMemoryFreeFrames());
    appendText(slot->content, index, sizeof(slot->content), "\nAllocatedKiB:  ");
    appendUint(slot->content, index, sizeof(slot->content), physicalMemoryUsedFrames() * 4);
    appendText(slot->content, index, sizeof(slot->content), "\n");
    slot->length = index;
    return &slot->file;
}

File* createProcessesFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }

    uint32_t index = 0;
    appendText(slot->content, index, sizeof(slot->content), "PID STATE   MEMKiB NAME\n");
    for (uint32_t i = 0; i < processCount(); ++i) {
        ProcessSnapshot process;
        if (!processSnapshotAt(i, process)) {
            continue;
        }
        appendUint(slot->content, index, sizeof(slot->content), process.pid);
        appendText(slot->content, index, sizeof(slot->content), "   ");
        appendText(slot->content, index, sizeof(slot->content), process.state);
        appendText(slot->content, index, sizeof(slot->content), " ");
        appendUint(slot->content, index, sizeof(slot->content), process.memory_kib);
        appendText(slot->content, index, sizeof(slot->content), "      ");
        appendText(slot->content, index, sizeof(slot->content), process.name);
        appendText(slot->content, index, sizeof(slot->content), "\n");
    }
    slot->length = index;
    return &slot->file;
}

File* createDevicesFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }

    slot->length = formatHardwareDeviceList(slot->content, sizeof(slot->content));
    return &slot->file;
}

File* createAcpiFile() {
    return createStaticVirtualFile(acpiPowerReady() ? "PowerControl: ready\n" : "PowerControl: unavailable\n");
}

File* createAudioFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }

    slot->length = formatAudioStatus(slot->content, sizeof(slot->content));
    return &slot->file;
}

File* createNetworkFile() {
    VirtualFileSlot* slot = allocateVirtualFileSlot();
    if (slot == nullptr) {
        return nullptr;
    }

    slot->length = formatNetworkStatus(slot->content, sizeof(slot->content));
    return &slot->file;
}

} // namespace

void initializeVfs() {
    initializeAudio();
    initializeFat32();
    registerDevice("/dev/console", &g_dev_console);
    registerDevice("/dev/null", &g_dev_null);
    registerDevice("/dev/zero", &g_dev_zero);
    registerDevice("/dev/full", &g_dev_full);
    registerDevice("/dev/random", &g_dev_random);
    registerDevice("/dev/urandom", &g_dev_urandom);
    registerDevice("/dev/tty", &g_dev_console);
    registerDevice("/dev/display0", displayDeviceFile());
    registerDevice("/dev/input/event0", inputDeviceFile());
    registerDevice("/dev/mixer", audioMixerFile());
    registerDevice("/dev/net0", networkDeviceFile());
}

void registerDevice(const char* path, File* device_file) {
    if (g_device_count >= kMaxDevices) {
        return;
    }
    g_devices[g_device_count++] = {path, device_file};
}

File* vfsOpen(const char* path, uint32_t flags) {
    if (path == nullptr) {
        return nullptr;
    }

    if (stringEquals(path, "/doom.wad")) {
        return openWadFile();
    }
    if (stringEquals(path, "/dev/dsp") || stringEquals(path, "/dev/audio")) {
        return audioOpenDsp();
    }
    if (stringEquals(path, "/dev/rtc")) {
        return openRtcFile();
    }
    if (stringEquals(path, "/dev/mixer")) {
        return createAudioFile();
    }
    if (stringEquals(path, "/proc/net")) {
        return createNetworkFile();
    }

    for (uint32_t i = 0; i < g_device_count; ++i) {
        if (stringEquals(path, g_devices[i].path)) {
            return g_devices[i].file;
        }
    }

    if (stringEquals(path, "/proc/uptime")) {
        return createUptimeFile();
    }
    if (stringEquals(path, "/proc/cpuinfo")) {
        return createCpuinfoFile();
    }
    if (stringEquals(path, "/proc/cmdline")) {
        return createStaticVirtualFile("BOOT_IMAGE=/boot/sagami-os.elf root=/dev/ram0 console=tty0\n");
    }
    if (stringEquals(path, "/proc/mounts")) {
        return createStaticVirtualFile("rootfs / rootfs ro 0 0\nproc /proc proc ro 0 0\ndevtmpfs /dev devtmpfs rw 0 0\ntmpfs /tmp tmpfs rw 0 0\n");
    }
    if (stringEquals(path, "/proc/filesystems")) {
        return createStaticVirtualFile("nodev\tproc\nnodev\tdevtmpfs\nnodev\ttmpfs\n\tfat32\n");
    }
    if (stringEquals(path, "/etc/os-release")) {
        return createStaticVirtualFile("NAME=\"SagamiOS\"\nID=sagamios\nVERSION_ID=\"0.1\"\nPRETTY_NAME=\"SagamiOS 0.1\"\n");
    }
    if (stringEquals(path, "/etc/passwd")) {
        return createStaticVirtualFile("root:x:0:0:root:/root:/bin/sh\nguest:x:1000:1000:guest:/home/guest:/bin/sh\n");
    }
    if (stringEquals(path, "/etc/group")) {
        return createStaticVirtualFile("root:x:0:\nwheel:x:10:root\nguest:x:1000:\n");
    }
    if (stringEquals(path, "/etc/hostname")) {
        return createStaticVirtualFile("sagamios\n");
    }
    if (stringEquals(path, "/proc/hostname")) {
        return createStaticVirtualFile("sagamios\n");
    }
    if (stringEquals(path, "/etc/shells")) {
        return createStaticVirtualFile("/bin/sh\n/bin/sagami-shell\n");
    }
    if (stringEquals(path, "/proc/loadavg")) {
        return createLoadavgFile();
    }
    if (stringEquals(path, "/proc/interrupts")) {
        return createInterruptsFile();
    }
    if (stringEquals(path, "/etc/motd")) {
        return createStaticVirtualFile("Welcome to SagamiOS.\nType help for commands.\n");
    }
    if (stringEquals(path, "/proc/version")) {
        return createStaticVirtualFile("SagamiOS kernel shell preview\n");
    }
    if (stringEquals(path, "/proc/meminfo")) {
        return createMeminfoFile();
    }
    if (stringEquals(path, "/proc/processes")) {
        return createProcessesFile();
    }
    if (stringEquals(path, "/proc/devices")) {
        return createDevicesFile();
    }
    if (stringEquals(path, "/proc/acpi")) {
        return createAcpiFile();
    }
    if (stringEquals(path, "/proc/audio")) {
        return createAudioFile();
    }
    if (stringEquals(path, "/proc/net")) {
        return createNetworkFile();
    }
    if (stringEquals(path, "/iso/boot/grub/grub.cfg")) {
        return createStaticVirtualFile("set timeout=0\nset default=0\n\nmenuentry \"SagamiOS\" {\n    multiboot2 /boot/sagami-os.elf\n    boot\n}\n");
    }
    if (stringEquals(path, "/iso/boot/sagami-os.elf")) {
        return createStaticVirtualFile("ELF 64-bit LSB executable, x86-64, version 1 (SYSV), statically linked\n");
    }

    if (stringEquals(path, "/tmp") || startsWith(path, "/tmp/")) {
        return ramfsOpen(path, flags);
    }
    if (startsWith(path, "/disk")) {
        const char* subpath = path + 5;
        if (subpath[0] == '\0') {
            subpath = "/";
        }

        bool exists = false;
        bool is_dir = false;
        uint32_t size = 0;
        if (!fat32Stat(subpath, exists, is_dir, size) || is_dir) {
            return nullptr;
        }

        return openDiskFile(subpath, size);
    }

    return nullptr;
}

bool vfsStat(const char* path, VfsStat& out) {
    out = {};
    if (path == nullptr) {
        return false;
    }

    if (stringEquals(path, "/") || stringEquals(path, "/dev") || stringEquals(path, "/dev/input") ||
        stringEquals(path, "/etc") || stringEquals(path, "/home") || stringEquals(path, "/proc") ||
        stringEquals(path, "/iso") || stringEquals(path, "/iso/boot") || stringEquals(path, "/iso/boot/grub") ||
        stringEquals(path, "/disk")) {
        out.type = VfsNodeType::Directory;
        out.mode = 0555;
        return true;
    }

    if (stringEquals(path, "/tmp") || startsWith(path, "/tmp/")) {
        return ramfsStat(path, out);
    }
    if (startsWith(path, "/disk")) {
        const char* subpath = path + 5;
        if (subpath[0] == '\0') {
            subpath = "/";
        }
        bool exists = false;
        bool is_dir = false;
        uint32_t size = 0;
        if (fat32Stat(subpath, exists, is_dir, size)) {
            out.type = is_dir ? VfsNodeType::Directory : VfsNodeType::File;
            out.size = size;
            out.mode = is_dir ? 0555 : 0444;
            return true;
        }
        return false;
    }

    for (uint32_t i = 0; i < g_device_count; ++i) {
        if (stringEquals(path, g_devices[i].path)) {
            out.type = VfsNodeType::Device;
            out.mode = 0666;
            return true;
        }
    }

    if (stringEquals(path, "/dev/dsp") || stringEquals(path, "/dev/audio")) {
        out.type = VfsNodeType::Device;
        out.mode = 0666;
        return true;
    }

    if (stringEquals(path, "/doom.wad")) {
        uintptr_t start = 0;
        uint32_t size = 0;
        if (!bootModuleWad(start, size)) {
            return false;
        }
        out.type = VfsNodeType::File;
        out.size = size;
        out.mode = 0444;
        return true;
    }
    if (stringEquals(path, "/etc/motd")) {
        out.type = VfsNodeType::File;
        out.size = 45;
        out.mode = 0444;
        return true;
    }
    if (startsWith(path, "/proc/") || startsWith(path, "/etc/")) {
        // Only report files that vfsReadDir lists, so stat and ls agree.
        const char* dir = startsWith(path, "/proc/") ? "/proc" : "/etc";
        const char* base = path + (startsWith(path, "/proc/") ? 6 : 5);
        bool listed = false;
        for (uint32_t i = 0; i < 64; ++i) {
            VfsDirEntry entry;
            if (!vfsReadDir(dir, i, entry)) break;
            if (stringEquals(base, entry.name)) { listed = true; break; }
        }
        if (!listed) return false;
        out.type = VfsNodeType::File;
        out.mode = 0444;
        // Sizes of the static /etc files (matching vfsOpen's literal
        // contents) so stat/fstat agree with read. Dynamic /proc
        // files keep size 0, as on Linux.
        if (stringEquals(path, "/etc/os-release")) out.size = 72;
        else if (stringEquals(path, "/etc/passwd")) out.size = 74;
        else if (stringEquals(path, "/etc/group")) out.size = 40;
        else if (stringEquals(path, "/etc/hostname")) out.size = 9;
        else if (stringEquals(path, "/etc/shells")) out.size = 26;
        return true;
    }
    if (stringEquals(path, "/iso/boot/grub/grub.cfg")) {
        out.type = VfsNodeType::File;
        out.size = 94;
        out.mode = 0444;
        return true;
    }
    if (stringEquals(path, "/iso/boot/sagami-os.elf")) {
        out.type = VfsNodeType::File;
        out.size = 78;
        out.mode = 0444;
        return true;
    }

    return false;
}

bool vfsReadDir(const char* path, uint32_t index, VfsDirEntry& out) {
    out = {};
    if (path == nullptr) {
        return false;
    }

    const char* root_names[] = {"dev", "etc", "home", "iso", "proc", "tmp", "disk", "doom.wad"};
    const char* dev_names[] = {"audio", "console", "display0", "dsp", "input", "mixer", "net0", "null", "zero", "full", "random", "urandom", "tty", "rtc"};
    const char* dev_input_names[] = {"event0"};
    const char* etc_names[] = {"motd", "os-release", "passwd", "group", "hostname", "shells"};
    const char* home_names[] = {"local", "guest"};
    const char* proc_names[] = {"acpi", "audio", "devices", "meminfo", "net", "processes", "version", "uptime", "cpuinfo", "cmdline", "mounts", "filesystems", "hostname", "loadavg", "interrupts"};
    const char* iso_names[] = {"boot"};
    const char* iso_boot_names[] = {"grub", "sagami-os.elf"};
    const char* iso_boot_grub_names[] = {"grub.cfg"};

    if (stringEquals(path, "/tmp") || startsWith(path, "/tmp/")) {
        return ramfsReadDir(path, index, out);
    }
    if (stringEquals(path, "/disk") || startsWith(path, "/disk/")) {
        const char* subpath = path + 5;
        if (subpath[0] == '\0') subpath = "/";
        char name[32] {};
        bool is_dir = false;
        uint32_t size = 0;
        if (!fat32ReadDir(subpath, index, name, is_dir, size)) return false;
        out = {};
        copyString(out.name, sizeof(out.name), name);
        out.type = is_dir ? VfsNodeType::Directory : VfsNodeType::File;
        out.size = size;
        return true;
    }
    const char** names = nullptr;
    uint32_t count = 0;
    VfsNodeType default_type = VfsNodeType::File;

    if (stringEquals(path, "/")) {
        names = root_names;
        count = sizeof(root_names) / sizeof(root_names[0]);
        default_type = VfsNodeType::Directory;
    } else if (stringEquals(path, "/dev")) {
        names = dev_names;
        count = sizeof(dev_names) / sizeof(dev_names[0]);
        default_type = VfsNodeType::Device;
    } else if (stringEquals(path, "/dev/input")) {
        names = dev_input_names;
        count = sizeof(dev_input_names) / sizeof(dev_input_names[0]);
        default_type = VfsNodeType::Device;
    } else if (stringEquals(path, "/etc")) {
        names = etc_names;
        count = sizeof(etc_names) / sizeof(etc_names[0]);
    } else if (stringEquals(path, "/home")) {
        names = home_names;
        count = sizeof(home_names) / sizeof(home_names[0]);
        default_type = VfsNodeType::Directory;
    } else if (stringEquals(path, "/proc")) {
        names = proc_names;
        count = sizeof(proc_names) / sizeof(proc_names[0]);
    } else if (stringEquals(path, "/iso")) {
        names = iso_names;
        count = sizeof(iso_names) / sizeof(iso_names[0]);
        default_type = VfsNodeType::Directory;
    } else if (stringEquals(path, "/iso/boot")) {
        names = iso_boot_names;
        count = sizeof(iso_boot_names) / sizeof(iso_boot_names[0]);
        default_type = VfsNodeType::Directory;
    } else if (stringEquals(path, "/iso/boot/grub")) {
        names = iso_boot_grub_names;
        count = sizeof(iso_boot_grub_names) / sizeof(iso_boot_grub_names[0]);
        default_type = VfsNodeType::File;
    }

    if (names == nullptr || index >= count) {
        return false;
    }

    copyString(out.name, sizeof(out.name), names[index]);
    out.type = default_type;
    if (stringEquals(path, "/") || (stringEquals(path, "/dev") && stringEquals(names[index], "input")) ||
        stringEquals(path, "/iso") || (stringEquals(path, "/iso/boot") && stringEquals(names[index], "grub")) ||
        (stringEquals(path, "/") && stringEquals(names[index], "disk"))) {
        out.type = VfsNodeType::Directory;
    }
    if (stringEquals(path, "/iso/boot") && stringEquals(names[index], "sagami-os.elf")) {
        out.type = VfsNodeType::File;
    }
    if (stringEquals(path, "/proc")) {
        out.type = VfsNodeType::File;
    }
    return true;
}

} // namespace sagami::kernel
