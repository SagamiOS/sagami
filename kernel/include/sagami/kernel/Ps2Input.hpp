#pragma once

namespace sagami::kernel {

// Probes the 8042 controller and initialises whichever of the
// keyboard/mouse ports answer. Safe on machines without PS/2:
// returns with both unavailable instead of hanging.
void initializePs2Input();
[[nodiscard]] bool ps2KeyboardAvailable();
[[nodiscard]] bool ps2MouseAvailable();
void keyboardIrqHandler();
void mouseIrqHandler();

} // namespace sagami::kernel
