// tkinter rendering: widgets into the platform frame buffer.
#pragma once

// ---- rendering ----
// Optional clip rectangle (canvas/text interiors); w <= 0 disables it.
static int py_tk_clip_x;
static int py_tk_clip_y;
static int py_tk_clip_w;
static int py_tk_clip_h;

static void py_tk_fill(int x, int y, int w, int h, unsigned int color) {
    if (py_tk_pixels == PY_NONE) return;
    for (int py = y; py < y + h; ++py) {
        if (py < 0 || py >= py_tk_frame_h) continue;
        if (py_tk_clip_w > 0 &&
            (py < py_tk_clip_y || py >= py_tk_clip_y + py_tk_clip_h)) {
            continue;
        }
        for (int px = x; px < x + w; ++px) {
            if (px < 0 || px >= py_tk_frame_w) continue;
            if (py_tk_clip_w > 0 &&
                (px < py_tk_clip_x || px >= py_tk_clip_x + py_tk_clip_w)) {
                continue;
            }
            py_tk_pixels[py * py_tk_frame_w + px] = color;
        }
    }
}

static void py_tk_border(int x, int y, int w, int h, unsigned int color) {
    py_tk_fill(x, y, w, 1, color);
    py_tk_fill(x, y + h - 1, w, 1, color);
    py_tk_fill(x, y, 1, h, color);
    py_tk_fill(x + w - 1, y, 1, h, color);
}

static void py_tk_line(int x0, int y0, int x1, int y1, unsigned int color,
                       int width) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int sx = x0 < x1 ? 1 : -1;
    int dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        py_tk_fill(x0, y0, width, width, color);
        if (x0 == x1 && y0 == y1) break;
        int e2 = err * 2;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void py_tk_oval(int x, int y, int w, int h, unsigned int fill,
                       unsigned int outline, int has_fill) {
    if (w <= 0 || h <= 0) return;
    double rx = w / 2.0;
    double ry = h / 2.0;
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            double nx = (px + 0.5 - rx) / rx;
            double ny = (py + 0.5 - ry) / ry;
            double d = nx * nx + ny * ny;
            if (d <= 1.0) {
                if (has_fill) py_tk_fill(x + px, y + py, 1, 1, fill);
                if (d > 0.82) py_tk_fill(x + px, y + py, 1, 1, outline);
            }
        }
    }
}

static void py_tk_blend_pixel(int x, int y, unsigned int color, int alpha) {
    if (py_tk_pixels == PY_NONE || alpha <= 0) return;
    if (x < 0 || x >= py_tk_frame_w || y < 0 || y >= py_tk_frame_h) return;
    if (py_tk_clip_w > 0 &&
        (x < py_tk_clip_x || x >= py_tk_clip_x + py_tk_clip_w ||
         y < py_tk_clip_y || y >= py_tk_clip_y + py_tk_clip_h)) {
        return;
    }
    unsigned int dst = py_tk_pixels[y * py_tk_frame_w + x];
    int inv = 255 - alpha;
    int r = ((int)((color >> 16) & 0xFF) * alpha +
             (int)((dst >> 16) & 0xFF) * inv) / 255;
    int g = ((int)((color >> 8) & 0xFF) * alpha +
             (int)((dst >> 8) & 0xFF) * inv) / 255;
    int b = ((int)(color & 0xFF) * alpha + (int)(dst & 0xFF) * inv) / 255;
    py_tk_pixels[y * py_tk_frame_w + x] =
        0xFF000000u | ((unsigned int)r << 16) | ((unsigned int)g << 8) |
        (unsigned int)b;
}

static void py_tk_draw_text(int x, int y, const char* text, int length,
                            unsigned int color) {
    if (py_tk_pixels == PY_NONE) return;
    int cursor_x = x;
    int cursor_y = y;
    for (int i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)text[i];
        if (c == '\n') {
            cursor_x = x;
            cursor_y += SAGAMI_FONT_HEIGHT;
            continue;
        }
        for (int row = 0; row < SAGAMI_FONT_HEIGHT; ++row) {
            for (int col = 0; col < SAGAMI_FONT_WIDTH; ++col) {
                int alpha = sagami_font_pixel(c, row, col);
                if (alpha > 0) {
                    py_tk_blend_pixel(cursor_x + col, cursor_y + row, color,
                                      alpha);
                }
            }
        }
        cursor_x += sagami_font_char_advance(c);
    }
}

// Draw an image with its top-left at x/y, honouring transparency and
// the current clip rectangle.
static void py_tk_draw_image(struct PyObj* image, int x, int y) {
    if (image == PY_NONE) return;
    int w = py_tk_image_w(image);
    int h = py_tk_image_h(image);
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            unsigned int pixel = py_tk_image_pixel(image, px, py);
            if ((pixel >> 24) == 0) continue;
            py_tk_fill(x + px, y + py, 1, 1, pixel);
        }
    }
}

static void py_tk_draw_widget(struct PyObj* obj);

static void py_tk_draw_children(struct PyObj* obj) {
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (py_tk_is_layout_child(child) &&
            (child->gui_state & PY_TK_MAPPED) &&
            !(child->gui_state & PY_TK_DESTROYED) &&
            !(child->gui_state & PY_TK_WITHDRAWN)) {
            py_tk_draw_widget(child);
        }
    }
}

// Menubar strip at the top of a window's client area.
static void py_tk_draw_menubar(struct PyObj* window) {
    struct PyObj* menu = py_tk_menubar_of(window);
    if (menu == PY_NONE) return;
    int y = window->gui_y + py_tk_titlebar_h(window);
    py_tk_fill(window->gui_x, y, window->gui_w, PY_TK_MENUBAR_H,
               PY_TK_PANEL);
    py_tk_fill(window->gui_x, y + PY_TK_MENUBAR_H - 1, window->gui_w, 1,
               PY_TK_BORDER);
    int x = window->gui_x + 4;
    for (int i = 0; i < py_tk_menu_count(menu); ++i) {
        PyValue item = py_tk_menu_item(menu, i);
        int entry_w = py_tk_menubar_entry_w(item);
        int open = py_tk_open_menu_count > 0 &&
                   py_tk_open_menus[0].window == window &&
                   py_tk_menu_bar_index == i;
        int hover = py_tk_pointer_y >= y &&
                    py_tk_pointer_y < y + PY_TK_MENUBAR_H &&
                    py_tk_pointer_x >= x && py_tk_pointer_x < x + entry_w;
        if (open || hover) {
            py_tk_fill(x, y + 2, entry_w, PY_TK_MENUBAR_H - 4,
                       open ? PY_TK_ACCENT : PY_TK_BUTTON_HOVER);
        }
        if (!py_streq(py_tk_menu_item_type(item), "separator")) {
            int label_len = 0;
            const char* label = py_tk_menu_item_label(item, &label_len);
            unsigned int color =
                item.o->count > 4 && item.o->items[4].type == PY_T_STR &&
                        py_streq(item.o->items[4].o->text, "disabled")
                    ? PY_TK_DISABLED
                    : (open ? 0xFFFFFFFFu : PY_TK_FG);
            py_tk_draw_text(x + 10, y + 4, label, label_len, color);
        }
        x += entry_w;
    }
}

// One open dropdown menu panel.
static void py_tk_draw_dropdown(struct PyTkOpenMenu* open) {
    struct PyObj* menu = open->menu;
    py_tk_fill(open->x + 3, open->y + 3, open->w, open->h, 0xFF14161Au);
    py_tk_fill(open->x, open->y, open->w, open->h, PY_TK_PANEL);
    py_tk_border(open->x, open->y, open->w, open->h, PY_TK_BORDER);
    int y = open->y + 2;
    for (int i = 0; i < py_tk_menu_count(menu); ++i) {
        PyValue item = py_tk_menu_item(menu, i);
        const char* type = py_tk_menu_item_type(item);
        int item_h = py_tk_menu_item_height(item);
        if (py_streq(type, "separator")) {
            py_tk_fill(open->x + 8, y + item_h / 2, open->w - 16, 1,
                       PY_TK_BORDER);
            y += item_h;
            continue;
        }
        int disabled = item.o->count > 4 &&
                       item.o->items[4].type == PY_T_STR &&
                       py_streq(item.o->items[4].o->text, "disabled");
        if (i == open->highlight && !disabled) {
            py_tk_fill(open->x + 2, y, open->w - 4, item_h, PY_TK_ACCENT);
        }
        unsigned int color = disabled ? PY_TK_DISABLED
                             : i == open->highlight ? 0xFFFFFFFFu
                                                    : PY_TK_FG;
        // Check/radio mark from the bound variable.
        if ((py_streq(type, "checkbutton") ||
             py_streq(type, "radiobutton")) &&
            item.o->count > 7 && item.o->items[6].type == PY_T_WIDGET) {
            struct PyObj* var = item.o->items[6].o;
            int checked;
            if (py_streq(type, "radiobutton")) {
                PyValue want = py_to_str(item.o->items[7]);
                checked = var->length == want.o->length &&
                          py_slice_eq(var->text != PY_NONE ? var->text : "",
                                      var->length, want.o->text);
            } else {
                checked = var->length > 0 &&
                          !(var->length == 1 && var->text[0] == '0');
            }
            if (checked) {
                py_tk_line(open->x + 7, y + 11, open->x + 10, y + 15,
                           color, 2);
                py_tk_line(open->x + 10, y + 15, open->x + 17, y + 5,
                           color, 2);
            }
        }
        int label_len = 0;
        const char* label = py_tk_menu_item_label(item, &label_len);
        py_tk_draw_text(open->x + 24, y + 3, label, label_len, color);
        if (item.o->count > 5 && item.o->items[5].type == PY_T_STR &&
            item.o->items[5].o->length > 0) {
            int accel_len = item.o->items[5].o->length;
            py_tk_draw_text(open->x + open->w - 18 -
                                sagami_font_text_width(
                                    item.o->items[5].o->text, accel_len),
                            y + 3, item.o->items[5].o->text, accel_len,
                            disabled ? PY_TK_DISABLED : PY_TK_MUTED);
        }
        if (py_streq(type, "cascade")) {
            py_tk_draw_text(open->x + open->w - 16, y + 3, ">", 1, color);
        }
        y += item_h;
    }
}

static int py_tk_var_checked(struct PyObj* obj) {
    if (obj->gui_variable != PY_NONE &&
        obj->gui_variable->type == PY_T_WIDGET) {
        struct PyObj* var = obj->gui_variable->o;
        PyValue on = py_tk_opt_get(obj, "onvalue");
        if (on.type != PY_T_NONE) {
            PyValue current = py_strn(var->text != PY_NONE ? var->text : "",
                                      var->length);
            PyValue on_text = py_to_str(on);
            return current.o->length == on_text.o->length &&
                   py_slice_eq(current.o->text, current.o->length,
                               on_text.o->text);
        }
        return !(var->length == 1 && var->text[0] == '0') && var->length > 0;
    }
    return (obj->gui_state & PY_TK_CHECKED) != 0;
}

// ---- button faces ----
// Two bevel styles share the state logic (normal / hover / pressed /
// checked / focused / disabled / default):
//  - "qt" relief: the light Fusion-style face real PyQt draws on
//    Linux (measured from PyQt6: #ABABAB border, #FEFEFE -> #EEEEEE
//    gradient, hover keeps the bottom lighter, pressed/checked is a
//    flat sunken #DBDBDB with a lighter inner edge, the default
//    button gets a #26709E border and a bluish gradient, disabled
//    keeps the gradient with a #C4C4C4 border).
//  - raised/sunken (tkinter default): the same bevel idea in the
//    dark desktop theme, with the classic 1px text shift when sunk.
static unsigned int py_tk_lerp_color(unsigned int a, unsigned int b,
                                     int num, int den) {
    if (den <= 0) return a;
    int r = (int)((a >> 16) & 0xFF) +
            ((int)((b >> 16) & 0xFF) - (int)((a >> 16) & 0xFF)) * num / den;
    int g = (int)((a >> 8) & 0xFF) +
            ((int)((b >> 8) & 0xFF) - (int)((a >> 8) & 0xFF)) * num / den;
    int bl = (int)(a & 0xFF) +
             ((int)(b & 0xFF) - (int)(a & 0xFF)) * num / den;
    return 0xFF000000u | ((unsigned int)r << 16) |
           ((unsigned int)g << 8) | (unsigned int)bl;
}

// Rounded rectangle with a vertical gradient and a 1px border.
// Corner pixels are blended so the curve does not look jagged.
static void py_tk_rounded_face(int x, int y, int w, int h,
                               unsigned int top, unsigned int bottom,
                               unsigned int border) {
    if (w < 4 || h < 4) {
        py_tk_fill(x, y, w, h, top);
        py_tk_border(x, y, w, h, border);
        return;
    }
    for (int row = 0; row < h; ++row) {
        int edge = row < h - 1 - row ? row : h - 1 - row;
        int inset = edge == 0 ? 2 : edge == 1 ? 1 : 0;
        unsigned int face = py_tk_lerp_color(top, bottom, row, h - 1);
        int span_x = x + inset;
        int span_w = w - inset * 2;
        if (row == 0 || row == h - 1) {
            py_tk_fill(span_x, y + row, span_w, 1, border);
        } else {
            py_tk_fill(span_x, y + row, span_w, 1, face);
            py_tk_fill(span_x, y + row, 1, 1, border);
            py_tk_fill(span_x + span_w - 1, y + row, 1, 1, border);
        }
        if (inset > 0) {
            // Anti-alias the two corner steps against what is below.
            py_tk_blend_pixel(span_x - 1, y + row, border, 110);
            py_tk_blend_pixel(span_x + span_w, y + row, border, 110);
        }
    }
}

// Dotted focus rectangle just inside the face, like classic Tk/Qt
// keyboard focus. Drawn only for the focused, enabled button.
static void py_tk_focus_dots(int x, int y, int w, int h,
                             unsigned int color) {
    if (w < 10 || h < 10) return;
    for (int px = x + 3; px < x + w - 3; px += 2) {
        py_tk_fill(px, y + 3, 1, 1, color);
        py_tk_fill(px, y + h - 4, 1, 1, color);
    }
    for (int py = y + 3; py < y + h - 3; py += 2) {
        py_tk_fill(x + 3, py, 1, 1, color);
        py_tk_fill(x + w - 4, py, 1, 1, color);
    }
}

// Draw one button face. Returns the content shift (0 or 1) the
// caller applies to text/image so a sunk button feels pressed.
static int py_tk_draw_button_face(struct PyObj* obj, int x, int y,
                                  int w, int h, int disabled) {
    const char* relief = py_tk_opt_str(obj, "relief", "raised");
    int qt = py_streq(relief, "qt") || py_streq(relief, "qtsunken") ||
             py_streq(relief, "qtflat");
    int flat = py_streq(relief, "flat") || py_streq(relief, "qtflat");
    int sunken = py_streq(relief, "sunken") ||
                 py_streq(relief, "qtsunken") ||
                 (!disabled && (obj->gui_state & PY_TK_PRESSED));
    int hover = !disabled && (obj->gui_state & PY_TK_HOVER);
    int focused = !disabled && (obj->gui_state & PY_TK_FOCUSED);
    int is_default =
        py_streq(py_tk_opt_str(obj, "default", "normal"), "active");
    int custom_bg = py_tk_opt_has(obj, "bg") ||
                    py_tk_opt_has(obj, "background");

    if (qt) {
        if (flat && !hover && !sunken && !focused) {
            return 0; // QToolButton: no face until hovered/pressed
        }
        unsigned int border = 0xFFABABABu;
        unsigned int top = 0xFFFEFEFEu;
        unsigned int bottom = hover ? 0xFFF7F7F7u : 0xFFEEEEEEu;
        if (disabled) {
            border = 0xFFC4C4C4u;
            bottom = 0xFFEEEEEEu;
        } else if (sunken) {
            top = 0xFFDBDBDBu;
            bottom = 0xFFDBDBDBu;
        } else if (is_default) {
            border = 0xFF26709Eu;
            top = 0xFFFCFDFDu;
            bottom = 0xFFDDE5EAu;
        }
        if (custom_bg) {
            unsigned int bg = py_tk_bg(obj, top);
            top = bg;
            bottom = py_tk_lerp_color(bg, 0xFF000000u, sunken ? 28 : 12,
                                      255);
        }
        py_tk_rounded_face(x, y, w, h, top, bottom, border);
        if (sunken && !disabled && h > 6) {
            // Sunken inner edge: lighter line under the top border.
            py_tk_fill(x + 2, y + 1, w - 4, 1, 0xFFDFDFDFu);
            py_tk_fill(x + 2, y + h - 2, w - 4, 1, 0xFFDFDFDFu);
        }
        if (focused && !is_default) {
            py_tk_focus_dots(x, y, w, h, 0xFF6E6E6Eu);
        }
        return 0; // Fusion keeps the label still when pressed
    }

    if (flat && !hover && !sunken) {
        if (custom_bg) py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_BG));
        if (focused) py_tk_focus_dots(x, y, w, h, PY_TK_MUTED);
        return 0;
    }
    // Dark bevel for tkinter buttons (raised by default).
    unsigned int face_top = hover ? 0xFF454E5Eu : 0xFF39404Du;
    unsigned int face_bottom = hover ? 0xFF39404Du : 0xFF2F3540u;
    if (custom_bg) {
        unsigned int bg = py_tk_bg(obj, PY_TK_BUTTON_BG);
        face_top = py_tk_lerp_color(bg, 0xFFFFFFFFu, 18, 255);
        face_bottom = py_tk_lerp_color(bg, 0xFF000000u, 18, 255);
    }
    if (disabled) {
        face_top = 0xFF2C313Au;
        face_bottom = 0xFF282C34u;
    } else if (sunken) {
        face_top = 0xFF262B33u;
        face_bottom = 0xFF2C313Au;
    }
    py_tk_rounded_face(x, y, w, h, face_top, face_bottom,
                       is_default && !disabled ? PY_TK_ACCENT
                                                : 0xFF16181Du);
    if (!disabled && w > 6 && h > 6) {
        // Bevel light: top/left when raised, bottom/right when sunk.
        unsigned int light = 0xFF5A6478u;
        unsigned int shade = 0xFF1D2026u;
        if (sunken) {
            py_tk_fill(x + 2, y + 1, w - 4, 1, shade);
            py_tk_fill(x + 1, y + 2, 1, h - 4, shade);
            py_tk_fill(x + 2, y + h - 2, w - 4, 1, light);
            py_tk_fill(x + w - 2, y + 2, 1, h - 4, light);
        } else {
            py_tk_fill(x + 2, y + 1, w - 4, 1, light);
            py_tk_fill(x + 1, y + 2, 1, h - 4, light);
            py_tk_fill(x + 2, y + h - 2, w - 4, 1, shade);
            py_tk_fill(x + w - 2, y + 2, 1, h - 4, shade);
        }
    }
    if (focused) py_tk_focus_dots(x, y, w, h, PY_TK_MUTED);
    return sunken && !disabled ? 1 : 0;
}

static void py_tk_draw_widget(struct PyObj* obj) {
    int x = obj->gui_x;
    int y = obj->gui_y;
    int w = obj->gui_w;
    int h = obj->gui_h;
    if (w <= 0 || h <= 0) return;
    int disabled = py_tk_disabled(obj);
    unsigned int fg = py_tk_fg(obj, disabled ? PY_TK_DISABLED : PY_TK_FG);
    int text_len = 0;
    const char* text = py_tk_widget_text(obj, &text_len);
    int tw = 0;
    int th = 0;
    py_tk_text_metrics(text, text_len, &tw, &th);

    switch (obj->gui_kind) {
        case PY_TK_ROOT:
        case PY_TK_TOPLEVEL:
        case PY_TK_FRAME: {
            unsigned int bg = py_tk_bg(obj, obj->gui_kind == PY_TK_FRAME
                                                ? PY_TK_PANEL : PY_TK_BG);
            if (obj->gui_kind == PY_TK_TOPLEVEL) {
                // Shadow, body, titlebar with close box, menubar.
                py_tk_fill(x + 4, y + 4, w, h, 0xFF14161Au);
                py_tk_fill(x, y, w, h, bg);
                int title_h = py_tk_titlebar_h(obj);
                if (title_h > 0) {
                    int active = py_tk_active_window == obj;
                    py_tk_fill(x, y, w, title_h,
                               active ? PY_TK_BUTTON_BG : PY_TK_PANEL);
                    py_tk_fill(x, y + title_h - 1, w, 1, PY_TK_BORDER);
                    const char* title = obj->gui_title[0] != '\0'
                                            ? obj->gui_title : "tk";
                    int title_len = py_str_len(title);
                    int max_chars = (w - 48) / SAGAMI_FONT_ADVANCE;
                    if (max_chars < 0) max_chars = 0;
                    if (title_len > max_chars) title_len = max_chars;
                    py_tk_draw_text(x + 10, y + 6, title, title_len,
                                    active ? PY_TK_FG : PY_TK_MUTED);
                    int close_x = x + w - 26;
                    int close_hover =
                        py_tk_pointer_x >= close_x &&
                        py_tk_pointer_x < close_x + 20 &&
                        py_tk_pointer_y >= y + 4 &&
                        py_tk_pointer_y < y + title_h - 4;
                    if (close_hover) {
                        py_tk_fill(close_x, y + 4, 20, title_h - 8,
                                   0xFFC0392Bu);
                    }
                    py_tk_line(close_x + 6, y + 9, close_x + 14,
                               y + title_h - 10, PY_TK_FG, 2);
                    py_tk_line(close_x + 14, y + 9, close_x + 6,
                               y + title_h - 10, PY_TK_FG, 2);
                }
                py_tk_border(x, y, w, h,
                             py_tk_active_window == obj ? PY_TK_ACCENT
                                                        : PY_TK_BORDER);
                // Resize grip when resizable.
                if (py_tk_opt_int(obj, "_resizable_w", 1) &&
                    py_tk_opt_int(obj, "_resizable_h", 1)) {
                    py_tk_line(x + w - 12, y + h - 3, x + w - 3,
                               y + h - 12, PY_TK_MUTED, 1);
                    py_tk_line(x + w - 8, y + h - 3, x + w - 3, y + h - 8,
                               PY_TK_MUTED, 1);
                }
            } else if (obj->gui_kind == PY_TK_FRAME &&
                       py_tk_opt_has(obj, "relief") &&
                       !py_streq(py_tk_opt_str(obj, "relief", "flat"),
                                 "flat")) {
                py_tk_fill(x, y, w, h, bg);
                py_tk_border(x, y, w, h, PY_TK_BORDER);
            } else if (py_tk_opt_has(obj, "bg") ||
                       py_tk_opt_has(obj, "background") ||
                       obj->gui_kind == PY_TK_ROOT) {
                py_tk_fill(x, y, w, h, bg);
            }
            if (obj->gui_kind == PY_TK_FRAME && text_len > 0) {
                py_tk_draw_text(x + 8, y + 2, text, text_len, PY_TK_MUTED);
            }
            if (py_tk_is_window(obj)) py_tk_draw_menubar(obj);
            break;
        }
        case PY_TK_LABEL: {
            if (py_tk_opt_has(obj, "bg") || py_tk_opt_has(obj, "background")) {
                py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_BG));
            }
            struct PyObj* image = py_tk_image_of(obj);
            const char* compound = py_tk_opt_str(obj, "compound", "none");
            if (image != PY_NONE) {
                int iw = py_tk_image_w(image);
                int ih = py_tk_image_h(image);
                py_tk_clip_x = x;
                py_tk_clip_y = y;
                py_tk_clip_w = w;
                py_tk_clip_h = h;
                if (text_len == 0 || py_streq(compound, "none") ||
                    py_streq(compound, "center")) {
                    py_tk_draw_image(image, x + (w - iw) / 2,
                                     y + (h - ih) / 2);
                    if (py_streq(compound, "center") && text_len > 0) {
                        py_tk_draw_text(x + (w - tw) / 2, y + (h - th) / 2,
                                        text, text_len, fg);
                    }
                } else if (py_streq(compound, "left")) {
                    int total_w = iw + 6 + tw;
                    py_tk_draw_image(image, x + (w - total_w) / 2,
                                     y + (h - ih) / 2);
                    py_tk_draw_text(x + (w - total_w) / 2 + iw + 6,
                                    y + (h - th) / 2, text, text_len, fg);
                } else if (py_streq(compound, "right")) {
                    int total_w = iw + 6 + tw;
                    py_tk_draw_text(x + (w - total_w) / 2, y + (h - th) / 2,
                                    text, text_len, fg);
                    py_tk_draw_image(image,
                                     x + (w - total_w) / 2 + tw + 6,
                                     y + (h - ih) / 2);
                } else if (py_streq(compound, "top")) {
                    int total_h = ih + 4 + th;
                    py_tk_draw_image(image, x + (w - iw) / 2,
                                     y + (h - total_h) / 2);
                    py_tk_draw_text(x + (w - tw) / 2,
                                    y + (h - total_h) / 2 + ih + 4, text,
                                    text_len, fg);
                } else { // bottom
                    int total_h = ih + 4 + th;
                    py_tk_draw_text(x + (w - tw) / 2, y + (h - total_h) / 2,
                                    text, text_len, fg);
                    py_tk_draw_image(image, x + (w - iw) / 2,
                                     y + (h - total_h) / 2 + th + 4);
                }
                py_tk_clip_w = 0;
                py_tk_clip_h = 0;
                break;
            }
            const char* anchor = py_tk_opt_str(obj, "anchor", "center");
            int tx = x + (w - tw) / 2;
            int ty = y + (h - th) / 2;
            if (anchor[0] == 'w' || py_streq(anchor, "nw") ||
                py_streq(anchor, "sw")) {
                tx = x + 4;
            }
            if (anchor[0] == 'e' || py_streq(anchor, "ne") ||
                py_streq(anchor, "se")) {
                tx = x + w - tw - 4;
            }
            py_tk_draw_text(tx, ty, text, text_len, fg);
            break;
        }
        case PY_TK_BUTTON: {
            int shift = py_tk_draw_button_face(obj, x, y, w, h, disabled);
            x += shift;
            y += shift;
            {
                struct PyObj* image = py_tk_image_of(obj);
                const char* compound =
                    py_tk_opt_str(obj, "compound", "none");
                const char* relief = py_tk_opt_str(obj, "relief", "raised");
                int qt = py_streq(relief, "qt") ||
                         py_streq(relief, "qtsunken") ||
                         py_streq(relief, "qtflat");
                unsigned int text_color = fg;
                if (qt && !py_tk_opt_has(obj, "fg") &&
                    !py_tk_opt_has(obj, "foreground")) {
                    // Fusion label: black, grey when disabled. A flat
                    // tool button has no face until hovered, so its
                    // label uses the window foreground instead.
                    int face_shown =
                        !py_streq(relief, "qtflat") ||
                        (obj->gui_state & (PY_TK_HOVER | PY_TK_PRESSED |
                                           PY_TK_FOCUSED));
                    text_color = disabled ? 0xFFBEBEBEu
                                 : face_shown ? 0xFF000000u
                                              : PY_TK_FG;
                }
                if (image != PY_NONE) {
                    int iw = py_tk_image_w(image);
                    int ih = py_tk_image_h(image);
                    py_tk_clip_x = x + 1;
                    py_tk_clip_y = y + 1;
                    py_tk_clip_w = w - 2;
                    py_tk_clip_h = h - 2;
                    if (text_len == 0 || py_streq(compound, "none") ||
                        py_streq(compound, "center")) {
                        py_tk_draw_image(image, x + (w - iw) / 2,
                                         y + (h - ih) / 2);
                        if (py_streq(compound, "center") && text_len > 0) {
                            py_tk_draw_text(x + (w - tw) / 2,
                                            y + (h - th) / 2, text,
                                            text_len, text_color);
                        }
                    } else if (py_streq(compound, "right")) {
                        int total_w = iw + 6 + tw;
                        py_tk_draw_text(x + (w - total_w) / 2,
                                        y + (h - th) / 2, text, text_len,
                                        text_color);
                        py_tk_draw_image(image,
                                         x + (w - total_w) / 2 + tw + 6,
                                         y + (h - ih) / 2);
                    } else if (py_streq(compound, "top")) {
                        int total_h = ih + 4 + th;
                        py_tk_draw_image(image, x + (w - iw) / 2,
                                         y + (h - total_h) / 2);
                        py_tk_draw_text(x + (w - tw) / 2,
                                        y + (h - total_h) / 2 + ih + 4, text,
                                        text_len, text_color);
                    } else if (py_streq(compound, "bottom")) {
                        int total_h = ih + 4 + th;
                        py_tk_draw_text(x + (w - tw) / 2,
                                        y + (h - total_h) / 2, text,
                                        text_len, text_color);
                        py_tk_draw_image(image, x + (w - iw) / 2,
                                         y + (h - total_h) / 2 + th + 4);
                    } else { // left
                        int total_w = iw + 6 + tw;
                        py_tk_draw_image(image, x + (w - total_w) / 2,
                                         y + (h - ih) / 2);
                        py_tk_draw_text(x + (w - total_w) / 2 + iw + 6,
                                        y + (h - th) / 2, text, text_len,
                                        text_color);
                    }
                    py_tk_clip_w = 0;
                    py_tk_clip_h = 0;
                } else {
                    py_tk_draw_text(x + (w - tw) / 2, y + (h - th) / 2, text,
                                    text_len, text_color);
                }
            }
            break;
        }
        case PY_TK_SCROLLBAR: {
            int vertical = !py_streq(py_tk_opt_str(obj, "orient", "vertical"),
                                     "horizontal");
            py_tk_fill(x, y, w, h,
                       py_tk_color(py_tk_opt_get(obj, "troughcolor"),
                                   PY_TK_ENTRY_BG));
            py_tk_border(x, y, w, h, PY_TK_BORDER);
            unsigned int arrow_color =
                disabled ? PY_TK_DISABLED : PY_TK_MUTED;
            if (vertical) {
                py_tk_line(x + w / 2 - 4, y + 9, x + w / 2, y + 5,
                           arrow_color, 2);
                py_tk_line(x + w / 2, y + 5, x + w / 2 + 4, y + 9,
                           arrow_color, 2);
                py_tk_line(x + w / 2 - 4, y + h - 10, x + w / 2, y + h - 6,
                           arrow_color, 2);
                py_tk_line(x + w / 2, y + h - 6, x + w / 2 + 4, y + h - 10,
                           arrow_color, 2);
            } else {
                py_tk_line(x + 9, y + h / 2 - 4, x + 5, y + h / 2,
                           arrow_color, 2);
                py_tk_line(x + 5, y + h / 2, x + 9, y + h / 2 + 4,
                           arrow_color, 2);
                py_tk_line(x + w - 10, y + h / 2 - 4, x + w - 6, y + h / 2,
                           arrow_color, 2);
                py_tk_line(x + w - 6, y + h / 2, x + w - 10, y + h / 2 + 4,
                           arrow_color, 2);
            }
            int tx = 0, ty = 0, tw2 = 0, th2 = 0;
            py_tk_scrollbar_thumb(obj, &tx, &ty, &tw2, &th2);
            unsigned int thumb = disabled ? PY_TK_DISABLED
                                 : (obj->gui_state & PY_TK_PRESSED)
                                     ? PY_TK_ACCENT
                                 : (obj->gui_state & PY_TK_HOVER)
                                     ? PY_TK_BUTTON_HOVER
                                     : PY_TK_BUTTON_BG;
            py_tk_fill(tx, ty, tw2, th2, thumb);
            py_tk_border(tx, ty, tw2, th2, PY_TK_BORDER);
            break;
        }
        case PY_TK_ENTRY: {
            py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_ENTRY_BG));
            py_tk_border(x, y, w, h,
                         (obj->gui_state & PY_TK_FOCUSED) ? PY_TK_ACCENT
                                                          : PY_TK_BORDER);
            const char* shown = obj->text != PY_NONE ? obj->text : "";
            int shown_len = obj->length;
            if (obj->gui_variable != PY_NONE &&
                obj->gui_variable->type == PY_T_WIDGET) {
                struct PyObj* var = obj->gui_variable->o;
                shown = var->text != PY_NONE ? var->text : "";
                shown_len = var->length;
            }
            const char* show = py_tk_opt_str(obj, "show", "");
            char masked[256];
            if (show[0] != '\0') {
                int n = shown_len < 255 ? shown_len : 255;
                for (int i = 0; i < n; ++i) masked[i] = show[0];
                masked[n] = '\0';
                shown = masked;
                shown_len = n;
            }
            int start = 0;
            while (start < obj->gui_cursor &&
                   sagami_font_text_width(shown + start,
                                          obj->gui_cursor - start) >
                       w - 14) {
                ++start;
            }
            if (start > shown_len) start = shown_len;
            int draw_len = sagami_font_fit_chars(shown + start,
                                                 shown_len - start, w - 14);
            py_tk_draw_text(x + 7, y + (h - SAGAMI_FONT_HEIGHT) / 2,
                            shown + start, draw_len, fg);
            if ((obj->gui_state & PY_TK_FOCUSED) && !disabled) {
                int caret_x = x + 7 + sagami_font_text_width(
                                          shown + start,
                                          obj->gui_cursor - start);
                py_tk_fill(caret_x, y + 5, 1, h - 10, PY_TK_FG);
            }
            break;
        }
        case PY_TK_TEXT: {
            py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_ENTRY_BG));
            py_tk_border(x, y, w, h,
                         (obj->gui_state & PY_TK_FOCUSED) ? PY_TK_ACCENT
                                                          : PY_TK_BORDER);
            const char* shown = obj->text != PY_NONE ? obj->text : "";
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(obj, 1, &total, &visible, &offset);
            int total_x = 1, visible_x = 1, offset_x = 0;
            py_tk_view_metrics(obj, 0, &total_x, &visible_x, &offset_x);
            py_tk_clip_x = x + 1;
            py_tk_clip_y = y + 1;
            py_tk_clip_w = w - 2;
            py_tk_clip_h = h - 2;
            int line_no = 0;
            int start = 0;
            for (int i = 0; i <= obj->length; ++i) {
                if (i == obj->length || shown[i] == '\n') {
                    if (line_no >= offset &&
                        line_no < offset + visible) {
                        int line_len = i - start;
                        int draw_start = offset_x < line_len ? offset_x
                                                             : line_len;
                        int draw_len = line_len - draw_start;
                        if (draw_len > visible_x) draw_len = visible_x;
                        py_tk_draw_text(
                            x + 7,
                            y + 6 + (line_no - offset) *
                                        SAGAMI_FONT_HEIGHT,
                            shown + start + draw_start, draw_len, fg);
                    }
                    ++line_no;
                    start = i + 1;
                }
            }
            if ((obj->gui_state & PY_TK_FOCUSED) && !disabled) {
                int cursor_line = 0;
                int line_start = 0;
                int at = obj->gui_cursor;
                if (at < 0) at = 0;
                if (at > obj->length) at = obj->length;
                for (int i = 0; i < at; ++i) {
                    if (shown[i] == '\n') {
                        ++cursor_line;
                        line_start = i + 1;
                    }
                }
                if (cursor_line >= offset &&
                    cursor_line < offset + visible) {
                    int col = at - line_start - offset_x;
                    if (col >= 0 && col <= visible_x) {
                        py_tk_fill(x + 7 + sagami_font_text_width(
                                               shown + line_start + offset_x,
                                               col),
                                   y + 6 + (cursor_line - offset) *
                                               SAGAMI_FONT_HEIGHT,
                                   1, SAGAMI_FONT_HEIGHT - 2, PY_TK_FG);
                    }
                }
            }
            py_tk_clip_w = 0;
            py_tk_clip_h = 0;
            break;
        }
        case PY_TK_CHECK: {
            int box = 16;
            int by = y + (h - box) / 2;
            py_tk_fill(x + 2, by, box, box, PY_TK_ENTRY_BG);
            py_tk_border(x + 2, by, box, box, PY_TK_BORDER);
            if (py_tk_var_checked(obj)) {
                py_tk_line(x + 5, by + 8, x + 8, by + 12, PY_TK_ACCENT, 2);
                py_tk_line(x + 8, by + 12, x + 15, by + 4, PY_TK_ACCENT, 2);
            }
            py_tk_draw_text(x + 24, y + (h - th) / 2, text, text_len, fg);
            break;
        }
        case PY_TK_RADIO: {
            int by = y + (h - 16) / 2;
            py_tk_oval(x + 2, by, 16, 16, PY_TK_ENTRY_BG, PY_TK_BORDER, 1);
            if (py_tk_var_checked(obj)) {
                py_tk_oval(x + 6, by + 4, 8, 8, PY_TK_ACCENT, PY_TK_ACCENT, 1);
            }
            py_tk_draw_text(x + 24, y + (h - th) / 2, text, text_len, fg);
            break;
        }
        case PY_TK_SCALE: {
            double from = 0;
            double to = 100;
            PyValue v = py_tk_opt_get(obj, "from_");
            if (py_is_number(v)) from = v.type == PY_T_FLOAT ? v.f : (double)v.i;
            v = py_tk_opt_get(obj, "to");
            if (py_is_number(v)) to = v.type == PY_T_FLOAT ? v.f : (double)v.i;
            double value = (double)obj->range_start;
            double ratio = to != from ? (value - from) / (to - from) : 0;
            if (ratio < 0) ratio = 0;
            if (ratio > 1) ratio = 1;
            if (text_len > 0) {
                py_tk_draw_text(x + 2, y + 1, text, text_len, PY_TK_MUTED);
            }
            if (py_streq(py_tk_opt_str(obj, "orient", "horizontal"),
                         "vertical")) {
                int track_x = x + w / 2 - 2;
                py_tk_fill(track_x, y + 8, 4, h - 16, PY_TK_BORDER);
                int thumb_y = y + 8 + (int)((h - 28) * ratio);
                py_tk_fill(x + w / 2 - 9, thumb_y, 18, 12, PY_TK_BUTTON_BG);
                py_tk_border(x + w / 2 - 9, thumb_y, 18, 12, PY_TK_BORDER);
            } else {
                int track_y = y + h - 16;
                py_tk_fill(x + 8, track_y, w - 16, 4, PY_TK_BORDER);
                int thumb_x = x + 8 + (int)((w - 28) * ratio);
                py_tk_fill(thumb_x, track_y - 6, 12, 16, PY_TK_BUTTON_BG);
                py_tk_border(thumb_x, track_y - 6, 12, 16, PY_TK_BORDER);
            }
            break;
        }
        case PY_TK_LISTBOX: {
            py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_ENTRY_BG));
            py_tk_border(x, y, w, h,
                         (obj->gui_state & PY_TK_FOCUSED) ? PY_TK_ACCENT
                                                          : PY_TK_BORDER);
            if (obj->gui_items != PY_NONE) {
                PyValue rows = *obj->gui_items;
                int total = 1, visible = 1, start = 0;
                py_tk_view_metrics(obj, 1, &total, &visible, &start);
                int total_x = 1, visible_x = 1, offset_x = 0;
                py_tk_view_metrics(obj, 0, &total_x, &visible_x, &offset_x);
                py_tk_clip_x = x + 1;
                py_tk_clip_y = y + 1;
                py_tk_clip_w = w - 2;
                py_tk_clip_h = h - 2;
                for (int i = 0; i < visible && start + i < rows.o->count;
                     ++i) {
                    int index = start + i;
                    int ry = y + 5 + i * SAGAMI_FONT_HEIGHT;
                    if (index == obj->gui_cursor) {
                        py_tk_fill(x + 1, ry, w - 2, SAGAMI_FONT_HEIGHT,
                                   PY_TK_ACCENT);
                    }
                    PyValue row = rows.o->items[index].type == PY_T_STR
                                      ? rows.o->items[index]
                                      : py_to_str(rows.o->items[index]);
                    int draw_start = offset_x < row.o->length
                                         ? offset_x : row.o->length;
                    int draw_len = row.o->length - draw_start;
                    if (draw_len > visible_x) draw_len = visible_x;
                    py_tk_draw_text(x + 7, ry, row.o->text + draw_start,
                                    draw_len,
                                    index == obj->gui_cursor ? 0xFFFFFFFFu
                                                             : fg);
                }
                py_tk_clip_w = 0;
                py_tk_clip_h = 0;
            }
            break;
        }
        case PY_TK_CANVAS: {
            py_tk_fill(x, y, w, h, py_tk_bg(obj, 0xFFFFFFFFu));
            py_tk_border(x, y, w, h, PY_TK_BORDER);
            int region[4];
            py_tk_canvas_region(obj, region);
            int total_x = 1, visible_x = 1, offset_x = 0;
            int total_y = 1, visible_y = 1, offset_y = 0;
            py_tk_view_metrics(obj, 0, &total_x, &visible_x, &offset_x);
            py_tk_view_metrics(obj, 1, &total_y, &visible_y, &offset_y);
            int origin_x = region[0] + offset_x;
            int origin_y = region[1] + offset_y;
            py_tk_clip_x = x + 1;
            py_tk_clip_y = y + 1;
            py_tk_clip_w = w - 2;
            py_tk_clip_h = h - 2;
            if (obj->gui_items != PY_NONE) {
                PyValue items = *obj->gui_items;
                for (int i = 0; i < items.o->count; ++i) {
                    PyValue item = items.o->items[i];
                    if (item.type != PY_T_LIST || item.o->count < 8) continue;
                    const char* kind = item.o->items[0].o->text;
                    int x0 = (int)item.o->items[1].i - origin_x;
                    int y0 = (int)item.o->items[2].i - origin_y;
                    int x1 = (int)item.o->items[3].i - origin_x;
                    int y1 = (int)item.o->items[4].i - origin_y;
                    unsigned int fill = py_tk_color(item.o->items[5], 0);
                    unsigned int outline =
                        py_tk_color(item.o->items[6], 0xFF000000u);
                    int line_width = (int)py_tk_arg_double(item.o->items[7], 1);
                    if (line_width < 1) line_width = 1;
                    int has_fill = item.o->items[5].type == PY_T_STR &&
                                   item.o->items[5].o->length > 0;
                    int has_outline = item.o->items[6].type == PY_T_STR &&
                                      item.o->items[6].o->length > 0;
                    if (py_streq(kind, "line")) {
                        if (item.o->count > 9 &&
                            item.o->items[9].type == PY_T_LIST &&
                            item.o->items[9].o->count >= 4) {
                            PyValue pts = item.o->items[9];
                            for (int k = 0; k + 3 < pts.o->count; k += 2) {
                                py_tk_line(
                                    x + (int)pts.o->items[k].i - origin_x,
                                    y + (int)pts.o->items[k + 1].i - origin_y,
                                    x + (int)pts.o->items[k + 2].i - origin_x,
                                    y + (int)pts.o->items[k + 3].i - origin_y,
                                    has_fill ? fill : outline, line_width);
                            }
                        } else {
                            py_tk_line(x + x0, y + y0, x + x1, y + y1,
                                       has_fill ? fill : outline, line_width);
                        }
                    } else if (py_streq(kind, "rectangle")) {
                        int rx = x0 < x1 ? x0 : x1;
                        int ry = y0 < y1 ? y0 : y1;
                        int rw = x0 < x1 ? x1 - x0 : x0 - x1;
                        int rh = y0 < y1 ? y1 - y0 : y0 - y1;
                        if (has_fill) py_tk_fill(x + rx, y + ry, rw, rh, fill);
                        if (has_outline || !has_fill) {
                            py_tk_border(x + rx, y + ry, rw, rh, outline);
                        }
                    } else if (py_streq(kind, "oval") ||
                               py_streq(kind, "arc")) {
                        int rx = x0 < x1 ? x0 : x1;
                        int ry = y0 < y1 ? y0 : y1;
                        int rw = x0 < x1 ? x1 - x0 : x0 - x1;
                        int rh = y0 < y1 ? y1 - y0 : y0 - y1;
                        py_tk_oval(x + rx, y + ry, rw, rh, fill, outline,
                                   has_fill);
                    } else if (py_streq(kind, "polygon")) {
                        if (item.o->count > 9 &&
                            item.o->items[9].type == PY_T_LIST) {
                            PyValue pts = item.o->items[9];
                            int point_count = pts.o->count / 2;
                            if (point_count >= 2) {
                                int min_y = (int)pts.o->items[1].i;
                                int max_y = min_y;
                                for (int k = 0; k < point_count; ++k) {
                                    int py = (int)pts.o->items[k * 2 + 1].i;
                                    if (py < min_y) min_y = py;
                                    if (py > max_y) max_y = py;
                                }
                                if (has_fill) {
                                    // Even-odd scanline fill.
                                    for (int scan_y = min_y; scan_y <= max_y;
                                         ++scan_y) {
                                        int nodes[64];
                                        int node_count = 0;
                                        for (int k = 0; k < point_count;
                                             ++k) {
                                            int next = (k + 1) % point_count;
                                            int ax = (int)pts.o->items[k * 2].i;
                                            int ay = (int)pts.o->items[k * 2 + 1].i;
                                            int bx = (int)pts.o->items[next * 2].i;
                                            int by = (int)pts.o->items[next * 2 + 1].i;
                                            if ((ay <= scan_y && by > scan_y) ||
                                                (by <= scan_y && ay > scan_y)) {
                                                int node_x = ax + (scan_y - ay) *
                                                                      (bx - ax) /
                                                                      (by - ay);
                                                if (node_count < 64) {
                                                    nodes[node_count++] =
                                                        node_x;
                                                }
                                            }
                                        }
                                        for (int a = 0; a < node_count; ++a) {
                                            for (int b = a + 1;
                                                 b < node_count; ++b) {
                                                if (nodes[b] < nodes[a]) {
                                                    int tmp = nodes[a];
                                                    nodes[a] = nodes[b];
                                                    nodes[b] = tmp;
                                                }
                                            }
                                        }
                                        for (int a = 0; a + 1 < node_count;
                                             a += 2) {
                                            py_tk_fill(
                                                x + nodes[a] - origin_x,
                                                y + scan_y - origin_y,
                                                nodes[a + 1] - nodes[a] + 1,
                                                1, fill);
                                        }
                                    }
                                }
                                if (has_outline || !has_fill) {
                                    for (int k = 0; k < point_count; ++k) {
                                        int next = (k + 1) % point_count;
                                        py_tk_line(
                                            x + (int)pts.o->items[k * 2].i -
                                                origin_x,
                                            y + (int)pts.o->items[k * 2 + 1].i -
                                                origin_y,
                                            x + (int)pts.o->items[next * 2].i -
                                                origin_x,
                                            y + (int)pts.o->items[next * 2 + 1].i -
                                                origin_y,
                                            outline, line_width);
                                    }
                                }
                            }
                        }
                    } else if (py_streq(kind, "text")) {
                        PyValue label = item.o->items[8];
                        if (label.type == PY_T_STR) {
                            int tw2 = 0, th2 = 0;
                            py_tk_text_metrics(label.o->text,
                                               label.o->length, &tw2, &th2);
                            const char* anchor =
                                item.o->count > 10 &&
                                        item.o->items[10].type == PY_T_STR
                                    ? item.o->items[10].o->text : "center";
                            int tx = x + x0 - tw2 / 2;
                            int ty = y + y0 - th2 / 2;
                            if (py_streq(anchor, "nw") ||
                                py_streq(anchor, "w") ||
                                py_streq(anchor, "sw")) {
                                tx = x + x0;
                            }
                            if (py_streq(anchor, "ne") ||
                                py_streq(anchor, "e") ||
                                py_streq(anchor, "se")) {
                                tx = x + x0 - tw2;
                            }
                            if (py_streq(anchor, "nw") ||
                                py_streq(anchor, "n") ||
                                py_streq(anchor, "ne")) {
                                ty = y + y0;
                            }
                            if (py_streq(anchor, "sw") ||
                                py_streq(anchor, "s") ||
                                py_streq(anchor, "se")) {
                                ty = y + y0 - th2;
                            }
                            py_tk_draw_text(tx, ty, label.o->text,
                                            label.o->length,
                                            has_fill ? fill : outline);
                        }
                    } else if (py_streq(kind, "image") ||
                               py_streq(kind, "bitmap")) {
                        if (item.o->count > 9 &&
                            item.o->items[9].type == PY_T_WIDGET &&
                            item.o->items[9].o->gui_kind == PY_TK_IMAGE) {
                            struct PyObj* image = item.o->items[9].o;
                            int iw = py_tk_image_w(image);
                            int ih = py_tk_image_h(image);
                            const char* anchor =
                                item.o->count > 10 &&
                                        item.o->items[10].type == PY_T_STR
                                    ? item.o->items[10].o->text : "center";
                            int ix = x + x0 - iw / 2;
                            int iy = y + y0 - ih / 2;
                            if (py_streq(anchor, "nw") ||
                                py_streq(anchor, "w") ||
                                py_streq(anchor, "sw")) {
                                ix = x + x0;
                            }
                            if (py_streq(anchor, "ne") ||
                                py_streq(anchor, "e") ||
                                py_streq(anchor, "se")) {
                                ix = x + x0 - iw;
                            }
                            if (py_streq(anchor, "nw") ||
                                py_streq(anchor, "n") ||
                                py_streq(anchor, "ne")) {
                                iy = y + y0;
                            }
                            if (py_streq(anchor, "sw") ||
                                py_streq(anchor, "s") ||
                                py_streq(anchor, "se")) {
                                iy = y + y0 - ih;
                            }
                            py_tk_draw_image(image, ix, iy);
                        }
                    }
                }
            }
            py_tk_clip_w = 0;
            py_tk_clip_h = 0;
            break;
        }
        default:
            break;
    }
    py_tk_draw_children(obj);
}

static void py_tk_draw_dialog(void) {
    if (py_tk_dialog_kind == 0) return;
    int w = 360;
    int h = 150;
    int x = (py_tk_frame_w - w) / 2;
    int y = (py_tk_frame_h - h) / 2;
    py_tk_fill(x, y, w, h, PY_TK_PANEL);
    py_tk_border(x, y, w, h, PY_TK_BORDER);
    py_tk_draw_text(x + 16, y + 12, py_tk_dialog_title,
                    py_str_len(py_tk_dialog_title), PY_TK_FG);
    py_tk_draw_text(x + 16, y + 44, py_tk_dialog_text,
                    py_str_len(py_tk_dialog_text), PY_TK_MUTED);
    if (py_tk_dialog_kind == 2) {
        py_tk_rounded_face(x + w - 196, y + h - 44, 84, 30, 0xFF39404Du,
                           0xFF2F3540u, PY_TK_ACCENT);
        py_tk_fill(x + w - 194, y + h - 43, 80, 1, 0xFF5A6478u);
        py_tk_draw_text(x + w - 196 + 30, y + h - 38, "Yes", 3, PY_TK_FG);
        py_tk_rounded_face(x + w - 100, y + h - 44, 84, 30, 0xFF39404Du,
                           0xFF2F3540u, 0xFF16181Du);
        py_tk_fill(x + w - 98, y + h - 43, 80, 1, 0xFF5A6478u);
        py_tk_draw_text(x + w - 100 + 33, y + h - 38, "No", 2, PY_TK_FG);
    } else {
        py_tk_rounded_face(x + w - 100, y + h - 44, 84, 30, 0xFF39404Du,
                           0xFF2F3540u, PY_TK_ACCENT);
        py_tk_fill(x + w - 98, y + h - 43, 80, 1, 0xFF5A6478u);
        py_tk_draw_text(x + w - 100 + 33, y + h - 38, "OK", 2, PY_TK_FG);
    }
}

static int py_tk_ensure_window(int line) {
    if (py_tk_root == PY_NONE) {
        py_set_error("TclError", "no root window", line);
        return 0;
    }
    if (py_tk_pixels != PY_NONE) return 1;
    if (py_platform == PY_NONE || py_platform->gui_open == PY_NONE) {
        py_set_error("TclError", "no display available", line);
        return 0;
    }
    int w = 0;
    int h = 0;
    py_tk_req_size(py_tk_root, &w, &h);
    int geo_w = py_tk_opt_int(py_tk_root, "_geo_w", 0);
    int geo_h = py_tk_opt_int(py_tk_root, "_geo_h", 0);
    if (geo_w > 0) w = geo_w;
    if (geo_h > 0) h = geo_h;
    // Grow the client frame so toplevels created before the first
    // frame fit inside it (they share the one client window).
    {
        struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
        int count = py_tk_collect_toplevels(windows);
        for (int i = 0; i < count; ++i) {
            if (!py_tk_window_visible(windows[i])) continue;
            int req_w = 0;
            int req_h = 0;
            py_tk_req_size(windows[i], &req_w, &req_h);
            int win_w = py_tk_opt_int(windows[i], "_geo_w", 0);
            int win_h = py_tk_opt_int(windows[i], "_geo_h", 0);
            if (win_w <= 0) win_w = req_w;
            if (win_h <= 0) win_h = req_h;
            int need_w = py_tk_opt_int(windows[i], "_geo_x", 40) + win_w + 8;
            int need_h = py_tk_opt_int(windows[i], "_geo_y", 40) + win_h + 8;
            if (need_w > w) w = need_w;
            if (need_h > h) h = need_h;
        }
    }
    if (w < 200) w = 200;
    if (h < 140) h = 140;
    if (w > 1280) w = 1280;
    if (h > 800) h = 800;
    const char* title = py_tk_root->gui_title[0] != '\0'
                            ? py_tk_root->gui_title : "tk";
    if (py_platform->gui_open(py_platform->ctx, w, h, title,
                              &py_tk_pixels) != 0 ||
        py_tk_pixels == PY_NONE) {
        py_set_error("TclError", "could not open window", line);
        return 0;
    }
    py_tk_frame_w = w;
    py_tk_frame_h = h;
    py_tk_dirty = 1;
    return 1;
}

static void py_tk_redraw(void) {
    if (py_tk_root == PY_NONE || py_tk_pixels == PY_NONE) return;
    py_tk_clip_w = 0;
    py_tk_clip_h = 0;
    py_tk_layout(py_tk_root, 0, 0, py_tk_frame_w, py_tk_frame_h);
    py_tk_layout_toplevels();
    // Scrollbar thumbs must match content from the first frame; this
    // may run Python (usually just Scrollbar.set).
    py_tk_sync_scrollbars(py_tk_root, 0);
    if (py_tk_root == PY_NONE || py_tk_pixels == PY_NONE) return;
    py_tk_layout(py_tk_root, 0, 0, py_tk_frame_w, py_tk_frame_h);
    py_tk_layout_toplevels();
    py_tk_fill(0, 0, py_tk_frame_w, py_tk_frame_h,
               py_tk_bg(py_tk_root, PY_TK_BG));
    py_tk_draw_widget(py_tk_root);
    {
        struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
        int count = py_tk_collect_toplevels(windows);
        for (int i = 0; i < count; ++i) {
            if (py_tk_window_visible(windows[i])) {
                py_tk_draw_widget(windows[i]);
            }
        }
    }
    for (int i = 0; i < py_tk_open_menu_count; ++i) {
        py_tk_draw_dropdown(&py_tk_open_menus[i]);
    }
    py_tk_draw_dialog();
    if (py_platform != PY_NONE && py_platform->gui_present != PY_NONE) {
        py_platform->gui_present(py_platform->ctx);
    }
    py_tk_dirty = 0;
}
