/* See input_sagami.h. Key values come from doomkeys.h when building
 * for DOOM; host tests define SAGAMI_INPUT_HOST_TEST and get the same
 * numeric values from the table below (copied constants, not code). */
#include <string.h>

#include "input_sagami.h"

#ifdef SAGAMI_INPUT_HOST_TEST
#define KEY_UPARROW 0xad
#define KEY_DOWNARROW 0xaf
#define KEY_LEFTARROW 0xac
#define KEY_RIGHTARROW 0xae
#define KEY_STRAFE_L 0xa0
#define KEY_STRAFE_R 0xa1
#define KEY_USE 0xa2
#define KEY_FIRE 0xa3
#define KEY_ESCAPE 27
#define KEY_ENTER 13
#define KEY_TAB 9
#define KEY_BACKSPACE 0x7f
#define KEY_EQUALS 0x3d
#define KEY_MINUS 0x2d
#define KEY_RSHIFT (0x80 + 0x36)
#define KEY_RALT (0x80 + 0x38)
#define KEY_CAPSLOCK (0x80 + 0x3a)
#define KEY_HOME (0x80 + 0x47)
#define KEY_END (0x80 + 0x4f)
#define KEY_PGUP (0x80 + 0x49)
#define KEY_PGDN (0x80 + 0x51)
#define KEY_INS (0x80 + 0x52)
#define KEY_DEL (0x80 + 0x53)
#define KEY_F1 (0x80 + 0x3b)
#define KEY_F2 (0x80 + 0x3c)
#define KEY_F3 (0x80 + 0x3d)
#define KEY_F4 (0x80 + 0x3e)
#define KEY_F5 (0x80 + 0x3f)
#define KEY_F6 (0x80 + 0x40)
#define KEY_F7 (0x80 + 0x41)
#define KEY_F8 (0x80 + 0x42)
#define KEY_F9 (0x80 + 0x43)
#define KEY_F10 (0x80 + 0x44)
#define KEY_F11 (0x80 + 0x57)
#define KEY_F12 (0x80 + 0x58)
#else
#include "doomkeys.h"
#endif

/* Kernel Key enum ordinals (kernel/include/sagami/kernel/
 * Ps2Keyboard.hpp). Kept numeric because userland has no shared
 * header for it yet; if the enum changes, this table must follow.
 * Values from 105 up are the proposed append-only additions (Tab,
 * modifiers, F-keys, navigation) that the kernel does not report
 * yet; mapping them now means no userland change is needed when it
 * does. */
enum sagami_key {
    SK_UP = 3, SK_DOWN = 4, SK_LEFT = 5, SK_RIGHT = 6,
    SK_RETURN = 7, SK_SPACE = 8, SK_BACKSPACE = 9, SK_ESCAPE = 10,
    SK_A = 11, /* .. SK_Z = 36, letters are contiguous */
    SK_UPPER_A = 37, /* .. SK_UPPER_Z = 62 */
    SK_NUM0 = 63, /* .. SK_NUM9 = 72 */
    SK_SLASH = 73, SK_DOT = 74, SK_COMMA = 75, SK_MINUS = 76,
    SK_EQUALS = 77, SK_LEFT_BRACKET = 78, SK_RIGHT_BRACKET = 79,
    SK_SEMICOLON = 80, SK_QUOTE = 81, SK_BACKSLASH = 82, SK_GRAVE = 83,
    SK_EXCLAMATION = 84, SK_AT = 85, SK_HASH = 86, SK_DOLLAR = 87,
    SK_PERCENT = 88, SK_CARET = 89, SK_AMPERSAND = 90, SK_STAR = 91,
    SK_LEFT_PAREN = 92, SK_RIGHT_PAREN = 93, SK_UNDERSCORE = 94,
    SK_PLUS = 95, SK_LEFT_BRACE = 96, SK_RIGHT_BRACE = 97,
    SK_COLON = 98, SK_DOUBLE_QUOTE = 99, SK_PIPE = 100,
    SK_LESS_THAN = 101, SK_GREATER_THAN = 102, SK_QUESTION = 103,
    SK_TILDE = 104,
    SK_TAB = 105, SK_LEFT_SHIFT = 106, SK_RIGHT_SHIFT = 107,
    SK_LEFT_CTRL = 108, SK_RIGHT_CTRL = 109,
    SK_LEFT_ALT = 110, SK_RIGHT_ALT = 111,
    SK_F1 = 112, /* .. SK_F12 = 123 */
    SK_CAPS_LOCK = 124, SK_HOME = 125, SK_END = 126,
    SK_PAGE_UP = 127, SK_PAGE_DOWN = 128, SK_INSERT = 129,
    SK_DELETE = 130,
};

unsigned char sagami_input_translate(int32_t code) {
    if (code >= SK_A && code <= SK_A + 25) {
        return (unsigned char)('a' + (code - SK_A));
    }
    if (code >= SK_UPPER_A && code <= SK_UPPER_A + 25) {
        return (unsigned char)('a' + (code - SK_UPPER_A));
    }
    if (code >= SK_NUM0 && code <= SK_NUM0 + 9) {
        return (unsigned char)('0' + (code - SK_NUM0));
    }
    if (code >= SK_F1 && code <= SK_F1 + 11) {
        static const unsigned char fkeys[] = {
            KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6,
            KEY_F7, KEY_F8, KEY_F9, KEY_F10, KEY_F11, KEY_F12,
        };
        return fkeys[code - SK_F1];
    }
    switch (code) {
    case SK_UP: return KEY_UPARROW;
    case SK_DOWN: return KEY_DOWNARROW;
    case SK_LEFT: return KEY_LEFTARROW;
    case SK_RIGHT: return KEY_RIGHTARROW;
    case SK_RETURN: return KEY_ENTER;
    case SK_SPACE: return KEY_USE;
    case SK_BACKSPACE: return KEY_BACKSPACE;
    case SK_ESCAPE: return KEY_ESCAPE;
    case SK_COMMA:
    case SK_LESS_THAN: return KEY_STRAFE_L;
    case SK_DOT:
    case SK_GREATER_THAN: return KEY_STRAFE_R;
    case SK_SLASH:
    case SK_QUESTION: return '/';
    case SK_MINUS:
    case SK_UNDERSCORE: return KEY_MINUS;
    case SK_EQUALS:
    case SK_PLUS: return KEY_EQUALS;
    case SK_LEFT_BRACKET:
    case SK_LEFT_BRACE: return '[';
    case SK_RIGHT_BRACKET:
    case SK_RIGHT_BRACE: return ']';
    case SK_SEMICOLON:
    case SK_COLON: return ';';
    case SK_QUOTE:
    case SK_DOUBLE_QUOTE: return '\'';
    case SK_BACKSLASH:
    case SK_PIPE: return '\\';
    case SK_GRAVE:
    case SK_TILDE: return '`';
    /* Shifted digits select the same weapon as the digit itself. */
    case SK_EXCLAMATION: return '1';
    case SK_AT: return '2';
    case SK_HASH: return '3';
    case SK_DOLLAR: return '4';
    case SK_PERCENT: return '5';
    case SK_CARET: return '6';
    case SK_AMPERSAND: return '7';
    case SK_STAR: return '8';
    case SK_LEFT_PAREN: return '9';
    case SK_RIGHT_PAREN: return '0';
    case SK_TAB: return KEY_TAB;
    case SK_LEFT_SHIFT:
    case SK_RIGHT_SHIFT: return KEY_RSHIFT;
    case SK_LEFT_CTRL:
    case SK_RIGHT_CTRL: return KEY_FIRE;
    case SK_LEFT_ALT:
    case SK_RIGHT_ALT: return KEY_RALT;
    case SK_CAPS_LOCK: return KEY_CAPSLOCK;
    case SK_HOME: return KEY_HOME;
    case SK_END: return KEY_END;
    case SK_PAGE_UP: return KEY_PGUP;
    case SK_PAGE_DOWN: return KEY_PGDN;
    case SK_INSERT: return KEY_INS;
    case SK_DELETE: return KEY_DEL;
    default: return 0; /* None, CtrlQ, CtrlS, anything unknown */
    }
}

void sagami_input_init(struct sagami_input_state* state) {
    memset(state, 0, sizeof(*state));
}

static void queue_key(struct sagami_input_state* state, int pressed,
                      unsigned char key) {
    int next = (state->queue_tail + 1) % SAGAMI_INPUT_KEY_QUEUE;
    if (next == state->queue_head) {
        return; /* full: drop, DOOM polls every tic */
    }
    state->queue[state->queue_tail].pressed = pressed;
    state->queue[state->queue_tail].key = key;
    state->queue_tail = next;
}

static void press_code(struct sagami_input_state* state, int32_t code,
                       unsigned char key, uint32_t now_ms) {
    state->last_activity_ms[key] = now_ms;
    if (code >= 0 && code < 256 && state->code_down[code]) {
        return; /* typematic repeat of a key already down */
    }
    if (code >= 0 && code < 256) {
        state->code_down[code] = 1;
    }
    if (state->doom_ref[key] == 0) {
        queue_key(state, 1, key);
    }
    if (state->doom_ref[key] < 255) {
        state->doom_ref[key]++;
    }
}

static void release_code(struct sagami_input_state* state, int32_t code,
                         unsigned char key) {
    state->real_release_seen[key] = 1;
    if (code >= 0 && code < 256) {
        if (!state->code_down[code]) {
            return; /* release without a press we saw */
        }
        state->code_down[code] = 0;
    }
    if (state->doom_ref[key] > 0) {
        state->doom_ref[key]--;
    }
    if (state->doom_ref[key] == 0) {
        queue_key(state, 0, key);
    }
}

void sagami_input_handle(struct sagami_input_state* state,
                         const struct sagami_input_event* event,
                         uint32_t now_ms) {
    if (event->type == 2) {
        state->mouse_dx += event->dx;
        state->mouse_dy += event->dy;
        state->mouse_wheel += event->value;
        if (event->dx != 0 || event->dy != 0 || event->value != 0 ||
            event->buttons != state->mouse_buttons) {
            state->mouse_pending = 1;
        }
        state->mouse_buttons = event->buttons;
        return;
    }
    if (event->type != 1) {
        return;
    }
    unsigned char key = sagami_input_translate(event->code);
    if (!key) {
        return;
    }
    if (event->value == 0) {
        release_code(state, event->code, key);
    } else {
        /* 1 = press, 2 = repeat; both keep the key alive. */
        press_code(state, event->code, key, now_ms);
    }
}

void sagami_input_poll_synthetic(struct sagami_input_state* state,
                                 uint32_t now_ms) {
    for (int key = 0; key < 256; ++key) {
        if (state->doom_ref[key] == 0 || state->real_release_seen[key]) {
            continue;
        }
        if (now_ms - state->last_activity_ms[key] <
            SAGAMI_INPUT_SYNTHETIC_RELEASE_MS) {
            continue;
        }
        state->doom_ref[key] = 0;
        for (int code = 0; code < 256; ++code) {
            if (state->code_down[code] &&
                sagami_input_translate(code) == key) {
                state->code_down[code] = 0;
            }
        }
        queue_key(state, 0, (unsigned char)key);
    }
}

int sagami_input_next_key(struct sagami_input_state* state, int* pressed,
                          unsigned char* key) {
    if (state->queue_head == state->queue_tail) {
        return 0;
    }
    *pressed = state->queue[state->queue_head].pressed;
    *key = state->queue[state->queue_head].key;
    state->queue_head = (state->queue_head + 1) % SAGAMI_INPUT_KEY_QUEUE;
    return 1;
}

void sagami_input_inject_key(struct sagami_input_state* state, int pressed,
                             unsigned char key) {
    queue_key(state, pressed, key);
}

int sagami_input_take_mouse(struct sagami_input_state* state,
                            uint32_t* buttons, int32_t* dx, int32_t* dy,
                            int32_t* wheel) {
    if (!state->mouse_pending) {
        return 0;
    }
    *buttons = state->mouse_buttons;
    *dx = state->mouse_dx;
    *dy = state->mouse_dy;
    *wheel = state->mouse_wheel;
    state->mouse_dx = 0;
    state->mouse_dy = 0;
    state->mouse_wheel = 0;
    state->mouse_pending = 0;
    return 1;
}
