#include "sagami/kernel/UserProcess.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/VideoDriver.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/PhysicalMemory.hpp"
#include "sagami/kernel/Vfs.hpp"


namespace sagami::kernel {

using namespace desktop_internal;

void Desktop::drawFiles(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rgba content_bg = light ? Rgba {248, 249, 252, 255} : Rgba {18, 22, 30, 255};
    const Rgba sidebar_bg = light ? Rgba {237, 240, 245, 255} : Rgba {24, 29, 39, 255};
    const Rgba sidebar_border = light ? Rgba {218, 224, 232, 255} : Rgba {47, 55, 70, 255};
    const Rgba selected_bg = light ? Rgba {222, 234, 255, 255} : Rgba {38, 48, 66, 255};
    const Rgba text = light ? Rgba {30, 38, 52, 255} : Rgba {232, 238, 248, 255};
    const Rgba muted = light ? Rgba {70, 82, 100, 255} : Rgba {155, 166, 186, 255};
    const Rgba item_text = light ? Rgba {55, 65, 80, 255} : Rgba {184, 194, 210, 255};
    const Rgba field_bg = light ? Rgba {255, 255, 255, 255} : Rgba {28, 34, 45, 255};
    const Rgba field_border = light ? Rgba {218, 224, 232, 255} : Rgba {58, 68, 86, 255};
    const Rgba search_bg = light ? Rgba {242, 244, 248, 255} : Rgba {20, 25, 34, 255};
    const Rgba header_bg = light ? Rgba {232, 240, 255, 255} : Rgba {36, 47, 66, 255};
    const Rgba row_even = light ? Rgba {255, 255, 255, 255} : Rgba {24, 29, 39, 255};
    const Rgba row_odd = light ? Rgba {247, 249, 252, 255} : Rgba {28, 34, 45, 255};
    const Rgba row_border = light ? Rgba {232, 236, 243, 255} : Rgba {43, 51, 66, 255};
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    framebuffer.fillRect(content, content_bg);

    const int32_t sidebar_width = content.width < 360 ? 96 : 132;
    const Rect sidebar {content.x, content.y, sidebar_width, content.height};
    framebuffer.fillRect(sidebar, sidebar_bg);
    framebuffer.fillRect({sidebar.x + sidebar.width - 1, sidebar.y, 1, sidebar.height}, sidebar_border);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 18, "Places", muted);
    const int32_t active_sidebar_y = file_browser_location_ == 3 ? 42 :
                                     file_browser_location_ == 2 ? 66 :
                                     file_browser_location_ == 1 ? 90 :
                                     file_browser_location_ == 4 || file_browser_location_ == 5 || file_browser_location_ == 6 ? 114 :
                                     file_browser_location_ == 7 || file_browser_location_ == 8 || file_browser_location_ == 9 ? 138 :
                                     file_browser_location_ == 10 ? 162 : 42;
    framebuffer.fillRect({sidebar.x + 8, sidebar.y + active_sidebar_y, sidebar.width - 16, 24}, selected_bg);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 48, "Home", text);
    font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 72, "System", item_text);
    if (content.height > 118) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 96, "Devices", item_text);
    }
    if (content.height > 142) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 120, "ISO Image", item_text);
    }
    if (content.height > 166) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 144, "FAT32 Disk", item_text);
    }
    if (content.height > 190) {
        font.drawText(framebuffer, sidebar.x + 14, sidebar.y + 168, "Tmp (ramfs)", item_text);
    }

    const int32_t main_x = content.x + sidebar.width + 12;
    const int32_t main_w = content.width - sidebar.width - 24;
    if (main_w < 120 || content.height < 90) {
        return;
    }

    const char* path = file_browser_location_ == 1 ? "/dev" :
                       file_browser_location_ == 2 ? "/proc" :
                       file_browser_location_ == 3 ? "/home" :
                       file_browser_location_ == 4 ? "/iso" :
                       file_browser_location_ == 5 ? "/iso/boot" :
                       file_browser_location_ == 6 ? "/iso/boot/grub" :
                       file_browser_location_ == 7 ? "/disk" :
                       file_browser_location_ == 8 ? "/disk/scripts" :
                       file_browser_location_ == 9 ? "/disk/docs" :
                       file_browser_location_ == 10 ? "/tmp" : "/";

    const Rect back_button {main_x, content.y + 12, 26, 26};
    framebuffer.fillRect(back_button, sidebar_bg);
    framebuffer.drawRect(back_button, field_border);
    font.drawText(framebuffer, back_button.x + 8, back_button.y + 5, "<", file_browser_location_ != 0 ? text : muted);

    const int32_t path_box_x = main_x + 32;
    const int32_t path_box_w = main_w - 32;
    framebuffer.fillRect({path_box_x, content.y + 12, path_box_w, 26}, field_bg);
    framebuffer.drawRect({path_box_x, content.y + 12, path_box_w, 26}, field_border);
    font.drawText(framebuffer, path_box_x + 10, content.y + 18, path, text);

    if (main_w > 260) {
        const Rect search {main_x + main_w - 116, content.y + 16, 104, 18};
        framebuffer.fillRect(search, search_bg);
        framebuffer.drawRect(search, field_border);
        font.drawText(framebuffer, search.x + 8, search.y + 3, "Search", muted);
    }

    int32_t y = content.y + 56;
    framebuffer.fillRect({main_x, y, main_w, 22}, header_bg);
    font.drawText(framebuffer, main_x + 10, y + 4, "Name", muted);
    if (main_w > 230) {
        font.drawText(framebuffer, main_x + main_w - 78, y + 4, "Type", muted);
    }
    y += 24;

    const char* root_names[9] = {"dev", "disk", "etc", "home", "iso", "proc", "motd", "meminfo", "processes"};
    const char* root_types[9] = {"Folder", "Folder", "Folder", "Folder", "Folder", "Folder", "Text", "Proc", "Proc"};
    const char* dev_names[3] = {"console", "display0", "input"};
    const char* dev_types[3] = {"Device", "Device", "Folder"};
    const char* proc_names[5] = {"acpi", "devices", "meminfo", "processes", "version"};
    const char* proc_types[5] = {"Proc", "Proc", "Proc", "Proc", "Proc"};
    const char* home_names[2] = {"local", "guest"};
    const char* home_types[2] = {"Folder", "Folder"};
    const char* iso_names[1] = {"boot"};
    const char* iso_types[1] = {"Folder"};
    const char* iso_boot_names[2] = {"grub", "sagami-os.elf"};
    const char* iso_boot_types[2] = {"Folder", "Text"};
    const char* iso_boot_grub_names[1] = {"grub.cfg"};
    const char* iso_boot_grub_types[1] = {"Text"};
    const char* disk_names[3] = {"hello.txt", "scripts", "docs"};
    const char* disk_types[3] = {"Text", "Folder", "Folder"};
    const char* disk_scripts_names[1] = {"welcome.sh"};
    const char* disk_scripts_types[1] = {"Text"};
    const char* disk_docs_names[1] = {"readme.md"};
    const char* disk_docs_types[1] = {"Text"};

    const char** names = root_names;
    const char** types = root_types;
    uint32_t count = 9;
    if (file_browser_location_ == 1) {
        names = dev_names;
        types = dev_types;
        count = 3;
    } else if (file_browser_location_ == 2) {
        names = proc_names;
        types = proc_types;
        count = 5;
    } else if (file_browser_location_ == 3) {
        names = home_names;
        types = home_types;
        count = 2;
    } else if (file_browser_location_ == 4) {
        names = iso_names;
        types = iso_types;
        count = 1;
    } else if (file_browser_location_ == 5) {
        names = iso_boot_names;
        types = iso_boot_types;
        count = 2;
    } else if (file_browser_location_ == 6) {
        names = iso_boot_grub_names;
        types = iso_boot_grub_types;
        count = 1;
    } else if (file_browser_location_ == 7) {
        names = disk_names;
        types = disk_types;
        count = 3;
    } else if (file_browser_location_ == 8) {
        names = disk_scripts_names;
        types = disk_scripts_types;
        count = 1;
    } else if (file_browser_location_ == 9) {
        names = disk_docs_names;
        types = disk_docs_types;
        count = 1;
    }

    // List from the real VFS (ramfs /tmp is dynamic, and /proc, /dev
    // and /etc grow over time); only the FAT32 disk locations keep
    // their static tables because vfsReadDir has no /disk backend.
    char tmp_names[24][32] {};
    const char* tmp_name_ptrs[24] {};
    const char* tmp_type_ptrs[24] {};
    if (file_browser_location_ < 7 || file_browser_location_ == 10) {
        count = 0;
        for (uint32_t i = 0; i < 24; ++i) {
            VfsDirEntry entry;
            if (!vfsReadDir(path, i, entry)) break;
            for (uint32_t j = 0; j < sizeof(tmp_names[i]); ++j) tmp_names[i][j] = entry.name[j];
            tmp_name_ptrs[i] = tmp_names[i];
            tmp_type_ptrs[i] = entry.type == VfsNodeType::Directory ? "Folder" :
                entry.type == VfsNodeType::Device ? "Device" : "Text";
            ++count;
        }
        names = tmp_name_ptrs;
        types = tmp_type_ptrs;
        if (count == 0) {
            font.drawText(framebuffer, main_x + 10, y + 5, file_browser_location_ == 10 ? "(empty - create files with touch / echo >)" : "(empty)", muted);
        }
    }

    for (uint32_t i = 0; i < count; ++i) {
        if (y + 24 > content.y + content.height - 8) {
            break;
        }
        const Rgba row_bg = (i % 2 == 0) ? row_even : row_odd;
        framebuffer.fillRect({main_x, y, main_w, 24}, row_bg);
        framebuffer.fillRect({main_x, y + 23, main_w, 1}, row_border);

        const bool folder = types[i][0] == 'F';
        const Rgba icon = folder ? Rgba {246, 190, 70, 255} : Rgba {105, 140, 210, 255};
        framebuffer.fillRect({main_x + 10, y + 6, 14, 12}, icon);
        if (folder) {
            framebuffer.fillRect({main_x + 12, y + 4, 8, 4}, {255, 210, 95, 255});
        }
        font.drawText(framebuffer, main_x + 34, y + 5, names[i], text);
        if (main_w > 230) {
            font.drawText(framebuffer, main_x + main_w - 78, y + 5, types[i], muted);
        }
        y += 24;
    }

    if (content.height > 250 && y + 54 < content.y + content.height) {
        const Rect details {main_x, content.y + content.height - 58, main_w, 46};
        framebuffer.fillRect(details, light ? Rgba {244, 247, 252, 255} : Rgba {22, 27, 36, 255});
        framebuffer.drawRect(details, row_border);
        font.drawText(framebuffer, details.x + 10, details.y + 8, "Details", muted);
        const char* description = file_browser_location_ == 1 ? "Device nodes exposed by the kernel VFS." :
                                  file_browser_location_ == 2 ? "Live kernel information files." :
                                  file_browser_location_ == 3 ? "Local user home directories." :
                                  file_browser_location_ == 4 ? "ISO 9660 boot media filesystem contents." :
                                  file_browser_location_ == 5 ? "Bootloader executable and configuration directories." :
                                  file_browser_location_ == 6 ? "GRUB bootloader configuration files." :
                                  file_browser_location_ == 7 ? "FAT32 partition direct from IDE master drive." :
                                  file_browser_location_ == 8 ? "Shell scripts directory." :
                                  file_browser_location_ == 9 ? "System documents directory." :
                                  file_browser_location_ == 10 ? "Writable ramfs. Lost on reboot." :
                                  "Root of the Sagami virtual filesystem.";
        font.drawText(framebuffer, details.x + 10, details.y + 26, description, text);
    }
}

void Desktop::drawSettings(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rect content {
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    };
    const Rgba content_bg = light ? Rgba {246, 248, 252, 255} : Rgba {17, 21, 29, 255};
    const Rgba sidebar_bg = light ? Rgba {255, 255, 255, 255} : Rgba {23, 28, 38, 255};
    const Rgba sidebar_border = light ? Rgba {226, 231, 239, 255} : Rgba {48, 57, 73, 255};
    const Rgba nav_bg = light ? Rgba {232, 240, 255, 255} : Rgba {37, 49, 68, 255};
    const Rgba nav_border = light ? Rgba {196, 214, 245, 255} : Rgba {72, 93, 126, 255};
    const Rgba text = light ? Rgba {26, 34, 48, 255} : Rgba {232, 238, 248, 255};
    const Rgba muted = light ? Rgba {95, 106, 124, 255} : Rgba {154, 166, 188, 255};
    const Rgba nav_text = light ? Rgba {24, 88, 170, 255} : Rgba {174, 207, 255, 255};
    const Rgba card = light ? Rgba {255, 255, 255, 255} : Rgba {25, 31, 42, 255};
    const Rgba control_bg = light ? Rgba {246, 248, 252, 255} : Rgba {33, 40, 54, 255};
    const Rgba off_bg = light ? Rgba {215, 222, 232, 255} : Rgba {47, 55, 70, 255};
    const Rgba border = light ? Rgba {219, 225, 235, 255} : Rgba {58, 69, 88, 255};
    const Rgba accent = theme_ == AppTheme::Blue ? Rgba {24, 106, 202, 255} :
                        theme_ == AppTheme::Graphite ? Rgba {103, 116, 140, 255} :
                        Rgba {34, 126, 230, 255};
    framebuffer.fillRect(content, content_bg);

    const Rect sidebar {content.x, content.y, kSettingsSidebarWidth, content.height};
    framebuffer.fillRect(sidebar, sidebar_bg);
    framebuffer.fillRect({sidebar.x + sidebar.width - 1, sidebar.y, 1, sidebar.height}, sidebar_border);
    font.drawText(framebuffer, sidebar.x + 16, sidebar.y + 18, "Sagami", text);
    const char* nav_labels[3] = {"General", "Display", "Input"};
    for (uint32_t i = 0; i < 3; ++i) {
        const int32_t nav_y = sidebar.y + 54 + static_cast<int32_t>(i) * 36;
        if (settings_page_ == i) {
            framebuffer.fillRect({sidebar.x + 10, nav_y, sidebar.width - 20, 28}, nav_bg);
            framebuffer.drawRect({sidebar.x + 10, nav_y, sidebar.width - 20, 28}, nav_border);
        }
        font.drawText(framebuffer, sidebar.x + 22, nav_y + 8, nav_labels[i], settings_page_ == i ? nav_text : muted);
    }

    const int32_t main_x = content.x + kSettingsSidebarWidth + 22;
    const int32_t main_w = content.width - kSettingsSidebarWidth - 44;
    if (main_w < 260 || content.height < 220) {
        return;
    }

    int32_t y = content.y + 18;
    font.drawText(framebuffer, main_x, y, settings_page_ == 1 ? "Display" : settings_page_ == 2 ? "Input" : "General", text);
    if (settings_page_ != 0) {
        const Rect info {main_x, y + 26, main_w, 150};
        framebuffer.fillRect(info, card);
        framebuffer.drawRect(info, border);
        char resolution_text[24];
        formatResolution(resolution_text, screen_width_, screen_height_);
        if (settings_page_ == 1) {
            font.drawText(framebuffer, info.x + 14, info.y + 14, "Resolution", text);
            font.drawText(framebuffer, info.x + 14, info.y + 38, resolution_text, muted);
            font.drawText(framebuffer, info.x + 14, info.y + 62, "Video backend", text);
            font.drawText(framebuffer, info.x + 14, info.y + 86, compactVideoBackendName(), muted);
            font.drawText(framebuffer, info.x + 14, info.y + 110, "Mode set", text);
            font.drawText(framebuffer, info.x + 14, info.y + 134, compactModeStatus(), muted);
        } else {
            font.drawText(framebuffer, info.x + 14, info.y + 14, "Keyboard", text);
            font.drawText(framebuffer, info.x + 14, info.y + 38, "PS/2 keyboard, US layout", muted);
            font.drawText(framebuffer, info.x + 14, info.y + 62, "Mouse", text);
            font.drawText(framebuffer, info.x + 14, info.y + 86, "PS/2 mouse, wheel supported", muted);
            font.drawText(framebuffer, info.x + 14, info.y + 110, "USB HID", text);
            font.drawText(framebuffer, info.x + 14, info.y + 134, "UHCI keyboard/mouse when present", muted);
        }
        return;
    }
    if (main_w > 340) {
        font.drawText(framebuffer, main_x + main_w - 128, y, "Saved instantly", muted);
    }
    y += 26;

    const Rect appearance_group {main_x, y, main_w, 86};
    framebuffer.fillRect(appearance_group, card);
    framebuffer.drawRect(appearance_group, border);
    font.drawText(framebuffer, appearance_group.x + 14, appearance_group.y + 12, "Appearance", text);
    framebuffer.fillRect({appearance_group.x + 14, appearance_group.y + 34, appearance_group.width - 28, 1}, border);
    font.drawText(framebuffer, appearance_group.x + 14, appearance_group.y + 52, "Theme", text);

    const char* theme_labels[3] = {"Light", "Blue", "Dark"};
    const char* compact_theme_labels[3] = {"L", "B", "D"};
    const int32_t option_start_x = appearance_group.x + 104;
    const int32_t option_gap = 8;
    const int32_t option_width = (appearance_group.width - 120 - option_gap * 2) / 3;
    for (uint32_t i = 0; i < 3; ++i) {
        const Rect option {option_start_x + static_cast<int32_t>(i) * (option_width + option_gap), appearance_group.y + 44, option_width, 26};
        const bool selected = static_cast<uint8_t>(theme_) == i;
        framebuffer.fillRect(option, selected ? accent : control_bg);
        framebuffer.drawRect(option, selected ? accent : border);
        font.drawText(framebuffer, option.x + 6, option.y + 8, option_width > 60 ? theme_labels[i] : compact_theme_labels[i], selected ? Rgba {255, 255, 255, 255} : text);
    }

    y += 102;
    const Rect system_group {main_x, y, main_w, 178};
    framebuffer.fillRect(system_group, card);
    framebuffer.drawRect(system_group, border);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 12, "System", text);
    framebuffer.fillRect({system_group.x + 14, system_group.y + 34, system_group.width - 28, 1}, border);

    const Rect terminal_row {system_group.x + 14, system_group.y + 42, system_group.width - 28, 30};
    font.drawText(framebuffer, terminal_row.x, terminal_row.y + 1, "Terminal history", text);
    font.drawText(framebuffer, terminal_row.x, terminal_row.y + 17, terminal_history_enabled_ ? "Scrollback enabled" : "Follows caret", muted);

    Rect toggle {terminal_row.x + terminal_row.width - 52, terminal_row.y + 3, 48, 24};
    framebuffer.fillRect(toggle, terminal_history_enabled_ ? accent : off_bg);
    framebuffer.drawRect(toggle, terminal_history_enabled_ ? accent : border);
    framebuffer.fillRect({toggle.x + (terminal_history_enabled_ ? 27 : 3), toggle.y + 3, 18, 18}, {255, 255, 255, 255});

    framebuffer.fillRect({system_group.x + 14, system_group.y + 78, system_group.width - 28, 1}, border);
    char resolution_text[24];
    formatResolution(resolution_text, screen_width_, screen_height_);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 88, "Resolution", text);
    font.drawText(framebuffer, system_group.x + system_group.width - 150, system_group.y + 88, resolution_text, muted);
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
        const bool selected = screen_width_ == kDisplayPresets[i].width && screen_height_ == kDisplayPresets[i].height;
        framebuffer.fillRect(preset, selected ? accent : control_bg);
        framebuffer.drawRect(preset, selected ? accent : border);
        const char* preset_label = stringWidth(kDisplayPresets[i].label) + 10 <= preset_width ? kDisplayPresets[i].label : kDisplayPresets[i].compact_label;
        font.drawText(framebuffer, preset.x + 5, preset.y + 6, preset_label, selected ? Rgba {255, 255, 255, 255} : text);
    }
    framebuffer.fillRect({system_group.x + 14, system_group.y + 136, system_group.width - 28, 1}, border);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 144, "Video", text);
    const int32_t value_x = system_group.x + system_group.width - 150;
    font.drawText(framebuffer, value_x, system_group.y + 144, compactVideoBackendName(), muted);
    font.drawText(framebuffer, system_group.x + 14, system_group.y + 160, "Mode set", text);
    font.drawText(framebuffer, value_x, system_group.y + 160, compactModeStatus(), muted);
}

void Desktop::drawAbout(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t logo_x = window.frame.x + 28;
    const int32_t logo_y = window.frame.y + 54;
    const Rgba blue {40, 150, 255, 255};

    font.drawText(framebuffer, logo_x + 20, logo_y, "  _____", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height, " / ___/", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 2, " \\__ \\", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 3, "___/ /", blue);
    font.drawText(framebuffer, logo_x + 20, logo_y + BitmapFont::line_height * 4, "/____/", blue);

    const int32_t x = window.frame.x + 170;
    int32_t y = window.frame.y + 54;
    font.drawText(framebuffer, x, y, "Sagami OS 0.1", {245, 245, 245, 255});
    y += BitmapFont::line_height * 2;
    font.drawText(framebuffer, x, y, "Kernel : Sagami-Kernel 0.1", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Shell  : Sagami Shell 0.1", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "WM     : Sagami Desktop", {225, 225, 225, 255});
    y += BitmapFont::line_height;
    font.drawText(framebuffer, x, y, "Arch   : x86_64", {225, 225, 225, 255});
    y += BitmapFont::line_height * 2;
    font.drawText(framebuffer, window.frame.x + 28, y + 6, "A tiny graphical operating system suite.", {210, 210, 210, 255});
}

void Desktop::drawTaskManager(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    auto formatDec = [](char* dest, uint32_t val) {
        if (val == 0) {
            dest[0] = '0';
            dest[1] = '\0';
            return;
        }
        char tmp[12];
        int i = 0;
        while (val > 0) {
            tmp[i++] = '0' + (val % 10);
            val /= 10;
        }
        int j = 0;
        while (i > 0) {
            dest[j++] = tmp[--i];
        }
        dest[j] = '\0';
    };

    auto formatMemorySize = [&](char* dest, uint32_t kib) {
        if (kib >= 1024) {
            uint32_t mib = kib / 1024;
            uint32_t dec = (kib % 1024) * 10 / 1024;
            formatDec(dest, mib);
            uint32_t len = 0;
            while (dest[len] != '\0') len++;
            dest[len++] = '.';
            dest[len++] = '0' + dec;
            dest[len++] = 'M';
            dest[len++] = 'i';
            dest[len++] = 'B';
            dest[len++] = '\0';
        } else {
            formatDec(dest, kib);
            uint32_t len = 0;
            while (dest[len] != '\0') len++;
            dest[len++] = 'K';
            dest[len++] = 'i';
            dest[len++] = 'B';
            dest[len++] = '\0';
        }
    };

    auto formatUptime = [&](char* dest, uint32_t secs) {
        uint32_t hrs = secs / 3600;
        uint32_t mins = (secs % 3600) / 60;
        uint32_t s = secs % 60;
        
        uint32_t idx = 0;
        auto writeNum = [&](uint32_t val) {
            char tmp[16];
            formatDec(tmp, val);
            uint32_t ti = 0;
            while (tmp[ti] != '\0') {
                dest[idx++] = tmp[ti++];
            }
        };
        
        if (hrs > 0) {
            writeNum(hrs);
            dest[idx++] = 'h';
            dest[idx++] = ' ';
        }
        if (mins > 0 || hrs > 0) {
            writeNum(mins);
            dest[idx++] = 'm';
            dest[idx++] = ' ';
        }
        writeNum(s);
        dest[idx++] = 's';
        dest[idx++] = '\0';
    };

    uint32_t total = physicalMemoryTotalFrames() * 4;
    uint32_t used = physicalMemoryUsedFrames() * 4;
    uint32_t now = timerTicks();
    if (!g_suite.initialized || now - g_suite.monitor.last_tick >= 120) {
        g_suite.monitor.last_tick = now;
        for (int i = 0; i < MonitorState::history_len - 1; ++i) {
            g_suite.monitor.history[i] = g_suite.monitor.history[i + 1];
        }
        uint8_t pct = total > 0 ? static_cast<uint8_t>((used * 100) / total) : 0;
        g_suite.monitor.history[MonitorState::history_len - 1] = pct;
        g_suite.initialized = true;
    }

    int32_t start_y = window.frame.y + 46;
    char buf[48];
    formatMemorySize(buf, used);
    font.drawText(framebuffer, window.frame.x + 24, start_y, "Used Mem : ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y, buf, {100, 255, 120, 255});

    formatMemorySize(buf, total);
    font.drawText(framebuffer, window.frame.x + 24, start_y + 18, "Total Mem: ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 18, buf, {120, 180, 255, 255});

    uint32_t uptime = now / 120;
    char upt_buf[32];
    formatUptime(upt_buf, uptime);
    font.drawText(framebuffer, window.frame.x + 24, start_y + 36, "Uptime   : ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 36, upt_buf, {255, 220, 100, 255});

    formatMemorySize(buf, total > used ? total - used : 0);
    font.drawText(framebuffer, window.frame.x + 24, start_y + 54, "Free Mem : ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 54, buf, {160, 220, 255, 255});
    formatDec(buf, processCount());
    font.drawText(framebuffer, window.frame.x + 24, start_y + 72, "Processes: ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 72, buf, {255, 180, 220, 255});
    formatDec(buf, ramfsNodeCount());
    font.drawText(framebuffer, window.frame.x + 24, start_y + 90, "Tmp nodes: ", {240, 240, 240, 255});
    font.drawText(framebuffer, window.frame.x + 130, start_y + 90, buf, {180, 255, 200, 255});

    const int32_t graph_x = window.frame.x + 240;
    const int32_t graph_y = window.frame.y + 46;
    const int32_t graph_w = 150;
    const int32_t graph_h = 100;
    framebuffer.fillRect({graph_x, graph_y, graph_w, graph_h}, {12, 14, 20, 255});
    framebuffer.drawRect({graph_x, graph_y, graph_w, graph_h}, {58, 64, 76, 255});
    font.drawText(framebuffer, graph_x + 6, graph_y + 6, "Live RAM Usage %", {180, 190, 200, 255});

    for (int j = 1; j < 4; ++j) {
        int32_t gy = graph_y + (j * graph_h) / 4;
        framebuffer.fillRect({graph_x + 1, gy, graph_w - 2, 1}, {34, 38, 48, 255});
    }

    int32_t bar_w = graph_w / MonitorState::history_len;
    for (int i = 0; i < MonitorState::history_len; ++i) {
        uint8_t val = g_suite.monitor.history[i];
        int32_t bar_h = (val * (graph_h - 4)) / 100;
        int32_t bx = graph_x + i * bar_w + 1;
        int32_t by = graph_y + graph_h - bar_h - 1;
        framebuffer.fillRect({bx, by, bar_w - 1, bar_h}, {50, 180, 255, 255});
    }
}

void Desktop::drawPaint(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t grid_x = window.frame.x + 14;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t grid_size = 6;
    
    framebuffer.drawRect({grid_x - 1, grid_y - 1, 32 * grid_size + 2, 16 * grid_size + 2}, {58, 64, 76, 255});
    
    const Rgba palette_colors[5] = {
        Rgba {20, 24, 32, 255},
        Rgba {40, 150, 255, 255},
        Rgba {100, 255, 120, 255},
        Rgba {255, 100, 100, 255},
        Rgba {255, 220, 100, 255}
    };
    
    for (int y0 = 0; y0 < 16; ++y0) {
        for (int x0 = 0; x0 < 32; ++x0) {
            uint8_t color_idx = g_suite.paint.canvas[y0 * PaintState::width + x0];
            if (color_idx > 4) color_idx = 0;
            framebuffer.fillRect({grid_x + x0 * grid_size, grid_y + y0 * grid_size, grid_size, grid_size}, palette_colors[color_idx]);
        }
    }
    
    const int32_t pal_x = window.frame.x + 224;
    const int32_t pal_y = window.frame.y + 46;
    font.drawText(framebuffer, pal_x, pal_y - 12, "Palette", {200, 210, 220, 255});
    
    const char* col_names[5] = {"Eraser", "Blue", "Green", "Red", "Yellow"};
    for (int i = 0; i < 5; ++i) {
        Rect col_rect {pal_x, pal_y + i * 19, 14, 14};
        bool selected = g_suite.paint.selected_color == i;
        framebuffer.fillRect(col_rect, palette_colors[i]);
        framebuffer.drawRect(col_rect, selected ? Rgba {255, 255, 255, 255} : Rgba {80, 80, 80, 255});
        if (selected) {
            framebuffer.drawRect({col_rect.x - 1, col_rect.y - 1, col_rect.width + 2, col_rect.height + 2}, {255, 255, 255, 255});
        }
        font.drawText(framebuffer, col_rect.x + 20, col_rect.y + 2, col_names[i], selected ? Rgba {255, 255, 255, 255} : Rgba {160, 170, 180, 255});
    }
    
    Rect clear_rect {pal_x, pal_y + 5 * 19 + 6, 68, 20};
    framebuffer.fillRect(clear_rect, {48, 54, 68, 255});
    framebuffer.drawRect(clear_rect, {84, 100, 120, 255});
    font.drawText(framebuffer, clear_rect.x + (68 - stringWidth("Clear")) / 2, clear_rect.y + 4, "Clear", {240, 245, 250, 255});
    Rect save_rect {pal_x, pal_y + 5 * 19 + 32, 68, 20};
    framebuffer.fillRect(save_rect, {48, 54, 68, 255});
    framebuffer.drawRect(save_rect, {84, 100, 120, 255});
    font.drawText(framebuffer, save_rect.x + (68 - stringWidth("Save")) / 2, save_rect.y + 4, "Save", {240, 245, 250, 255});
    font.drawText(framebuffer, pal_x, pal_y + 5 * 19 + 58, "/tmp/paint.ppm", {150, 160, 175, 255});
}

void Desktop::drawMinesweeper(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    framebuffer.fillRect({
        window.frame.x + 1,
        window.frame.y + 32,
        window.frame.width - 2,
        window.frame.height - 33,
    }, {20, 24, 32, 255});

    const int32_t grid_x = window.frame.x + 15;
    const int32_t grid_y = window.frame.y + 46;
    const int32_t cell_size = 18;
    
    framebuffer.drawRect({grid_x - 1, grid_y - 1, 8 * cell_size + 2, 8 * cell_size + 2}, {58, 64, 76, 255});
    
    const Rgba cell_unrevealed {50, 56, 70, 255};
    const Rgba cell_revealed {30, 34, 42, 255};
    const Rgba number_colors[9] = {
        Rgba {0, 0, 0, 0},
        Rgba {80, 160, 255, 255},
        Rgba {100, 255, 120, 255},
        Rgba {255, 100, 100, 255},
        Rgba {120, 80, 255, 255},
        Rgba {255, 140, 50, 255},
        Rgba {0, 255, 255, 255},
        Rgba {255, 255, 255, 255},
        Rgba {150, 150, 150, 255}
    };
    
    for (int y0 = 0; y0 < 8; ++y0) {
        for (int x0 = 0; x0 < 8; ++x0) {
            int cell_idx = y0 * 8 + x0;
            uint8_t cell = g_suite.mines.grid[cell_idx];
            
            bool rev = (cell & 2) != 0;
            bool flag = (cell & 4) != 0;
            bool mine = (cell & 1) != 0;
            int adj = (cell >> 3) & 0x0F;
            
            Rect cell_rect {grid_x + x0 * cell_size, grid_y + y0 * cell_size, cell_size, cell_size};
            
            bool hovered = cursor_x_ >= cell_rect.x && cursor_x_ < cell_rect.x + cell_size &&
                           cursor_y_ >= cell_rect.y && cursor_y_ < cell_rect.y + cell_size;
            
            framebuffer.fillRect(cell_rect, rev ? cell_revealed : (hovered ? Rgba {70, 78, 96, 255} : cell_unrevealed));
            framebuffer.drawRect(cell_rect, {40, 44, 52, 255});
            
            if (rev) {
                if (mine) {
                    framebuffer.fillRect(cell_rect, {255, 60, 60, 255});
                    font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, "*", {255, 255, 255, 255});
                } else if (adj > 0) {
                    char num_str[2] = {static_cast<char>('0' + adj), '\0'};
                    font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, num_str, number_colors[adj]);
                }
            } else if (flag) {
                font.drawText(framebuffer, cell_rect.x + 6, cell_rect.y + 3, "F", {255, 210, 100, 255});
            }
        }
    }
    
    const int32_t panel_x = window.frame.x + 180;
    const int32_t panel_y = window.frame.y + 46;
    
    Rect reset_rect {panel_x, panel_y, 64, 26};
    framebuffer.fillRect(reset_rect, {48, 54, 68, 255});
    framebuffer.drawRect(reset_rect, {84, 100, 120, 255});
    
    const char* face = " :-) ";
    if (g_suite.mines.game_over) face = " :-( ";
    else if (g_suite.mines.won) face = " B-) ";
    font.drawText(framebuffer, reset_rect.x + 14, reset_rect.y + 7, face, {255, 220, 100, 255});
    
    int flags = 0;
    for (int idx = 0; idx < 64; ++idx) {
        if (g_suite.mines.grid[idx] & 4) ++flags;
    }
    char mines_text[24] = "Mines: ";
    int remaining = MinesState::mine_count - flags;
    int pos = 7;
    if (remaining < 0) { mines_text[pos++] = '-'; remaining = -remaining; }
    if (remaining >= 10) mines_text[pos++] = static_cast<char>('0' + remaining / 10);
    mines_text[pos++] = static_cast<char>('0' + remaining % 10);
    mines_text[pos] = '\0';
    font.drawText(framebuffer, panel_x, panel_y + 34, mines_text, {255, 210, 100, 255});
    uint32_t elapsed = 0;
    if (g_suite.mines.initialized) {
        uint32_t end = g_suite.mines.finished_tick != 0 ? g_suite.mines.finished_tick : timerTicks();
        elapsed = (end - g_suite.mines.started_tick) / 120;
    }
    char time_text[24] = "Time: ";
    pos = 6;
    uint32_t value = elapsed;
    char digits[12] {}; int count = 0;
    if (value == 0) digits[count++] = '0';
    while (value > 0) { digits[count++] = static_cast<char>('0' + value % 10); value /= 10; }
    while (count > 0) time_text[pos++] = digits[--count];
    time_text[pos++] = 's'; time_text[pos] = '\0';
    font.drawText(framebuffer, panel_x, panel_y + 50, time_text, {200, 220, 255, 255});
    font.drawText(framebuffer, panel_x, panel_y + 72, "Controls:", {200, 210, 220, 255});
    font.drawText(framebuffer, panel_x, panel_y + 90, "L-Click: Reveal", {170, 180, 190, 255});
    font.drawText(framebuffer, panel_x, panel_y + 108, "R-Click: Flag", {170, 180, 190, 255});
    
    if (g_suite.mines.game_over) {
        font.drawText(framebuffer, panel_x, panel_y + 132, "GAME OVER", {255, 100, 100, 255});
    } else if (g_suite.mines.won) {
        font.drawText(framebuffer, panel_x, panel_y + 132, "YOU WIN!", {100, 255, 120, 255});
    }
}




} // namespace sagami::kernel
