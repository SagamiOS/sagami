// tkinter-compatible GUI module for the SagamiOS Python subset.
//
// Implements the practical core of the tkinter API (Tk, Label,
// Button, Entry, Text, Checkbutton, Radiobutton, Scale, Listbox,
// Frame, Canvas, StringVar/IntVar, pack/grid/place, bind, after,
// mainloop) on top of the platform GUI hooks, which present frames
// in a real desktop window. One root window exists at a time; see
// userland/python/README.md for the exact supported range.
//
// Widgets are PY_T_WIDGET values. Options live in the object's dict
// storage, children form a linked list, and rendering draws into the
// platform frame buffer with the shared bitmap font.
#pragma once

#include "../lib/sagami_font.h"

enum PyTkKind {
    PY_TK_ROOT = 1,
    PY_TK_FRAME,
    PY_TK_LABEL,
    PY_TK_BUTTON,
    PY_TK_ENTRY,
    PY_TK_TEXT,
    PY_TK_CHECK,
    PY_TK_RADIO,
    PY_TK_SCALE,
    PY_TK_LISTBOX,
    PY_TK_CANVAS,
    PY_TK_VAR,
    PY_TK_EVENT
};

enum {
    PY_TK_MAPPED = 1,
    PY_TK_DESTROYED = 2,
    PY_TK_CHECKED = 4,
    PY_TK_FOCUSED = 8,
    PY_TK_PRESSED = 16,
    PY_TK_HOVER = 32
};

// Theme: flat graphite matching the desktop suite.
#define PY_TK_BG 0xFF23262Du
#define PY_TK_PANEL 0xFF2B2F37u
#define PY_TK_BUTTON_BG 0xFF333945u
#define PY_TK_BUTTON_HOVER 0xFF3D4452u
#define PY_TK_BORDER 0xFF4A5262u
#define PY_TK_FG 0xFFECF0F4u
#define PY_TK_MUTED 0xFF9EA6B4u
#define PY_TK_ACCENT 0xFF5B8DEFu
#define PY_TK_ENTRY_BG 0xFF191C21u
#define PY_TK_DISABLED 0xFF6B7280u

static struct PyObj* py_tk_root;
static unsigned int* py_tk_pixels;
static int py_tk_frame_w;
static int py_tk_frame_h;
static int py_tk_dirty = 1;
static int py_tk_running;
static int py_tk_elapsed_ms;
static struct PyObj* py_tk_focus;
static struct PyObj* py_tk_hover;
static struct PyObj* py_tk_pressed_widget;
static int py_tk_pointer_x;
static int py_tk_pointer_y;
static int py_tk_pointer_buttons;
// Modal dialog (messagebox): 0 none, 1 info, 2 yes/no.
static int py_tk_dialog_kind;
static char py_tk_dialog_title[64];
static char py_tk_dialog_text[256];
static int py_tk_dialog_result;

struct PyTkTimer {
    int due_ms;
    PyValue callback;
    PyValue args; // tuple
    struct PyTkTimer* next;
};
static struct PyTkTimer* py_tk_timers;

static void py_tk_reset(void) {
    py_tk_root = PY_NONE;
    py_tk_pixels = PY_NONE;
    py_tk_frame_w = 0;
    py_tk_frame_h = 0;
    py_tk_dirty = 1;
    py_tk_running = 0;
    py_tk_elapsed_ms = 0;
    py_tk_focus = PY_NONE;
    py_tk_hover = PY_NONE;
    py_tk_pressed_widget = PY_NONE;
    py_tk_pointer_buttons = 0;
    py_tk_dialog_kind = 0;
    py_tk_timers = PY_NONE;
}

// ---- option helpers (dict storage on the widget object) ----
static PyValue py_tk_widget_value(struct PyObj* obj) {
    PyValue v;
    v.type = PY_T_WIDGET;
    v.i = 0;
    v.f = 0;
    v.o = obj;
    return v;
}

static int py_tk_opt_find(struct PyObj* obj, const char* name) {
    PyValue self = py_tk_widget_value(obj);
    return py_dict_find(self, py_str(name));
}

static PyValue py_tk_opt_get(struct PyObj* obj, const char* name) {
    int index = py_tk_opt_find(obj, name);
    if (index < 0) return py_none();
    return obj->dict_vals[index];
}

static int py_tk_opt_has(struct PyObj* obj, const char* name) {
    return py_tk_opt_find(obj, name) >= 0;
}

static void py_tk_opt_set(struct PyObj* obj, const char* name, PyValue value) {
    py_dict_set(py_tk_widget_value(obj), py_str(name), value);
}

static int py_tk_opt_int(struct PyObj* obj, const char* name, int fallback) {
    PyValue v = py_tk_opt_get(obj, name);
    if (py_is_number(v)) return (int)(v.type == PY_T_FLOAT ? v.f : (double)v.i);
    return fallback;
}

static const char* py_tk_opt_str(struct PyObj* obj, const char* name,
                                 const char* fallback) {
    PyValue v = py_tk_opt_get(obj, name);
    if (v.type == PY_T_STR) return v.o->text;
    return fallback;
}

static int py_tk_disabled(struct PyObj* obj) {
    return py_streq(py_tk_opt_str(obj, "state", "normal"), "disabled");
}

// ---- colors ----
static unsigned int py_tk_color(PyValue v, unsigned int fallback) {
    if (v.type != PY_T_STR || v.o->length == 0) return fallback;
    const char* s = v.o->text;
    if (s[0] == '#') {
        unsigned int value = 0;
        int digits = 0;
        for (int i = 1; s[i] != '\0' && digits < 6; ++i) {
            char c = s[i];
            int d;
            if (c >= '0' && c <= '9') d = c - '0';
            else if (c >= 'a' && c <= 'f') d = c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') d = c - 'A' + 10;
            else return fallback;
            value = value * 16u + (unsigned int)d;
            ++digits;
        }
        if (digits == 3) {
            unsigned int r = (value >> 8) & 0xF;
            unsigned int g = (value >> 4) & 0xF;
            unsigned int b = value & 0xF;
            return 0xFF000000u | (r * 17u << 16) | (g * 17u << 8) | b * 17u;
        }
        if (digits == 6) return 0xFF000000u | value;
        return fallback;
    }
    static const struct { const char* name; unsigned int color; } table[] = {
        {"black", 0xFF000000u}, {"white", 0xFFFFFFFFu},
        {"red", 0xFFFF3B30u}, {"green", 0xFF34C759u},
        {"blue", 0xFF0A84FFu}, {"yellow", 0xFFFFD60Au},
        {"orange", 0xFFFF9F0Au}, {"purple", 0xFFBF5AF2u},
        {"pink", 0xFFFF6482u}, {"cyan", 0xFF64D2FFu},
        {"magenta", 0xFFFF00FFu}, {"gray", 0xFF8E8E93u},
        {"grey", 0xFF8E8E93u}, {"lightgray", 0xFFD1D1D6u},
        {"darkgray", 0xFF48484Au}, {"brown", 0xFFA2845Eu},
        {"gold", 0xFFFFD700u}, {"silver", 0xFFC0C0C0u},
        {"navy", 0xFF000080u}, {"teal", 0xFF008080u},
        {"lime", 0xFF00FF00u}, {"maroon", 0xFF800000u},
        {"olive", 0xFF808000u}, {"aqua", 0xFF00FFFFu},
    };
    for (int i = 0; i < (int)(sizeof(table) / sizeof(table[0])); ++i) {
        // Case-insensitive compare.
        const char* a = s;
        const char* b = table[i].name;
        int equal = 1;
        while (*a != '\0' && *b != '\0') {
            char ca = *a >= 'A' && *a <= 'Z' ? (char)(*a - 'A' + 'a') : *a;
            if (ca != *b) equal = 0;
            ++a;
            ++b;
        }
        if (equal && *a == '\0' && *b == '\0') return table[i].color;
    }
    return fallback;
}

static unsigned int py_tk_bg(struct PyObj* obj, unsigned int fallback) {
    PyValue v = py_tk_opt_get(obj, "bg");
    if (v.type == PY_T_NONE) v = py_tk_opt_get(obj, "background");
    return py_tk_color(v, fallback);
}

static unsigned int py_tk_fg(struct PyObj* obj, unsigned int fallback) {
    PyValue v = py_tk_opt_get(obj, "fg");
    if (v.type == PY_T_NONE) v = py_tk_opt_get(obj, "foreground");
    return py_tk_color(v, fallback);
}

// ---- text helpers ----
static const char* py_tk_widget_text(struct PyObj* obj, int* length) {
    if (obj->gui_variable != PY_NONE &&
        obj->gui_variable->type == PY_T_WIDGET &&
        obj->gui_kind != PY_TK_CHECK && obj->gui_kind != PY_TK_RADIO &&
        obj->gui_kind != PY_TK_SCALE) {
        struct PyObj* var = obj->gui_variable->o;
        *length = var->length;
        return var->text != PY_NONE ? var->text : "";
    }
    PyValue v = py_tk_opt_get(obj, "text");
    if (v.type == PY_T_STR) {
        *length = v.o->length;
        return v.o->text;
    }
    *length = 0;
    return "";
}

static void py_tk_text_metrics(const char* text, int length, int* width,
                               int* height) {
    int max_line = 0;
    int line = 0;
    int lines = 1;
    for (int i = 0; i < length; ++i) {
        if (text[i] == '\n') {
            if (line > max_line) max_line = line;
            line = 0;
            ++lines;
        } else {
            ++line;
        }
    }
    if (line > max_line) max_line = line;
    *width = max_line * SAGAMI_FONT_ADVANCE;
    *height = lines * SAGAMI_FONT_HEIGHT;
}

// ---- requested size ----
static void py_tk_req_size(struct PyObj* obj, int* width, int* height);
static void py_tk_children_extent(struct PyObj* obj, int* width, int* height);

static void py_tk_req_size(struct PyObj* obj, int* width, int* height) {
    int text_len = 0;
    const char* text = py_tk_widget_text(obj, &text_len);
    int tw = 0;
    int th = 0;
    py_tk_text_metrics(text, text_len, &tw, &th);
    int w = 0;
    int h = 0;
    switch (obj->gui_kind) {
        case PY_TK_LABEL: {
            int chars = py_tk_opt_int(obj, "width", 0);
            int lines = py_tk_opt_int(obj, "height", 0);
            w = (chars > 0 ? chars * SAGAMI_FONT_ADVANCE : tw) + 8;
            h = (lines > 0 ? lines * SAGAMI_FONT_HEIGHT : th) + 6;
            break;
        }
        case PY_TK_BUTTON: {
            int chars = py_tk_opt_int(obj, "width", 0);
            w = (chars > 0 ? chars * SAGAMI_FONT_ADVANCE : tw) + 28;
            h = th + 14;
            if (h < 30) h = 30;
            break;
        }
        case PY_TK_ENTRY: {
            int chars = py_tk_opt_int(obj, "width", 20);
            w = chars * SAGAMI_FONT_ADVANCE + 14;
            h = 28;
            break;
        }
        case PY_TK_TEXT: {
            int chars = py_tk_opt_int(obj, "width", 40);
            int lines = py_tk_opt_int(obj, "height", 10);
            w = chars * SAGAMI_FONT_ADVANCE + 14;
            h = lines * SAGAMI_FONT_HEIGHT + 12;
            break;
        }
        case PY_TK_CHECK:
        case PY_TK_RADIO:
            w = tw + 30;
            h = th + 10;
            if (h < 26) h = 26;
            break;
        case PY_TK_SCALE: {
            int length = py_tk_opt_int(obj, "length", 160);
            if (py_streq(py_tk_opt_str(obj, "orient", "horizontal"),
                         "vertical")) {
                w = 44;
                h = length;
            } else {
                w = length;
                h = 40;
            }
            break;
        }
        case PY_TK_LISTBOX: {
            int chars = py_tk_opt_int(obj, "width", 20);
            int rows = py_tk_opt_int(obj, "height", 8);
            w = chars * SAGAMI_FONT_ADVANCE + 14;
            h = rows * SAGAMI_FONT_HEIGHT + 10;
            break;
        }
        case PY_TK_CANVAS:
            w = py_tk_opt_int(obj, "width", 200);
            h = py_tk_opt_int(obj, "height", 150);
            break;
        case PY_TK_FRAME:
        case PY_TK_ROOT: {
            py_tk_children_extent(obj, &w, &h);
            w += py_tk_opt_int(obj, "padx", 0) * 2;
            h += py_tk_opt_int(obj, "pady", 0) * 2;
            int fixed_w = py_tk_opt_int(obj, "width", 0);
            int fixed_h = py_tk_opt_int(obj, "height", 0);
            if (fixed_w > 0 && w < fixed_w) w = fixed_w;
            if (fixed_h > 0 && h < fixed_h) h = fixed_h;
            break;
        }
        default:
            w = 10;
            h = 10;
            break;
    }
    *width = w;
    *height = h;
}

// Natural size of the mapped children under pack/grid.
static void py_tk_children_extent(struct PyObj* obj, int* width, int* height) {
    int pack_w = 0;
    int pack_h = 0;
    int grid_w = 0;
    int grid_h = 0;
    int col_w[32];
    int row_h[32];
    for (int i = 0; i < 32; ++i) col_w[i] = row_h[i] = 0;
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED)) {
            continue;
        }
        const char* manager = py_tk_opt_str(child, "_manager", "pack");
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        cw += py_tk_opt_int(child, "_padx", 0) * 2;
        ch += py_tk_opt_int(child, "_pady", 0) * 2;
        if (py_streq(manager, "grid")) {
            int row = py_tk_opt_int(child, "_row", 0);
            int col = py_tk_opt_int(child, "_column", 0);
            int rowspan = py_tk_opt_int(child, "_rowspan", 1);
            int colspan = py_tk_opt_int(child, "_columnspan", 1);
            if (colspan <= 1 && col >= 0 && col < 32 && cw > col_w[col]) {
                col_w[col] = cw;
            }
            if (rowspan <= 1 && row >= 0 && row < 32 && ch > row_h[row]) {
                row_h[row] = ch;
            }
        } else if (py_streq(manager, "place")) {
            int px = py_tk_opt_int(child, "_x", 0) + cw;
            int py = py_tk_opt_int(child, "_y", 0) + ch;
            if (px > pack_w) pack_w = px;
            if (py > pack_h) pack_h = py;
        } else {
            const char* side = py_tk_opt_str(child, "_side", "top");
            if (py_streq(side, "left") || py_streq(side, "right")) {
                pack_w += cw;
                if (ch > pack_h) pack_h = ch;
            } else {
                pack_h += ch;
                if (cw > pack_w) pack_w = cw;
            }
        }
    }
    for (int i = 0; i < 32; ++i) {
        grid_w += col_w[i];
        grid_h += row_h[i];
    }
    *width = pack_w > grid_w ? pack_w : grid_w;
    *height = pack_h > grid_h ? pack_h : grid_h;
}

// ---- layout ----
static void py_tk_layout(struct PyObj* obj, int x, int y, int w, int h);

static void py_tk_layout_children(struct PyObj* obj, int x, int y, int w,
                                  int h) {
    // place
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED)) {
            continue;
        }
        if (!py_streq(py_tk_opt_str(child, "_manager", "pack"), "place")) {
            continue;
        }
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        int fixed_w = py_tk_opt_int(child, "_width", 0);
        int fixed_h = py_tk_opt_int(child, "_height", 0);
        if (fixed_w > 0) cw = fixed_w;
        if (fixed_h > 0) ch = fixed_h;
        double relx = 0;
        double rely = 0;
        PyValue rv = py_tk_opt_get(child, "_relx");
        if (py_is_number(rv)) relx = rv.type == PY_T_FLOAT ? rv.f : (double)rv.i;
        rv = py_tk_opt_get(child, "_rely");
        if (py_is_number(rv)) rely = rv.type == PY_T_FLOAT ? rv.f : (double)rv.i;
        int cx = x + py_tk_opt_int(child, "_x", 0) + (int)(relx * w);
        int cy = y + py_tk_opt_int(child, "_y", 0) + (int)(rely * h);
        const char* anchor = py_tk_opt_str(child, "_anchor", "nw");
        if (py_streq(anchor, "center")) {
            cx -= cw / 2;
            cy -= ch / 2;
        } else if (py_streq(anchor, "ne")) {
            cx -= cw;
        } else if (py_streq(anchor, "sw")) {
            cy -= ch;
        } else if (py_streq(anchor, "se")) {
            cx -= cw;
            cy -= ch;
        }
        py_tk_layout(child, cx, cy, cw, ch);
    }

    // pack: distribute leftover space to expanders along each axis.
    int total_req_h = 0;
    int total_req_w = 0;
    int expanders_v = 0;
    int expanders_h = 0;
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED) ||
            !py_streq(py_tk_opt_str(child, "_manager", "pack"), "pack")) {
            continue;
        }
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        cw += py_tk_opt_int(child, "_padx", 0) * 2;
        ch += py_tk_opt_int(child, "_pady", 0) * 2;
        const char* side = py_tk_opt_str(child, "_side", "top");
        int expand = py_tk_opt_int(child, "_expand", 0);
        if (py_streq(side, "left") || py_streq(side, "right")) {
            total_req_w += cw;
            if (expand) ++expanders_h;
        } else {
            total_req_h += ch;
            if (expand) ++expanders_v;
        }
    }
    int extra_v = expanders_v > 0 && h > total_req_h
                      ? (h - total_req_h) / expanders_v : 0;
    int extra_h = expanders_h > 0 && w > total_req_w
                      ? (w - total_req_w) / expanders_h : 0;
    int rx = x;
    int ry = y;
    int rw = w;
    int rh = h;
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED) ||
            !py_streq(py_tk_opt_str(child, "_manager", "pack"), "pack")) {
            continue;
        }
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        int padx = py_tk_opt_int(child, "_padx", 0);
        int pady = py_tk_opt_int(child, "_pady", 0);
        const char* side = py_tk_opt_str(child, "_side", "top");
        const char* fill = py_tk_opt_str(child, "_fill", "none");
        int expand = py_tk_opt_int(child, "_expand", 0);
        int parcel_x = rx;
        int parcel_y = ry;
        int parcel_w = rw;
        int parcel_h = rh;
        if (py_streq(side, "top")) {
            parcel_h = ch + pady * 2 + (expand ? extra_v : 0);
            if (parcel_h > rh) parcel_h = rh;
            ry += parcel_h;
            rh -= parcel_h;
        } else if (py_streq(side, "bottom")) {
            parcel_h = ch + pady * 2 + (expand ? extra_v : 0);
            if (parcel_h > rh) parcel_h = rh;
            parcel_y = ry + rh - parcel_h;
            rh -= parcel_h;
        } else if (py_streq(side, "left")) {
            parcel_w = cw + padx * 2 + (expand ? extra_h : 0);
            if (parcel_w > rw) parcel_w = rw;
            rx += parcel_w;
            rw -= parcel_w;
        } else { // right
            parcel_w = cw + padx * 2 + (expand ? extra_h : 0);
            if (parcel_w > rw) parcel_w = rw;
            parcel_x = rx + rw - parcel_w;
            rw -= parcel_w;
        }
        int inner_w = parcel_w - padx * 2;
        int inner_h = parcel_h - pady * 2;
        int final_w = cw;
        int final_h = ch;
        if (py_streq(fill, "x") || py_streq(fill, "both")) final_w = inner_w;
        if (py_streq(fill, "y") || py_streq(fill, "both")) final_h = inner_h;
        if (final_w > inner_w) final_w = inner_w;
        if (final_h > inner_h) final_h = inner_h;
        if (final_w < 0) final_w = 0;
        if (final_h < 0) final_h = 0;
        const char* anchor = py_tk_opt_str(child, "_anchor", "center");
        int cx = parcel_x + padx + (inner_w - final_w) / 2;
        int cy = parcel_y + pady + (inner_h - final_h) / 2;
        if (py_streq(anchor, "w") || py_streq(anchor, "nw") ||
            py_streq(anchor, "sw")) {
            cx = parcel_x + padx;
        }
        if (py_streq(anchor, "e") || py_streq(anchor, "ne") ||
            py_streq(anchor, "se")) {
            cx = parcel_x + padx + inner_w - final_w;
        }
        if (py_streq(anchor, "n") || py_streq(anchor, "nw") ||
            py_streq(anchor, "ne")) {
            cy = parcel_y + pady;
        }
        if (py_streq(anchor, "s") || py_streq(anchor, "sw") ||
            py_streq(anchor, "se")) {
            cy = parcel_y + pady + inner_h - final_h;
        }
        py_tk_layout(child, cx, cy, final_w, final_h);
    }

    // grid
    int col_w[32];
    int row_h[32];
    int col_x[32];
    int row_y[32];
    for (int i = 0; i < 32; ++i) col_w[i] = row_h[i] = 0;
    int has_grid = 0;
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED) ||
            !py_streq(py_tk_opt_str(child, "_manager", "pack"), "grid")) {
            continue;
        }
        has_grid = 1;
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        cw += py_tk_opt_int(child, "_padx", 0) * 2;
        ch += py_tk_opt_int(child, "_pady", 0) * 2;
        int row = py_tk_opt_int(child, "_row", 0);
        int col = py_tk_opt_int(child, "_column", 0);
        if (py_tk_opt_int(child, "_columnspan", 1) <= 1 && col >= 0 &&
            col < 32 && cw > col_w[col]) {
            col_w[col] = cw;
        }
        if (py_tk_opt_int(child, "_rowspan", 1) <= 1 && row >= 0 &&
            row < 32 && ch > row_h[row]) {
            row_h[row] = ch;
        }
    }
    if (!has_grid) return;
    int used_w = 0;
    int used_h = 0;
    int weight_w = 0;
    int weight_h = 0;
    for (int i = 0; i < 32; ++i) {
        used_w += col_w[i];
        used_h += row_h[i];
        char key[24];
        int pos = 0;
        const char* prefix = "_colweight_";
        while (prefix[pos] != '\0') { key[pos] = prefix[pos]; ++pos; }
        if (i >= 10) key[pos++] = (char)('0' + i / 10);
        key[pos++] = (char)('0' + i % 10);
        key[pos] = '\0';
        weight_w += py_tk_opt_int(obj, key, 0);
        pos = 0;
        prefix = "_rowweight_";
        while (prefix[pos] != '\0') { key[pos] = prefix[pos]; ++pos; }
        if (i >= 10) key[pos++] = (char)('0' + i / 10);
        key[pos++] = (char)('0' + i % 10);
        key[pos] = '\0';
        weight_h += py_tk_opt_int(obj, key, 0);
    }
    int cursor = x;
    for (int i = 0; i < 32; ++i) {
        col_x[i] = cursor;
        int extra = 0;
        if (weight_w > 0 && w > used_w) {
            char key[24];
            int pos = 0;
            const char* prefix = "_colweight_";
            while (prefix[pos] != '\0') { key[pos] = prefix[pos]; ++pos; }
            if (i >= 10) key[pos++] = (char)('0' + i / 10);
            key[pos++] = (char)('0' + i % 10);
            key[pos] = '\0';
            extra = (w - used_w) * py_tk_opt_int(obj, key, 0) / weight_w;
        }
        col_w[i] += extra;
        cursor += col_w[i];
    }
    cursor = y;
    for (int i = 0; i < 32; ++i) {
        row_y[i] = cursor;
        int extra = 0;
        if (weight_h > 0 && h > used_h) {
            char key[24];
            int pos = 0;
            const char* prefix = "_rowweight_";
            while (prefix[pos] != '\0') { key[pos] = prefix[pos]; ++pos; }
            if (i >= 10) key[pos++] = (char)('0' + i / 10);
            key[pos++] = (char)('0' + i % 10);
            key[pos] = '\0';
            extra = (h - used_h) * py_tk_opt_int(obj, key, 0) / weight_h;
        }
        row_h[i] += extra;
        cursor += row_h[i];
    }
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (!(child->gui_state & PY_TK_MAPPED) ||
            (child->gui_state & PY_TK_DESTROYED) ||
            !py_streq(py_tk_opt_str(child, "_manager", "pack"), "grid")) {
            continue;
        }
        int row = py_tk_opt_int(child, "_row", 0);
        int col = py_tk_opt_int(child, "_column", 0);
        int rowspan = py_tk_opt_int(child, "_rowspan", 1);
        int colspan = py_tk_opt_int(child, "_columnspan", 1);
        if (row < 0) row = 0;
        if (col < 0) col = 0;
        if (row > 31) row = 31;
        if (col > 31) col = 31;
        int cell_w = 0;
        int cell_h = 0;
        for (int i = 0; i < colspan && col + i < 32; ++i) cell_w += col_w[col + i];
        for (int i = 0; i < rowspan && row + i < 32; ++i) cell_h += row_h[row + i];
        int cw = 0;
        int ch = 0;
        py_tk_req_size(child, &cw, &ch);
        int padx = py_tk_opt_int(child, "_padx", 0);
        int pady = py_tk_opt_int(child, "_pady", 0);
        const char* sticky = py_tk_opt_str(child, "_sticky", "");
        int has_n = 0, has_s = 0, has_e = 0, has_w = 0;
        for (int i = 0; sticky[i] != '\0'; ++i) {
            if (sticky[i] == 'n') has_n = 1;
            if (sticky[i] == 's') has_s = 1;
            if (sticky[i] == 'e') has_e = 1;
            if (sticky[i] == 'w') has_w = 1;
        }
        int final_w = has_e && has_w ? cell_w - padx * 2 : cw;
        int final_h = has_n && has_s ? cell_h - pady * 2 : ch;
        int cx = col_x[col] + padx + (cell_w - padx * 2 - final_w) / 2;
        int cy = row_y[row] + pady + (cell_h - pady * 2 - final_h) / 2;
        if (has_w && !has_e) cx = col_x[col] + padx;
        if (has_e && !has_w) cx = col_x[col] + cell_w - padx - final_w;
        if (has_n && !has_s) cy = row_y[row] + pady;
        if (has_s && !has_n) cy = row_y[row] + cell_h - pady - final_h;
        py_tk_layout(child, cx, cy, final_w, final_h);
    }
}

static void py_tk_layout(struct PyObj* obj, int x, int y, int w, int h) {
    obj->gui_x = x;
    obj->gui_y = y;
    obj->gui_w = w;
    obj->gui_h = h;
    int padx = obj->gui_kind == PY_TK_FRAME || obj->gui_kind == PY_TK_ROOT
                   ? py_tk_opt_int(obj, "padx", 0) : 0;
    int pady = obj->gui_kind == PY_TK_FRAME || obj->gui_kind == PY_TK_ROOT
                   ? py_tk_opt_int(obj, "pady", 0) : 0;
    py_tk_layout_children(obj, x + padx, y + pady, w - padx * 2, h - pady * 2);
}

