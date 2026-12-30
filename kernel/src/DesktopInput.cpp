#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/Vfs.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

void Desktop::handleKey(Key key) {
    char c = 0;
    if (key >= Key::A && key <= Key::Z) {
        c = 'a' + (static_cast<int>(key) - static_cast<int>(Key::A));
    } else if (key >= Key::UpperA && key <= Key::UpperZ) {
        c = 'A' + (static_cast<int>(key) - static_cast<int>(Key::UpperA));
    } else if (key >= Key::Num0 && key <= Key::Num9) {
        c = '0' + (static_cast<int>(key) - static_cast<int>(Key::Num0));
    } else if (key == Key::Space) {
        c = ' ';
    } else if (key == Key::Return) {
        c = '\n';
    } else if (key == Key::Backspace) {
        c = '\b';
    } else if (key == Key::Dot) {
        c = '.';
    } else if (key == Key::Slash) {
        c = '/';
    } else if (key == Key::Comma) {
        c = ',';
    } else if (key == Key::Minus) {
        c = '-';
    } else if (key == Key::Equals) {
        c = '=';
    } else if (key == Key::LeftBracket) {
        c = '[';
    } else if (key == Key::RightBracket) {
        c = ']';
    } else if (key == Key::Semicolon) {
        c = ';';
    } else if (key == Key::Quote) {
        c = '\'';
    } else if (key == Key::Backslash) {
        c = '\\';
    } else if (key == Key::Grave) {
        c = '`';
    } else if (key == Key::Exclamation) {
        c = '!';
    } else if (key == Key::At) {
        c = '@';
    } else if (key == Key::Hash) {
        c = '#';
    } else if (key == Key::Dollar) {
        c = '$';
    } else if (key == Key::Percent) {
        c = '%';
    } else if (key == Key::Caret) {
        c = '^';
    } else if (key == Key::Ampersand) {
        c = '&';
    } else if (key == Key::Star) {
        c = '*';
    } else if (key == Key::LeftParen) {
        c = '(';
    } else if (key == Key::RightParen) {
        c = ')';
    } else if (key == Key::Underscore) {
        c = '_';
    } else if (key == Key::Plus) {
        c = '+';
    } else if (key == Key::LeftBrace) {
        c = '{';
    } else if (key == Key::RightBrace) {
        c = '}';
    } else if (key == Key::Colon) {
        c = ':';
    } else if (key == Key::DoubleQuote) {
        c = '"';
    } else if (key == Key::Pipe) {
        c = '|';
    } else if (key == Key::LessThan) {
        c = '<';
    } else if (key == Key::GreaterThan) {
        c = '>';
    } else if (key == Key::Question) {
        c = '?';
    } else if (key == Key::Tilde) {
        c = '~';
    } else if (key == Key::CtrlQ) {
        c = '\x11';
    } else if (key == Key::CtrlS) {
        c = '\x13';
    }

    if (handleAppKey(key)) {
        return;
    }
    bool terminal_focused = false;
    for (uint32_t i = 0; i < window_count; ++i) {
        if (windows_[i].kind == WindowKind::Terminal && windows_[i].visible && windows_[i].focused) {
            terminal_focused = true;
            break;
        }
    }

    if (!terminal_focused) {
        return;
    }

    if (c != 0) {
        pushStdin(c);
    } else if (key == Key::Up) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('A');
    } else if (key == Key::Down) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('B');
    } else if (key == Key::Right) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('C');
    } else if (key == Key::Left) {
        pushStdin('\x1B');
        pushStdin('[');
        pushStdin('D');
    }
}


// Keyboard control for the focused bundled app. Terminal and DOOM
// keep their own key paths; everything else lands here.
bool Desktop::handleAppKey(Key key) {
    const WindowModel* focused = nullptr;
    for (uint32_t i = 0; i < window_count; ++i) {
        if (windows_[i].visible && windows_[i].focused) focused = &windows_[i];
    }
    if (focused == nullptr || focused->kind == WindowKind::Terminal ||
        focused->kind == WindowKind::Doom) {
        return false;
    }
    switch (focused->kind) {
    case WindowKind::Files: {
        uint32_t count = 0;
        for (uint32_t i = 0; i < 32; ++i) {
            VfsDirEntry entry;
            if (!vfsReadDir(file_browser_path_, i, entry)) break;
            ++count;
        }
        if (key == Key::Down && count > 0) {
            int32_t next = g_suite.files.selected + 1;
            if (next >= static_cast<int32_t>(count)) next = static_cast<int32_t>(count) - 1;
            g_suite.files.selected = next;
        } else if (key == Key::Up && count > 0) {
            int32_t next = g_suite.files.selected - 1;
            if (next < 0) next = 0;
            g_suite.files.selected = next;
        } else if (key == Key::Return) {
            return openFilesSelection();
        } else if (key == Key::Backspace) {
            return goFilesParent();
        } else {
            return false;
        }
        render_requested_ = true;
        return true;
    }
    case WindowKind::TaskManager: {
        if (key != Key::Down && key != Key::Up) return false;
        int32_t current = -1;
        int32_t total = 0;
        for (uint32_t i = 0; i < 64; ++i) {
            ProcessSnapshot snapshot;
            if (!processSnapshotAt(i, snapshot)) break;
            if (snapshot.pid == g_suite.monitor.selected_pid) current = total;
            ++total;
        }
        if (total == 0) return false;
        int32_t next = current < 0 ? 0
                       : key == Key::Down ? current + 1 : current - 1;
        if (next < 0) next = 0;
        if (next >= total) next = total - 1;
        ProcessSnapshot snapshot;
        if (processSnapshotAt(static_cast<uint32_t>(next), snapshot)) {
            g_suite.monitor.selected_pid = snapshot.pid;
            g_suite.monitor.status = 0;
        }
        render_requested_ = true;
        return true;
    }
    case WindowKind::Settings:
        if (key == Key::Right) {
            settings_page_ = static_cast<uint8_t>((settings_page_ + 1) % 4);
        } else if (key == Key::Left) {
            settings_page_ = static_cast<uint8_t>((settings_page_ + 3) % 4);
        } else if (key == Key::T) {
            theme_ = static_cast<AppTheme>((static_cast<uint8_t>(theme_) + 1) % 3);
        } else {
            return false;
        }
        render_requested_ = true;
        return true;
    case WindowKind::About:
        if (key == Key::Right) {
            g_suite.about.tab = static_cast<uint8_t>((g_suite.about.tab + 1) % 3);
        } else if (key == Key::Left) {
            g_suite.about.tab = static_cast<uint8_t>((g_suite.about.tab + 2) % 3);
        } else {
            return false;
        }
        render_requested_ = true;
        return true;
    case WindowKind::Paint:
        if (key >= Key::Num1 && key <= Key::Num4) {
            g_suite.paint.tool = static_cast<uint8_t>(
                static_cast<int>(key) - static_cast<int>(Key::Num1));
            g_suite.paint.drawing = false;
        } else if (key == Key::B) {
            g_suite.paint.brush = static_cast<uint8_t>(g_suite.paint.brush % 3 + 1);
        } else if (key == Key::U && g_suite.paint.undo_valid) {
            for (int32_t i = 0; i < PaintState::width * PaintState::height; ++i) {
                const uint8_t current = g_suite.paint.canvas[i];
                g_suite.paint.canvas[i] = g_suite.paint.undo_canvas[i];
                g_suite.paint.undo_canvas[i] = current;
            }
            g_suite.paint.dirty = true;
        } else {
            return false;
        }
        render_requested_ = true;
        return true;
    case WindowKind::Minesweeper:
        if (key >= Key::Num1 && key <= Key::Num3) {
            setMinesDifficulty(static_cast<uint8_t>(
                static_cast<int>(key) - static_cast<int>(Key::Num1)));
        } else if (key == Key::N) {
            resetMines();
        } else {
            return false;
        }
        render_requested_ = true;
        return true;
    default:
        return false;
    }
}

bool Desktop::activateTaskbarItem() {
    const int32_t y = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    if (cursor_y_ < y) {
        return false;
    }

    int32_t x = chrome::kTaskbarFirstButtonX;
    for (uint32_t i = 0; i < window_count; ++i) {
        const WindowModel& window = windows_[i];
        if ((!window.visible && !window.minimized) || window.closing) {
            continue;
        }

        const Rect rect {x, y + (kTaskbarHeight - chrome::kTaskbarButtonHeight) / 2, kTaskbarButtonWidth, chrome::kTaskbarButtonHeight};
        if (containsPoint(rect, cursor_x_, cursor_y_)) {
            focusWindow(i);
            return true;
        }

        x += kTaskbarButtonWidth + kTaskbarButtonGap;
        if (x + kTaskbarButtonWidth > static_cast<int32_t>(screen_width_) - 12) {
            break;
        }
    }

    return true;
}




} // namespace sagami::kernel
