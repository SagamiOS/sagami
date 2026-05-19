#include "sagami_syscalls.h"

// Helper definitions
#define WIDTH 8
#define HEIGHT 8
#define MINE_COUNT 10

static int strlen_s(const char* s) {
    int len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static void print(const char* s) {
    sagami_write(1, s, strlen_s(s));
}

static void print_uint(unsigned int value) {
    char digits[11];
    int count = 0;
    if (value == 0) {
        print("0");
        return;
    }
    while (value > 0 && count < (int)sizeof(digits)) {
        digits[count++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while (count > 0) {
        char c = digits[--count];
        sagami_write(1, &c, 1);
    }
}

// Game State
static unsigned char grid[WIDTH * HEIGHT]; // bit 0: mine, bit 1: revealed, bit 2: flagged, bits 3-6: neighbor count
static int cursor_x = 0;
static int cursor_y = 0;
static int game_over = 0;
static int won = 0;
static int initialized = 0;

static void reveal_cell(int cx, int cy) {
    int idx = cy * WIDTH + cx;
    if (grid[idx] & 2) return; // already revealed
    if (grid[idx] & 4) return; // flagged

    grid[idx] |= 2; // set revealed

    // if neighbor count is 0, auto-reveal adjacent
    int count = (grid[idx] >> 3) & 0x0F;
    if (count == 0 && !(grid[idx] & 1)) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                int ny = cy + dy;
                int nx = cx + dx;
                if (ny >= 0 && ny < HEIGHT && nx >= 0 && nx < WIDTH) {
                    reveal_cell(nx, ny);
                }
            }
        }
    }
}

static void draw_board(void) {
    // Clear screen
    print("\f");
    print("\x1B[1;36m*** Sagami Minesweeper (CUI Edition) ***\x1B[0m\n");
    print("Move: \x1B[1;33mW/A/S/D\x1B[0m | Reveal: \x1B[1;32mSpace\x1B[0m | Flag: \x1B[1;35mF\x1B[0m | Reset: \x1B[1;37mR\x1B[0m\n\n");

    print("   ");
    for (int x = 0; x < WIDTH; ++x) {
        print_uint(x);
        print(" ");
    }
    print("\n");

    for (int y = 0; y < HEIGHT; ++y) {
        print_uint(y);
        print("  ");
        for (int x = 0; x < WIDTH; ++x) {
            int idx = y * WIDTH + x;
            int is_cursor = (x == cursor_x && y == cursor_y);

            if (is_cursor) {
                print("\x1B[1;37;44m"); // Cursor highlighted in blue/white
            }

            if (grid[idx] & 2) {
                // Revealed
                if (grid[idx] & 1) {
                    print("\x1B[1;31m*\x1B[0m"); // Mine
                } else {
                    int count = (grid[idx] >> 3) & 0x0F;
                    if (count == 0) {
                        print(" ");
                    } else {
                        // Colored numbers
                        if (count == 1) print("\x1B[1;34m1\x1B[0m");
                        else if (count == 2) print("\x1B[1;32m2\x1B[0m");
                        else if (count == 3) print("\x1B[1;31m3\x1B[0m");
                        else if (count == 4) print("\x1B[1;35m4\x1B[0m");
                        else {
                            print_uint(count);
                        }
                    }
                }
            } else if (grid[idx] & 4) {
                // Flagged
                print("\x1B[1;33mF\x1B[0m");
            } else {
                // Unrevealed
                print(".");
            }

            if (is_cursor) {
                print("\x1B[0m");
            }
            print(" ");
        }
        print("\n");
    }

    print("\n");
    if (game_over) {
        print("\x1B[1;31m💥 GAME OVER! You stepped on a mine. Press R to restart. 💥\x1B[0m\n");
    } else if (won) {
        print("\x1B[1;32m😎 CONGRATULATIONS! You cleared the minefield! Press R to restart. 😎\x1B[0m\n");
    } else {
        print("Status: Playing...\n");
    }
}

static void init_game(int start_x, int start_y) {
    for (int i = 0; i < WIDTH * HEIGHT; ++i) {
        grid[i] = 0;
    }
    game_over = 0;
    won = 0;

    // Place mines randomly but avoid start_x, start_y
    unsigned int seed = 1234567; // dummy seed or could use system time/ticks if available
    int placed = 0;
    while (placed < MINE_COUNT) {
        seed = seed * 1103515245 + 12345;
        int rx = (seed / 65536) % WIDTH;
        seed = seed * 1103515245 + 12345;
        int ry = (seed / 65536) % HEIGHT;

        if (rx == start_x && ry == start_y) continue;
        int idx = ry * WIDTH + rx;
        if (!(grid[idx] & 1)) {
            grid[idx] |= 1; // set mine
            placed++;
        }
    }

    // Calculate neighbor counts
    for (int y = 0; y < HEIGHT; ++y) {
        for (int x = 0; x < WIDTH; ++x) {
            if (grid[y * WIDTH + x] & 1) continue;
            int count = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int ny = y + dy;
                    int nx = x + dx;
                    if (ny >= 0 && ny < HEIGHT && nx >= 0 && nx < WIDTH) {
                        if (grid[ny * WIDTH + nx] & 1) count++;
                    }
                }
            }
            grid[y * WIDTH + x] |= (count << 3);
        }
    }
    initialized = 1;
}

int main(void) {
    cursor_x = 0;
    cursor_y = 0;
    initialized = 0;
    game_over = 0;
    won = 0;

    // Pre-initialize empty board
    for (int i = 0; i < WIDTH * HEIGHT; ++i) {
        grid[i] = 0;
    }
    draw_board();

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
                print("\fExiting Minesweeper...\n");
                return 0;
            }

            if (c == 'r' || c == 'R') {
                initialized = 0;
                cursor_x = 0;
                cursor_y = 0;
                game_over = 0;
                won = 0;
                for (int idx = 0; idx < WIDTH * HEIGHT; ++idx) grid[idx] = 0;
                draw_board();
                continue;
            }

            if (game_over || won) continue;

            if (c == 'w' || c == 'W') {
                if (cursor_y > 0) cursor_y--;
            } else if (c == 's' || c == 'S') {
                if (cursor_y < HEIGHT - 1) cursor_y++;
            } else if (c == 'a' || c == 'A') {
                if (cursor_x > 0) cursor_x--;
            } else if (c == 'd' || c == 'D') {
                if (cursor_x < WIDTH - 1) cursor_x++;
            } else if (c == ' ') {
                if (!initialized) {
                    init_game(cursor_x, cursor_y);
                }
                int idx = cursor_y * WIDTH + cursor_x;
                if (!(grid[idx] & 4)) { // not flagged
                    if (grid[idx] & 1) {
                        // Explode all mines
                        for (int m = 0; m < WIDTH * HEIGHT; ++m) {
                            if (grid[m] & 1) grid[m] |= 2;
                        }
                        game_over = 1;
                    } else {
                        reveal_cell(cursor_x, cursor_y);
                        // Check win
                        int win = 1;
                        for (int m = 0; m < WIDTH * HEIGHT; ++m) {
                            if (!(grid[m] & 1) && !(grid[m] & 2)) {
                                win = 0;
                                break;
                            }
                        }
                        if (win) won = 1;
                    }
                }
            } else if (c == 'f' || c == 'F') {
                int idx = cursor_y * WIDTH + cursor_x;
                if (!(grid[idx] & 2)) {
                    grid[idx] ^= 4; // toggle flag
                }
            }

            draw_board();
        }
    }
    return 0;
}
