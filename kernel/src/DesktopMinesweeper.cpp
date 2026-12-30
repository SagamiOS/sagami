#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Pit.hpp"

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

const char* kDifficulty[3] = {"Easy", "Normal", "Hard"};
bool g_flag_mode = false;

Rect difficultyRect(const MinesLayout& layout, int32_t index) {
    return {layout.toolbar.x + 8 + index * 80, layout.toolbar.y + 3, 74, 24};
}
Rect newGameRect(const MinesLayout& layout) {
    return {layout.toolbar.x + 252, layout.toolbar.y + 3, 92, 24};
}
Rect flagModeRect(const MinesLayout& layout) {
    return {layout.toolbar.x + 350, layout.toolbar.y + 3, 92, 24};
}

int32_t countFlags() {
    int32_t flags = 0;
    const MinesState& mines = g_suite.mines;
    for (int32_t i = 0; i < mines.cols * mines.rows; ++i) {
        if (mines.grid[i] & 4) ++flags;
    }
    return flags;
}

int32_t countRevealed() {
    int32_t revealed = 0;
    const MinesState& mines = g_suite.mines;
    for (int32_t i = 0; i < mines.cols * mines.rows; ++i) {
        if ((mines.grid[i] & 2) && !(mines.grid[i] & 1)) ++revealed;
    }
    return revealed;
}

uint32_t elapsedSeconds() {
    const MinesState& mines = g_suite.mines;
    if (!mines.initialized) return 0;
    const uint32_t end = mines.finished_tick != 0
                             ? mines.finished_tick
                             : static_cast<uint32_t>(timerTicks());
    return (end - mines.started_tick) / 120;
}

void placeMines(int32_t safe_x, int32_t safe_y) {
    MinesState& mines = g_suite.mines;
    uint32_t seed = static_cast<uint32_t>(timerTicks()) * 2654435761u + 97u;
    int32_t placed = 0;
    while (placed < mines.mine_count) {
        seed = seed * 1103515245u + 12345u;
        const int32_t rx = static_cast<int32_t>((seed >> 16) %
                                                static_cast<uint32_t>(mines.cols));
        seed = seed * 1103515245u + 12345u;
        const int32_t ry = static_cast<int32_t>((seed >> 16) %
                                                static_cast<uint32_t>(mines.rows));
        // Keep the first click and its neighbours safe.
        if (rx >= safe_x - 1 && rx <= safe_x + 1 &&
            ry >= safe_y - 1 && ry <= safe_y + 1) continue;
        const int32_t idx = ry * mines.cols + rx;
        if (!(mines.grid[idx] & 1)) {
            mines.grid[idx] |= 1;
            ++placed;
        }
    }
    for (int32_t y = 0; y < mines.rows; ++y) {
        for (int32_t x = 0; x < mines.cols; ++x) {
            if (mines.grid[y * mines.cols + x] & 1) continue;
            int32_t count = 0;
            for (int32_t dy = -1; dy <= 1; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    const int32_t nx = x + dx;
                    const int32_t ny = y + dy;
                    if (nx >= 0 && nx < mines.cols && ny >= 0 && ny < mines.rows &&
                        (mines.grid[ny * mines.cols + nx] & 1)) ++count;
                }
            }
            mines.grid[y * mines.cols + x] |= static_cast<uint8_t>(count << 3);
        }
    }
    mines.initialized = true;
    mines.started_tick = static_cast<uint32_t>(timerTicks());
    mines.finished_tick = 0;
}

void finishIfWon() {
    MinesState& mines = g_suite.mines;
    if (countRevealed() != mines.cols * mines.rows - mines.mine_count) return;
    mines.won = true;
    mines.finished_tick = static_cast<uint32_t>(timerTicks());
    const uint32_t seconds = elapsedSeconds();
    uint32_t& best = mines.best_seconds[mines.difficulty];
    if (best == 0 || seconds < best) best = seconds == 0 ? 1 : seconds;
}

void loseGame() {
    MinesState& mines = g_suite.mines;
    mines.game_over = true;
    mines.finished_tick = static_cast<uint32_t>(timerTicks());
    for (int32_t i = 0; i < mines.cols * mines.rows; ++i) {
        if (mines.grid[i] & 1) mines.grid[i] |= 2;
    }
}

} // namespace

void Desktop::drawMinesweeper(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    MinesState& mines = g_suite.mines;
    const MinesLayout layout = minesLayout(window, mines.cols, mines.rows);
    framebuffer.fillRect(layout.content, pal.bg);

    framebuffer.fillRect(layout.toolbar, pal.sidebar);
    framebuffer.fillRect({layout.toolbar.x, layout.toolbar.y + layout.toolbar.height - 1,
                          layout.toolbar.width, 1}, pal.border);
    for (int32_t i = 0; i < 3; ++i) {
        const Rect rect = difficultyRect(layout, i);
        drawButton(framebuffer, rect, kDifficulty[i], pal, mines.difficulty == i,
                   pointIn(rect, cursor_x_, cursor_y_));
    }
    drawButton(framebuffer, newGameRect(layout), "New Game", pal, false,
               pointIn(newGameRect(layout), cursor_x_, cursor_y_));
    drawButton(framebuffer, flagModeRect(layout), "Flag", pal, g_flag_mode,
               pointIn(flagModeRect(layout), cursor_x_, cursor_y_));

    framebuffer.drawRect({layout.board.x - 1, layout.board.y - 1,
                          layout.board.width + 2, layout.board.height + 2}, pal.border);
    const Rgba number_colors[9] = {
        {0, 0, 0, 255}, pal.accent, pal.good, pal.bad,
        {140, 100, 230, 255}, {240, 140, 50, 255},
        {40, 190, 200, 255}, pal.text, pal.muted,
    };
    for (int32_t y = 0; y < mines.rows; ++y) {
        for (int32_t x = 0; x < mines.cols; ++x) {
            const uint8_t cell = mines.grid[y * mines.cols + x];
            const bool revealed = (cell & 2) != 0;
            const bool flagged = (cell & 4) != 0;
            const bool mine = (cell & 1) != 0;
            const int32_t adjacent = (cell >> 3) & 0x0F;
            const Rect rect {layout.board.x + x * layout.cell,
                             layout.board.y + y * layout.cell,
                             layout.cell, layout.cell};
            const bool hovered = pointIn(rect, cursor_x_, cursor_y_) &&
                                 !mines.game_over && !mines.won;
            Rgba bg = revealed ? pal.bg : hovered ? pal.hover : pal.panel;
            if (revealed && mine) bg = pal.bad;
            framebuffer.fillRect(rect, bg);
            framebuffer.drawRect(rect, pal.border);
            const int32_t text_x = rect.x + (layout.cell - font.charAdvance('8')) / 2;
            const int32_t text_y = rect.y + (layout.cell - BitmapFont::line_height) / 2;
            if (revealed && mine) {
                font.drawText(framebuffer, text_x, text_y, "*",
                              {255, 255, 255, 255});
            } else if (revealed && adjacent > 0) {
                char digit[2] = {static_cast<char>('0' + adjacent), '\0'};
                font.drawText(framebuffer, text_x, text_y, digit,
                              number_colors[adjacent]);
            } else if (!revealed && flagged) {
                font.drawText(framebuffer, text_x, text_y, "F", pal.warn);
            }
        }
    }

    const int32_t side_x = layout.side.x;
    int32_t y = layout.side.y;
    char value[32];
    const int32_t remaining = mines.mine_count - countFlags();
    appendSigned(value, sizeof(value), 0, remaining);
    drawLabelValue(framebuffer, side_x, y, layout.side.width, "Mines", value, pal);
    y += 26;
    appendNum(value, sizeof(value), 0, elapsedSeconds());
    int32_t index = 0;
    while (value[index] != '\0') ++index;
    appendText(value, sizeof(value), index, "s");
    drawLabelValue(framebuffer, side_x, y, layout.side.width, "Time", value, pal);
    y += 26;
    if (mines.best_seconds[mines.difficulty] > 0) {
        appendNum(value, sizeof(value), 0, mines.best_seconds[mines.difficulty]);
        index = 0;
        while (value[index] != '\0') ++index;
        appendText(value, sizeof(value), index, "s");
    } else {
        appendText(value, sizeof(value), 0, "--");
    }
    drawLabelValue(framebuffer, side_x, y, layout.side.width, "Best", value, pal);
    y += 26;
    const int32_t safe_cells = mines.cols * mines.rows - mines.mine_count;
    const int32_t revealed = countRevealed();
    index = appendNum(value, sizeof(value), 0, static_cast<uint32_t>(revealed));
    index = appendText(value, sizeof(value), index, "/");
    appendNum(value, sizeof(value), index, static_cast<uint32_t>(safe_cells));
    drawLabelValue(framebuffer, side_x, y, layout.side.width, "Cleared", value, pal);
    y += 24;
    drawMeter(framebuffer, {side_x, y, layout.side.width, 10},
              safe_cells > 0 ? static_cast<uint32_t>(revealed * 100 / safe_cells) : 0, pal);
    y += 28;
    font.drawText(framebuffer, side_x, y, "Left: reveal", pal.muted);
    font.drawText(framebuffer, side_x, y + 20, "Right: flag", pal.muted);
    font.drawText(framebuffer, side_x, y + 40, "Number: chord", pal.muted);
    if (mines.game_over) {
        font.drawText(framebuffer, side_x, y + 72, "GAME OVER", pal.bad);
    } else if (mines.won) {
        font.drawText(framebuffer, side_x, y + 72, "YOU WIN!", pal.good);
    } else if (!mines.initialized) {
        font.drawText(framebuffer, side_x, y + 72, "First click is safe.", pal.muted);
    }

    char left[64];
    index = appendText(left, sizeof(left), 0, kDifficulty[mines.difficulty]);
    index = appendText(left, sizeof(left), index, "  ");
    index = appendNum(left, sizeof(left), index, static_cast<uint32_t>(mines.cols));
    index = appendText(left, sizeof(left), index, "x");
    index = appendNum(left, sizeof(left), index, static_cast<uint32_t>(mines.rows));
    index = appendText(left, sizeof(left), index, "  ");
    index = appendNum(left, sizeof(left), index, static_cast<uint32_t>(mines.mine_count));
    appendText(left, sizeof(left), index, " mines");
    char right[32];
    index = appendNum(right, sizeof(right), 0, elapsedSeconds());
    appendText(right, sizeof(right), index, "s");
    drawStatusBar(framebuffer, layout.content, pal, left, right);
}

bool Desktop::activateMinesweeperControl(const WindowModel& window) {
    MinesState& mines = g_suite.mines;
    const MinesLayout layout = minesLayout(window, mines.cols, mines.rows);
    for (int32_t i = 0; i < 3; ++i) {
        if (pointIn(difficultyRect(layout, i), cursor_x_, cursor_y_)) {
            setMinesDifficulty(static_cast<uint8_t>(i));
            render_requested_ = true;
            return true;
        }
    }
    if (pointIn(newGameRect(layout), cursor_x_, cursor_y_)) {
        resetMines();
        render_requested_ = true;
        return true;
    }
    if (pointIn(flagModeRect(layout), cursor_x_, cursor_y_)) {
        g_flag_mode = !g_flag_mode;
        render_requested_ = true;
        return true;
    }
    if (!pointIn(layout.board, cursor_x_, cursor_y_)) return false;
    if (mines.game_over || mines.won) return true;

    const int32_t cx = (cursor_x_ - layout.board.x) / layout.cell;
    const int32_t cy = (cursor_y_ - layout.board.y) / layout.cell;
    if (cx >= mines.cols || cy >= mines.rows) return false;
    const int32_t idx = cy * mines.cols + cx;
    const bool flagging = right_button_ || g_flag_mode;

    if (!mines.initialized) {
        if (flagging) return true; // flags before the first reveal do nothing
        placeMines(cx, cy);
    }

    if (flagging) {
        if (!(mines.grid[idx] & 2)) mines.grid[idx] ^= 4;
    } else if (mines.grid[idx] & 2) {
        // Chord: reveal neighbours when surrounding flags match the number.
        const int32_t adjacent = (mines.grid[idx] >> 3) & 0x0F;
        int32_t flags = 0;
        for (int32_t dy = -1; dy <= 1; ++dy) {
            for (int32_t dx = -1; dx <= 1; ++dx) {
                const int32_t nx = cx + dx;
                const int32_t ny = cy + dy;
                if (nx >= 0 && nx < mines.cols && ny >= 0 && ny < mines.rows &&
                    (mines.grid[ny * mines.cols + nx] & 4)) ++flags;
            }
        }
        if (adjacent > 0 && flags == adjacent) {
            for (int32_t dy = -1; dy <= 1 && !mines.game_over; ++dy) {
                for (int32_t dx = -1; dx <= 1; ++dx) {
                    const int32_t nx = cx + dx;
                    const int32_t ny = cy + dy;
                    if (nx < 0 || nx >= mines.cols || ny < 0 || ny >= mines.rows) continue;
                    const uint8_t cell = mines.grid[ny * mines.cols + nx];
                    if ((cell & 2) || (cell & 4)) continue;
                    if (cell & 1) {
                        loseGame();
                        break;
                    }
                    revealCell(nx, ny);
                }
            }
            if (!mines.game_over) finishIfWon();
        }
    } else if (!(mines.grid[idx] & 4)) {
        if (mines.grid[idx] & 1) {
            loseGame();
        } else {
            revealCell(cx, cy);
            finishIfWon();
        }
    }
    render_requested_ = true;
    return true;
}

} // namespace sagami::kernel
