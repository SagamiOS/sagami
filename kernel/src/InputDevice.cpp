#include "sagami/kernel/InputDevice.hpp"

#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/Socket.hpp"

namespace sagami::kernel {

namespace {

File g_input_file;

int32_t inputRead(File&, char* buffer, uint32_t length) {
    if (length < sizeof(UserInputEvent)) {
        return -22;
    }

    InputEvent event;
    if (!userInputQueue().pop(event)) {
        return -11; // EAGAIN
    }

    UserInputEvent out {};
    if (event.type == InputEventType::Key) {
        out.type = static_cast<uint32_t>(UserInputEventType::Key);
        out.code = static_cast<int32_t>(event.key);
        out.value = 1;
    } else if (event.type == InputEventType::Mouse) {
        out.type = static_cast<uint32_t>(event.absolute
                                             ? UserInputEventType::PointerAbs
                                             : UserInputEventType::Pointer);
        out.code = event.abs_x;
        out.value = event.abs_y;
        out.dx = event.mouse.dx;
        out.dy = event.mouse.dy;
        out.buttons = (event.mouse.left ? 1u : 0u) |
                      (event.mouse.right ? 2u : 0u) |
                      (event.mouse.middle ? 4u : 0u);
    } else {
        return -11;
    }

    auto* typed = reinterpret_cast<UserInputEvent*>(buffer);
    *typed = out;
    return static_cast<int32_t>(sizeof(UserInputEvent));
}

uint32_t inputPoll(File&) {
    return userInputQueue().hasEvents() ? kPollIn : 0;
}

const FileOps g_input_ops {
    .read = inputRead,
    .poll = inputPoll,
};

} // namespace

File* inputDeviceFile() {
    g_input_file.ops = &g_input_ops;
    return &g_input_file;
}

} // namespace sagami::kernel
