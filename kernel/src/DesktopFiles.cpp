#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/Pit.hpp"
#include "sagami/kernel/RamFs.hpp"
#include "sagami/kernel/Vfs.hpp"

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

struct Place {
    const char* label;
    const char* path;
    MaterialIcon icon;
};
constexpr Place kPlaces[] = {
    {"Home", "/home", MaterialIcon::Folder},
    {"Root", "/", MaterialIcon::Folder},
    {"System", "/proc", MaterialIcon::Monitor},
    {"Devices", "/dev", MaterialIcon::Settings},
    {"ISO Image", "/iso", MaterialIcon::Folder},
    {"FAT32 Disk", "/disk", MaterialIcon::Folder},
    {"Tmp (ramfs)", "/tmp", MaterialIcon::Folder},
};
constexpr int32_t kPlaceCount = static_cast<int32_t>(sizeof(kPlaces) / sizeof(kPlaces[0]));
constexpr uint32_t kMaxEntries = 32;

bool strEq(const char* a, const char* b) {
    uint32_t i = 0;
    while (a[i] != '\0' && a[i] == b[i]) ++i;
    return a[i] == b[i];
}

bool isTmpPath(const char* path) {
    return path[0] == '/' && path[1] == 't' && path[2] == 'm' && path[3] == 'p' &&
           (path[4] == '\0' || path[4] == '/');
}

void copyPath(char* out, int32_t capacity, const char* text) {
    int32_t i = 0;
    while (text[i] != '\0' && i < capacity - 1) {
        out[i] = text[i];
        ++i;
    }
    out[i] = '\0';
}

// Join dir + name into out; false when it does not fit.
bool joinPath(char* out, int32_t capacity, const char* dir, const char* name) {
    int32_t index = appendText(out, capacity, 0, dir);
    if (!(index == 1 && out[0] == '/')) {
        index = appendText(out, capacity, index, "/");
    }
    index = appendText(out, capacity, index, name);
    return index < capacity - 1;
}

struct Entry {
    char name[32] {};
    VfsNodeType type = VfsNodeType::Missing;
    uint32_t size = 0;
    bool size_known = false;
};

uint32_t collectEntries(const char* path, Entry* entries) {
    uint32_t count = 0;
    for (uint32_t i = 0; i < kMaxEntries; ++i) {
        VfsDirEntry raw;
        if (!vfsReadDir(path, i, raw)) break;
        Entry& entry = entries[count++];
        copyPath(entry.name, sizeof(entry.name), raw.name);
        entry.type = raw.type;
        entry.size = raw.size;
        entry.size_known = raw.type == VfsNodeType::File && raw.size > 0;
        if (raw.type == VfsNodeType::File && !entry.size_known) {
            char full[96];
            if (joinPath(full, sizeof(full), path, raw.name)) {
                VfsStat stat;
                if (vfsStat(full, stat) && stat.size > 0) {
                    entry.size = stat.size;
                    entry.size_known = true;
                }
            }
        }
    }
    return count;
}

const char* typeLabel(VfsNodeType type) {
    switch (type) {
    case VfsNodeType::Directory: return "Folder";
    case VfsNodeType::Device: return "Device";
    default: return "File";
    }
}

Rect actionRect(const FilesLayout& layout, int32_t index) {
    const int32_t widths[4] = {64, 84, 96, 72};
    int32_t x = layout.actions.x;
    for (int32_t i = 0; i < index; ++i) x += widths[i] + 6;
    return {x, layout.actions.y, widths[index], 26};
}

} // namespace

void Desktop::drawFiles(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const FilesLayout layout = filesLayout(window);
    const Rect body = bodyRect(layout.content);
    framebuffer.fillRect(layout.content, pal.bg);

    framebuffer.fillRect(layout.sidebar, pal.sidebar);
    framebuffer.fillRect({layout.sidebar.x + layout.sidebar.width - 1, layout.sidebar.y,
                          1, layout.sidebar.height}, pal.border);
    font.drawText(framebuffer, layout.sidebar.x + 10, layout.sidebar.y + 10, "Places", pal.muted);
    for (int32_t i = 0; i < kPlaceCount; ++i) {
        const Rect rect = filesPlaceRect(layout, i);
        if (rect.y + rect.height > body.y + body.height) break;
        const bool active = strEq(file_browser_path_, kPlaces[i].path);
        const bool hovered = pointIn(rect, cursor_x_, cursor_y_);
        if (active) framebuffer.fillRect(rect, pal.selected);
        else if (hovered) framebuffer.fillRect(rect, pal.hover);
        drawMaterialIcon(framebuffer, kPlaces[i].icon, rect.x + 6, rect.y + 5, 16,
                         active ? pal.accent : pal.muted);
        font.drawText(framebuffer, rect.x + 28, rect.y + 5, kPlaces[i].label,
                      active ? pal.text : pal.muted);
    }

    if (layout.main_w < 160) {
        drawStatusBar(framebuffer, layout.content, pal, file_browser_path_, "");
        return;
    }

    const bool at_root = strEq(file_browser_path_, "/");
    drawButton(framebuffer, layout.back, "<", pal, false,
               pointIn(layout.back, cursor_x_, cursor_y_), !at_root);
    drawButton(framebuffer, layout.up, "^", pal, false,
               pointIn(layout.up, cursor_x_, cursor_y_), !at_root);
    framebuffer.fillRect(layout.path_box, pal.field);
    framebuffer.drawRect(layout.path_box, pal.border);
    drawMaterialIcon(framebuffer, MaterialIcon::Folder, layout.path_box.x + 6,
                     layout.path_box.y + 5, 16, pal.muted);
    font.drawText(framebuffer, layout.path_box.x + 28, layout.path_box.y + 5,
                  file_browser_path_, pal.text);

    Entry entries[kMaxEntries];
    const uint32_t count = collectEntries(file_browser_path_, entries);
    if (g_suite.files.selected >= static_cast<int32_t>(count)) {
        g_suite.files.selected = count > 0 ? static_cast<int32_t>(count) - 1 : -1;
    }
    const bool has_selection = g_suite.files.selected >= 0;
    const bool writable = isTmpPath(file_browser_path_);
    const char* actions[4] = {"Open", "New File", "New Folder", "Delete"};
    const bool enabled[4] = {has_selection, writable, writable, writable && has_selection};
    for (int32_t i = 0; i < 4; ++i) {
        const Rect rect = actionRect(layout, i);
        if (rect.x + rect.width > layout.main_x + layout.main_w) break;
        drawButton(framebuffer, rect, actions[i], pal, false,
                   pointIn(rect, cursor_x_, cursor_y_), enabled[i]);
    }
    if (!writable && layout.main_w > 560) {
        font.drawText(framebuffer,
                      layout.main_x + layout.main_w - textWidth("read-only location"),
                      layout.actions.y + 5, "read-only location", pal.muted);
    }

    const int32_t size_x = layout.main_x + layout.main_w - 150;
    const int32_t type_x = layout.main_x + layout.main_w - 72;
    framebuffer.fillRect({layout.main_x, layout.header_y, layout.main_w, 22}, pal.header);
    framebuffer.drawRect({layout.main_x, layout.header_y, layout.main_w, 22}, pal.border);
    font.drawText(framebuffer, layout.main_x + 30, layout.header_y + 3, "Name", pal.muted);
    if (layout.main_w > 300) font.drawText(framebuffer, size_x, layout.header_y + 3, "Size", pal.muted);
    font.drawText(framebuffer, type_x, layout.header_y + 3, "Type", pal.muted);

    int32_t y = layout.rows_y;
    if (count == 0) {
        font.drawText(framebuffer, layout.main_x + 10, y + 5,
                      writable ? "(empty - use New File / New Folder)" : "(empty)", pal.muted);
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (y + kRowHeight > layout.rows_bottom) break;
        const Rect row {layout.main_x, y, layout.main_w, kRowHeight};
        const bool selected = static_cast<int32_t>(i) == g_suite.files.selected;
        const bool hovered = pointIn(row, cursor_x_, cursor_y_);
        framebuffer.fillRect(row, selected ? pal.selected : hovered ? pal.hover
                                       : (i % 2 == 0 ? pal.panel : pal.bg));
        framebuffer.fillRect({row.x, row.y + kRowHeight - 1, row.width, 1}, pal.border);
        if (selected) framebuffer.fillRect({row.x, row.y, 3, kRowHeight}, pal.accent);
        const bool folder = entries[i].type == VfsNodeType::Directory;
        drawMaterialIcon(framebuffer,
                         folder ? MaterialIcon::Folder
                                : entries[i].type == VfsNodeType::Device
                                      ? MaterialIcon::Settings : MaterialIcon::Info,
                         row.x + 8, row.y + 4, 16,
                         folder ? Rgba {224, 168, 60, 255} : pal.muted);
        font.drawText(framebuffer, row.x + 30, row.y + 4, entries[i].name, pal.text);
        if (layout.main_w > 300) {
            char size_text[24] = "--";
            if (entries[i].size_known) formatBytes(size_text, sizeof(size_text), entries[i].size);
            font.drawText(framebuffer, size_x, row.y + 4, size_text, pal.muted);
        }
        font.drawText(framebuffer, type_x, row.y + 4, typeLabel(entries[i].type), pal.muted);
        y += kRowHeight;
    }

    if (layout.details.height > 0) {
        framebuffer.fillRect(layout.details, pal.panel);
        framebuffer.drawRect(layout.details, pal.border);
        if (file_preview_name_[0] != '\0') {
            char title[80];
            int32_t index = appendText(title, sizeof(title), 0, "Preview: ");
            appendText(title, sizeof(title), index, file_preview_name_);
            font.drawText(framebuffer, layout.details.x + 10, layout.details.y + 6, title, pal.muted);
            int32_t line_y = layout.details.y + 26;
            const char* text = file_preview_;
            while (*text != '\0' && line_y + 17 <= layout.details.y + layout.details.height) {
                char line[72];
                int32_t length = 0;
                while (text[length] != '\0' && text[length] != '\n' && length < 70) {
                    line[length] = text[length];
                    ++length;
                }
                line[length] = '\0';
                font.drawText(framebuffer, layout.details.x + 10, line_y, line, pal.text);
                text += length + (text[length] == '\n' ? 1 : 0);
                line_y += 17;
            }
        } else if (has_selection) {
            const Entry& entry = entries[g_suite.files.selected];
            char full[96];
            joinPath(full, sizeof(full), file_browser_path_, entry.name);
            font.drawText(framebuffer, layout.details.x + 10, layout.details.y + 6, full, pal.text);
            char detail[96];
            int32_t index = appendText(detail, sizeof(detail), 0, typeLabel(entry.type));
            if (entry.size_known) {
                char size_text[24];
                formatBytes(size_text, sizeof(size_text), entry.size);
                index = appendText(detail, sizeof(detail), index, "  ");
                index = appendText(detail, sizeof(detail), index, size_text);
                index = appendText(detail, sizeof(detail), index, " (");
                index = appendNum(detail, sizeof(detail), index, entry.size);
                appendText(detail, sizeof(detail), index, " bytes)");
            }
            font.drawText(framebuffer, layout.details.x + 10, layout.details.y + 26, detail, pal.muted);
            font.drawText(framebuffer, layout.details.x + 10, layout.details.y + 46,
                          entry.type == VfsNodeType::Directory
                              ? "Double-click or Open to enter."
                              : "Double-click or Open to preview.", pal.muted);
        } else {
            font.drawText(framebuffer, layout.details.x + 10, layout.details.y + 6,
                          "Select an item.", pal.muted);
        }
    }

    char left[96];
    int32_t index = appendNum(left, sizeof(left), 0, count);
    index = appendText(left, sizeof(left), index, count == 1 ? " item" : " items");
    if (has_selection) {
        index = appendText(left, sizeof(left), index, "  |  ");
        appendText(left, sizeof(left), index, entries[g_suite.files.selected].name);
    }
    const char* status = file_status_ == 1 ? "created"
                         : file_status_ == 2 ? "deleted"
                         : file_status_ == 3 ? "operation failed"
                         : file_status_ == 4 ? "preview loaded" : "";
    drawStatusBar(framebuffer, layout.content, pal, left,
                  writable ? "ramfs: lost on reboot" : status);
    if (writable && status[0] != '\0') {
        // Keep the operation result visible next to the item count.
        font.drawText(framebuffer, layout.content.x + 8 + textWidth(left) + 18,
                      statusRect(layout.content).y + 3, status,
                      file_status_ == 3 ? pal.bad : pal.good);
    }
}

namespace {

bool openSelected(Desktop& desktop, char* path, char* preview_name,
                  char* preview, uint8_t& status) {
    (void)desktop;
    Entry entries[kMaxEntries];
    const uint32_t count = collectEntries(path, entries);
    const int32_t selected = g_suite.files.selected;
    if (selected < 0 || selected >= static_cast<int32_t>(count)) return false;
    char full[96];
    if (!joinPath(full, sizeof(full), path, entries[selected].name)) {
        status = 3;
        return true;
    }
    if (entries[selected].type == VfsNodeType::Directory) {
        copyPath(path, 64, full);
        g_suite.files.selected = -1;
        preview_name[0] = '\0';
        preview[0] = '\0';
        status = 0;
        return true;
    }
    if (entries[selected].type != VfsNodeType::File) {
        status = 3;
        return true;
    }
    File* file = vfsOpen(full, 0);
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        status = 3;
        return true;
    }
    const int32_t read = file->ops->read(*file, preview, 383);
    if (file->ops->close != nullptr) file->ops->close(*file);
    if (read < 0) {
        status = 3;
        return true;
    }
    preview[read] = '\0';
    for (int32_t i = 0; i < read; ++i) {
        const char c = preview[i];
        if (c != '\n' && c != '\t' && (c < 32 || c > 126)) preview[i] = '.';
        if (preview[i] == '\t') preview[i] = ' ';
    }
    copyPath(preview_name, 64, full);
    status = 4;
    return true;
}

} // namespace

bool Desktop::activateFilesControl(const WindowModel& window) {
    const FilesLayout layout = filesLayout(window);
    for (int32_t i = 0; i < kPlaceCount; ++i) {
        if (pointIn(filesPlaceRect(layout, i), cursor_x_, cursor_y_)) {
            copyPath(file_browser_path_, sizeof(file_browser_path_), kPlaces[i].path);
            g_suite.files.selected = -1;
            file_preview_name_[0] = '\0';
            file_status_ = 0;
            render_requested_ = true;
            return true;
        }
    }
    if (layout.main_w < 160) return false;

    if (pointIn(layout.back, cursor_x_, cursor_y_) ||
        pointIn(layout.up, cursor_x_, cursor_y_)) {
        if (!strEq(file_browser_path_, "/")) {
            int32_t length = 0;
            while (file_browser_path_[length] != '\0') ++length;
            while (length > 1 && file_browser_path_[length - 1] != '/') --length;
            file_browser_path_[length > 1 ? length - 1 : 1] = '\0';
            g_suite.files.selected = -1;
            file_preview_name_[0] = '\0';
            file_status_ = 0;
        }
        render_requested_ = true;
        return true;
    }

    Entry entries[kMaxEntries];
    const uint32_t count = collectEntries(file_browser_path_, entries);
    const bool writable = isTmpPath(file_browser_path_);
    for (int32_t i = 0; i < 4; ++i) {
        if (!pointIn(actionRect(layout, i), cursor_x_, cursor_y_)) continue;
        if (i == 0) {
            openSelected(*this, file_browser_path_, file_preview_name_,
                         file_preview_, file_status_);
        } else if ((i == 1 || i == 2) && writable) {
            // First free untitled name wins; failure is reported, not hidden.
            bool done = false;
            for (uint32_t attempt = 0; attempt < 20 && !done; ++attempt) {
                char name[32];
                int32_t index = appendText(name, sizeof(name), 0,
                                           i == 1 ? "untitled" : "folder");
                if (attempt > 0) {
                    index = appendText(name, sizeof(name), index, "-");
                    index = appendNum(name, sizeof(name), index, attempt);
                }
                if (i == 1) appendText(name, sizeof(name), index, ".txt");
                char full[96];
                joinPath(full, sizeof(full), file_browser_path_, name);
                VfsStat stat;
                if (vfsStat(full, stat)) continue;
                if (i == 2) {
                    done = ramfsMkdir(full) == 0;
                } else {
                    File* file = ramfsOpen(full, 1 | 0100 | 01000);
                    if (file != nullptr) {
                        if (file->ops->close != nullptr) file->ops->close(*file);
                        done = true;
                    }
                }
            }
            file_status_ = done ? 1 : 3;
        } else if (i == 3 && writable && g_suite.files.selected >= 0 &&
                   g_suite.files.selected < static_cast<int32_t>(count)) {
            char full[96];
            joinPath(full, sizeof(full), file_browser_path_,
                     entries[g_suite.files.selected].name);
            file_status_ = ramfsUnlink(full) == 0 ? 2 : 3;
            if (file_status_ == 2) g_suite.files.selected = -1;
        } else {
            file_status_ = 3;
        }
        render_requested_ = true;
        return true;
    }

    int32_t y = layout.rows_y;
    for (uint32_t i = 0; i < count; ++i) {
        if (y + kRowHeight > layout.rows_bottom) break;
        const Rect row {layout.main_x, y, layout.main_w, kRowHeight};
        if (pointIn(row, cursor_x_, cursor_y_)) {
            const uint32_t now = static_cast<uint32_t>(timerTicks());
            const bool double_click =
                g_suite.files.last_click_index == static_cast<int32_t>(i) &&
                now - g_suite.files.last_click_tick < 48; // 0.4 s at 120 Hz
            g_suite.files.selected = static_cast<int32_t>(i);
            g_suite.files.last_click_index = static_cast<int32_t>(i);
            g_suite.files.last_click_tick = now;
            if (double_click && !right_button_) {
                openSelected(*this, file_browser_path_, file_preview_name_,
                             file_preview_, file_status_);
                g_suite.files.last_click_index = -1;
            }
            render_requested_ = true;
            return true;
        }
        y += kRowHeight;
    }
    return false;
}

bool Desktop::openFilesSelection() {
    const bool done = openSelected(*this, file_browser_path_, file_preview_name_,
                                   file_preview_, file_status_);
    if (done) render_requested_ = true;
    return done;
}

bool Desktop::goFilesParent() {
    if (strEq(file_browser_path_, "/")) return false;
    int32_t length = 0;
    while (file_browser_path_[length] != '\0') ++length;
    while (length > 1 && file_browser_path_[length - 1] != '/') --length;
    file_browser_path_[length > 1 ? length - 1 : 1] = '\0';
    g_suite.files.selected = -1;
    file_preview_name_[0] = '\0';
    file_status_ = 0;
    render_requested_ = true;
    return true;
}

} // namespace sagami::kernel
