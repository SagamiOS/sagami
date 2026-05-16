#include "sagami/kernel/Vfs.hpp"

#include "sagami/kernel/Desktop.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/InputDevice.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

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
    .write = consoleWrite,
    .close = consoleClose,
};

File g_dev_console {
    .ops = &g_console_ops,
};

struct RegisteredDevice {
    const char* path = nullptr;
    File* file = nullptr;
};

constexpr uint32_t kMaxDevices = 32;
RegisteredDevice g_devices[kMaxDevices];
uint32_t g_device_count = 0;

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

} // namespace

void initializeVfs() {
    registerDevice("/dev/console", &g_dev_console);
    registerDevice("/dev/display0", displayDeviceFile());
    registerDevice("/dev/input/event0", inputDeviceFile());
}

void registerDevice(const char* path, File* device_file) {
    if (g_device_count >= kMaxDevices) {
        return;
    }
    g_devices[g_device_count++] = {path, device_file};
}

File* vfsOpen(const char* path, uint32_t) {
    if (path == nullptr) {
        return nullptr;
    }

    for (uint32_t i = 0; i < g_device_count; ++i) {
        if (stringEquals(path, g_devices[i].path)) {
            return g_devices[i].file;
        }
    }

    return nullptr;
}

} // namespace sagami::kernel
