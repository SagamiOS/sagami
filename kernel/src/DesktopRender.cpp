#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/DisplayDevice.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"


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

    if (theme_ == AppTheme::Light) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {200, 208, 220, 255}, {250, 251, 253, 255}, {255, 255, 255, 255}, {32, 41, 56, 255});
    } else if (theme_ == AppTheme::Blue) {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {84, 139, 214, 255}, {34, 92, 170, 255}, {5, 12, 24, 255}, {238, 246, 255, 255});
    } else {
        framebuffer.drawWindow(rendered_window.frame, rendered_window.title, rendered_window.focused, {82, 88, 104, 255}, {44, 48, 58, 255}, {10, 12, 16, 255}, {236, 239, 244, 255});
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
    framebuffer.blendRect({window.frame.x + 1, window.frame.y + 1, window.frame.width - 2, 30}, title, alpha);
    blendRectBorder(framebuffer, window.frame, border, alpha);
}

void Desktop::drawDesktopIcons(Framebuffer& framebuffer) {
    BitmapFont font;
    const Rgba text_color = (theme_ == AppTheme::Light) ? Rgba {30, 38, 52, 255} : Rgba {245, 245, 245, 255};

    // 1. Monitor Icon
    const int32_t ix1 = 40 + (80 - 32) / 2;
    const int32_t iy1 = 60 + 5;
    bool hover1 = containsPoint({40, 60, 80, 70}, cursor_x_, cursor_y_);
    if (hover1) {
        framebuffer.blendRect({40, 60, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 60, 80, 70}, {255, 255, 255, 50});
    }
    // Monitor Frame
    framebuffer.fillRect({ix1, iy1, 32, 22}, {15, 20, 28, 255});
    framebuffer.drawRect({ix1, iy1, 32, 22}, {100, 120, 160, 255});
    // Stand
    framebuffer.fillRect({ix1 + 14, iy1 + 22, 4, 4}, {100, 120, 160, 255});
    framebuffer.fillRect({ix1 + 8, iy1 + 26, 16, 2}, {100, 120, 160, 255});
    // Screen Wave (ECG/CPU wave)
    framebuffer.fillRect({ix1 + 3, iy1 + 10, 6, 1}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 9, iy1 + 4, 1, 12}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 10, iy1 + 16, 1, 4}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 10, iy1 + 4, 3, 1}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 13, iy1 + 4, 1, 10}, {80, 255, 120, 255});
    framebuffer.fillRect({ix1 + 14, iy1 + 14, 14, 1}, {80, 255, 120, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Monitor")) / 2, 60 + 52, "Monitor", text_color);

    // 2. Paint Icon
    const int32_t ix2 = 40 + (80 - 32) / 2;
    const int32_t iy2 = 160 + 5;
    bool hover2 = containsPoint({40, 160, 80, 70}, cursor_x_, cursor_y_);
    if (hover2) {
        framebuffer.blendRect({40, 160, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 160, 80, 70}, {255, 255, 255, 50});
    }
    // Wood palette shape
    framebuffer.fillRect({ix2 + 4, iy2 + 6, 24, 18}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 8, iy2 + 3, 16, 3}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 8, iy2 + 24, 16, 3}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 1, iy2 + 9, 3, 12}, {180, 130, 70, 255});
    framebuffer.fillRect({ix2 + 28, iy2 + 9, 3, 12}, {180, 130, 70, 255});
    // Thumb hole
    framebuffer.fillRect({ix2 + 6, iy2 + 12, 4, 4}, {32, 35, 42, 255});
    // Color blobs
    framebuffer.fillRect({ix2 + 12, iy2 + 7, 4, 4}, {255, 80, 80, 255}); // Red
    framebuffer.fillRect({ix2 + 20, iy2 + 9, 4, 4}, {80, 220, 100, 255}); // Green
    framebuffer.fillRect({ix2 + 20, iy2 + 16, 4, 4}, {255, 210, 80, 255}); // Yellow
    framebuffer.fillRect({ix2 + 12, iy2 + 18, 4, 4}, {80, 150, 255, 255}); // Blue
    // Diagonal brush
    for (int d = 0; d < 12; ++d) {
        framebuffer.fillRect({ix2 + 6 + d, iy2 + 22 - d, 2, 2}, {220, 220, 220, 255});
    }
    framebuffer.fillRect({ix2 + 18, iy2 + 10, 3, 3}, {100, 70, 40, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Paint")) / 2, 160 + 52, "Paint", text_color);

    // 3. Minesweeper Icon
    const int32_t ix3 = 40 + (80 - 32) / 2;
    const int32_t iy3 = 260 + 5;
    bool hover3 = containsPoint({40, 260, 80, 70}, cursor_x_, cursor_y_);
    if (hover3) {
        framebuffer.blendRect({40, 260, 80, 70}, {255, 255, 255, 30}, 255);
        framebuffer.drawRect({40, 260, 80, 70}, {255, 255, 255, 50});
    }
    // Spikes
    framebuffer.fillRect({ix3 + 15, iy3 + 2, 2, 28}, {90, 95, 105, 255});
    framebuffer.fillRect({ix3 + 2, iy3 + 15, 28, 2}, {90, 95, 105, 255});
    for (int d = 0; d < 8; ++d) {
        framebuffer.fillRect({ix3 + 6 + d, iy3 + 6 + d, 2, 2}, {90, 95, 105, 255});
        framebuffer.fillRect({ix3 + 24 - d, iy3 + 6 + d, 2, 2}, {90, 95, 105, 255});
    }
    // Mine Body
    framebuffer.fillRect({ix3 + 8, iy3 + 8, 16, 16}, {50, 55, 65, 255});
    framebuffer.fillRect({ix3 + 10, iy3 + 6, 12, 20}, {50, 55, 65, 255});
    framebuffer.fillRect({ix3 + 6, iy3 + 10, 20, 12}, {50, 55, 65, 255});
    // Highlight
    framebuffer.fillRect({ix3 + 10, iy3 + 10, 4, 4}, {120, 125, 135, 255});
    // Blinker
    framebuffer.fillRect({ix3 + 15, iy3 + 15, 2, 2}, {255, 60, 60, 255});
    // Fuse
    framebuffer.fillRect({ix3 + 20, iy3 + 4, 3, 3}, {140, 110, 70, 255});
    framebuffer.fillRect({ix3 + 23, iy3 + 1, 2, 2}, {255, 220, 80, 255});
    // Label
    font.drawText(framebuffer, 40 + (80 - stringWidth("Mines")) / 2, 260 + 52, "Mines", text_color);


}

void Desktop::drawTaskbar(Framebuffer& framebuffer) {
    BitmapFont font;
    const int32_t y = static_cast<int32_t>(screen_height_) - kTaskbarHeight;
    const bool light = theme_ == AppTheme::Light;

    // Enhanced taskbar background with gradient-like appearance
    const Rgba bar_start = light ? Rgba {240, 242, 248, 250} : Rgba {30, 32, 38, 250};
    const Rgba border = light ? Rgba {200, 205, 215, 255} : Rgba {60, 65, 75, 255};

    // Draw taskbar background
    framebuffer.blendRect({0, y, static_cast<int32_t>(screen_width_), kTaskbarHeight}, bar_start, 250);
    framebuffer.fillRect({0, y, static_cast<int32_t>(screen_width_), 1}, border);

    // Draw "Sagami" logo/text on left
    font.drawText(framebuffer, 12, y + 10, "Sagami", light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255});

    int32_t x = 80;
    for (uint32_t i = 0; i < window_count; ++i) {
        const WindowModel& window = windows_[i];
        if ((!window.visible && !window.minimized) || window.closing) {
            continue;
        }

        // Enhanced taskbar button with better proportions and hover-like effects
        const int32_t button_width = 100;
        const int32_t button_height = 28;
        const int32_t button_spacing = 8;
        const Rect rect {x, y + (kTaskbarHeight - button_height) / 2, button_width, button_height};

        // Button background
        Rgba button_bg = window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {36, 101, 190, 255} : Rgba {72, 88, 116, 255}) : // Active
            (theme_ == AppTheme::Light ? Rgba {248, 250, 253, 200} : Rgba {43, 48, 58, 200}); // Inactive

        // Button border
        const Rgba button_border = window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {36, 101, 190, 255} : Rgba {72, 88, 116, 255}) :
            (theme_ == AppTheme::Light ? Rgba {200, 205, 215, 100} : Rgba {60, 65, 75, 100});

        framebuffer.fillRect(rect, button_bg);
        framebuffer.drawRect(rect, button_border);

        // Window icon placeholder (small colored square)
        const int32_t icon_size = 16;
        const Rect icon_rect {rect.x + 8, rect.y + (button_height - icon_size) / 2, icon_size, icon_size};
        framebuffer.fillRect(icon_rect, window.focused ?
            (theme_ == AppTheme::Blue ? Rgba {255, 255, 255, 255} : Rgba {200, 220, 255, 255}) :
            (theme_ == AppTheme::Light ? Rgba {100, 120, 150, 180} : Rgba {180, 190, 210, 180}));

        // Window title text
        const int32_t text_x = icon_rect.x + icon_size + 6;
        const int32_t max_text_width = rect.width - icon_size - 16; // Leave room for icon and padding
        const int32_t text_width = stringWidth(window.title) * BitmapFont::advance;
        const char* display_title = window.title;

        // Truncate title if too long
        if (text_width > max_text_width) {
            // Simple truncation - in a real implementation we'd add "..."
            // For now, we'll just limit drawing
        }

        font.drawText(framebuffer, text_x, rect.y + 8, display_title,
            window.focused ? Rgba {255, 255, 255, 255} :
            (theme_ == AppTheme::Light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255}));

        // Minimized indicator (small dot)
        if (window.minimized) {
            const int32_t dot_size = 4;
            const Rect dot_rect {rect.x + rect.width - dot_size - 4, rect.y + rect.height - dot_size - 4, dot_size, dot_size};
            framebuffer.fillRect(dot_rect, window.focused ?
                (theme_ == AppTheme::Blue ? Rgba {255, 255, 255, 255} : Rgba {200, 220, 255, 255}) :
                (theme_ == AppTheme::Light ? Rgba {100, 120, 150, 180} : Rgba {180, 190, 210, 180}));
        }

        x += button_width + button_spacing;
        if (x + button_width > static_cast<int32_t>(screen_width_) - 12) {
            break;
        }
    }

    // System tray area on right (placeholder for clock, etc.)
    const int32_t tray_width = 100;
    const Rect tray_rect {static_cast<int32_t>(screen_width_) - tray_width - 8, y + 4, tray_width, kTaskbarHeight - 8};
    framebuffer.fillRect(tray_rect, light ? Rgba {240, 242, 248, 100} : Rgba {35, 40, 50, 100});
    framebuffer.drawRect(tray_rect, light ? Rgba {200, 205, 215, 150} : Rgba {50, 55, 65, 150});

    // Clock placeholder
    font.drawText(framebuffer, tray_rect.x + 8, tray_rect.y + 6, "12:00",
        light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255});
}

void Desktop::drawContextMenu(Framebuffer& framebuffer) {
    BitmapFont font;
    framebuffer.fillRect({context_menu_frame_.x + 4, context_menu_frame_.y + 4, context_menu_frame_.width, context_menu_frame_.height}, {0, 0, 0, 120});
    framebuffer.fillRect(context_menu_frame_, {24, 24, 24, 255});
    framebuffer.drawRect(context_menu_frame_, {100, 100, 100, 255});

    const char* labels[kContextMenuItems] = {"Open Terminal", "Open Files", "Open Settings", "About SagamiOS"};
    for (uint32_t i = 0; i < kContextMenuItems; ++i) {
        const int32_t item_y = context_menu_frame_.y + static_cast<int32_t>(i) * kContextMenuItemHeight;
        if (cursor_x_ >= context_menu_frame_.x && cursor_x_ < context_menu_frame_.x + context_menu_frame_.width &&
            cursor_y_ >= item_y && cursor_y_ < item_y + kContextMenuItemHeight) {
            framebuffer.fillRect({context_menu_frame_.x + 1, item_y + 1, context_menu_frame_.width - 2, kContextMenuItemHeight - 2}, {55, 80, 120, 255});
        }
        font.drawText(framebuffer, context_menu_frame_.x + 10, item_y + 6, labels[i], {245, 245, 245, 255});
    }
}


} // namespace sagami::kernel
