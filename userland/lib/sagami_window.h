#pragma once

// Client-window helper for userland GUI programs.
//
// A program opens a window, draws into a tightly packed 0xAARRGGBB
// pixel buffer, and presents it; the desktop composites the frame
// inside a real window (title bar, taskbar entry, move/resize) and
// routes keyboard and pointer input back while the window is
// focused. One client window exists at a time, shared with DOOM.
//
// Input records come from /dev/input/event0:
//   type 1 (key):     code is a Ps2Keyboard Key ordinal (see
//                     sagami_key_char / sagami_key_name below)
//   type 3 (pointer): x/y are absolute client-frame coordinates,
//                     buttons is a bitfield (1 left, 2 right, 4 middle)

#include "sagami_graphics.h"

enum {
    SAGAMI_WINDOW_EVENT_KEY = 1,
    SAGAMI_WINDOW_EVENT_POINTER = 3,
};

struct sagami_window_event {
    unsigned int type;
    int code;    // key ordinal for key events
    int value;   // 1 = press
    int x;       // pointer position in frame coordinates
    int y;
    unsigned int buttons;
};

typedef struct sagami_window {
    int display_fd;
    int input_fd;
    int buffer_fd;
    unsigned int* pixels;
    unsigned int width;
    unsigned int height;
} sagami_window_t;

// The frame memfd is mapped at a fixed address clear of the ELF
// image (0x40000000) and DOOM's backbuffer (0x43000000).
#define SAGAMI_WINDOW_FRAME_ADDRESS ((void*)0x44000000u)
#define SAGAMI_WINDOW_MAX_WIDTH 1280u
#define SAGAMI_WINDOW_MAX_HEIGHT 800u

static inline int sagami_window_set_title(sagami_window_t* window,
                                          const char* title) {
    if (!window || window->display_fd < 0 || !title) return -1;
    char buffer[sizeof(struct sagami_display_command) + 63];
    struct sagami_display_command* command =
        (struct sagami_display_command*)buffer;
    int length = 0;
    while (title[length] != '\0' && length < 63) ++length;
    command->type = 3; // WindowTitle
    command->buffer_fd = 0;
    command->x = 0;
    command->y = 0;
    command->width = (sagami_u32)length;
    command->height = 0;
    for (int i = 0; i < length; ++i) {
        buffer[sizeof(struct sagami_display_command) + i] = title[i];
    }
    return sagami_write(window->display_fd, buffer,
                        (int)sizeof(struct sagami_display_command) + length) < 0
               ? -1
               : 0;
}

static inline int sagami_window_open(sagami_window_t* window,
                                     unsigned int width, unsigned int height,
                                     const char* title) {
    if (!window || width == 0 || height == 0 ||
        width > SAGAMI_WINDOW_MAX_WIDTH ||
        height > SAGAMI_WINDOW_MAX_HEIGHT) {
        return -1;
    }
    window->display_fd = -1;
    window->input_fd = -1;
    window->buffer_fd = -1;
    window->pixels = (unsigned int*)0;
    window->width = width;
    window->height = height;

    window->display_fd = sagami_open("/dev/display0", 0);
    if (window->display_fd < 0) return -1;
    // First read returns the display mode; drain it so later reads
    // are events. The mode itself is not needed for a client window.
    struct sagami_display_mode_info mode;
    sagami_read(window->display_fd, (char*)&mode, (int)sizeof(mode));

    const int byte_size = (int)(width * height * 4u);
    window->buffer_fd = sagami_memfd_create(byte_size);
    if (window->buffer_fd < 0) return -1;
    if (sagami_ftruncate(window->buffer_fd, byte_size) < 0) return -1;
    long mapped = sagami_mmap(SAGAMI_WINDOW_FRAME_ADDRESS, byte_size,
                              window->buffer_fd);
    if (mapped < 0) return -1;
    window->pixels = (unsigned int*)SAGAMI_WINDOW_FRAME_ADDRESS;

    window->input_fd = sagami_open("/dev/input/event0", 0);
    if (title) sagami_window_set_title(window, title);
    return 0;
}

static inline int sagami_window_present(sagami_window_t* window) {
    if (!window || window->display_fd < 0 || window->buffer_fd < 0) {
        return -1;
    }
    struct sagami_display_command command;
    command.type = SAGAMI_DISPLAY_COMMAND_WINDOW_FRAME;
    command.buffer_fd = (sagami_u32)window->buffer_fd;
    command.x = 0;
    command.y = 0;
    command.width = window->width;
    command.height = window->height;
    return sagami_write(window->display_fd, (const char*)&command,
                        (int)sizeof(command)) < 0
               ? -1
               : 0;
}

// Raw chrome mode: the frame already contains the window decoration
// (the Win32 runtime draws a Windows 7 Aero frame), so the desktop
// shows it as the whole window. Set before the first present.
static inline int sagami_window_set_raw_chrome(sagami_window_t* window,
                                               int raw) {
    if (!window || window->display_fd < 0) return -1;
    struct sagami_display_command command;
    command.type = 5; // WindowChrome
    command.buffer_fd = 0;
    command.x = 0;
    command.y = 0;
    command.width = raw ? 1u : 0u;
    command.height = 0;
    return sagami_write(window->display_fd, (const char*)&command,
                        (int)sizeof(command)) < 0
               ? -1
               : 0;
}

// Hide the window and release the client slot. The frame mapping is
// left in place so the window can be reopened in the same process.
static inline void sagami_window_close(sagami_window_t* window) {
    if (!window || window->display_fd < 0) return;
    struct sagami_display_command command;
    command.type = 4; // WindowClose
    command.buffer_fd = 0;
    command.x = 0;
    command.y = 0;
    command.width = 0;
    command.height = 0;
    sagami_write(window->display_fd, (const char*)&command,
                 (int)sizeof(command));
    if (window->input_fd >= 0) sagami_close(window->input_fd);
    if (window->buffer_fd >= 0) sagami_close(window->buffer_fd);
    sagami_close(window->display_fd);
    window->display_fd = -1;
    window->input_fd = -1;
    window->buffer_fd = -1;
    window->pixels = (unsigned int*)0;
}

// Returns 1 when an event was read, 0 when none is pending.
static inline int sagami_window_poll_event(sagami_window_t* window,
                                           struct sagami_window_event* event) {
    if (!window || window->input_fd < 0 || !event) return 0;
    struct {
        unsigned int type;
        int code;
        int value;
        int dx;
        int dy;
        unsigned int buttons;
    } record;
    int count = sagami_read(window->input_fd, (char*)&record,
                            (int)sizeof(record));
    if (count != (int)sizeof(record)) return 0;
    event->type = record.type;
    event->code = record.code;
    event->value = record.value;
    event->x = record.code;
    event->y = record.value;
    event->buttons = record.buttons;
    if (record.type == SAGAMI_WINDOW_EVENT_KEY) {
        event->x = 0;
        event->y = 0;
    }
    return 1;
}

// Key ordinals mirror kernel Ps2Keyboard::Key. Printable keys map to
// their character; everything else returns 0 (see sagami_key_name).
static inline char sagami_key_char(int code) {
    if (code >= 11 && code <= 36) return (char)('a' + code - 11);
    if (code >= 37 && code <= 62) return (char)('A' + code - 37);
    if (code >= 63 && code <= 72) return (char)('0' + code - 63);
    switch (code) {
        case 7: return '\r';   // Return
        case 8: return ' ';    // Space
        case 9: return '\b';   // Backspace
        case 10: return 27;    // Escape
        case 73: return '/';
        case 74: return '.';
        case 75: return ',';
        case 76: return '-';
        case 77: return '=';
        case 78: return '[';
        case 79: return ']';
        case 80: return ';';
        case 81: return '\'';
        case 82: return '\\';
        case 83: return '`';
        case 84: return '!';
        case 85: return '@';
        case 86: return '#';
        case 87: return '$';
        case 88: return '%';
        case 89: return '^';
        case 90: return '&';
        case 91: return '*';
        case 92: return '(';
        case 93: return ')';
        case 94: return '_';
        case 95: return '+';
        case 96: return '{';
        case 97: return '}';
        case 98: return ':';
        case 99: return '"';
        case 100: return '|';
        case 101: return '<';
        case 102: return '>';
        case 103: return '?';
        case 104: return '~';
        case 105: return '\t'; // Tab
        default: return 0;
    }
}

// Ctrl+letter keys: CtrlQ/CtrlS keep their early ordinals (1/2);
// the rest were appended after F12 (125..148, q and s omitted).
// Returns 'a'..'z', or 0 when the key is not a Ctrl+letter.
static inline char sagami_key_ctrl_letter(int code) {
    if (code == 1) return 'q';
    if (code == 2) return 's';
    if (code < 125 || code > 148) return 0;
    int index = code - 125;
    if (index >= 16) ++index; // skip q
    if (index >= 18) ++index; // skip s
    return (char)('a' + index);
}

static inline const char* sagami_key_name(int code) {
    static char ctrl_name[11] = "Control-x";
    char ctrl = sagami_key_ctrl_letter(code);
    if (ctrl) {
        ctrl_name[8] = ctrl;
        return ctrl_name;
    }
    switch (code) {
        case 3: return "Up";
        case 4: return "Down";
        case 5: return "Left";
        case 6: return "Right";
        case 7: return "Return";
        case 8: return "space";
        case 9: return "BackSpace";
        case 10: return "Escape";
        case 1: return "Control-q";
        case 2: return "Control-s";
        case 105: return "Tab";
        case 106: return "Alt";
        case 107: return "Home";
        case 108: return "End";
        case 109: return "PageUp";
        case 110: return "PageDown";
        case 111: return "Delete";
        case 112: return "Insert";
        case 113: return "F1";
        case 114: return "F2";
        case 115: return "F3";
        case 116: return "F4";
        case 117: return "F5";
        case 118: return "F6";
        case 119: return "F7";
        case 120: return "F8";
        case 121: return "F9";
        case 122: return "F10";
        case 123: return "F11";
        case 124: return "F12";
        default: return "";
    }
}
