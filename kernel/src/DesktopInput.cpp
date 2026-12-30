#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"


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

bool Desktop::activateSettingsControl(const WindowModel& window) {
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const int32_t main_x = content.x + kSettingsSidebarWidth + 22;
    const int32_t main_w = content.width - kSettingsSidebarWidth - 44;
    for (uint32_t i = 0; i < 3; ++i) {
        const Rect nav {content.x + 10, content.y + 54 + static_cast<int32_t>(i) * 36, kSettingsSidebarWidth - 20, 28};
        if (containsPoint(nav, cursor_x_, cursor_y_)) {
            settings_page_ = static_cast<uint8_t>(i);
            render_requested_ = true;
            return true;
        }
    }
    if (settings_page_ != 0) return false;
    if (main_w < 260 || content.height < 220) {
        return false;
    }

    int32_t y = content.y + 44;
    const int32_t option_start_x = main_x + 88;
    const int32_t option_gap = 8;
    const int32_t option_width = (main_w - 120 - option_gap * 2) / 3;
    for (uint32_t i = 0; i < 3; ++i) {
        const Rect option {option_start_x + static_cast<int32_t>(i) * (option_width + option_gap), y + 44, option_width, 26};
        if (containsPoint(option, cursor_x_, cursor_y_)) {
            theme_ = static_cast<AppTheme>(i);
            render_requested_ = true;
            return true;
        }
    }

    y += 102;
    const Rect terminal_toggle {main_x + main_w - 66, y + 45, 48, 24};
    if (containsPoint(terminal_toggle, cursor_x_, cursor_y_)) {
        terminal_history_enabled_ = !terminal_history_enabled_;
        scrollTerminalToCaret();
        render_requested_ = true;
        return true;
    }

    const Rect system_group {main_x, y, main_w, 178};
    const int32_t preset_y = system_group.y + 106;
    const int32_t preset_gap = 6;
    const int32_t preset_width = (system_group.width - 28 - preset_gap * 3) / 4;
    for (uint32_t i = 0; i < sizeof(kDisplayPresets) / sizeof(kDisplayPresets[0]); ++i) {
        const Rect preset {
            system_group.x + 14 + static_cast<int32_t>(i) * (preset_width + preset_gap),
            preset_y,
            preset_width,
            24,
        };
        if (containsPoint(preset, cursor_x_, cursor_y_)) {
            requested_video_width_ = kDisplayPresets[i].width;
            requested_video_height_ = kDisplayPresets[i].height;
            requested_video_bpp_ = 32;
            video_mode_request_pending_ = true;
            render_requested_ = true;
            return true;
        }
    }

    return false;
}

bool Desktop::activateAboutControl(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::updateAboutDrag(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::activateTaskManagerControl(const WindowModel& window) {
    (void)window;
    return false;
}

bool Desktop::activatePaintControl(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    // Canvas pixels
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 32 * grid_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 16 * grid_size) {
        int32_t px = (cursor_x_ - grid_x) / grid_size;
        int32_t py = (cursor_y_ - grid_y) / grid_size;
        g_suite.paint.canvas[py * PaintState::width + px] = g_suite.paint.selected_color;
        render_requested_ = true;
        return true;
    }
    
    // Palette selection
    const int32_t pal_x = window.frame.x + 224;
    const int32_t pal_y = window.frame.y + 46;
    for (int i = 0; i < 5; ++i) {
        Rect col_rect {pal_x, pal_y + i * 19, 14, 14};
        if (containsPoint(col_rect, cursor_x_, cursor_y_)) {
            g_suite.paint.selected_color = i;
            render_requested_ = true;
            return true;
        }
    }
    
    // Save button: write the canvas as a binary PPM into ramfs.
    Rect save_rect {pal_x, pal_y + 5 * 19 + 32, 68, 20};
    if (containsPoint(save_rect, cursor_x_, cursor_y_)) {
        static const uint8_t rgb[5][3] = {
            {20,24,32}, {40,150,255}, {100,255,120}, {255,100,100}, {255,220,100}};
        char header[] = "P6\n32 16\n255\n";
        File* file = ramfsOpen("/tmp/paint.ppm", 1 | 0100 | 01000);
        if (file != nullptr) {
            file->ops->write(*file, header, sizeof(header) - 1);
            for (int idx = 0; idx < PaintState::width * PaintState::height; ++idx) {
                uint8_t color = g_suite.paint.canvas[idx];
                if (color > 4) color = 0;
                file->ops->write(*file, reinterpret_cast<const char*>(rgb[color]), 3);
            }
            file->ops->close(*file);
        }
        render_requested_ = true;
        return true;
    }
    // Clear Button
    Rect clear_rect {pal_x, pal_y + 5 * 19 + 6, 68, 20};
    if (containsPoint(clear_rect, cursor_x_, cursor_y_)) {
        for (int idx = 0; idx < PaintState::width * PaintState::height; ++idx) {
            g_suite.paint.canvas[idx] = 0;
        }
        render_requested_ = true;
        return true;
    }
    return false;
}

bool Desktop::updatePaintDrag(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 32 * grid_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 16 * grid_size) {
        int32_t px = (cursor_x_ - grid_x) / grid_size;
        int32_t py = (cursor_y_ - grid_y) / grid_size;
        g_suite.paint.canvas[py * PaintState::width + px] = g_suite.paint.selected_color;
        render_requested_ = true;
        return true;
    }
    return false;
}

bool Desktop::activateMinesweeperControl(const WindowModel& window) {
    const int32_t grid_x = window.frame.x + 15;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t cell_size = 18;
    
    // Check grid clicks
    if (cursor_x_ >= grid_x && cursor_x_ < grid_x + 8 * cell_size &&
        cursor_y_ >= grid_y && cursor_y_ < grid_y + 8 * cell_size) {
        
        if (g_suite.mines.game_over || g_suite.mines.won) {
            return false;
        }
        
        int32_t cx = (cursor_x_ - grid_x) / cell_size;
        int32_t cy = (cursor_y_ - grid_y) / cell_size;
        
        bool flag_mode = right_button_;
        
        if (!g_suite.mines.initialized) {
            uint32_t seed = timerTicks();
            int placed = 0;
            while (placed < MinesState::mine_count) {
                seed = seed * 1103515245 + 12345;
                int rx = (seed / 65536) % 8;
                seed = seed * 1103515245 + 12345;
                int ry = (seed / 65536) % 8;
                
                if (rx == cx && ry == cy) continue;
                int idx = ry * 8 + rx;
                if (!(g_suite.mines.grid[idx] & 1)) {
                    g_suite.mines.grid[idx] |= 1;
                    placed++;
                }
            }
            
            for (int y0 = 0; y0 < 8; ++y0) {
                for (int x0 = 0; x0 < 8; ++x0) {
                    if (g_suite.mines.grid[y0 * 8 + x0] & 1) continue;
                    int count = 0;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            int ny = y0 + dy;
                            int nx = x0 + dx;
                            if (ny >= 0 && ny < 8 && nx >= 0 && nx < 8) {
                                if (g_suite.mines.grid[ny * 8 + nx] & 1) count++;
                            }
                        }
                    }
                    g_suite.mines.grid[y0 * 8 + x0] |= (count << 3);
                }
            }
            g_suite.mines.initialized = true;
            g_suite.mines.started_tick = timerTicks();
            g_suite.mines.finished_tick = 0;
        }
        
        int cell_idx = cy * 8 + cx;
        if (flag_mode) {
            g_suite.mines.grid[cell_idx] ^= 4;
        } else {
            if (!(g_suite.mines.grid[cell_idx] & 4) && !(g_suite.mines.grid[cell_idx] & 2)) {
                if (g_suite.mines.grid[cell_idx] & 1) {
                    g_suite.mines.game_over = true;
                    g_suite.mines.finished_tick = timerTicks();
                } else {
                    revealCell(cx, cy);
                    bool win = true;
                    for (int idx = 0; idx < 64; ++idx) {
                        if (!(g_suite.mines.grid[idx] & 1) && !(g_suite.mines.grid[idx] & 2)) {
                            win = false;
                            break;
                        }
                    }
                    if (win) {
                        g_suite.mines.won = true;
                        g_suite.mines.finished_tick = timerTicks();
                    }
                }
            }
        }
        render_requested_ = true;
        return true;
    }
    
    // Smiley Face Reset Click
    const int32_t panel_x = window.frame.x + 180;
    const int32_t panel_y = window.frame.y + 46;
    Rect reset_rect {panel_x, panel_y, 64, 26};
    if (containsPoint(reset_rect, cursor_x_, cursor_y_)) {
        for (int idx = 0; idx < 64; ++idx) {
            g_suite.mines.grid[idx] = 0;
        }
        g_suite.mines.game_over = false;
        g_suite.mines.won = false;
        g_suite.mines.initialized = false;
        g_suite.mines.started_tick = 0;
        g_suite.mines.finished_tick = 0;
        render_requested_ = true;
        return true;
    }
    return false;
}



bool Desktop::activateFilesControl(const WindowModel& window) {
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const int32_t sidebar_width = content.width < 360 ? 96 : 132;
    const Rect sidebar {content.x, content.y, sidebar_width, content.height};

    if (containsPoint({sidebar.x + 8, sidebar.y + 42, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 3;
        render_requested_ = true;
        return true;
    }
    if (containsPoint({sidebar.x + 8, sidebar.y + 66, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 2;
        render_requested_ = true;
        return true;
    }
    if (containsPoint({sidebar.x + 8, sidebar.y + 90, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
        file_browser_location_ = 1;
        render_requested_ = true;
        return true;
    }
    if (content.height > 142) {
        if (containsPoint({sidebar.x + 8, sidebar.y + 114, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
            file_browser_location_ = 4;
            render_requested_ = true;
            return true;
        }
    }
    if (content.height > 166) {
        if (containsPoint({sidebar.x + 8, sidebar.y + 138, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
            file_browser_location_ = 7;
            render_requested_ = true;
            return true;
        }
    }
    if (content.height > 190) {
        if (containsPoint({sidebar.x + 8, sidebar.y + 162, sidebar.width - 16, 24}, cursor_x_, cursor_y_)) {
            file_browser_location_ = 10;
            render_requested_ = true;
            return true;
        }
    }

    const int32_t main_x = content.x + sidebar_width + 12;
    const int32_t main_w = content.width - sidebar_width - 24;
    if (main_w < 120 || content.height < 90) {
        return false;
    }

    const Rect back_button {main_x, content.y + 12, 26, 26};
    if (containsPoint(back_button, cursor_x_, cursor_y_)) {
        if (file_browser_location_ != 0) {
            int32_t parent = 0;
            if (file_browser_location_ == 5) {
                parent = 4;
            } else if (file_browser_location_ == 6) {
                parent = 5;
            } else if (file_browser_location_ == 7) {
                parent = 0;
            } else if (file_browser_location_ == 8) {
                parent = 7;
            } else if (file_browser_location_ == 9) {
                parent = 7;
            }
            file_browser_location_ = parent;
            render_requested_ = true;
            return true;
        }
    }

    uint32_t count = 9;
    if (file_browser_location_ == 1) {
        count = 3;
    } else if (file_browser_location_ == 2) {
        count = 5;
    } else if (file_browser_location_ == 3) {
        count = 2;
    } else if (file_browser_location_ == 4) {
        count = 1;
    } else if (file_browser_location_ == 5) {
        count = 2;
    } else if (file_browser_location_ == 6) {
        count = 1;
    } else if (file_browser_location_ == 7) {
        count = 3;
    } else if (file_browser_location_ == 8) {
        count = 1;
    } else if (file_browser_location_ == 9) {
        count = 1;
    }

    int32_t y = content.y + 80;
    for (uint32_t i = 0; i < count; ++i) {
        const Rect row {main_x, y, main_w, 24};
        if (containsPoint(row, cursor_x_, cursor_y_)) {
            if (file_browser_location_ == 0) {
                if (i == 0) file_browser_location_ = 1;
                else if (i == 1) file_browser_location_ = 7;
                else if (i == 3) file_browser_location_ = 3;
                else if (i == 4) file_browser_location_ = 4;
                else if (i == 5) file_browser_location_ = 2;
            } else if (file_browser_location_ == 1 && i == 2) {
                file_browser_location_ = 0;
            } else if (file_browser_location_ == 4 && i == 0) {
                file_browser_location_ = 5;
            } else if (file_browser_location_ == 5 && i == 0) {
                file_browser_location_ = 6;
            } else if (file_browser_location_ == 7) {
                if (i == 1) file_browser_location_ = 8;
                else if (i == 2) file_browser_location_ = 9;
            }
            render_requested_ = true;
            return true;
        }
        y += 24;
    }

    return false;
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
