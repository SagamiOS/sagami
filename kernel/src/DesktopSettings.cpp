#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/VideoDriver.hpp"

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

const char* kPages[4] = {"General", "Display", "Input", "System"};

// Row geometry shared by drawing and hit testing.
Rect themeOptionRect(const SettingsLayout& layout, int32_t index) {
    const int32_t width = (layout.main_w - 116 - 16) / 3;
    return {layout.main_x + 100 + index * (width + 8), layout.body_y + 62, width, 28};
}
Rect toggleRect(const SettingsLayout& layout, int32_t row) {
    return {layout.main_x + layout.main_w - 60, layout.body_y + 108 + row * 44, 52, 26};
}
Rect presetRect(const SettingsLayout& layout, int32_t index) {
    const int32_t width = (layout.main_w - 18) / 4;
    return {layout.main_x + index * (width + 6), layout.body_y + 96, width, 28};
}

void drawToggle(Framebuffer& fb, Rect rect, bool on, const AppPalette& pal) {
    fb.fillRect(rect, on ? pal.accent : pal.sidebar);
    fb.drawRect(rect, on ? pal.accent : pal.border);
    fb.fillRect({rect.x + (on ? rect.width - 24 : 3), rect.y + 3, 21, rect.height - 6},
                {255, 255, 255, 255});
}

void drawRow(Framebuffer& fb, const SettingsLayout& layout, int32_t row,
             const char* label, const char* detail, const AppPalette& pal) {
    BitmapFont font;
    const int32_t y = layout.body_y + 108 + row * 44;
    if (row > 0) {
        fb.fillRect({layout.main_x, y - 8, layout.main_w, 1}, pal.border);
    }
    font.drawText(fb, layout.main_x, y + 1, label, pal.text);
    font.drawText(fb, layout.main_x, y + 19, detail, pal.muted);
}

} // namespace

void Desktop::drawSettings(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const SettingsLayout layout = settingsLayout(window);
    const Rect body = bodyRect(layout.content);
    framebuffer.fillRect(layout.content, pal.bg);
    framebuffer.fillRect(layout.sidebar, pal.sidebar);
    framebuffer.fillRect({layout.sidebar.x + layout.sidebar.width - 1, layout.sidebar.y,
                          1, layout.sidebar.height}, pal.border);
    drawMaterialIcon(framebuffer, MaterialIcon::Settings, layout.sidebar.x + 10,
                     layout.sidebar.y + 10, 18, pal.accent);
    font.drawText(framebuffer, layout.sidebar.x + 34, layout.sidebar.y + 11, "Settings", pal.text);
    const MaterialIcon page_icons[4] = {MaterialIcon::Apps, MaterialIcon::Monitor,
                                        MaterialIcon::Terminal, MaterialIcon::Info};
    for (int32_t i = 0; i < 4; ++i) {
        const Rect nav = settingsNavRect(layout, i);
        const bool active = settings_page_ == i;
        if (active) framebuffer.fillRect(nav, pal.selected);
        else if (pointIn(nav, cursor_x_, cursor_y_)) framebuffer.fillRect(nav, pal.hover);
        drawMaterialIcon(framebuffer, page_icons[i], nav.x + 8, nav.y + 7, 16,
                         active ? pal.accent : pal.muted);
        font.drawText(framebuffer, nav.x + 32, nav.y + 7, kPages[i],
                      active ? pal.text : pal.muted);
    }

    if (layout.main_w < 240 || body.height < 200) {
        drawStatusBar(framebuffer, layout.content, pal, kPages[settings_page_ & 3], "");
        return;
    }
    font.drawText(framebuffer, layout.main_x, layout.body_y + 12,
                  kPages[settings_page_ & 3], pal.text);
    framebuffer.fillRect({layout.main_x, layout.body_y + 36, layout.main_w, 1}, pal.border);

    char resolution[24];
    formatResolution(resolution, screen_width_, screen_height_);
    const char* status = "";

    if (settings_page_ == 0) {
        font.drawText(framebuffer, layout.main_x, layout.body_y + 68, "Theme", pal.text);
        const char* themes[3] = {"Light", "Blue", "Graphite"};
        for (int32_t i = 0; i < 3; ++i) {
            const Rect rect = themeOptionRect(layout, i);
            drawButton(framebuffer, rect, themes[i], pal,
                       static_cast<int32_t>(theme_) == i,
                       pointIn(rect, cursor_x_, cursor_y_));
        }
        drawRow(framebuffer, layout, 0, "Terminal history",
                terminal_history_enabled_ ? "Scrollback with wheel / scrollbar"
                                          : "View follows the caret", pal);
        drawToggle(framebuffer, toggleRect(layout, 0), terminal_history_enabled_, pal);
        drawRow(framebuffer, layout, 1, "Cursor smoothing",
                cursor_smoothing_enabled_ ? "Cursor eases toward the pointer"
                                          : "Cursor follows the pointer directly", pal);
        drawToggle(framebuffer, toggleRect(layout, 1), cursor_smoothing_enabled_, pal);
        status = "changes apply immediately";
    } else if (settings_page_ == 1) {
        drawLabelValue(framebuffer, layout.main_x, layout.body_y + 52, layout.main_w,
                       "Current resolution", resolution, pal);
        font.drawText(framebuffer, layout.main_x, layout.body_y + 74, "Mode", pal.text);
        for (int32_t i = 0; i < 4; ++i) {
            const Rect rect = presetRect(layout, i);
            const bool selected = screen_width_ == kDisplayPresets[i].width &&
                                  screen_height_ == kDisplayPresets[i].height;
            const char* label = textWidth(kDisplayPresets[i].label) + 8 <= rect.width
                                    ? kDisplayPresets[i].label
                                    : kDisplayPresets[i].compact_label;
            drawButton(framebuffer, rect, label, pal, selected,
                       pointIn(rect, cursor_x_, cursor_y_));
        }
        int32_t y = layout.body_y + 142;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Video backend", compactVideoBackendName(), pal);
        y += 26;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Mode set", compactModeStatus(), pal);
        y += 26;
        char bpp[16];
        int32_t index = appendNum(bpp, sizeof(bpp), 0, currentVideoMode().bpp);
        appendText(bpp, sizeof(bpp), index, " bpp");
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Colour depth", bpp, pal);
        status = videoModeSettingSupported() ? "mode set supported by backend"
                                             : "backend keeps the boot mode";
    } else if (settings_page_ == 2) {
        drawRow(framebuffer, layout, 0, "Cursor smoothing",
                cursor_smoothing_enabled_ ? "On" : "Off", pal);
        drawToggle(framebuffer, toggleRect(layout, 0), cursor_smoothing_enabled_, pal);
        int32_t y = layout.body_y + 168;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Keyboard", "PS/2, US layout", pal);
        y += 26;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Mouse", "PS/2 + wheel", pal);
        y += 26;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "USB HID", "keyboard / mouse / tablet", pal);
        status = "wheel scrolls the terminal";
    } else {
        char value[40];
        int32_t y = layout.body_y + 52;
        formatBytes(value, sizeof(value), installedMemoryKib() * 1024ull);
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Installed memory", value, pal);
        y += 26;
        formatBytes(value, sizeof(value), physicalMemoryUsedFrames() * 4096u);
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Memory in use", value, pal);
        y += 26;
        formatUptime(value, sizeof(value),
                     static_cast<uint32_t>(timerTicks() / 120));
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w, "Uptime", value, pal);
        y += 26;
        appendNum(value, sizeof(value), 0, processCount());
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w, "Processes", value, pal);
        y += 26;
        formatBytes(value, sizeof(value), ramfsUsedBytes());
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Tmp (ramfs) used", value, pal);
        y += 26;
        drawLabelValue(framebuffer, layout.main_x, y, layout.main_w,
                       "Display", resolution, pal);
        status = "live values";
    }
    drawStatusBar(framebuffer, layout.content, pal, status, resolution);
}

bool Desktop::activateSettingsControl(const WindowModel& window) {
    const SettingsLayout layout = settingsLayout(window);
    for (int32_t i = 0; i < 4; ++i) {
        if (pointIn(settingsNavRect(layout, i), cursor_x_, cursor_y_)) {
            settings_page_ = static_cast<uint8_t>(i);
            render_requested_ = true;
            return true;
        }
    }
    if (layout.main_w < 240) return false;
    if (settings_page_ == 0) {
        for (int32_t i = 0; i < 3; ++i) {
            if (pointIn(themeOptionRect(layout, i), cursor_x_, cursor_y_)) {
                theme_ = static_cast<AppTheme>(i);
                render_requested_ = true;
                return true;
            }
        }
        if (pointIn(toggleRect(layout, 0), cursor_x_, cursor_y_)) {
            terminal_history_enabled_ = !terminal_history_enabled_;
            scrollTerminalToCaret();
            render_requested_ = true;
            return true;
        }
        if (pointIn(toggleRect(layout, 1), cursor_x_, cursor_y_)) {
            cursor_smoothing_enabled_ = !cursor_smoothing_enabled_;
            render_requested_ = true;
            return true;
        }
    } else if (settings_page_ == 1) {
        for (int32_t i = 0; i < 4; ++i) {
            if (pointIn(presetRect(layout, i), cursor_x_, cursor_y_)) {
                requested_video_width_ = kDisplayPresets[i].width;
                requested_video_height_ = kDisplayPresets[i].height;
                requested_video_bpp_ = 32;
                video_mode_request_pending_ = true;
                render_requested_ = true;
                return true;
            }
        }
    } else if (settings_page_ == 2) {
        if (pointIn(toggleRect(layout, 0), cursor_x_, cursor_y_)) {
            cursor_smoothing_enabled_ = !cursor_smoothing_enabled_;
            render_requested_ = true;
            return true;
        }
    }
    return false;
}

} // namespace sagami::kernel
