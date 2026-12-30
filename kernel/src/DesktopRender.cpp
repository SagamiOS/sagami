#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Rtc.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

void Desktop::render(Framebuffer& framebuffer) {
    render(framebuffer, {0, 0, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_)});
}

void Desktop::render(Framebuffer& framebuffer, Rect clip) {
    const Rect old_clip = framebuffer.clip();
    framebuffer.setClip(clip);
    if (theme_ == AppTheme::Light) {
        framebuffer.drawDesktop(clip, {255, 255, 255, 255}, {23, 30, 42, 255}, {58, 68, 84, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawDesktop(clip, {20, 82, 154, 255}, {255, 255, 255, 255}, {222, 235, 255, 255});
    } else {
        framebuffer.drawDesktop(clip, {32, 35, 42, 255}, {246, 248, 252, 255}, {206, 213, 224, 255});
    }
    drawDesktopIcons(framebuffer);
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }
        if (!rectsIntersect(windowDamageRect(animatedWindowFrame(window)), clip)) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    const Rect taskbar {0, static_cast<int32_t>(screen_height_) - kTaskbarHeight, static_cast<int32_t>(screen_width_), kTaskbarHeight};
    if (rectsIntersect(taskbar, clip)) {
        drawTaskbar(framebuffer);
    }
    if (context_menu_open_) {
        if (rectsIntersect(context_menu_frame_, clip)) {
            drawContextMenu(framebuffer);
        }
    }
    framebuffer.setClip(old_clip);
}

void Desktop::renderWithoutDraggedWindow(Framebuffer& framebuffer) {
    renderWithoutDraggedWindow(framebuffer, {0, 0, static_cast<int32_t>(screen_width_), static_cast<int32_t>(screen_height_)});
}

void Desktop::renderWithoutDraggedWindow(Framebuffer& framebuffer, Rect clip) {
    const Rect old_clip = framebuffer.clip();
    framebuffer.setClip(clip);
    if (theme_ == AppTheme::Light) {
        framebuffer.drawDesktop(clip, Rgba {255, 255, 255, 255}, Rgba {23, 30, 42, 255}, Rgba {58, 68, 84, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawDesktop(clip, Rgba {20, 82, 154, 255}, Rgba {255, 255, 255, 255}, Rgba {222, 235, 255, 255});
    } else {
        framebuffer.drawDesktop(clip, Rgba {32, 35, 42, 255}, Rgba {246, 248, 252, 255}, Rgba {206, 213, 224, 255});
    }
    drawDesktopIcons(framebuffer);
    for (uint32_t window_index = 0; window_index < window_count; ++window_index) {
        const WindowModel& window = windows_[window_index];
        if (!window.visible) {
            continue;
        }
        if (dragging_ && drag_target_ == HitTarget::Titlebar && window_index == drag_index_) {
            continue;
        }
        if (!rectsIntersect(windowDamageRect(animatedWindowFrame(window)), clip)) {
            continue;
        }

        drawWindowContent(framebuffer, window);
    }
    const Rect taskbar {0, static_cast<int32_t>(screen_height_) - kTaskbarHeight, static_cast<int32_t>(screen_width_), kTaskbarHeight};
    if (rectsIntersect(taskbar, clip)) {
        drawTaskbar(framebuffer);
    }
    if (context_menu_open_) {
        if (rectsIntersect(context_menu_frame_, clip)) {
            drawContextMenu(framebuffer);
        }
    }
    framebuffer.setClip(old_clip);
}

void Desktop::renderDraggedWindow(Framebuffer& framebuffer) {
    if (!dragging_ || drag_target_ != HitTarget::Titlebar || drag_index_ >= window_count ||
        !windows_[drag_index_].visible || windows_[drag_index_].closing) {
        return;
    }
    drawWindowContent(framebuffer, windows_[drag_index_]);
}

void Desktop::renderSelection(Framebuffer& framebuffer) {
    if (snap_preview_visible_) {
        framebuffer.drawSelectionRect(snap_preview_frame_);
    }
    if (!selecting_) {
        return;
    }
    framebuffer.drawSelectionRect(selection_frame_);
}

void Desktop::renderCursor(Framebuffer& framebuffer) {
    framebuffer.drawCursor(cursor_x_, cursor_y_, cursorKind());
}

Rect Desktop::cursorDamageRect() const {
    return {cursor_x_ - 40, cursor_y_ - 40, 96, 96};
}

void Desktop::drawWindowContent(Framebuffer& framebuffer, const WindowModel& window) {
    WindowModel rendered_window = window;
    rendered_window.frame = animatedWindowFrame(window);
    if (window.opening || window.closing) {
        drawOpeningWindowPreview(framebuffer, rendered_window);
        return;
    }

    int32_t hover_button = -1;
    if (rendered_window.focused) {
        for (int32_t index = 0; index < 3; ++index) {
            const Rect button {rendered_window.frame.x + chrome::buttonX(rendered_window.frame.width, index),
                               rendered_window.frame.y + chrome::kButtonTop,
                               chrome::kButtonSize, chrome::kButtonSize};
            if (containsPoint(button, cursor_x_, cursor_y_)) {
                hover_button = index;
            }
        }
    }
    if (theme_ == AppTheme::Light) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, iconForWindowKind(rendered_window.kind), rendered_window.focused, rendered_window.maximized, {200, 208, 220, 255}, {250, 251, 253, 255}, {255, 255, 255, 255}, {32, 41, 56, 255}, 255, hover_button);
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, iconForWindowKind(rendered_window.kind), rendered_window.focused, rendered_window.maximized, {84, 139, 214, 255}, {34, 92, 170, 255}, {5, 12, 24, 255}, {238, 246, 255, 255}, 255, hover_button);
    } else {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, iconForWindowKind(rendered_window.kind), rendered_window.focused, rendered_window.maximized, {82, 88, 104, 255}, {44, 48, 58, 255}, {10, 12, 16, 255}, {236, 239, 244, 255}, 255, hover_button);
    }

    if (rendered_window.kind == WindowKind::Terminal) {
        drawTerminal(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Files) {
        drawFiles(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Settings) {
        drawSettings(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::About) {
        drawAbout(framebuffer, rendered_window);

    } else if (rendered_window.kind == WindowKind::TaskManager) {
        drawTaskManager(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Minesweeper) {
        drawMinesweeper(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Paint) {
        drawPaint(framebuffer, rendered_window);
    } else if (rendered_window.kind == WindowKind::Doom) {
        drawDoom(framebuffer, rendered_window);
    }
}

void Desktop::drawDoom(Framebuffer& framebuffer, const WindowModel& window) {
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const Rect full_content = contentRect(window);
    const Rect content {
        window.frame.x + 6,
        window.frame.y + kTitlebarHeight,
        window.frame.width - 12,
        window.frame.height - kTitlebarHeight - 6 - kStatusBarHeight,
    };
    if (content.width <= 0 || content.height <= 0) {
        return;
    }
    framebuffer.fillRect(full_content, pal.bg);
    framebuffer.fillRect(content, {0, 0, 0, 255});

    DisplayClientFrame frame;
    if (!displayClientFrame(frame)) {
        BitmapFont font;
        drawMaterialIcon(framebuffer, MaterialIcon::SportsEsports,
                         content.x + 16, content.y + 18, 28, pal.muted);
        font.drawText(framebuffer, content.x + 60, content.y + 20,
                      "Waiting for client...", pal.text);
        font.drawText(framebuffer, content.x + 60, content.y + 40,
                      "DOOM or a Python GUI program submits frames here.",
                      pal.muted);
        drawStatusBar(framebuffer, full_content, pal, "no client frame yet",
                      "640x400 native");
        return;
    }
    const Rect destination =
        clientFrameDestination(window.frame, frame.width, frame.height);
    const BitmapSprite sprite {frame.width, frame.height, frame.pixels, false};
    framebuffer.drawSpriteScaled(sprite, destination);
    char left[64];
    int32_t index = appendNum(left, sizeof(left), 0, frame.width);
    index = appendText(left, sizeof(left), index, "x");
    index = appendNum(left, sizeof(left), index, frame.height);
    index = appendText(left, sizeof(left), index, "  frame ");
    appendNum(left, sizeof(left), index, frame.sequence);
    drawStatusBar(framebuffer, full_content, pal, left,
                  window.focused ? "input goes to client" : "click to focus");
}

void Desktop::drawOpeningWindowPreview(Framebuffer& framebuffer, const WindowModel& window) {
    const uint8_t alpha = animatedWindowAlpha(window);
    const Rgba border = theme_ == AppTheme::Light ? Rgba {185, 194, 208, 255} : Rgba {82, 88, 104, 255};
    const Rgba title = theme_ == AppTheme::Blue ? Rgba {34, 92, 170, 255} : Rgba {44, 48, 58, 255};
    const Rgba body = theme_ == AppTheme::Light ? Rgba {255, 255, 255, 255} : Rgba {16, 18, 24, 255};
    const uint8_t shadow_alpha = static_cast<uint8_t>(alpha / 5);

    framebuffer.blendRect({window.frame.x + 8, window.frame.y + 10, window.frame.width, window.frame.height}, {0, 0, 0, 255}, shadow_alpha);
    framebuffer.blendRect({window.frame.x + 1, window.frame.y + 1, window.frame.width - 2, window.frame.height - 2}, body, alpha);
    framebuffer.blendRect({window.frame.x + 1, window.frame.y + 1, window.frame.width - 2, kTitlebarHeight}, title, alpha);
    blendRectBorder(framebuffer, window.frame, border, alpha);
    const Rgba glyph = theme_ == AppTheme::Light ? Rgba {32, 41, 56, 255} : Rgba {236, 239, 244, 255};
    drawMaterialIcon(framebuffer, iconForWindowKind(window.kind),
                     window.frame.x + chrome::kTitleIconX,
                     window.frame.y + (kTitlebarHeight - chrome::kTitleIconSize) / 2,
                     chrome::kTitleIconSize, glyph, alpha);
    const MaterialIcon button_icons[3] = {
        MaterialIcon::Close,
        window.maximized ? MaterialIcon::Restore : MaterialIcon::Maximize,
        MaterialIcon::Minimize,
    };
    for (int32_t index = 0; index < 3; ++index) {
        const int32_t inset = (chrome::kButtonSize - chrome::kButtonIconSize) / 2;
        drawMaterialIcon(framebuffer, button_icons[index],
                         window.frame.x + chrome::buttonX(window.frame.width, index) + inset,
                         window.frame.y + chrome::kButtonTop + inset,
                         chrome::kButtonIconSize, glyph, alpha);
    }
}

void Desktop::drawDesktopIcons(Framebuffer& framebuffer) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rgba text_color = light ? Rgba {30, 38, 52, 255} : Rgba {245, 245, 245, 255};
    for (int32_t i = 0; i < 8; ++i) {
        const Rect cell = desktopIconRect(i);
        if (cell.y + cell.height > static_cast<int32_t>(screen_height_) - kTaskbarHeight) {
            continue;
        }
        if (containsPoint(cell, cursor_x_, cursor_y_)) {
            framebuffer.blendRect(cell, {255, 255, 255, 30}, 255);
            framebuffer.drawRect(cell, {255, 255, 255, 50});
        }
        constexpr int32_t kTileSize = 40;
        const int32_t tile_x = cell.x + (cell.width - kTileSize) / 2;
        const int32_t tile_y = cell.y + 4;
        framebuffer.drawRoundedRect({tile_x, tile_y, kTileSize, kTileSize}, 9,
                                    kAppEntries[i].tile);
        constexpr int32_t kGlyphSize = 28;
        drawMaterialIcon(framebuffer, iconForWindowKind(kAppEntries[i].kind),
                         tile_x + (kTileSize - kGlyphSize) / 2,
                         tile_y + (kTileSize - kGlyphSize) / 2,
                         kGlyphSize, {255, 255, 255, 255});
        const int32_t label_x = cell.x + (cell.width - stringWidth(kAppEntries[i].label)) / 2;
        if (!light) {
            font.drawText(framebuffer, label_x + 1, cell.y + 53, kAppEntries[i].label,
                          {0, 0, 0, 255});
        }
        font.drawText(framebuffer, label_x, cell.y + 52, kAppEntries[i].label, text_color);
    }
    // Bundled tkinter apps, in a row above the taskbar.
    for (int32_t i = 0; i < kPythonAppCount; ++i) {
        const Rect cell = pythonIconRect(
            i, static_cast<int32_t>(screen_height_));
        if (cell.y < 28) {
            continue;
        }
        if (containsPoint(cell, cursor_x_, cursor_y_)) {
            framebuffer.blendRect(cell, {255, 255, 255, 30}, 255);
            framebuffer.drawRect(cell, {255, 255, 255, 50});
        }
        constexpr int32_t kTileSize = 40;
        const int32_t tile_x = cell.x + (cell.width - kTileSize) / 2;
        const int32_t tile_y = cell.y + 4;
        framebuffer.drawRoundedRect({tile_x, tile_y, kTileSize, kTileSize}, 9,
                                    kPythonAppEntries[i].tile);
        constexpr int32_t kGlyphSize = 28;
        drawMaterialIcon(framebuffer, kPythonAppEntries[i].icon,
                         tile_x + (kTileSize - kGlyphSize) / 2,
                         tile_y + (kTileSize - kGlyphSize) / 2,
                         kGlyphSize, {255, 255, 255, 255});
        const int32_t label_x =
            cell.x + (cell.width - stringWidth(kPythonAppEntries[i].label)) / 2;
        if (!light) {
            font.drawText(framebuffer, label_x + 1, cell.y + 53,
                          kPythonAppEntries[i].label, {0, 0, 0, 255});
        }
        font.drawText(framebuffer, label_x, cell.y + 52,
                      kPythonAppEntries[i].label, text_color);
    }
}

void Desktop::drawTaskbar(Framebuffer& framebuffer) {
    BitmapFont font;
    const int32_t y = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    const bool light = theme_ == AppTheme::Light;
    const Rgba bar = light ? Rgba {240, 242, 248, 250} : Rgba {30, 32, 38, 250};
    const Rgba border = light ? Rgba {200, 205, 215, 255} : Rgba {60, 65, 75, 255};
    const Rgba text = light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255};

    framebuffer.blendRect({0, y, static_cast<int32_t>(screen_width_), kTaskbarHeight}, bar, 250);
    framebuffer.fillRect({0, y, static_cast<int32_t>(screen_width_), 1}, border);

    // Start area: apps icon + name.
    drawMaterialIcon(framebuffer, MaterialIcon::Apps, 12,
                     y + (kTaskbarHeight - chrome::kTaskbarIconSize) / 2,
                     chrome::kTaskbarIconSize, text);
    font.drawText(framebuffer, 12 + chrome::kTaskbarIconSize + 6,
                  y + (kTaskbarHeight - BitmapFont::line_height) / 2, "Sagami", text);

    int32_t x = chrome::kTaskbarFirstButtonX;
    for (uint32_t i = 0; i < window_count; ++i) {
        const WindowModel& window = windows_[i];
        if ((!window.visible && !window.minimized) || window.closing) {
            continue;
        }
        if (x + kTaskbarButtonWidth > static_cast<int32_t>(screen_width_) - 108) {
            break;
        }
        const Rect rect {x, y + (kTaskbarHeight - chrome::kTaskbarButtonHeight) / 2,
                         kTaskbarButtonWidth, chrome::kTaskbarButtonHeight};
        const bool hover = containsPoint(rect, cursor_x_, cursor_y_);
        Rgba button_bg = window.focused
            ? (theme_ == AppTheme::Blue ? Rgba {36, 101, 190, 255} : Rgba {72, 88, 116, 255})
            : (light ? Rgba {248, 250, 253, 200} : Rgba {43, 48, 58, 200});
        if (hover && !window.focused) {
            button_bg = light ? Rgba {232, 238, 248, 255} : Rgba {56, 62, 74, 255};
        }
        framebuffer.drawRoundedRect(rect, 6, button_bg);
        const Rgba content = window.focused ? Rgba {255, 255, 255, 255} : text;
        drawMaterialIcon(framebuffer, iconForWindowKind(window.kind),
                         rect.x + 8,
                         rect.y + (rect.height - chrome::kTaskbarIconSize) / 2,
                         chrome::kTaskbarIconSize, content);
        // Title, truncated with an ellipsis to fit the button.
        const int32_t text_x = rect.x + 8 + chrome::kTaskbarIconSize + 6;
        const int32_t max_width = rect.x + rect.width - 6 - text_x;
        char title_buffer[32];
        int32_t chars = 0;
        while (window.title[chars] != '\0' && chars < 31) {
            title_buffer[chars] = window.title[chars];
            ++chars;
        }
        title_buffer[chars] = '\0';
        if (font.textWidth(title_buffer) > max_width && max_width >= 24) {
            while (chars > 3 &&
                   font.textWidth(title_buffer, static_cast<uint32_t>(chars - 3)) +
                           font.textWidth("...") > max_width) {
                --chars;
            }
            title_buffer[chars - 3] = '.';
            title_buffer[chars - 2] = '.';
            title_buffer[chars - 1] = '.';
        }
        title_buffer[chars] = '\0';
        font.drawText(framebuffer, text_x,
                      rect.y + (rect.height - BitmapFont::line_height) / 2,
                      title_buffer, content);
        if (window.minimized) {
            framebuffer.fillRect({rect.x + rect.width / 2 - 6, rect.y + rect.height - 3, 12, 2}, content);
        }
        x += kTaskbarButtonWidth + kTaskbarButtonGap;
    }

    // Tray: real RTC clock with a schedule icon (was a fixed
    // "12:00" placeholder).
    const DateTime now = readRtcDateTime();
    char clock_text[6] = {
        static_cast<char>('0' + now.hour / 10), static_cast<char>('0' + now.hour % 10), ':',
        static_cast<char>('0' + now.minute / 10), static_cast<char>('0' + now.minute % 10), '\0',
    };
    const int32_t clock_width = stringWidth(clock_text);
    const int32_t clock_x = static_cast<int32_t>(screen_width_) - 12 - clock_width;
    drawMaterialIcon(framebuffer, MaterialIcon::Schedule,
                     clock_x - chrome::kTaskbarIconSize - 6,
                     y + (kTaskbarHeight - chrome::kTaskbarIconSize) / 2,
                     chrome::kTaskbarIconSize, text);
    font.drawText(framebuffer, clock_x,
                  y + (kTaskbarHeight - BitmapFont::line_height) / 2, clock_text, text);
}

void Desktop::drawContextMenu(Framebuffer& framebuffer) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    framebuffer.fillRect({context_menu_frame_.x + 4, context_menu_frame_.y + 4,
                          context_menu_frame_.width, context_menu_frame_.height},
                         {0, 0, 0, 120});
    framebuffer.fillRect(context_menu_frame_, pal.panel);
    framebuffer.drawRect(context_menu_frame_, pal.border);
    for (int32_t i = 0; i < kContextMenuItems; ++i) {
        const int32_t item_y = context_menu_frame_.y + i * kContextMenuItemHeight;
        if (cursor_x_ >= context_menu_frame_.x &&
            cursor_x_ < context_menu_frame_.x + context_menu_frame_.width &&
            cursor_y_ >= item_y && cursor_y_ < item_y + kContextMenuItemHeight) {
            framebuffer.fillRect({context_menu_frame_.x + 1, item_y + 1,
                                  context_menu_frame_.width - 2,
                                  kContextMenuItemHeight - 2}, pal.selected);
        }
        const MaterialIcon icon =
            i < 8 ? iconForWindowKind(kAppEntries[i].kind)
                  : kPythonAppEntries[i - 8].icon;
        drawMaterialIcon(framebuffer, icon,
                         context_menu_frame_.x + 8,
                         item_y + (kContextMenuItemHeight - 16) / 2, 16, pal.muted);
        char label[40];
        int32_t index = appendText(label, sizeof(label), 0, "Open ");
        if (i < 8) {
            appendText(label, sizeof(label), index, kAppEntries[i].label);
        } else {
            index = appendText(label, sizeof(label), index,
                               kPythonAppEntries[i - 8].label);
            appendText(label, sizeof(label), index, " (Python)");
        }
        font.drawText(framebuffer, context_menu_frame_.x + 32, item_y + 5, label, pal.text);
    }
}


} // namespace sagami::kernel
