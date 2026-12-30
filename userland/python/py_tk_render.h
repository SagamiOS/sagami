// tkinter rendering: widgets into the platform frame buffer.
#pragma once

// ---- rendering ----
static void py_tk_fill(int x, int y, int w, int h, unsigned int color) {
    if (py_tk_pixels == PY_NONE) return;
    for (int py = y; py < y + h; ++py) {
        if (py < 0 || py >= py_tk_frame_h) continue;
        for (int px = x; px < x + w; ++px) {
            if (px < 0 || px >= py_tk_frame_w) continue;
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

static void py_tk_draw_text(int x, int y, const char* text, int length,
                            unsigned int color) {
    if (py_tk_pixels == PY_NONE) return;
    int cursor_x = x;
    int cursor_y = y;
    int start = 0;
    for (int i = 0; i <= length; ++i) {
        if (i == length || text[i] == '\n') {
            sagami_font_draw_text(py_tk_pixels, py_tk_frame_w, py_tk_frame_h,
                                  cursor_x, cursor_y, text + start,
                                  i - start, color);
            cursor_y += SAGAMI_FONT_HEIGHT;
            start = i + 1;
        }
    }
}

static void py_tk_draw_widget(struct PyObj* obj);

static void py_tk_draw_children(struct PyObj* obj) {
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if ((child->gui_state & PY_TK_MAPPED) &&
            !(child->gui_state & PY_TK_DESTROYED)) {
            py_tk_draw_widget(child);
        }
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
        case PY_TK_FRAME: {
            unsigned int bg = py_tk_bg(obj, obj->gui_kind == PY_TK_ROOT
                                                ? PY_TK_BG : PY_TK_PANEL);
            if (obj->gui_kind == PY_TK_FRAME &&
                py_tk_opt_has(obj, "relief") &&
                !py_streq(py_tk_opt_str(obj, "relief", "flat"), "flat")) {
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
            break;
        }
        case PY_TK_LABEL: {
            if (py_tk_opt_has(obj, "bg") || py_tk_opt_has(obj, "background")) {
                py_tk_fill(x, y, w, h, py_tk_bg(obj, PY_TK_BG));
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
            unsigned int bg = py_tk_bg(obj, PY_TK_BUTTON_BG);
            if (!disabled && (obj->gui_state & PY_TK_PRESSED)) {
                bg = PY_TK_ACCENT;
            } else if (!disabled && (obj->gui_state & PY_TK_HOVER) &&
                       !py_tk_opt_has(obj, "bg")) {
                bg = PY_TK_BUTTON_HOVER;
            }
            py_tk_fill(x, y, w, h, bg);
            py_tk_border(x, y, w, h,
                         (obj->gui_state & PY_TK_FOCUSED) ? PY_TK_ACCENT
                                                          : PY_TK_BORDER);
            py_tk_draw_text(x + (w - tw) / 2, y + (h - th) / 2, text,
                            text_len,
                            (obj->gui_state & PY_TK_PRESSED) && !disabled
                                ? 0xFFFFFFFFu : fg);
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
            int visible = (w - 14) / SAGAMI_FONT_ADVANCE;
            int start = 0;
            if (obj->gui_cursor > visible) start = obj->gui_cursor - visible;
            if (start > shown_len) start = shown_len;
            int draw_len = shown_len - start;
            if (draw_len > visible) draw_len = visible;
            py_tk_draw_text(x + 7, y + (h - SAGAMI_FONT_HEIGHT) / 2,
                            shown + start, draw_len, fg);
            if ((obj->gui_state & PY_TK_FOCUSED) && !disabled) {
                int caret_x = x + 7 + (obj->gui_cursor - start) *
                                          SAGAMI_FONT_ADVANCE;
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
            py_tk_draw_text(x + 7, y + 6, shown, obj->length, fg);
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
                int visible = (h - 10) / SAGAMI_FONT_HEIGHT;
                int start = 0;
                if (obj->gui_cursor >= visible) {
                    start = obj->gui_cursor - visible + 1;
                }
                for (int i = 0; i < visible && start + i < rows.o->count; ++i) {
                    int index = start + i;
                    int ry = y + 5 + i * SAGAMI_FONT_HEIGHT;
                    if (index == obj->gui_cursor) {
                        py_tk_fill(x + 1, ry, w - 2, SAGAMI_FONT_HEIGHT,
                                   PY_TK_ACCENT);
                    }
                    PyValue row = py_to_str(rows.o->items[index]);
                    py_tk_draw_text(x + 7, ry, row.o->text, row.o->length,
                                    index == obj->gui_cursor ? 0xFFFFFFFFu
                                                             : fg);
                }
            }
            break;
        }
        case PY_TK_CANVAS: {
            py_tk_fill(x, y, w, h, py_tk_bg(obj, 0xFFFFFFFFu));
            py_tk_border(x, y, w, h, PY_TK_BORDER);
            if (obj->gui_items != PY_NONE) {
                PyValue items = *obj->gui_items;
                for (int i = 0; i < items.o->count; ++i) {
                    PyValue item = items.o->items[i];
                    if (item.type != PY_T_LIST || item.o->count < 8) continue;
                    const char* kind = item.o->items[0].o->text;
                    int x0 = (int)item.o->items[1].i;
                    int y0 = (int)item.o->items[2].i;
                    int x1 = (int)item.o->items[3].i;
                    int y1 = (int)item.o->items[4].i;
                    unsigned int fill = py_tk_color(item.o->items[5], 0);
                    unsigned int outline =
                        py_tk_color(item.o->items[6], 0xFF000000u);
                    int line_width = (int)item.o->items[7].i;
                    if (line_width < 1) line_width = 1;
                    int has_fill = item.o->items[5].type == PY_T_STR &&
                                   item.o->items[5].o->length > 0;
                    if (py_streq(kind, "line")) {
                        py_tk_line(x + x0, y + y0, x + x1, y + y1,
                                   has_fill ? fill : outline, line_width);
                    } else if (py_streq(kind, "rectangle")) {
                        int rx = x0 < x1 ? x0 : x1;
                        int ry = y0 < y1 ? y0 : y1;
                        int rw = x0 < x1 ? x1 - x0 : x0 - x1;
                        int rh = y0 < y1 ? y1 - y0 : y0 - y1;
                        if (has_fill) py_tk_fill(x + rx, y + ry, rw, rh, fill);
                        py_tk_border(x + rx, y + ry, rw, rh, outline);
                    } else if (py_streq(kind, "oval")) {
                        int rx = x0 < x1 ? x0 : x1;
                        int ry = y0 < y1 ? y0 : y1;
                        int rw = x0 < x1 ? x1 - x0 : x0 - x1;
                        int rh = y0 < y1 ? y1 - y0 : y0 - y1;
                        py_tk_oval(x + rx, y + ry, rw, rh, fill, outline,
                                   has_fill);
                    } else if (py_streq(kind, "text")) {
                        PyValue label = item.o->items[8];
                        if (label.type == PY_T_STR) {
                            py_tk_draw_text(x + x0, y + y0, label.o->text,
                                            label.o->length,
                                            has_fill ? fill : outline);
                        }
                    }
                }
            }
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
        py_tk_fill(x + w - 196, y + h - 44, 84, 30, PY_TK_BUTTON_BG);
        py_tk_border(x + w - 196, y + h - 44, 84, 30, PY_TK_BORDER);
        py_tk_draw_text(x + w - 196 + 30, y + h - 38, "Yes", 3, PY_TK_FG);
        py_tk_fill(x + w - 100, y + h - 44, 84, 30, PY_TK_BUTTON_BG);
        py_tk_border(x + w - 100, y + h - 44, 84, 30, PY_TK_BORDER);
        py_tk_draw_text(x + w - 100 + 33, y + h - 38, "No", 2, PY_TK_FG);
    } else {
        py_tk_fill(x + w - 100, y + h - 44, 84, 30, PY_TK_BUTTON_BG);
        py_tk_border(x + w - 100, y + h - 44, 84, 30, PY_TK_BORDER);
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
    py_tk_layout(py_tk_root, 0, 0, py_tk_frame_w, py_tk_frame_h);
    py_tk_fill(0, 0, py_tk_frame_w, py_tk_frame_h,
               py_tk_bg(py_tk_root, PY_TK_BG));
    py_tk_draw_widget(py_tk_root);
    py_tk_draw_dialog();
    if (py_platform != PY_NONE && py_platform->gui_present != PY_NONE) {
        py_platform->gui_present(py_platform->ctx);
    }
    py_tk_dirty = 0;
}
