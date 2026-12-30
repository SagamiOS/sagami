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
    const Rect content {
        window.frame.x + 6,
        window.frame.y + kTitlebarHeight,
        window.frame.width - 12,
        window.frame.height - kTitlebarHeight - 6,
    };
    if (content.width <= 0 || content.height <= 0) {
        return;
    }
    framebuffer.fillRect(content, {0, 0, 0, 255});

    DisplayClientFrame frame;
    if (!displayClientFrame(frame)) {
        BitmapFont font;
        font.drawText(framebuffer, content.x + 12, content.y + 12,
                      "Waiting for DOOM...", {220, 220, 220, 255});
        return;
    }
    // Fit the client frame into the content area, keeping aspect.
    int32_t out_width = content.width;
    int32_t out_height = static_cast<int32_t>(
        static_cast<uint32_t>(content.width) * frame.height / frame.width);
    if (out_height > content.height) {
        out_height = content.height;
        out_width = static_cast<int32_t>(
            static_cast<uint32_t>(content.height) * frame.width / frame.height);
    }
    const Rect destination {
        content.x + (content.width - out_width) / 2,
        content.y + (content.height - out_height) / 2,
        out_width,
        out_height,
    };
    const BitmapSprite sprite {frame.width, frame.height, frame.pixels, false};
    framebuffer.drawSpriteScaled(sprite, destination);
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
    const Rgba text_color = (theme_ == AppTheme::Light) ? Rgba {30, 38, 52, 255} : Rgba {245, 245, 245, 255};
    struct DesktopIcon {
        int32_t y;
        MaterialIcon icon;
        const char* label;
        Rgba tile;
    };
    const DesktopIcon icons[3] = {
        {60, MaterialIcon::Monitor, "Monitor", {51, 80, 110, 255}},
        {160, MaterialIcon::Brush, "Paint", {139, 26, 26, 255}},
        {260, MaterialIcon::Apps, "Mines", {46, 125, 91, 255}},
    };
    for (const DesktopIcon& entry : icons) {
        const Rect cell {40, entry.y, 80, 70};
        if (containsPoint(cell, cursor_x_, cursor_y_)) {
            framebuffer.blendRect(cell, {255, 255, 255, 30}, 255);
            framebuffer.drawRect(cell, {255, 255, 255, 50});
        }
        constexpr int32_t kTileSize = 40;
        const int32_t tile_x = cell.x + (cell.width - kTileSize) / 2;
        const int32_t tile_y = cell.y + 4;
        framebuffer.drawRoundedRect({tile_x, tile_y, kTileSize, kTileSize}, 9, entry.tile);
        constexpr int32_t kGlyphSize = 28;
        drawMaterialIcon(framebuffer, entry.icon,
                         tile_x + (kTileSize - kGlyphSize) / 2,
                         tile_y + (kTileSize - kGlyphSize) / 2,
                         kGlyphSize, {255, 255, 255, 255});
        // Label with a soft shadow so it stays readable on wallpaper.
        const int32_t label_x = cell.x + (cell.width - stringWidth(entry.label)) / 2;
        font.drawText(framebuffer, label_x + 1, cell.y + 53, entry.label, {0, 0, 0, 255});
        font.drawText(framebuffer, label_x, cell.y + 52, entry.label, text_color);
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
        const int32_t max_chars = (rect.x + rect.width - 6 - text_x) / BitmapFont::advance;
        char title_buffer[32];
        int32_t chars = 0;
        while (window.title[chars] != '\0' && chars < 31) {
            title_buffer[chars] = window.title[chars];
            ++chars;
        }
        if (chars > max_chars && max_chars >= 4) {
            chars = max_chars;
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
    framebuffer.fillRect({context_menu_frame_.x + 4, context_menu_frame_.y + 4, context_menu_frame_.width, context_menu_frame_.height}, {0, 0, 0, 120});
    framebuffer.fillRect(context_menu_frame_, {24, 24, 24, 255});
    framebuffer.drawRect(context_menu_frame_, {100, 100, 100, 255});

    const char* labels[kContextMenuItems] = {"Open Terminal", "Open Files", "Open Settings", "About SagamiOS"};
    const MaterialIcon icons[kContextMenuItems] = {
        MaterialIcon::Terminal, MaterialIcon::Folder,
        MaterialIcon::Settings, MaterialIcon::Info,
    };
    for (uint32_t i = 0; i < kContextMenuItems; ++i) {
        const int32_t item_y = context_menu_frame_.y + static_cast<int32_t>(i) * kContextMenuItemHeight;
        if (cursor_x_ >= context_menu_frame_.x && cursor_x_ < context_menu_frame_.x + context_menu_frame_.width &&
            cursor_y_ >= item_y && cursor_y_ < item_y + kContextMenuItemHeight) {
            framebuffer.fillRect({context_menu_frame_.x + 1, item_y + 1, context_menu_frame_.width - 2, kContextMenuItemHeight - 2}, {55, 80, 120, 255});
        }
        drawMaterialIcon(framebuffer, icons[i], context_menu_frame_.x + 8,
                         item_y + (kContextMenuItemHeight - 16) / 2, 16, {245, 245, 245, 255});
        font.drawText(framebuffer, context_menu_frame_.x + 32, item_y + 5, labels[i], {245, 245, 245, 255});
    }
}


} // namespace sagami::kernel
