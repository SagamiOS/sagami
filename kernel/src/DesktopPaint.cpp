#include "sagami/kernel/DesktopInternal.hpp"
#include "sagami/kernel/File.hpp"
#include "sagami/kernel/Font.hpp"
#include "sagami/kernel/RamFs.hpp"

namespace sagami::kernel {
using namespace desktop_internal;
namespace {

// Palette index 0 is paper (white); eraser paints it.
constexpr Rgba kPalette[PaintState::palette_count] = {
    {255, 255, 255, 255}, {24, 24, 28, 255},   {220, 48, 48, 255},
    {240, 130, 32, 255},  {245, 205, 48, 255}, {64, 180, 84, 255},
    {32, 170, 190, 255},  {40, 110, 220, 255},  {120, 72, 200, 255},
    {225, 90, 170, 255},  {140, 96, 64, 255},  {140, 148, 160, 255},
};
const char* kColorNames[PaintState::palette_count] = {
    "Paper", "Black", "Red", "Orange", "Yellow", "Green",
    "Cyan", "Blue", "Purple", "Pink", "Brown", "Gray",
};
const char* kTools[4] = {"Pen", "Eraser", "Fill", "Line"};

Rect toolRect(const PaintLayout& layout, int32_t index) {
    return {layout.toolbar.x + 8 + index * 76, layout.toolbar.y + 3, 70, 24};
}
Rect brushRect(const PaintLayout& layout, int32_t index) {
    return {layout.toolbar.x + 356 + index * 34, layout.toolbar.y + 3, 30, 24};
}
Rect swatchRect(const PaintLayout& layout, int32_t index) {
    const int32_t col = index % 4;
    const int32_t row = index / 4;
    return {layout.side.x + col * 30, layout.side.y + 22 + row * 30, 26, 26};
}
Rect sideButtonRect(const PaintLayout& layout, int32_t index) {
    return {layout.side.x, layout.side.y + 142 + index * 32, layout.side.width - 4, 26};
}

void pushUndo() {
    for (int32_t i = 0; i < PaintState::width * PaintState::height; ++i) {
        g_suite.paint.undo_canvas[i] = g_suite.paint.canvas[i];
    }
    g_suite.paint.undo_valid = true;
}

uint8_t activeColor() {
    return g_suite.paint.tool == 1 ? 0 : g_suite.paint.selected_color;
}

void stamp(int32_t cx, int32_t cy) {
    const int32_t brush = g_suite.paint.brush;
    const int32_t offset = brush / 2;
    for (int32_t y = cy - offset; y < cy - offset + brush; ++y) {
        for (int32_t x = cx - offset; x < cx - offset + brush; ++x) {
            if (x < 0 || x >= PaintState::width || y < 0 || y >= PaintState::height) continue;
            g_suite.paint.canvas[y * PaintState::width + x] = activeColor();
        }
    }
    g_suite.paint.dirty = true;
}

// Bresenham between cells so fast drags leave no gaps.
void strokeLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0;
    const int32_t sx = x0 < x1 ? 1 : -1;
    const int32_t sy = y0 < y1 ? 1 : -1;
    int32_t error = dx + dy;
    for (;;) {
        stamp(x0, y0);
        if (x0 == x1 && y0 == y1) break;
        const int32_t twice = error * 2;
        if (twice >= dy) { error += dy; x0 += sx; }
        if (twice <= dx) { error += dx; y0 += sy; }
    }
}

void floodFill(int32_t sx, int32_t sy) {
    const uint8_t target = g_suite.paint.canvas[sy * PaintState::width + sx];
    const uint8_t replacement = activeColor();
    if (target == replacement) return;
    // Iterative scan with an explicit stack bounded by the canvas.
    static int16_t stack_x[PaintState::width * PaintState::height];
    static int16_t stack_y[PaintState::width * PaintState::height];
    int32_t depth = 0;
    stack_x[depth] = static_cast<int16_t>(sx);
    stack_y[depth] = static_cast<int16_t>(sy);
    ++depth;
    while (depth > 0) {
        --depth;
        const int32_t x = stack_x[depth];
        const int32_t y = stack_y[depth];
        if (x < 0 || x >= PaintState::width || y < 0 || y >= PaintState::height) continue;
        uint8_t& cell = g_suite.paint.canvas[y * PaintState::width + x];
        if (cell != target) continue;
        cell = replacement;
        if (depth + 4 < PaintState::width * PaintState::height) {
            stack_x[depth] = static_cast<int16_t>(x + 1); stack_y[depth++] = static_cast<int16_t>(y);
            stack_x[depth] = static_cast<int16_t>(x - 1); stack_y[depth++] = static_cast<int16_t>(y);
            stack_x[depth] = static_cast<int16_t>(x); stack_y[depth++] = static_cast<int16_t>(y + 1);
            stack_x[depth] = static_cast<int16_t>(x); stack_y[depth++] = static_cast<int16_t>(y - 1);
        }
    }
    g_suite.paint.dirty = true;
}

bool canvasCell(const PaintLayout& layout, int32_t cursor_x, int32_t cursor_y,
                int32_t& cell_x, int32_t& cell_y) {
    if (!pointIn(layout.canvas, cursor_x, cursor_y)) return false;
    cell_x = (cursor_x - layout.canvas.x) / layout.cell;
    cell_y = (cursor_y - layout.canvas.y) / layout.cell;
    return cell_x < PaintState::width && cell_y < PaintState::height;
}

// Saved format: "SGP1\n<w> <h>\n" then two palette indices per byte.
// A raw PPM of a 96x64 canvas would exceed the ramfs per-file limit
// (4 KiB); the packed form is about 3 KiB and round-trips exactly.
bool savePaint() {
    char header[24];
    int32_t index = appendText(header, sizeof(header), 0, "SGP1\n");
    index = appendNum(header, sizeof(header), index, PaintState::width);
    index = appendText(header, sizeof(header), index, " ");
    index = appendNum(header, sizeof(header), index, PaintState::height);
    index = appendText(header, sizeof(header), index, "\n");
    File* file = ramfsOpen("/tmp/paint.sgp", 1 | 0100 | 01000);
    if (file == nullptr || file->ops == nullptr) return false;
    uint32_t written = 0;
    const int32_t header_written = file->ops->write(*file, header, index);
    if (header_written > 0) written += static_cast<uint32_t>(header_written);
    char row[PaintState::width / 2];
    for (int32_t y = 0; y < PaintState::height; ++y) {
        for (int32_t x = 0; x < PaintState::width; x += 2) {
            uint8_t high = g_suite.paint.canvas[y * PaintState::width + x];
            uint8_t low = g_suite.paint.canvas[y * PaintState::width + x + 1];
            if (high >= PaintState::palette_count) high = 0;
            if (low >= PaintState::palette_count) low = 0;
            row[x / 2] = static_cast<char>((high << 4) | low);
        }
        const int32_t n = file->ops->write(*file, row, sizeof(row));
        if (n <= 0) break;
        written += static_cast<uint32_t>(n);
    }
    if (file->ops->close != nullptr) file->ops->close(*file);
    g_suite.paint.saved_bytes = written;
    return written == static_cast<uint32_t>(index) +
                          PaintState::width * PaintState::height / 2u;
}

bool loadPaint() {
    File* file = ramfsOpen("/tmp/paint.sgp", 0);
    if (file == nullptr || file->ops == nullptr || file->ops->read == nullptr) {
        return false;
    }
    char expected[24];
    int32_t index = appendText(expected, sizeof(expected), 0, "SGP1\n");
    index = appendNum(expected, sizeof(expected), index, PaintState::width);
    index = appendText(expected, sizeof(expected), index, " ");
    index = appendNum(expected, sizeof(expected), index, PaintState::height);
    index = appendText(expected, sizeof(expected), index, "\n");
    char header[24] {};
    const int32_t header_read = file->ops->read(*file, header, index);
    bool matches = header_read == index;
    for (int32_t i = 0; matches && i < index; ++i) {
        if (header[i] != expected[i]) matches = false;
    }
    if (!matches) {
        if (file->ops->close != nullptr) file->ops->close(*file);
        return false;
    }
    pushUndo();
    bool ok = true;
    char row[PaintState::width / 2];
    for (int32_t y = 0; y < PaintState::height && ok; ++y) {
        int32_t got = 0;
        while (got < static_cast<int32_t>(sizeof(row))) {
            const int32_t n = file->ops->read(*file, row + got,
                                              static_cast<int32_t>(sizeof(row)) - got);
            if (n <= 0) { ok = false; break; }
            got += n;
        }
        if (!ok) break;
        for (int32_t x = 0; x < PaintState::width; x += 2) {
            const uint8_t packed = static_cast<uint8_t>(row[x / 2]);
            uint8_t high = packed >> 4;
            uint8_t low = packed & 0x0F;
            if (high >= PaintState::palette_count) high = 0;
            if (low >= PaintState::palette_count) low = 0;
            g_suite.paint.canvas[y * PaintState::width + x] = high;
            g_suite.paint.canvas[y * PaintState::width + x + 1] = low;
        }
    }
    if (file->ops->close != nullptr) file->ops->close(*file);
    if (ok) g_suite.paint.dirty = false;
    return ok;
}

} // namespace

void Desktop::drawPaint(Framebuffer& framebuffer, const WindowModel& window) {
    BitmapFont font;
    const AppPalette pal = paletteFor(static_cast<uint8_t>(theme_));
    const PaintLayout layout = paintLayout(window, PaintState::width, PaintState::height);
    framebuffer.fillRect(layout.content, pal.bg);

    framebuffer.fillRect(layout.toolbar, pal.sidebar);
    framebuffer.fillRect({layout.toolbar.x, layout.toolbar.y + layout.toolbar.height - 1,
                          layout.toolbar.width, 1}, pal.border);
    for (int32_t i = 0; i < 4; ++i) {
        const Rect rect = toolRect(layout, i);
        drawButton(framebuffer, rect, kTools[i], pal, g_suite.paint.tool == i,
                   pointIn(rect, cursor_x_, cursor_y_));
    }
    font.drawText(framebuffer, layout.toolbar.x + 314, layout.toolbar.y + 7,
                  "Size", pal.muted);
    for (int32_t i = 0; i < 3; ++i) {
        const Rect rect = brushRect(layout, i);
        char label[4];
        appendNum(label, sizeof(label), 0, static_cast<uint32_t>(i + 1));
        drawButton(framebuffer, rect, label, pal, g_suite.paint.brush == i + 1,
                   pointIn(rect, cursor_x_, cursor_y_));
    }

    framebuffer.drawRect({layout.canvas.x - 1, layout.canvas.y - 1,
                          layout.canvas.width + 2, layout.canvas.height + 2}, pal.border);
    for (int32_t y = 0; y < PaintState::height; ++y) {
        for (int32_t x = 0; x < PaintState::width; ++x) {
            uint8_t color = g_suite.paint.canvas[y * PaintState::width + x];
            if (color >= PaintState::palette_count) color = 0;
            framebuffer.fillRect({layout.canvas.x + x * layout.cell,
                                  layout.canvas.y + y * layout.cell,
                                  layout.cell, layout.cell}, kPalette[color]);
        }
    }
    int32_t hover_x = -1, hover_y = -1;
    if (canvasCell(layout, cursor_x_, cursor_y_, hover_x, hover_y)) {
        g_suite.paint.hover_x = hover_x;
        g_suite.paint.hover_y = hover_y;
        framebuffer.drawRect({layout.canvas.x + hover_x * layout.cell - 1,
                              layout.canvas.y + hover_y * layout.cell - 1,
                              layout.cell + 2, layout.cell + 2}, pal.accent);
    } else {
        g_suite.paint.hover_x = -1;
        g_suite.paint.hover_y = -1;
    }
    if (g_suite.paint.tool == 3 && g_suite.paint.drawing &&
        g_suite.paint.anchor_x >= 0 && hover_x >= 0) {
        framebuffer.drawRect({layout.canvas.x + g_suite.paint.anchor_x * layout.cell - 1,
                              layout.canvas.y + g_suite.paint.anchor_y * layout.cell - 1,
                              layout.cell + 2, layout.cell + 2}, pal.warn);
    }

    font.drawText(framebuffer, layout.side.x, layout.side.y + 2, "Colour", pal.muted);
    for (int32_t i = 0; i < PaintState::palette_count; ++i) {
        const Rect rect = swatchRect(layout, i);
        framebuffer.fillRect(rect, kPalette[i]);
        const bool selected = g_suite.paint.selected_color == i && g_suite.paint.tool != 1;
        framebuffer.drawRect(rect, selected ? pal.accent : pal.border);
        if (selected) {
            framebuffer.drawRect({rect.x - 2, rect.y - 2, rect.width + 4, rect.height + 4},
                                 pal.accent);
        } else if (pointIn(rect, cursor_x_, cursor_y_)) {
            framebuffer.drawRect({rect.x - 1, rect.y - 1, rect.width + 2, rect.height + 2},
                                 pal.text);
        }
    }
    font.drawText(framebuffer, layout.side.x, layout.side.y + 116,
                  g_suite.paint.tool == 1 ? "Eraser" : kColorNames[g_suite.paint.selected_color],
                  pal.text);
    const char* buttons[4] = {"Undo", "Clear", "Save", "Load"};
    const bool enabled[4] = {g_suite.paint.undo_valid, true, true, true};
    for (int32_t i = 0; i < 4; ++i) {
        const Rect rect = sideButtonRect(layout, i);
        drawButton(framebuffer, rect, buttons[i], pal, false,
                   pointIn(rect, cursor_x_, cursor_y_), enabled[i]);
    }
    font.drawText(framebuffer, layout.side.x, layout.side.y + 274, "/tmp/paint.sgp", pal.muted);

    char left[96];
    int32_t index = appendText(left, sizeof(left), 0, kTools[g_suite.paint.tool]);
    index = appendText(left, sizeof(left), index, "  ");
    index = appendNum(left, sizeof(left), index, PaintState::width);
    index = appendText(left, sizeof(left), index, "x");
    index = appendNum(left, sizeof(left), index, PaintState::height);
    if (g_suite.paint.hover_x >= 0) {
        index = appendText(left, sizeof(left), index, "  (");
        index = appendNum(left, sizeof(left), index,
                          static_cast<uint32_t>(g_suite.paint.hover_x));
        index = appendText(left, sizeof(left), index, ", ");
        index = appendNum(left, sizeof(left), index,
                          static_cast<uint32_t>(g_suite.paint.hover_y));
        appendText(left, sizeof(left), index, ")");
    }
    char right[64] = "";
    if (g_suite.paint.status == 1) {
        index = appendText(right, sizeof(right), 0, "saved ");
        index = appendNum(right, sizeof(right), index, g_suite.paint.saved_bytes);
        appendText(right, sizeof(right), index, " bytes");
    } else if (g_suite.paint.status == 2) {
        appendText(right, sizeof(right), 0, "failed - see /tmp");
    } else if (g_suite.paint.status == 3) {
        appendText(right, sizeof(right), 0, "cleared");
    } else if (g_suite.paint.status == 4) {
        appendText(right, sizeof(right), 0, "loaded /tmp/paint.sgp");
    } else {
        appendText(right, sizeof(right), 0, g_suite.paint.dirty ? "unsaved changes" : "ready");
    }
    drawStatusBar(framebuffer, layout.content, pal, left, right);
}

bool Desktop::activatePaintControl(const WindowModel& window) {
    const PaintLayout layout = paintLayout(window, PaintState::width, PaintState::height);
    for (int32_t i = 0; i < 4; ++i) {
        if (pointIn(toolRect(layout, i), cursor_x_, cursor_y_)) {
            g_suite.paint.tool = static_cast<uint8_t>(i);
            g_suite.paint.drawing = false;
            render_requested_ = true;
            return true;
        }
        if (i < 3 && pointIn(brushRect(layout, i), cursor_x_, cursor_y_)) {
            g_suite.paint.brush = static_cast<uint8_t>(i + 1);
            render_requested_ = true;
            return true;
        }
    }
    for (int32_t i = 0; i < PaintState::palette_count; ++i) {
        if (pointIn(swatchRect(layout, i), cursor_x_, cursor_y_)) {
            g_suite.paint.selected_color = static_cast<uint8_t>(i);
            if (g_suite.paint.tool == 1) g_suite.paint.tool = 0;
            render_requested_ = true;
            return true;
        }
    }
    for (int32_t i = 0; i < 4; ++i) {
        if (!pointIn(sideButtonRect(layout, i), cursor_x_, cursor_y_)) continue;
        if (i == 0 && g_suite.paint.undo_valid) {
            for (int32_t cell = 0; cell < PaintState::width * PaintState::height; ++cell) {
                const uint8_t current = g_suite.paint.canvas[cell];
                g_suite.paint.canvas[cell] = g_suite.paint.undo_canvas[cell];
                g_suite.paint.undo_canvas[cell] = current;
            }
            g_suite.paint.dirty = true;
            g_suite.paint.status = 0;
        } else if (i == 1) {
            pushUndo();
            for (int32_t cell = 0; cell < PaintState::width * PaintState::height; ++cell) {
                g_suite.paint.canvas[cell] = 0;
            }
            g_suite.paint.dirty = true;
            g_suite.paint.status = 3;
        } else if (i == 2) {
            const bool saved = savePaint();
            g_suite.paint.status = saved ? 1 : 2;
            if (saved) g_suite.paint.dirty = false;
        } else if (i == 3) {
            g_suite.paint.status = loadPaint() ? 4 : 2;
        }
        render_requested_ = true;
        return true;
    }

    int32_t cell_x = 0, cell_y = 0;
    if (!canvasCell(layout, cursor_x_, cursor_y_, cell_x, cell_y)) return false;
    pushUndo();
    if (right_button_) {
        // Right button erases regardless of the selected tool.
        const uint8_t saved_tool = g_suite.paint.tool;
        g_suite.paint.tool = 1;
        stamp(cell_x, cell_y);
        g_suite.paint.tool = saved_tool;
        g_suite.paint.drawing = true;
        g_suite.paint.anchor_x = cell_x;
        g_suite.paint.anchor_y = cell_y;
    } else if (g_suite.paint.tool == 2) {
        floodFill(cell_x, cell_y);
        g_suite.paint.drawing = false;
    } else if (g_suite.paint.tool == 3) {
        if (!g_suite.paint.drawing) {
            g_suite.paint.drawing = true;
            g_suite.paint.anchor_x = cell_x;
            g_suite.paint.anchor_y = cell_y;
            stamp(cell_x, cell_y);
        } else {
            strokeLine(g_suite.paint.anchor_x, g_suite.paint.anchor_y, cell_x, cell_y);
            g_suite.paint.drawing = false;
            g_suite.paint.anchor_x = -1;
            g_suite.paint.anchor_y = -1;
        }
    } else {
        stamp(cell_x, cell_y);
        g_suite.paint.drawing = true;
        g_suite.paint.anchor_x = cell_x;
        g_suite.paint.anchor_y = cell_y;
    }
    g_suite.paint.status = 0;
    render_requested_ = true;
    return true;
}

bool Desktop::updatePaintDrag(const WindowModel& window) {
    if (!g_suite.paint.drawing || g_suite.paint.tool == 2 || g_suite.paint.tool == 3) {
        return false;
    }
    const PaintLayout layout = paintLayout(window, PaintState::width, PaintState::height);
    int32_t cell_x = 0, cell_y = 0;
    if (!canvasCell(layout, cursor_x_, cursor_y_, cell_x, cell_y)) return false;
    if (cell_x == g_suite.paint.anchor_x && cell_y == g_suite.paint.anchor_y) return false;
    if (right_button_ && g_suite.paint.tool != 1) {
        const uint8_t saved_tool = g_suite.paint.tool;
        g_suite.paint.tool = 1;
        strokeLine(g_suite.paint.anchor_x, g_suite.paint.anchor_y, cell_x, cell_y);
        g_suite.paint.tool = saved_tool;
    } else {
        strokeLine(g_suite.paint.anchor_x, g_suite.paint.anchor_y, cell_x, cell_y);
    }
    g_suite.paint.anchor_x = cell_x;
    g_suite.paint.anchor_y = cell_y;
    render_requested_ = true;
    return true;
}

} // namespace sagami::kernel
