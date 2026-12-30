#pragma once

#include <stdint.h>

namespace sagami::kernel {

class Ps2Controller;

enum class Key {
    None,
    CtrlQ, CtrlS,
    Up, Down, Left, Right,
    Return, Space, Backspace, Escape,
    A, B, C, D, E, F, G, H, I, J, K, L, M, N, O, P, Q, R, S, T, U, V, W, X, Y, Z,
    UpperA, UpperB, UpperC, UpperD, UpperE, UpperF, UpperG, UpperH, UpperI, UpperJ, UpperK, UpperL, UpperM,
    UpperN, UpperO, UpperP, UpperQ, UpperR, UpperS, UpperT, UpperU, UpperV, UpperW, UpperX, UpperY, UpperZ,
    Num0, Num1, Num2, Num3, Num4, Num5, Num6, Num7, Num8, Num9,
    Slash, Dot, Comma, Minus, Equals, LeftBracket, RightBracket, Semicolon, Quote, Backslash, Grave,
    Exclamation, At, Hash, Dollar, Percent, Caret, Ampersand, Star, LeftParen, RightParen,
    Underscore, Plus, LeftBrace, RightBrace, Colon, DoubleQuote, Pipe, LessThan, GreaterThan, Question, Tilde,
    Tab, Alt, Home, End, PageUp, PageDown, Delete, Insert,
    F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
    // Appended after F12 so existing ordinals never change.
    CtrlA, CtrlB, CtrlC, CtrlD, CtrlE, CtrlF, CtrlG, CtrlH, CtrlI, CtrlJ, CtrlK, CtrlL, CtrlM,
    CtrlN, CtrlO, CtrlP, CtrlR, CtrlT, CtrlU, CtrlV, CtrlW, CtrlX, CtrlY, CtrlZ,
};

class Ps2Keyboard {
public:
    // Returns false when the device does not ACK (absent port).
    bool initialize(Ps2Controller& controller);
    Key handleByte(uint8_t scancode);

private:
    [[nodiscard]] Key applyLetterCase(Key key) const;

    bool extended_ = false;
    bool release_prefix_ = false;
    bool left_shift_down_ = false;
    bool right_shift_down_ = false;
    bool control_down_ = false;
    bool left_alt_down_ = false;
    bool right_alt_down_ = false;
    bool caps_lock_down_ = false;
    bool uppercase_enabled_ = false;
};

} // namespace sagami::kernel
