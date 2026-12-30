#pragma once

#include "sagami/kernel/Ps2Keyboard.hpp"
#include "sagami/kernel/Ps2Mouse.hpp"

#include <stdint.h>

namespace sagami::kernel {

enum class InputEventType {
    None,
    Key,
    Mouse,
};

struct InputEvent {
    InputEventType type = InputEventType::None;
    Key key = Key::None;
    MousePacket mouse;
    // Absolute position in client-frame coordinates when absolute is
    // set (pointer over the focused client window).
    int32_t abs_x = 0;
    int32_t abs_y = 0;
    bool absolute = false;
};

class InputQueue {
public:
    bool push(const InputEvent& event);
    bool pop(InputEvent& event);
    bool hasEvents() const;

private:
    static constexpr uint32_t capacity = 128;
    InputEvent events_[capacity] {};
    volatile uint32_t read_ = 0;
    volatile uint32_t write_ = 0;
};

InputQueue& inputQueue();
// Events routed to the focused userland client (/dev/input/event0),
// kept separate so the desktop loop and the client do not race for
// the same queue.
InputQueue& userInputQueue();

} // namespace sagami::kernel
