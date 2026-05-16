#pragma once

#include <cstdint>

namespace sagami::compositor::abi {

constexpr const char* display_device = "/dev/display0";
constexpr const char* input_device = "/dev/input/event0";

constexpr uint32_t poll_in = 1 << 0;
constexpr uint32_t poll_out = 1 << 1;

struct DisplayModeInfo {
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t pitch = 0;
    uint32_t bpp = 0;
    uint32_t framebuffer_size = 0;
};

enum class InputEventType : uint32_t {
    Key = 1,
    Pointer = 2,
};

struct InputEvent {
    uint32_t type = 0;
    int32_t code = 0;
    int32_t value = 0;
    int32_t dx = 0;
    int32_t dy = 0;
    uint32_t buttons = 0;
};

enum class Syscall : uint32_t {
    Exit = 1,
    Write = 2,
    Mmap = 3,
    Poll = 4,
    Socket = 5,
    Open = 6,
    Close = 7,
    MemfdCreate = 8,
    Read = 9,
    SocketPair = 10,
    SendFd = 11,
    RecvFd = 12,
    Ftruncate = 13,
};

} // namespace sagami::compositor::abi
