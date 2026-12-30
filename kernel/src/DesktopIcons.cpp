#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/RamFs.hpp"

// Desktop icon grid: dragging, snap-to-grid, overlap avoidance and
// position persistence. Icons are the 8 native apps followed by the
// 5 bundled Python apps, each occupying one grid cell.
namespace sagami::kernel {

using namespace desktop_internal;

namespace {

// Positions are saved on every drop and reloaded when the desktop
// is recreated. The only writable filesystem is the /tmp tmpfs, so
// positions survive a desktop restart but not a reboot; that limit
// is stated in the README instead of pretending otherwise.
constexpr const char* kIconPositionsPath = "/tmp/desktop-icons.txt";
constexpr int32_t kIconDragThreshold = 6;

int32_t absInt(int32_t value) {
    return value < 0 ? -value : value;
}

bool parseInt(const char*& cursor, const char* end, int32_t& value) {
    while (cursor < end && (*cursor == ' ' || *cursor == '\n' ||
                            *cursor == '\r' || *cursor == '\t')) {
        ++cursor;
    }
    bool negative = false;
    if (cursor < end && *cursor == '-') {
        negative = true;
        ++cursor;
    }
    if (cursor >= end || *cursor < '0' || *cursor > '9') {
        return false;
    }
    int32_t result = 0;
    while (cursor < end && *cursor >= '0' && *cursor <= '9') {
        result = result * 10 + (*cursor - '0');
        ++cursor;
    }
    value = negative ? -result : result;
    return true;
}

} // namespace

int32_t Desktop::iconGridCols() const {
    const int32_t usable = static_cast<int32_t>(screen_width_) -
                           kIconGridOriginX - kIconCellWidth;
    const int32_t cols = usable / kIconGridPitchX + 1;
    return cols < 1 ? 1 : cols;
}

int32_t Desktop::iconGridRows() const {
    const int32_t usable = static_cast<int32_t>(screen_height_) -
                           kTaskbarHeight - kIconGridOriginY -
                           kIconCellHeight;
    const int32_t rows = usable / kIconGridPitchY + 1;
    return rows < 1 ? 1 : rows;
}

Rect Desktop::iconRect(int32_t index) const {
    return iconCellRect(icon_col_[index], icon_row_[index]);
}

int32_t Desktop::iconAtCursor() const {
    // Later icons win if cells ever overlap transiently.
    for (int32_t i = icon_count - 1; i >= 0; --i) {
        if (containsPoint(iconRect(i), cursor_x_, cursor_y_)) {
            return i;
        }
    }
    return -1;
}

void Desktop::launchIcon(int32_t index) {
    if (index < 8) {
        focusWindowByKind(kAppEntries[index].kind);
    } else {
        launchPythonApp(index - 8);
    }
}

void Desktop::beginIconPress(int32_t index) {
    selected_icon_ = index;
    icon_press_index_ = index;
    icon_dragging_ = false;
    icon_press_cursor_x_ = cursor_x_;
    icon_press_cursor_y_ = cursor_y_;
    const Rect cell = iconRect(index);
    icon_drag_offset_x_ = cursor_x_ - cell.x;
    icon_drag_offset_y_ = cursor_y_ - cell.y;
    icon_drag_rect_ = cell;
    icon_drag_previous_rect_ = cell;
    requestRender(cell);
}

bool Desktop::updateIconDrag() {
    if (icon_press_index_ < 0) {
        return false;
    }
    if (!icon_dragging_) {
        if (absInt(cursor_x_ - icon_press_cursor_x_) <= kIconDragThreshold &&
            absInt(cursor_y_ - icon_press_cursor_y_) <= kIconDragThreshold) {
            return false;
        }
        icon_dragging_ = true;
    }
    icon_drag_previous_rect_ = icon_drag_rect_;
    icon_drag_rect_.x = clampInt(
        cursor_x_ - icon_drag_offset_x_, 0,
        maxInt(0, static_cast<int32_t>(screen_width_) - kIconCellWidth));
    icon_drag_rect_.y = clampInt(
        cursor_y_ - icon_drag_offset_y_, kTopbarMenuHeight,
        maxInt(kTopbarMenuHeight,
               static_cast<int32_t>(screen_height_) - kTaskbarHeight -
                   kIconCellHeight));
    // Repaint where the floating icon was, where it is, its home
    // cell and the snap target cell.
    Rect damage = unionRects(icon_drag_previous_rect_, icon_drag_rect_);
    damage = unionRects(damage, iconRect(icon_press_index_));
    const int32_t col = clampInt(
        (icon_drag_rect_.x + kIconCellWidth / 2 - kIconGridOriginX) /
            kIconGridPitchX,
        0, iconGridCols() - 1);
    const int32_t row = clampInt(
        (icon_drag_rect_.y + kIconCellHeight / 2 - kIconGridOriginY) /
            kIconGridPitchY,
        0, iconGridRows() - 1);
    damage = unionRects(damage, iconCellRect(col, row));
    requestRender(damage);
    return true;
}

void Desktop::finishIconPress() {
    const int32_t index = icon_press_index_;
    if (index < 0) {
        return;
    }
    icon_press_index_ = -1;
    if (!icon_dragging_) {
        // Press and release in place: a plain click, launch as before.
        launchIcon(index);
        requestRender(fullScreenDamageRect());
        return;
    }
    icon_dragging_ = false;
    const int32_t target_col = clampInt(
        (icon_drag_rect_.x + kIconCellWidth / 2 - kIconGridOriginX) /
            kIconGridPitchX,
        0, iconGridCols() - 1);
    const int32_t target_row = clampInt(
        (icon_drag_rect_.y + kIconCellHeight / 2 - kIconGridOriginY) /
            kIconGridPitchY,
        0, iconGridRows() - 1);
    // Snap to the target cell, or the nearest free cell when the
    // target is taken, so icons never stack on top of each other.
    int32_t best_col = icon_col_[index];
    int32_t best_row = icon_row_[index];
    int32_t best_distance = -1;
    for (int32_t row = 0; row < iconGridRows(); ++row) {
        for (int32_t col = 0; col < iconGridCols(); ++col) {
            bool occupied = false;
            for (int32_t i = 0; i < icon_count; ++i) {
                if (i != index && icon_col_[i] == col &&
                    icon_row_[i] == row) {
                    occupied = true;
                    break;
                }
            }
            if (occupied) {
                continue;
            }
            const int32_t distance = absInt(col - target_col) +
                                     absInt(row - target_row);
            if (best_distance < 0 || distance < best_distance) {
                best_distance = distance;
                best_col = col;
                best_row = row;
            }
        }
    }
    icon_col_[index] = best_col;
    icon_row_[index] = best_row;
    saveIconPositions();
    requestRender(fullScreenDamageRect());
}

void Desktop::clampIconPositions() {
    // After a resize (or loading), keep every icon inside the grid
    // and move any that collide to the nearest free cell.
    for (int32_t i = 0; i < icon_count; ++i) {
        icon_col_[i] = clampInt(icon_col_[i], 0, iconGridCols() - 1);
        icon_row_[i] = clampInt(icon_row_[i], 0, iconGridRows() - 1);
        bool collides = true;
        while (collides) {
            collides = false;
            for (int32_t j = 0; j < i; ++j) {
                if (icon_col_[j] == icon_col_[i] &&
                    icon_row_[j] == icon_row_[i]) {
                    collides = true;
                    break;
                }
            }
            if (!collides) {
                break;
            }
            // Step right, wrapping to the next row, until free.
            if (++icon_col_[i] >= iconGridCols()) {
                icon_col_[i] = 0;
                if (++icon_row_[i] >= iconGridRows()) {
                    icon_row_[i] = 0;
                }
            }
        }
    }
}

void Desktop::saveIconPositions() const {
    char text[256];
    int32_t index = appendText(text, sizeof(text), 0, "SGI1\n");
    for (int32_t i = 0; i < icon_count; ++i) {
        index = appendNum(text, sizeof(text), index,
                          static_cast<uint32_t>(icon_col_[i]));
        index = appendText(text, sizeof(text), index, " ");
        index = appendNum(text, sizeof(text), index,
                          static_cast<uint32_t>(icon_row_[i]));
        index = appendText(text, sizeof(text), index, "\n");
    }
    File* file = ramfsOpen(kIconPositionsPath, 1 | 0100 | 01000);
    if (file == nullptr || file->ops == nullptr ||
        file->ops->write == nullptr) {
        return;
    }
    file->ops->write(*file, text, static_cast<uint32_t>(index));
    if (file->ops->close != nullptr) {
        file->ops->close(*file);
    }
}

void Desktop::loadIconPositions() {
    File* file = ramfsOpen(kIconPositionsPath, 0);
    if (file == nullptr || file->ops == nullptr ||
        file->ops->read == nullptr) {
        return;
    }
    char text[256] {};
    const int32_t read = file->ops->read(*file, text, sizeof(text) - 1);
    if (file->ops->close != nullptr) {
        file->ops->close(*file);
    }
    if (read <= 5 || text[0] != 'S' || text[1] != 'G' || text[2] != 'I' ||
        text[3] != '1') {
        return;
    }
    const char* cursor = text + 4;
    const char* end = text + read;
    for (int32_t i = 0; i < icon_count; ++i) {
        int32_t col = 0;
        int32_t row = 0;
        if (!parseInt(cursor, end, col) || !parseInt(cursor, end, row)) {
            return;
        }
        icon_col_[i] = col;
        icon_row_[i] = row;
    }
}

void Desktop::drawDesktopIcon(Framebuffer& framebuffer, int32_t index,
                              Rect cell, bool highlighted) {
    BitmapFont font;
    const bool light = theme_ == AppTheme::Light;
    const Rgba text_color =
        light ? Rgba {30, 38, 52, 255} : Rgba {245, 245, 245, 255};
    const char* label = index < 8 ? kAppEntries[index].label
                                  : kPythonAppEntries[index - 8].label;
    const Rgba tile = index < 8 ? kAppEntries[index].tile
                                : kPythonAppEntries[index - 8].tile;
    const MaterialIcon icon =
        index < 8 ? iconForWindowKind(kAppEntries[index].kind)
                  : kPythonAppEntries[index - 8].icon;
    if (highlighted) {
        framebuffer.blendRect(cell, {255, 255, 255, 255}, 36);
        framebuffer.drawRect(cell, {200, 215, 235, 255});
    }
    constexpr int32_t kTileSize = 40;
    const int32_t tile_x = cell.x + (cell.width - kTileSize) / 2;
    const int32_t tile_y = cell.y + 4;
    framebuffer.drawRoundedRect({tile_x, tile_y, kTileSize, kTileSize}, 9,
                                tile);
    constexpr int32_t kGlyphSize = 28;
    drawMaterialIcon(framebuffer, icon,
                     tile_x + (kTileSize - kGlyphSize) / 2,
                     tile_y + (kTileSize - kGlyphSize) / 2, kGlyphSize,
                     {255, 255, 255, 255});
    const int32_t label_x = cell.x + (cell.width - stringWidth(label)) / 2;
    if (!light) {
        font.drawText(framebuffer, label_x + 1, cell.y + 53, label,
                      {0, 0, 0, 255});
    }
    font.drawText(framebuffer, label_x, cell.y + 52, label, text_color);
}

void Desktop::drawDraggedIcon(Framebuffer& framebuffer) {
    if (!icon_dragging_ || icon_press_index_ < 0) {
        return;
    }
    // Snap target outline under the floating icon.
    const int32_t col = clampInt(
        (icon_drag_rect_.x + kIconCellWidth / 2 - kIconGridOriginX) /
            kIconGridPitchX,
        0, iconGridCols() - 1);
    const int32_t row = clampInt(
        (icon_drag_rect_.y + kIconCellHeight / 2 - kIconGridOriginY) /
            kIconGridPitchY,
        0, iconGridRows() - 1);
    framebuffer.blendRect(iconCellRect(col, row), {255, 255, 255, 255}, 48);
    framebuffer.drawRect(iconCellRect(col, row), {220, 232, 248, 255});
    drawDesktopIcon(framebuffer, icon_press_index_, icon_drag_rect_, true);
}

} // namespace sagami::kernel
