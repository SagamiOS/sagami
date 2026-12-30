#include "sagami/kernel/Ps2Input.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/InputQueue.hpp"
#include "sagami/kernel/Ps2Controller.hpp"
#include "sagami/kernel/Ps2Keyboard.hpp"
#include "sagami/kernel/Ps2Mouse.hpp"
#include "sagami/kernel/Serial.hpp"

namespace sagami::kernel {

namespace {

Ps2Controller g_controller;
Ps2Keyboard g_keyboard;
Ps2Mouse g_mouse;
bool g_keyboard_available = false;
bool g_mouse_available = false;

void dispatchByte(const Ps2Byte& byte) {
    if (byte.source == Ps2ByteSource::Keyboard) {
        const Key key = g_keyboard.handleByte(byte.value);
        if (key != Key::None) {
            InputEvent event {};
            event.type = InputEventType::Key;
            event.key = key;
            inputQueue().push(event);
        }
    } else if (byte.source == Ps2ByteSource::Mouse) {
        const MousePacket packet = g_mouse.handleByte(byte.value);
        if (packet.valid) {
            InputEvent event {};
            event.type = InputEventType::Mouse;
            event.mouse = packet;
            inputQueue().push(event);
        }
    }
}

// Drain every queued byte, not just one. The IRQ is edge-triggered
// through the I/O APIC: a byte that arrives while the handler runs
// (a mouse packet is 3-4 bytes) produces no new edge once the
// output buffer is already full, so reading one byte per IRQ can
// wedge input until the next keypress.
void drainController() {
    for (uint32_t i = 0; i < 64; ++i) {
        const Ps2Byte byte = g_controller.poll();
        if (byte.source == Ps2ByteSource::None) {
            return;
        }
        dispatchByte(byte);
    }
}

} // namespace

void initializePs2Input() {
    g_keyboard_available = false;
    g_mouse_available = false;

    // Firmware that reports no 8042 (ACPI-reduced machines) is taken
    // at its word: ports 0x60/0x64 may not decode to a controller.
    if (acpiHwReduced()) {
        serialWrite("ps2: no 8042 controller (ACPI-reduced hardware)\n");
        return;
    }

    g_controller.writeCommand(0xAD); // disable first port
    g_controller.writeCommand(0xA7); // disable second port
    g_controller.flushOutput();

    // Controller self-test: 0xAA must answer 0x55. A floating port
    // (no controller) reads 0xFF and never answers.
    g_controller.writeCommand(0xAA);
    uint8_t result = 0;
    if (!g_controller.tryReadData(result) || result != 0x55) {
        serialWrite("ps2: controller self-test failed, PS/2 disabled\n");
        return;
    }
    // The self-test can reset the configuration and re-enable
    // ports; disable again before per-device setup.
    g_controller.writeCommand(0xAD);
    g_controller.writeCommand(0xA7);
    g_controller.flushOutput();

    g_keyboard_available = g_keyboard.initialize(g_controller);
    g_mouse_available = g_mouse.initialize(g_controller);
    serialWrite(g_keyboard_available ? "ps2: keyboard ready\n"
                                     : "ps2: no PS/2 keyboard\n");
    serialWrite(g_mouse_available ? "ps2: mouse ready\n"
                                  : "ps2: no PS/2 mouse\n");
}

bool ps2KeyboardAvailable() {
    return g_keyboard_available;
}

bool ps2MouseAvailable() {
    return g_mouse_available;
}

void keyboardIrqHandler() {
    drainController();
}

void mouseIrqHandler() {
    drainController();
}

} // namespace sagami::kernel
