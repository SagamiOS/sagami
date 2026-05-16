#pragma once

#include <stdint.h>

namespace sagami::kernel {

class Ps2Controller;

enum class Key {
    None,
    Up, Down, Left, Right,
    Return, Space, Backspace, Escape,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Slash, Dot, Comma,
};

class Ps2Keyboard {
public:
    void initialize(Ps2Controller& controller);
    Key handleByte(uint8_t scancode);

private:
    bool extended_ = false;
};

} // namespace sagami::kernel
