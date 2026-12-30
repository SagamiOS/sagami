#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

void Desktop::writeTerminal(const char* text, uint32_t length) {
    terminal_ansi_output_ = false;
    for (uint32_t i = 0; i < length; ++i) {
        putTerminalChar(text[i]);
    }
    if (!terminal_ansi_output_ && !terminal_application_mode_) {
        scrollTerminalToCaret();
    }
    caret_visible_ = true;
    requestRender(terminalWindowDamageRect());
}

void Desktop::putTerminalChar(char c) {
    if (handleTerminalEscape(c)) {
        return;
    }

    if (c == '\n') {
        terminal_.cursor_row++;
        terminal_.cursor_col = 0;
    } else if (c == '\b') {
        if (terminal_.cursor_col > 0) {
            terminal_.cursor_col--;
            terminal_.lines[terminal_.cursor_row % terminal_rows][terminal_.cursor_col % terminal_columns] = ' ';
        }
    } else if (c == '\f') {
        clearTerminal();
    } else {
        terminal_.lines[terminal_.cursor_row % terminal_rows][terminal_.cursor_col % terminal_columns] = c;
        terminal_.cursor_col++;
        if (terminal_.cursor_col >= terminal_columns) {
            terminal_.cursor_row++;
            terminal_.cursor_col = 0;
        }
    }

    if (terminal_.cursor_row >= terminal_rows) {
        scrollTerminal();
    }
}

bool Desktop::handleTerminalEscape(char c) {
    if (terminal_escape_state_ == 0) {
        if (c == '\x1B') {
            terminal_ansi_output_ = true;
            terminal_escape_state_ = 1;
            terminal_csi_values_[0] = 0;
            terminal_csi_values_[1] = 0;
            terminal_csi_index_ = 0;
            terminal_csi_private_ = false;
            return true;
        }
        return false;
    }

    if (terminal_escape_state_ == 1) {
        if (c == '[') {
            terminal_escape_state_ = 2;
            return true;
        }
        terminal_escape_state_ = 0;
        return true;
    }

    if (c == '?') {
        terminal_csi_private_ = true;
        return true;
    }
    if (c >= '0' && c <= '9') {
        terminal_csi_values_[terminal_csi_index_] =
            terminal_csi_values_[terminal_csi_index_] * 10u + static_cast<uint32_t>(c - '0');
        return true;
    }
    if (c == ';') {
        if (terminal_csi_index_ < 1) {
            terminal_csi_index_++;
        }
        return true;
    }

    const uint32_t first = terminal_csi_values_[0];
    const uint32_t second = terminal_csi_values_[1];
    if (terminal_csi_private_ && first == 1049 && c == 'h') {
        terminal_application_mode_ = true;
    } else if (terminal_csi_private_ && first == 1049 && c == 'l') {
        terminal_application_mode_ = false;
        scrollTerminalToCaret();
    } else if (c == 'H' || c == 'f') {
        uint32_t row = first == 0 ? 0 : first - 1;
        uint32_t col = second == 0 ? 0 : second - 1;
        if (row >= terminal_rows) {
            row = terminal_rows - 1;
        }
        if (col >= terminal_columns) {
            col = terminal_columns - 1;
        }
        terminal_.cursor_row = row;
        terminal_.cursor_col = col;
    } else if (c == 'J') {
        if (first == 2 || first == 0) {
            clearTerminal();
        }
    } else if (c == 'K') {
        clearTerminalLine(terminal_.cursor_row);
    } else if (c == 'A') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_row = terminal_.cursor_row > amount ? terminal_.cursor_row - amount : 0;
    } else if (c == 'B') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_row = clampUint(terminal_.cursor_row + amount, terminal_rows - 1);
    } else if (c == 'C') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_col = clampUint(terminal_.cursor_col + amount, terminal_columns - 1);
    } else if (c == 'D') {
        const uint32_t amount = first == 0 ? 1 : first;
        terminal_.cursor_col = terminal_.cursor_col > amount ? terminal_.cursor_col - amount : 0;
    }

    terminal_escape_state_ = 0;
    terminal_csi_values_[0] = 0;
    terminal_csi_values_[1] = 0;
    terminal_csi_index_ = 0;
    terminal_csi_private_ = false;
    return true;
}

void Desktop::clearTerminal() {
    for (uint32_t i = 0; i < terminal_rows; ++i) {
        clearTerminalLine(i);
    }
    terminal_.cursor_row = 0;
    terminal_.cursor_col = 0;
    terminal_row_offset_ = 0;
    terminal_col_offset_ = 0;
}

void Desktop::clearTerminalLine(uint32_t row) {
    if (row >= terminal_rows) {
        return;
    }
    for (uint32_t j = 0; j < terminal_columns; ++j) {
        terminal_.lines[row][j] = ' ';
    }
}

void Desktop::scrollTerminal() {
    for (uint32_t i = 0; i < terminal_rows - 1; ++i) {
        for (uint32_t j = 0; j < terminal_columns; ++j) {
            terminal_.lines[i][j] = terminal_.lines[i + 1][j];
        }
    }
    for (uint32_t j = 0; j < terminal_columns; ++j) {
        terminal_.lines[terminal_rows - 1][j] = ' ';
    }
    terminal_.cursor_row = terminal_rows - 1;
}

void Desktop::scrollTerminalToCaret() {
    uint32_t visible_columns = terminal_columns;
    uint32_t visible_rows = terminal_rows;

    for (int32_t i = static_cast<int32_t>(window_count) - 1; i >= 0; --i) {
        if (!windows_[i].visible || windows_[i].kind != WindowKind::Terminal) {
            continue;
        }

        const Rect text_rect = terminalTextRect(windows_[i]);
        const int32_t text_width = text_rect.width;
        const int32_t text_height = text_rect.height;
        if (text_width > BitmapFont::advance) {
            visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
        }
        if (text_height > BitmapFont::line_height) {
            visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
        }
        break;
    }

    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }
    if (visible_columns == 0) {
        visible_columns = 1;
    }
    if (visible_rows == 0) {
        visible_rows = 1;
    }

    if (terminal_.cursor_row < terminal_row_offset_) {
        terminal_row_offset_ = terminal_.cursor_row;
    } else if (terminal_.cursor_row >= terminal_row_offset_ + visible_rows) {
        terminal_row_offset_ = terminal_.cursor_row - visible_rows + 1;
    }

    if (terminal_.cursor_col < terminal_col_offset_) {
        terminal_col_offset_ = terminal_.cursor_col;
    } else if (terminal_.cursor_col >= terminal_col_offset_ + visible_columns) {
        terminal_col_offset_ = terminal_.cursor_col - visible_columns + 1;
    }

    terminal_row_offset_ = clampUint(terminal_row_offset_, terminal_rows - visible_rows);
    terminal_col_offset_ = clampUint(terminal_col_offset_, terminal_columns - visible_columns);
}

namespace {

// Tab-strip buttons, shared by drawing and hit testing.
Rect terminalButtonRect(const WindowModel& window, int32_t index) {
    const Rect tab = terminalTabRect(window);
    const int32_t widths[4] = {64, 52, 72, 84};
    int32_t x = tab.x + tab.width - 8;
    for (int32_t i = 3; i >= index; --i) x -= widths[i] + (i > index ? 6 : 0);
    return {x, tab.y + 2, widths[index], 24};
}

} // namespace

void Desktop::drawTerminal(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font; // UI font for chrome
    BitmapFont console_font(FontKind::Console); // terminal text, cmd-like
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const Rect content = contentRect(window);
    const Rect body = bodyRect(content);
    const bool light = theme_ == AppTheme::Light;
    const Rgba term_bg = light ? Rgba {255, 255, 255, 255}
                         : theme_ == AppTheme::Blue ? Rgba {8, 18, 34, 255}
                                                    : Rgba {10, 11, 14, 255};
    const Rgba term_text = light ? Rgba {28, 34, 44, 255} : Rgba {232, 238, 246, 255};
    framebuffer.fillRect(content, term_bg);

    // Tab strip: the single shell session plus real actions.
    const Rect tab = terminalTabRect(window);
    framebuffer.fillRect(tab, pal.sidebar);
    framebuffer.fillRect({tab.x, tab.y + tab.height - 1, tab.width, 1}, pal.border);
    const Rect session {tab.x + 8, tab.y + 2, 132, 24};
    framebuffer.fillRect(session, pal.selected);
    framebuffer.drawRect(session, pal.border);
    framebuffer.fillRect({session.x, session.y, session.width, 2}, pal.accent);
    drawMaterialIcon(framebuffer, MaterialIcon::Terminal, session.x + 7, session.y + 4, 16,
                     pal.accent);
    font.drawText(framebuffer, session.x + 29, session.y + 4, "shell", pal.text);
    const char* buttons[4] = {"Clear", "Top", "Bottom", "History"};
    for (int32_t i = 0; i < 4; ++i) {
        const Rect rect = terminalButtonRect(window, i);
        if (rect.x < session.x + session.width + 8) break;
        drawButton(framebuffer, rect, buttons[i], pal,
                   i == 3 && terminal_history_enabled_,
                   pointIn(rect, cursor_x_, cursor_y_));
    }

    const Rect text_rect = terminalTextRect(window);
    const int32_t text_x = text_rect.x;
    const int32_t text_y = text_rect.y;
    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_rect.width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_rect.width / BitmapFont::advance);
    }
    if (text_rect.height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_rect.height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) visible_columns = terminal_columns;
    if (visible_rows > terminal_rows) visible_rows = terminal_rows;

    if (terminal_history_enabled_) {
        terminal_col_offset_ = clampUint(terminal_col_offset_, terminal_columns - visible_columns);
        terminal_row_offset_ = clampUint(terminal_row_offset_, terminal_rows - visible_rows);
    } else {
        terminal_row_offset_ = terminal_.cursor_row >= visible_rows ? terminal_.cursor_row - visible_rows + 1 : 0;
        terminal_col_offset_ = terminal_.cursor_col >= visible_columns ? terminal_.cursor_col - visible_columns + 1 : 0;
    }

    for (uint32_t row = 0; row < visible_rows; ++row) {
        char row_str[terminal_columns + 1];
        for (uint32_t column = 0; column < visible_columns; ++column) {
            const uint32_t source_column = terminal_col_offset_ + column;
            row_str[column] = terminal_.lines[terminal_row_offset_ + row][source_column];
            if (row_str[column] == 0) row_str[column] = ' ';
        }
        row_str[visible_columns] = '\0';
        console_font.drawText(framebuffer, text_x, text_y + static_cast<int32_t>(row) * BitmapFont::line_height, row_str, term_text);
    }

    if (terminal_block_active_) {
        uint32_t first_row = terminal_block_start_row_;
        uint32_t first_col = terminal_block_start_col_;
        uint32_t last_row = terminal_block_end_row_;
        uint32_t last_col = terminal_block_end_col_;
        if (last_row < first_row || (last_row == first_row && last_col < first_col)) {
            first_row = terminal_block_end_row_;
            first_col = terminal_block_end_col_;
            last_row = terminal_block_start_row_;
            last_col = terminal_block_start_col_;
        }
        const uint32_t visible_first_row = terminal_row_offset_;
        const uint32_t visible_last_row = terminal_row_offset_ + visible_rows - 1;
        if (last_row >= visible_first_row && first_row <= visible_last_row) {
            if (first_row < visible_first_row) { first_row = visible_first_row; first_col = 0; }
            if (last_row > visible_last_row) { last_row = visible_last_row; last_col = terminal_columns - 1; }
            for (uint32_t row = first_row; row <= last_row && row < terminal_rows; ++row) {
                uint32_t row_first_col = row == first_row ? first_col : 0;
                uint32_t row_last_col = row == last_row ? last_col : terminal_columns - 1;
                if (row_first_col < terminal_col_offset_) row_first_col = terminal_col_offset_;
                if (row_last_col >= terminal_col_offset_ + visible_columns) {
                    row_last_col = terminal_col_offset_ + visible_columns - 1;
                }
                if (row_first_col > row_last_col) continue;
                const uint32_t visible_first = row_first_col - terminal_col_offset_;
                const uint32_t selected_columns = row_last_col - row_first_col + 1;
                const int32_t block_x = text_x + static_cast<int32_t>(visible_first) * BitmapFont::advance;
                const int32_t block_y = text_y + static_cast<int32_t>(row - terminal_row_offset_) * BitmapFont::line_height;
                framebuffer.fillRect({block_x, block_y, static_cast<int32_t>(selected_columns) * BitmapFont::advance, BitmapFont::line_height}, pal.selected);
                char selected_text[terminal_columns + 1];
                for (uint32_t column = 0; column < selected_columns; ++column) {
                    char c = terminal_.lines[row][row_first_col + column];
                    selected_text[column] = c == 0 ? ' ' : c;
                }
                selected_text[selected_columns] = '\0';
                console_font.drawText(framebuffer, block_x, block_y, selected_text, pal.text);
            }
        }
    }

    if (window.focused && caret_visible_ &&
        terminal_.cursor_row >= terminal_row_offset_ &&
        terminal_.cursor_row < terminal_row_offset_ + visible_rows &&
        terminal_.cursor_col >= terminal_col_offset_ &&
        terminal_.cursor_col < terminal_col_offset_ + visible_columns) {
        const int32_t caret_x = text_x + static_cast<int32_t>(terminal_.cursor_col - terminal_col_offset_) * BitmapFont::advance;
        const int32_t caret_y = text_y + static_cast<int32_t>(terminal_.cursor_row - terminal_row_offset_) * BitmapFont::line_height + 1;
        framebuffer.fillRect({caret_x, caret_y, 2, BitmapFont::line_height - 3}, pal.accent);
    }

    drawTerminalScrollbars(framebuffer, window, visible_columns, visible_rows);

    char left[80];
    int32_t index = appendText(left, sizeof(left), 0, "Ln ");
    index = appendNum(left, sizeof(left), index, terminal_.cursor_row + 1);
    index = appendText(left, sizeof(left), index, ", Col ");
    index = appendNum(left, sizeof(left), index, terminal_.cursor_col + 1);
    index = appendText(left, sizeof(left), index, "   ");
    index = appendNum(left, sizeof(left), index, visible_columns);
    index = appendText(left, sizeof(left), index, "x");
    index = appendNum(left, sizeof(left), index, visible_rows);
    if (terminal_row_offset_ > 0) {
        index = appendText(left, sizeof(left), index, "   scroll +");
        appendNum(left, sizeof(left), index, terminal_row_offset_);
    }
    (void)body;
    drawStatusBar(framebuffer, content, pal, left,
                  terminal_application_mode_ ? "application mode"
                  : terminal_history_enabled_ ? "history on" : "history off");
}

bool Desktop::activateTerminalControl(const WindowModel& window) {
    for (int32_t i = 0; i < 4; ++i) {
        if (!pointIn(terminalButtonRect(window, i), cursor_x_, cursor_y_)) continue;
        if (i == 0) {
            clearTerminal();
            terminal_block_active_ = false;
        } else if (i == 1) {
            terminal_history_enabled_ = true;
            terminal_row_offset_ = 0;
            terminal_col_offset_ = 0;
        } else if (i == 2) {
            scrollTerminalToCaret();
        } else {
            terminal_history_enabled_ = !terminal_history_enabled_;
            if (!terminal_history_enabled_) scrollTerminalToCaret();
        }
        render_requested_ = true;
        return true;
    }
    return false;
}

void Desktop::drawTerminalScrollbars(Framebuffer& framebuffer, const WindowModel& window, uint32_t visible_columns, uint32_t visible_rows) {
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const Rect text_rect = terminalTextRect(window);
    const Rect vertical_track {
        text_rect.x + text_rect.width + 2, text_rect.y,
        kScrollbarSize, text_rect.height,
    };
    const Rect horizontal_track {
        text_rect.x, text_rect.y + text_rect.height + 2,
        text_rect.width, kScrollbarSize,
    };
    framebuffer.fillRect(vertical_track, pal.sidebar);
    framebuffer.fillRect(horizontal_track, pal.sidebar);
    framebuffer.drawRect(vertical_track, pal.border);
    framebuffer.drawRect(horizontal_track, pal.border);

    const int32_t vertical_thumb_height = vertical_track.height <= 0 ? 0 : maxInt(18, (vertical_track.height * static_cast<int32_t>(visible_rows)) / static_cast<int32_t>(terminal_rows));
    const int32_t horizontal_thumb_width = horizontal_track.width <= 0 ? 0 : maxInt(24, (horizontal_track.width * static_cast<int32_t>(visible_columns)) / static_cast<int32_t>(terminal_columns));
    const int32_t vertical_range = maxInt(vertical_track.height - vertical_thumb_height, 1);
    const int32_t horizontal_range = maxInt(horizontal_track.width - horizontal_thumb_width, 1);
    const uint32_t max_row_offset = terminal_rows - visible_rows;
    const uint32_t max_col_offset = terminal_columns - visible_columns;
    const int32_t vertical_thumb_y = vertical_track.y + (max_row_offset == 0 ? 0 : (vertical_range * static_cast<int32_t>(terminal_row_offset_)) / static_cast<int32_t>(max_row_offset));
    const int32_t horizontal_thumb_x = horizontal_track.x + (max_col_offset == 0 ? 0 : (horizontal_range * static_cast<int32_t>(terminal_col_offset_)) / static_cast<int32_t>(max_col_offset));

    const Rgba thumb = terminal_history_enabled_ ? pal.accent : pal.muted;
    framebuffer.fillRect({vertical_track.x + 2, vertical_thumb_y + 2, vertical_track.width - 4, vertical_thumb_height - 4}, thumb);
    framebuffer.fillRect({horizontal_thumb_x + 2, horizontal_track.y + 2, horizontal_thumb_width - 4, horizontal_track.height - 4}, thumb);
}

bool Desktop::updateTerminalScrollFromCursor(const WindowModel& window) {
    if (!terminal_history_enabled_) {
        return false;
    }

    const Rect text_rect = terminalTextRect(window);
    const int32_t text_width = text_rect.width;
    const int32_t text_height = text_rect.height;
    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_width / BitmapFont::advance);
    }
    if (text_height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }

    const Rect vertical_track {
        text_rect.x + text_rect.width + 2, text_rect.y,
        kScrollbarSize, text_rect.height,
    };
    const Rect horizontal_track {
        text_rect.x, text_rect.y + text_rect.height + 2,
        text_rect.width, kScrollbarSize,
    };

    const uint32_t old_col_offset = terminal_col_offset_;
    const uint32_t old_row_offset = terminal_row_offset_;

    if (rectContains(vertical_track)) {
        const uint32_t max_row_offset = terminal_rows - visible_rows;
        if (max_row_offset == 0 || vertical_track.height <= 1) {
            terminal_row_offset_ = 0;
        } else {
            const int32_t relative_y = clampInt(cursor_y_ - vertical_track.y, 0, vertical_track.height - 1);
            terminal_row_offset_ = static_cast<uint32_t>((relative_y * static_cast<int32_t>(max_row_offset)) / maxInt(vertical_track.height - 1, 1));
        }
    }

    if (rectContains(horizontal_track)) {
        const uint32_t max_col_offset = terminal_columns - visible_columns;
        if (max_col_offset == 0 || horizontal_track.width <= 1) {
            terminal_col_offset_ = 0;
        } else {
            const int32_t relative_x = clampInt(cursor_x_ - horizontal_track.x, 0, horizontal_track.width - 1);
            terminal_col_offset_ = static_cast<uint32_t>((relative_x * static_cast<int32_t>(max_col_offset)) / maxInt(horizontal_track.width - 1, 1));
        }
    }

    return old_col_offset != terminal_col_offset_ || old_row_offset != terminal_row_offset_;
}

bool Desktop::updateTerminalBlockFromCursor(const WindowModel& window) {
    const Rect text_area = terminalTextRect(window);
    if (!containsPoint(text_area, cursor_x_, cursor_y_)) {
        return false;
    }

    uint32_t visible_columns = 1;
    uint32_t visible_rows = 1;
    if (text_area.width > BitmapFont::advance) {
        visible_columns = static_cast<uint32_t>(text_area.width / BitmapFont::advance);
    }
    if (text_area.height > BitmapFont::line_height) {
        visible_rows = static_cast<uint32_t>(text_area.height / BitmapFont::line_height);
    }
    if (visible_columns > terminal_columns) {
        visible_columns = terminal_columns;
    }
    if (visible_rows > terminal_rows) {
        visible_rows = terminal_rows;
    }

    const uint32_t column = terminal_col_offset_ + static_cast<uint32_t>((cursor_x_ - text_area.x) / BitmapFont::advance);
    const uint32_t row = terminal_row_offset_ + static_cast<uint32_t>((cursor_y_ - text_area.y) / BitmapFont::line_height);
    const uint32_t clamped_column = column >= terminal_columns ? terminal_columns - 1 : column;
    const uint32_t clamped_row = row >= terminal_rows ? terminal_rows - 1 : row;

    if (!terminal_block_active_) {
        terminal_block_active_ = true;
        terminal_block_dragging_ = true;
        terminal_block_start_row_ = clamped_row;
        terminal_block_end_row_ = clamped_row;
        terminal_block_start_col_ = clamped_column;
        terminal_block_end_col_ = clamped_column;
        return true;
    }

    const uint32_t old_row = terminal_block_end_row_;
    const uint32_t old_end = terminal_block_end_col_;
    terminal_block_dragging_ = true;
    terminal_block_end_row_ = clamped_row;
    terminal_block_end_col_ = clamped_column;
    return old_row != terminal_block_end_row_ || old_end != terminal_block_end_col_ || visible_columns == 0 || visible_rows == 0;
}


} // namespace sagami::kernel
