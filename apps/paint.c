#include "sagami_syscalls.h"

#define CANVAS_W 24
#define CANVAS_H 12

static int strlen_s(const char* s) {
    int len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static void print(const char* s) {
    sagami_write(1, s, strlen_s(s));
}

// Paint State
static unsigned char canvas[CANVAS_W * CANVAS_H];
static int cursor_x = 0;
static int cursor_y = 0;
static int selected_color = 1; // 0: Eraser, 1: Blue, 2: Green, 3: Red, 4: Yellow

static void draw_canvas(void) {
    print("\f");
    print("\x1B[1;36m*** Sagami Terminal Paint ***\x1B[0m\n");
    print("Move: \x1B[1;33mW/A/S/D\x1B[0m | Draw: \x1B[1;32mSpace\x1B[0m | Colors: \x1B[1;35m1-4 (0=Eraser)\x1B[0m | Clear: \x1B[1;37mC\x1B[0m\n");
    print("Active Color: ");
    if (selected_color == 0) print("\x1B[1;30;47m Eraser \x1B[0m");
    else if (selected_color == 1) print("\x1B[1;37;44m Blue \x1B[0m");
    else if (selected_color == 2) print("\x1B[1;37;42m Green \x1B[0m");
    else if (selected_color == 3) print("\x1B[1;37;41m Red \x1B[0m");
    else if (selected_color == 4) print("\x1B[1;30;43m Yellow \x1B[0m");
    print("\n\n");

    // Top border
    print("+");
    for (int x = 0; x < CANVAS_W; ++x) print("--");
    print("+\n");

    for (int y = 0; y < CANVAS_H; ++y) {
        print("|");
        for (int x = 0; x < CANVAS_W; ++x) {
            int idx = y * CANVAS_W + x;
            int is_cursor = (x == cursor_x && y == cursor_y);

            if (is_cursor) {
                print("\x1B[1;37;45m<>\x1B[0m"); // Flashing cursor markers
            } else {
                int col = canvas[idx];
                if (col == 0) print("  "); // Empty
                else if (col == 1) print("\x1B[44m  \x1B[0m"); // Blue
                else if (col == 2) print("\x1B[42m  \x1B[0m"); // Green
                else if (col == 3) print("\x1B[41m  \x1B[0m"); // Red
                else if (col == 4) print("\x1B[43m  \x1B[0m"); // Yellow
            }
        }
        print("|\n");
    }

    // Bottom border
    print("+");
    for (int x = 0; x < CANVAS_W; ++x) print("--");
    print("+\n");
}

int main(void) {
    cursor_x = 0;
    cursor_y = 0;
    selected_color = 1;
    for (int i = 0; i < CANVAS_W * CANVAS_H; ++i) canvas[i] = 0;

    draw_canvas();

    char buf[16];
    while (1) {
        int bytes = sagami_read(0, buf, sizeof(buf));
        if (bytes <= 0) {
            sagami_sleep(10);
            continue;
        }

        for (int i = 0; i < bytes; ++i) {
            char c = buf[i];

            if (c == 'q' || c == 'Q') {
                print("\fExiting Paint...\n");
                return 0;
            }

            if (c == 'c' || c == 'C') {
                for (int idx = 0; idx < CANVAS_W * CANVAS_H; ++idx) canvas[idx] = 0;
                draw_canvas();
                continue;
            }

            if (c >= '0' && c <= '4') {
                selected_color = c - '0';
                draw_canvas();
                continue;
            }

            if (c == 'w' || c == 'W') {
                if (cursor_y > 0) cursor_y--;
            } else if (c == 's' || c == 'S') {
                if (cursor_y < CANVAS_H - 1) cursor_y++;
            } else if (c == 'a' || c == 'A') {
                if (cursor_x > 0) cursor_x--;
            } else if (c == 'd' || c == 'D') {
                if (cursor_x < CANVAS_W - 1) cursor_x++;
            } else if (c == ' ') {
                canvas[cursor_y * CANVAS_W + cursor_x] = selected_color;
            }

            draw_canvas();
        }
    }
    return 0;
}
