#include "sagami/kernel/Ps2Input.hpp"

#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/Io.hpp"
#include "sagami/kernel/Ps2Controller.hpp"
#include "sagami/kernel/Ps2Keyboard.hpp"
#include "sagami/kernel/Ps2Mouse.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

Ps2Controller g_controller;
Ps2Keyboard g_keyboard;
Ps2Mouse g_mouse;

}

void initializePs2Input() {
    g_keyboard.initialize(g_controller);
    g_mouse.initialize(g_controller);
}

void keyboardIrqHandler() {
    const Ps2Byte byte = g_controller.poll();
    if (byte.source != Ps2ByteSource::Keyboard) {
        return;
    }

    const Key key = g_keyboard.handleByte(byte.value);
    if (key != Key::None) {
        InputEvent event {};
        event.type = InputEventType::Key;
        event.key = key;
        inputQueue().push(event);
    }
}

void mouseIrqHandler() {
    const Ps2Byte byte = g_controller.poll();
    if (byte.source != Ps2ByteSource::Mouse) {
        return;
    }

    const MousePacket packet = g_mouse.handleByte(byte.value);
    if (packet.valid) {
        InputEvent event {};
        event.type = InputEventType::Mouse;
        event.mouse = packet;
        inputQueue().push(event);
    }
}

} // namespace sagami::kernel
