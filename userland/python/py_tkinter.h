// tkinter-compatible GUI module for the SagamiOS Python subset.
//
// Implements the practical core of the tkinter API (Tk, Toplevel,
// Label, Button, Entry, Text, Checkbutton, Radiobutton, Scale,
// Listbox, Frame, Canvas, Menu, Scrollbar, PhotoImage/BitmapImage,
// StringVar/IntVar, pack/grid/place, bind, after, mainloop) on top
// of the platform GUI hooks, which present frames in a real desktop
// window. Toplevel windows are independent child windows drawn and
// hit-tested inside the single client frame; see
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
    PY_TK_EVENT,
    PY_TK_TOPLEVEL,
    PY_TK_MENU,
    PY_TK_SCROLLBAR,
    PY_TK_IMAGE
};

enum {
    PY_TK_MAPPED = 1,
    PY_TK_DESTROYED = 2,
    PY_TK_CHECKED = 4,
    PY_TK_FOCUSED = 8,
    PY_TK_PRESSED = 16,
    PY_TK_HOVER = 32,
    PY_TK_WITHDRAWN = 64
};

// Fixed chrome sizes inside the client frame.
#define PY_TK_TITLEBAR_H 28
#define PY_TK_MENUBAR_H 24
#define PY_TK_MENU_ITEM_H 22
#define PY_TK_MENU_SEP_H 9
#define PY_TK_SCROLLBAR_W 16
#define PY_TK_MAX_TOPLEVELS 32
#define PY_TK_MAX_OPEN_MENUS 4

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
static double py_tk_last_now_seconds;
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
// Active (frontmost focused) window: root or a toplevel.
static struct PyObj* py_tk_active_window;
// Widget holding an input grab (grab_set), or PY_NONE.
static struct PyObj* py_tk_grab_widget;
static int py_tk_z_counter;
// Open dropdown menus, level 0 is the one hanging from a menubar or
// posted with Menu.post; deeper levels are cascades.
struct PyTkOpenMenu {
    struct PyObj* menu;
    struct PyObj* window; // owning root/toplevel (menubar menus)
    int x;
    int y;
    int w;
    int h;
    int highlight; // item index or -1
};
static struct PyTkOpenMenu py_tk_open_menus[PY_TK_MAX_OPEN_MENUS];
static int py_tk_open_menu_count;
static int py_tk_menu_bar_index; // menubar entry that opened level 0
static int py_tk_menu_pressed_level;
static int py_tk_menu_pressed_index;
// Pointer drag state: 0 none, 1 move toplevel, 2 resize toplevel,
// 3 scrollbar thumb.
static struct PyObj* py_tk_drag_widget;
static int py_tk_drag_mode;
static int py_tk_drag_offset_x;
static int py_tk_drag_offset_y;
static int py_tk_press_consumed;
static int py_tk_scroll_notify_depth;

struct PyTkTimer {
    int id;
    int due_ms;
    PyValue callback;
    PyValue args; // tuple
    struct PyTkTimer* next;
};
static struct PyTkTimer* py_tk_timers;
static int py_tk_timer_next_id;

// Defined in py_tk_api.h; scroll notifications need it earlier.
static PyValue py_tk_invoke(PyValue callback, PyValue* args, int argc,
                            int line);

static void py_tk_reset(void) {
    py_tk_root = PY_NONE;
    py_tk_pixels = PY_NONE;
    py_tk_frame_w = 0;
    py_tk_frame_h = 0;
    py_tk_dirty = 1;
    py_tk_running = 0;
    py_tk_elapsed_ms = 0;
    py_tk_last_now_seconds = -1;
    py_tk_focus = PY_NONE;
    py_tk_hover = PY_NONE;
    py_tk_pressed_widget = PY_NONE;
    py_tk_pointer_buttons = 0;
    py_tk_dialog_kind = 0;
    py_tk_active_window = PY_NONE;
    py_tk_grab_widget = PY_NONE;
    py_tk_z_counter = 0;
    py_tk_open_menu_count = 0;
    py_tk_menu_bar_index = -1;
    py_tk_menu_pressed_level = -1;
    py_tk_menu_pressed_index = -1;
    py_tk_drag_widget = PY_NONE;
    py_tk_drag_mode = 0;
    py_tk_press_consumed = 0;
    py_tk_scroll_notify_depth = 0;
    py_tk_timers = PY_NONE;
    py_tk_timer_next_id = 0;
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

// Dict lookup by C string without allocating a key object: option
// access happens per frame and the arena is never freed.
static int py_tk_dict_find_cstr(PyValue dict, const char* name) {
    if (dict.type != PY_T_DICT && dict.type != PY_T_WIDGET) return -1;
    int length = py_str_len(name);
    for (int i = 0; i < dict.o->count; ++i) {
        PyValue key = dict.o->items[i];
        if (key.type == PY_T_STR && key.o->length == length &&
            py_slice_eq(key.o->text, length, name)) {
            return i;
        }
    }
    return -1;
}

static int py_tk_opt_find(struct PyObj* obj, const char* name) {
    return py_tk_dict_find_cstr(py_tk_widget_value(obj), name);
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
    int index = py_tk_opt_find(obj, name);
    if (index >= 0) {
        obj->dict_vals[index] = value;
        return;
    }
    py_dict_set(py_tk_widget_value(obj), py_str(name), value);
}

static int py_tk_opt_int(struct PyObj* obj, const char* name, int fallback) {
    PyValue v = py_tk_opt_get(obj, name);
    // pack(padx=(24, 24)) style tuples: use the first side; the
    // layout code applies it symmetrically.
    if ((v.type == PY_T_LIST || v.type == PY_T_TUPLE) &&
        v.o != PY_NONE && v.o->count > 0) {
        v = v.o->items[0];
    }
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

static double py_tk_parse_double(const char* text, int length) {
    double value = 0;
    double sign = 1;
    int i = 0;
    if (i < length && text[i] == '-') { sign = -1; ++i; }
    if (i < length && text[i] == '+') ++i;
    while (i < length && text[i] >= '0' && text[i] <= '9') {
        value = value * 10 + (text[i] - '0');
        ++i;
    }
    if (i < length && text[i] == '.') {
        double place = 0.1;
        ++i;
        while (i < length && text[i] >= '0' && text[i] <= '9') {
            value += (text[i] - '0') * place;
            place /= 10;
            ++i;
        }
    }
    return sign * value;
}

// Numeric argument that may arrive as a string (scrollbar commands
// pass fractions as strings, like Tk does).
static double py_tk_arg_double(PyValue value, double fallback) {
    if (py_is_number(value)) {
        return value.type == PY_T_FLOAT ? value.f : (double)value.i;
    }
    if (value.type == PY_T_STR) {
        return py_tk_parse_double(value.o->text, value.o->length);
    }
    return fallback;
}

static double py_tk_opt_double(struct PyObj* obj, const char* name,
                               double fallback) {
    PyValue v = py_tk_opt_get(obj, name);
    if (py_is_number(v)) return v.type == PY_T_FLOAT ? v.f : (double)v.i;
    return fallback;
}

static int py_tk_is_window(struct PyObj* obj) {
    return obj != PY_NONE &&
           (obj->gui_kind == PY_TK_ROOT || obj->gui_kind == PY_TK_TOPLEVEL);
}

// Kinds that never take part in pack/grid/place of their parent:
// toplevels float in the client frame, menus hang from a menubar or
// a cascade, images are not widgets.
static int py_tk_is_layout_child(struct PyObj* obj) {
    return obj->gui_kind != PY_TK_TOPLEVEL && obj->gui_kind != PY_TK_MENU &&
           obj->gui_kind != PY_TK_IMAGE && obj->gui_kind != PY_TK_VAR &&
           obj->gui_kind != PY_TK_EVENT;
}

static struct PyObj* py_tk_window_of(struct PyObj* obj) {
    for (struct PyObj* p = obj; p != PY_NONE; p = p->gui_parent) {
        if (py_tk_is_window(p)) return p;
    }
    return py_tk_root;
}

static int py_tk_is_descendant(struct PyObj* obj, struct PyObj* ancestor) {
    for (struct PyObj* p = obj; p != PY_NONE; p = p->gui_parent) {
        if (p == ancestor) return 1;
    }
    return 0;
}

static struct PyObj* py_tk_menubar_of(struct PyObj* window) {
    if (!py_tk_is_window(window)) return PY_NONE;
    PyValue v = py_tk_opt_get(window, "menu");
    if (v.type == PY_T_WIDGET && v.o->gui_kind == PY_TK_MENU &&
        !(v.o->gui_state & PY_TK_DESTROYED)) {
        return v.o;
    }
    return PY_NONE;
}

static int py_tk_titlebar_h(struct PyObj* obj) {
    if (obj->gui_kind != PY_TK_TOPLEVEL) return 0;
    if (py_tk_opt_int(obj, "_overrideredirect", 0)) return 0;
    return PY_TK_TITLEBAR_H;
}

static int py_tk_menubar_h(struct PyObj* obj) {
    return py_tk_menubar_of(obj) != PY_NONE ? PY_TK_MENUBAR_H : 0;
}

// Top inset of a window's client area (titlebar + menubar).
static int py_tk_window_inset(struct PyObj* obj) {
    return py_tk_titlebar_h(obj) + py_tk_menubar_h(obj);
}

static struct PyObj* py_tk_image_of(struct PyObj* obj) {
    PyValue v = py_tk_opt_get(obj, "image");
    if (v.type == PY_T_WIDGET && v.o->gui_kind == PY_TK_IMAGE &&
        !(v.o->gui_state & PY_TK_DESTROYED)) {
        return v.o;
    }
    return PY_NONE;
}

static int py_tk_image_w(struct PyObj* image) {
    return image != PY_NONE ? py_tk_opt_int(image, "_img_w", 0) : 0;
}

static int py_tk_image_h(struct PyObj* image) {
    return image != PY_NONE ? py_tk_opt_int(image, "_img_h", 0) : 0;
}

// Image pixels are packed R,G,B,A bytes in the object's text buffer
// (length = width * height * 4); alpha 0 is transparent.
static unsigned int py_tk_image_pixel(struct PyObj* image, int x, int y) {
    int w = py_tk_image_w(image);
    int h = py_tk_image_h(image);
    if (image == PY_NONE || image->text == PY_NONE || x < 0 || y < 0 ||
        x >= w || y >= h) {
        return 0;
    }
    const unsigned char* p =
        (const unsigned char*)image->text + (y * w + x) * 4;
    return ((unsigned int)p[3] << 24) | ((unsigned int)p[0] << 16) |
           ((unsigned int)p[1] << 8) | (unsigned int)p[2];
}

static void py_tk_image_set_pixel(struct PyObj* image, int x, int y,
                                  unsigned int argb) {
    int w = py_tk_image_w(image);
    int h = py_tk_image_h(image);
    if (image == PY_NONE || image->text == PY_NONE || x < 0 || y < 0 ||
        x >= w || y >= h) {
        return;
    }
    unsigned char* p = (unsigned char*)image->text + (y * w + x) * 4;
    p[0] = (unsigned char)(argb >> 16);
    p[1] = (unsigned char)(argb >> 8);
    p[2] = (unsigned char)argb;
    p[3] = (unsigned char)(argb >> 24);
}

// Collect live toplevels under obj (any depth), sorted back-to-front
// by their _z order. Returns the count written to out.
static void py_tk_collect_toplevels_into(struct PyObj* obj,
                                         struct PyObj** out, int* count) {
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        if (child->gui_state & PY_TK_DESTROYED) continue;
        if (child->gui_kind == PY_TK_TOPLEVEL) {
            if (*count < PY_TK_MAX_TOPLEVELS) out[(*count)++] = child;
        }
        py_tk_collect_toplevels_into(child, out, count);
    }
}

static int py_tk_collect_toplevels(struct PyObj** out) {
    int count = 0;
    if (py_tk_root != PY_NONE) {
        py_tk_collect_toplevels_into(py_tk_root, out, &count);
    }
    // Insertion sort by _z (few windows).
    for (int i = 1; i < count; ++i) {
        struct PyObj* item = out[i];
        int z = py_tk_opt_int(item, "_z", 0);
        int j = i - 1;
        while (j >= 0 && py_tk_opt_int(out[j], "_z", 0) > z) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = item;
    }
    return count;
}

static int py_tk_window_visible(struct PyObj* obj) {
    return obj != PY_NONE && (obj->gui_state & PY_TK_MAPPED) &&
           !(obj->gui_state & PY_TK_DESTROYED) &&
           !(obj->gui_state & PY_TK_WITHDRAWN);
}

static void py_tk_raise_window(struct PyObj* obj) {
    if (!py_tk_is_window(obj)) return;
    py_tk_opt_set(obj, "_z", py_int(++py_tk_z_counter));
    py_tk_active_window = obj;
    py_tk_dirty = 1;
}

// Close open dropdowns from the given level down (0 = all).
static void py_tk_close_menus(int from_level) {
    if (from_level < 0) from_level = 0;
    if (py_tk_open_menu_count > from_level) {
        py_tk_open_menu_count = from_level;
        py_tk_dirty = 1;
    }
    if (from_level == 0) {
        py_tk_menu_bar_index = -1;
        py_tk_menu_pressed_level = -1;
        py_tk_menu_pressed_index = -1;
    }
}

// ---- menu items ----
// A menu's gui_items list holds one list per entry:
// [type, label, command, submenu, state, accelerator, variable, value]
// type is "command"/"separator"/"cascade"/"checkbutton"/"radiobutton".
static int py_tk_menu_count(struct PyObj* menu) {
    if (menu == PY_NONE || menu->gui_items == PY_NONE) return 0;
    return menu->gui_items->o->count;
}

static PyValue py_tk_menu_item(struct PyObj* menu, int index) {
    return menu->gui_items->o->items[index];
}

static const char* py_tk_menu_item_type(PyValue item) {
    if (item.type != PY_T_LIST || item.o->count < 1 ||
        item.o->items[0].type != PY_T_STR) {
        return "";
    }
    return item.o->items[0].o->text;
}

static const char* py_tk_menu_item_label(PyValue item, int* length) {
    if (item.type != PY_T_LIST || item.o->count < 2 ||
        item.o->items[1].type != PY_T_STR) {
        *length = 0;
        return "";
    }
    *length = item.o->items[1].o->length;
    return item.o->items[1].o->text;
}

static int py_tk_menu_item_height(PyValue item) {
    return py_streq(py_tk_menu_item_type(item), "separator")
               ? PY_TK_MENU_SEP_H : PY_TK_MENU_ITEM_H;
}

static void py_tk_menu_size(struct PyObj* menu, int* width, int* height) {
    int w = 120;
    int h = 4;
    for (int i = 0; i < py_tk_menu_count(menu); ++i) {
        PyValue item = py_tk_menu_item(menu, i);
        int label_len = 0;
        const char* label = py_tk_menu_item_label(item, &label_len);
        int accel_w = 0;
        if (item.o->count > 5 && item.o->items[5].type == PY_T_STR) {
            accel_w = sagami_font_text_width(item.o->items[5].o->text,
                                             item.o->items[5].o->length);
        }
        int item_w = 28 + sagami_font_text_width(label, label_len) +
                     (accel_w > 0 ? 16 + accel_w : 0) +
                     (py_streq(py_tk_menu_item_type(item), "cascade") ? 14
                                                                      : 0);
        if (item_w > w) w = item_w;
        h += py_tk_menu_item_height(item);
    }
    *width = w;
    *height = h;
}

// Item index at local y inside a dropdown, or -1.
static int py_tk_menu_item_at(struct PyObj* menu, int local_y) {
    int y = 2;
    for (int i = 0; i < py_tk_menu_count(menu); ++i) {
        int h = py_tk_menu_item_height(py_tk_menu_item(menu, i));
        if (local_y >= y && local_y < y + h) return i;
        y += h;
    }
    return -1;
}

static int py_tk_menu_item_y(struct PyObj* menu, int index) {
    int y = 2;
    for (int i = 0; i < index && i < py_tk_menu_count(menu); ++i) {
        y += py_tk_menu_item_height(py_tk_menu_item(menu, i));
    }
    return y;
}

// Width of one menubar entry.
static int py_tk_menubar_entry_w(PyValue item) {
    if (py_streq(py_tk_menu_item_type(item), "separator")) return 10;
    int label_len = 0;
    const char* label = py_tk_menu_item_label(item, &label_len);
    return sagami_font_text_width(label, label_len) + 20;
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
            line += sagami_font_char_advance((unsigned char)text[i]);
        }
    }
    if (line > max_line) max_line = line;
    *width = max_line;
    *height = lines * SAGAMI_FONT_HEIGHT;
}

// ---- scrolling (Text / Listbox / Canvas / Entry) ----
// Offsets live in the _scroll_x/_scroll_y options, in lines/rows for
// Text and Listbox vertical, characters horizontally, and pixels for
// Canvas. Fractions follow the Tk convention: first/last of the
// visible part over the whole content.
static int py_tk_parse_ints(const char* text, int length, int* out,
                            int capacity) {
    int count = 0;
    int i = 0;
    while (i < length && count < capacity) {
        while (i < length &&
               (text[i] == ' ' || text[i] == '\t' || text[i] == ',')) {
            ++i;
        }
        if (i >= length) break;
        int sign = 1;
        if (text[i] == '-') { sign = -1; ++i; }
        else if (text[i] == '+') { ++i; }
        if (i >= length || text[i] < '0' || text[i] > '9') break;
        int value = 0;
        while (i < length && text[i] >= '0' && text[i] <= '9') {
            value = value * 10 + (text[i] - '0');
            ++i;
        }
        if (i < length && text[i] == '.') {
            ++i;
            while (i < length && text[i] >= '0' && text[i] <= '9') ++i;
        }
        out[count++] = sign * value;
    }
    return count;
}

// Canvas scroll region (x0, y0, x1, y1): the scrollregion option when
// set, otherwise the bounding box of the items.
static void py_tk_canvas_region(struct PyObj* obj, int region[4]) {
    region[0] = 0;
    region[1] = 0;
    region[2] = obj->gui_w > 0 ? obj->gui_w : 200;
    region[3] = obj->gui_h > 0 ? obj->gui_h : 150;
    PyValue v = py_tk_opt_get(obj, "scrollregion");
    if (v.type == PY_T_TUPLE || v.type == PY_T_LIST) {
        if (v.o->count >= 4) {
            for (int i = 0; i < 4; ++i) {
                if (py_is_number(v.o->items[i])) {
                    region[i] = (int)(v.o->items[i].type == PY_T_FLOAT
                                          ? v.o->items[i].f
                                          : (double)v.o->items[i].i);
                }
            }
            return;
        }
    } else if (v.type == PY_T_STR) {
        int parsed[4];
        if (py_tk_parse_ints(v.o->text, v.o->length, parsed, 4) == 4) {
            for (int i = 0; i < 4; ++i) region[i] = parsed[i];
            return;
        }
    }
    if (obj->gui_items == PY_NONE) return;
    PyValue items = *obj->gui_items;
    int have = 0;
    for (int i = 0; i < items.o->count; ++i) {
        PyValue item = items.o->items[i];
        if (item.type != PY_T_LIST || item.o->count < 5) continue;
        int coords[64];
        int coord_count = 0;
        if (item.o->count > 9 && item.o->items[9].type == PY_T_LIST &&
            py_streq(item.o->items[0].type == PY_T_STR
                         ? item.o->items[0].o->text : "",
                     "polygon")) {
            PyValue pts = item.o->items[9];
            for (int k = 0; k < pts.o->count && coord_count < 64; ++k) {
                coords[coord_count++] = (int)pts.o->items[k].i;
            }
        } else {
            for (int k = 0; k < 4; ++k) {
                coords[coord_count++] = (int)item.o->items[k + 1].i;
            }
            if (item.o->count > 9 && item.o->items[9].type == PY_T_WIDGET &&
                item.o->items[9].o->gui_kind == PY_TK_IMAGE) {
                coords[2] = coords[0] + py_tk_image_w(item.o->items[9].o);
                coords[3] = coords[1] + py_tk_image_h(item.o->items[9].o);
            }
        }
        for (int k = 0; k + 1 < coord_count; k += 2) {
            if (!have) {
                region[0] = region[2] = coords[k];
                region[1] = region[3] = coords[k + 1];
                have = 1;
            }
            if (coords[k] < region[0]) region[0] = coords[k];
            if (coords[k] > region[2]) region[2] = coords[k];
            if (coords[k + 1] < region[1]) region[1] = coords[k + 1];
            if (coords[k + 1] > region[3]) region[3] = coords[k + 1];
        }
    }
    if (have) {
        if (region[0] > 0) region[0] = 0;
        if (region[1] > 0) region[1] = 0;
    }
}

// Content size, visible size and clamped offset for one axis
// (0 = x, 1 = y) of a scrollable widget.
static void py_tk_view_metrics(struct PyObj* obj, int axis, int* total,
                               int* visible, int* offset) {
    int t = 1;
    int vis = 1;
    if (obj->gui_kind == PY_TK_TEXT) {
        const char* text = obj->text != PY_NONE ? obj->text : "";
        int lines = 1;
        int max_line = 0;
        int line = 0;
        for (int i = 0; i < obj->length; ++i) {
            if (text[i] == '\n') {
                if (line > max_line) max_line = line;
                line = 0;
                ++lines;
            } else {
                ++line;
            }
        }
        if (line > max_line) max_line = line;
        if (axis == 1) {
            t = lines;
            vis = (obj->gui_h - 12) / SAGAMI_FONT_HEIGHT;
            if (vis < 1) vis = py_tk_opt_int(obj, "height", 10);
        } else {
            t = max_line > 0 ? max_line : 1;
            vis = (obj->gui_w - 14) / SAGAMI_FONT_ADVANCE;
            if (vis < 1) vis = py_tk_opt_int(obj, "width", 40);
        }
    } else if (obj->gui_kind == PY_TK_LISTBOX) {
        PyValue rows = obj->gui_items != PY_NONE ? *obj->gui_items
                                                 : py_none();
        int count = rows.type == PY_T_LIST ? rows.o->count : 0;
        if (axis == 1) {
            t = count > 0 ? count : 1;
            vis = (obj->gui_h - 10) / SAGAMI_FONT_HEIGHT;
            if (vis < 1) vis = py_tk_opt_int(obj, "height", 8);
        } else {
            int max_len = 1;
            for (int i = 0; i < count; ++i) {
                PyValue row = rows.o->items[i];
                int row_len = row.type == PY_T_STR
                                  ? row.o->length
                                  : py_to_str(row).o->length;
                if (row_len > max_len) max_len = row_len;
            }
            t = max_len;
            vis = (obj->gui_w - 14) / SAGAMI_FONT_ADVANCE;
            if (vis < 1) vis = py_tk_opt_int(obj, "width", 20);
        }
    } else if (obj->gui_kind == PY_TK_CANVAS) {
        int region[4];
        py_tk_canvas_region(obj, region);
        if (axis == 1) {
            t = region[3] - region[1];
            vis = obj->gui_h > 2 ? obj->gui_h - 2
                                 : py_tk_opt_int(obj, "height", 150);
        } else {
            t = region[2] - region[0];
            vis = obj->gui_w > 2 ? obj->gui_w - 2
                                 : py_tk_opt_int(obj, "width", 200);
        }
        if (t < 1) t = 1;
    } else if (obj->gui_kind == PY_TK_ENTRY) {
        t = obj->length > 0 ? obj->length : 1;
        vis = (obj->gui_w - 14) / SAGAMI_FONT_ADVANCE;
        if (vis < 1) vis = py_tk_opt_int(obj, "width", 20);
    }
    if (vis < 1) vis = 1;
    int off = py_tk_opt_int(obj, axis == 1 ? "_scroll_y" : "_scroll_x", 0);
    int max_off = t > vis ? t - vis : 0;
    if (off < 0) off = 0;
    if (off > max_off) off = max_off;
    *total = t;
    *visible = vis;
    *offset = off;
}

static void py_tk_view_fractions(struct PyObj* obj, int axis, double* first,
                                 double* last) {
    int total = 1;
    int visible = 1;
    int offset = 0;
    py_tk_view_metrics(obj, axis, &total, &visible, &offset);
    *first = (double)offset / (double)total;
    *last = (double)(offset + visible) / (double)total;
    if (*last > 1.0) *last = 1.0;
    if (*first < 0.0) *first = 0.0;
}

static void py_tk_format_fraction(double value, char* buffer, int capacity) {
    int pos = 0;
    if (value < 0) value = 0;
    if (value > 1) value = 1;
    if (pos + 1 < capacity) buffer[pos++] = value >= 1.0 ? '1' : '0';
    if (pos + 1 < capacity) buffer[pos++] = '.';
    double frac = value - (double)(int)value;
    for (int i = 0; i < 6 && pos + 1 < capacity; ++i) {
        frac *= 10;
        int digit = (int)frac;
        if (digit > 9) digit = 9;
        buffer[pos++] = (char)('0' + digit);
        frac -= digit;
    }
    while (pos > 0 && buffer[pos - 1] == '0') --pos;
    if (pos > 0 && buffer[pos - 1] == '.') --pos;
    buffer[pos] = '\0';
}

// Tell the x/yscrollcommand (usually Scrollbar.set) the new fractions,
// but only when they actually changed since the last notification.
static void py_tk_notify_scroll(struct PyObj* obj, int axis, int line) {
    if (obj->gui_kind != PY_TK_TEXT && obj->gui_kind != PY_TK_LISTBOX &&
        obj->gui_kind != PY_TK_CANVAS && obj->gui_kind != PY_TK_ENTRY) {
        return;
    }
    double first = 0;
    double last = 1;
    py_tk_view_fractions(obj, axis, &first, &last);
    const char* first_key = axis == 1 ? "_notified_y_first"
                                      : "_notified_x_first";
    const char* last_key = axis == 1 ? "_notified_y_last" : "_notified_x_last";
    double old_first = py_tk_opt_double(obj, first_key, -1.0);
    double old_last = py_tk_opt_double(obj, last_key, -1.0);
    double df = first - old_first;
    double dl = last - old_last;
    if (df < 0) df = -df;
    if (dl < 0) dl = -dl;
    if (df < 0.0000005 && dl < 0.0000005) return;
    py_tk_opt_set(obj, first_key, py_float(first));
    py_tk_opt_set(obj, last_key, py_float(last));
    PyValue command = py_tk_opt_get(
        obj, axis == 1 ? "yscrollcommand" : "xscrollcommand");
    if (command.type != PY_T_FUNC && command.type != PY_T_BUILTIN) return;
    if (py_tk_scroll_notify_depth >= 4) return;
    char first_text[24];
    char last_text[24];
    py_tk_format_fraction(first, first_text, (int)sizeof(first_text));
    py_tk_format_fraction(last, last_text, (int)sizeof(last_text));
    PyValue args[2] = {py_str(first_text), py_str(last_text)};
    ++py_tk_scroll_notify_depth;
    py_tk_invoke(command, args, 2, line);
    --py_tk_scroll_notify_depth;
}

static void py_tk_notify_scroll_both(struct PyObj* obj, int line) {
    py_tk_notify_scroll(obj, 1, line);
    if (!py_error) py_tk_notify_scroll(obj, 0, line);
}

// Set the view offset (clamped) and notify the scrollbar.
static void py_tk_set_view_offset(struct PyObj* obj, int axis, int offset,
                                  int line) {
    int total = 1;
    int visible = 1;
    int current = 0;
    py_tk_view_metrics(obj, axis, &total, &visible, &current);
    int max_off = total > visible ? total - visible : 0;
    if (offset < 0) offset = 0;
    if (offset > max_off) offset = max_off;
    py_tk_opt_set(obj, axis == 1 ? "_scroll_y" : "_scroll_x",
                  py_int(offset));
    py_tk_dirty = 1;
    py_tk_notify_scroll(obj, axis, line);
}

// Sync every scrollable widget in the tree (called after layout, so a
// scrollbar thumb is right from the first frame).
static void py_tk_sync_scrollbars(struct PyObj* obj, int line) {
    if (obj == PY_NONE || (obj->gui_state & PY_TK_DESTROYED)) return;
    py_tk_notify_scroll_both(obj, line);
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        py_tk_sync_scrollbars(child, line);
        if (py_error) return;
    }
}

// Scrollbar thumb rectangle from its _first/_last fractions.
static void py_tk_scrollbar_thumb(struct PyObj* obj, int* tx, int* ty,
                                  int* tw, int* th) {
    int vertical = !py_streq(py_tk_opt_str(obj, "orient", "vertical"),
                             "horizontal");
    double first = py_tk_opt_double(obj, "_first", 0.0);
    double last = py_tk_opt_double(obj, "_last", 1.0);
    if (first < 0) first = 0;
    if (last > 1) last = 1;
    if (last < first) last = first;
    int arrow = 14;
    if (vertical) {
        int track_h = obj->gui_h - arrow * 2;
        if (track_h < 8) track_h = 8;
        int thumb_h = (int)(track_h * (last - first));
        if (thumb_h < 16) thumb_h = 16;
        if (thumb_h > track_h) thumb_h = track_h;
        *tx = obj->gui_x + 2;
        *tw = obj->gui_w - 4;
        *ty = obj->gui_y + arrow + (int)(track_h * first);
        // Keep the thumb inside the track even for tiny fractions.
        if (*ty + thumb_h > obj->gui_y + arrow + track_h) {
            *ty = obj->gui_y + arrow + track_h - thumb_h;
        }
        *th = thumb_h;
    } else {
        int track_w = obj->gui_w - arrow * 2;
        if (track_w < 8) track_w = 8;
        int thumb_w = (int)(track_w * (last - first));
        if (thumb_w < 16) thumb_w = 16;
        if (thumb_w > track_w) thumb_w = track_w;
        *ty = obj->gui_y + 2;
        *th = obj->gui_h - 4;
        *tx = obj->gui_x + arrow + (int)(track_w * first);
        if (*tx + thumb_w > obj->gui_x + arrow + track_w) {
            *tx = obj->gui_x + arrow + track_w - thumb_w;
        }
        *tw = thumb_w;
    }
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
        case PY_TK_LABEL:
        case PY_TK_BUTTON: {
            int chars = py_tk_opt_int(obj, "width", 0);
            int lines = py_tk_opt_int(obj, "height", 0);
            // Sizes measured from real PyQt6/Fusion: a push button
            // hints 80x25 (text + 16 wide, at least 80), a label 17
            // high (the font height). Tk buttons keep a little more
            // padding than Qt ones.
            const char* relief = py_tk_opt_str(obj, "relief", "");
            int qt_button = obj->gui_kind == PY_TK_BUTTON &&
                            relief[0] == 'q' && relief[1] == 't';
            int pad_w = obj->gui_kind == PY_TK_BUTTON
                            ? (qt_button ? 16 : 28) : 8;
            int pad_h = obj->gui_kind == PY_TK_BUTTON ? 8 : 0;
            w = (chars > 0 ? chars * SAGAMI_FONT_ADVANCE : tw) + pad_w;
            h = (obj->gui_kind == PY_TK_LABEL && lines > 0
                     ? lines * SAGAMI_FONT_HEIGHT : th) + pad_h;
            struct PyObj* image = py_tk_image_of(obj);
            if (image != PY_NONE) {
                int iw = py_tk_image_w(image);
                int ih = py_tk_image_h(image);
                const char* compound = py_tk_opt_str(obj, "compound", "none");
                if (text_len == 0 || py_streq(compound, "none") ||
                    py_streq(compound, "center")) {
                    // Image alone (center draws text over it).
                    w = iw + (obj->gui_kind == PY_TK_BUTTON ? 16 : 4);
                    h = ih + (obj->gui_kind == PY_TK_BUTTON ? 12 : 4);
                    if (chars > 0 && chars * SAGAMI_FONT_ADVANCE + pad_w > w) {
                        w = chars * SAGAMI_FONT_ADVANCE + pad_w;
                    }
                } else if (py_streq(compound, "left") ||
                           py_streq(compound, "right")) {
                    w = iw + tw + pad_w + 6;
                    h = (ih > th ? ih : th) + pad_h;
                } else { // top / bottom
                    w = (iw > tw ? iw : tw) + pad_w;
                    h = ih + th + pad_h + 4;
                }
            }
            if (obj->gui_kind == PY_TK_BUTTON && h < 25) h = 25;
            if (qt_button && w < 80) w = 80;
            break;
        }
        case PY_TK_SCROLLBAR: {
            int thickness = py_tk_opt_int(obj, "width", PY_TK_SCROLLBAR_W);
            if (thickness < 10) thickness = 10;
            if (py_streq(py_tk_opt_str(obj, "orient", "vertical"),
                         "horizontal")) {
                w = 120;
                h = thickness;
            } else {
                w = thickness;
                h = 120;
            }
            break;
        }
        case PY_TK_ENTRY: {
            int chars = py_tk_opt_int(obj, "width", 20);
            w = chars * SAGAMI_FONT_ADVANCE + 14;
            h = 25; // real QLineEdit/QComboBox hint height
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
            h = th + 5;
            if (h < 22) h = 22; // real QCheckBox hint height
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
        case PY_TK_ROOT:
        case PY_TK_TOPLEVEL: {
            py_tk_children_extent(obj, &w, &h);
            w += py_tk_opt_int(obj, "padx", 0) * 2;
            h += py_tk_opt_int(obj, "pady", 0) * 2;
            h += py_tk_window_inset(obj);
            int fixed_w = py_tk_opt_int(obj, "width", 0);
            int fixed_h = py_tk_opt_int(obj, "height", 0);
            if (fixed_w > 0 && w < fixed_w) w = fixed_w;
            if (fixed_h > 0 && h < fixed_h) h = fixed_h;
            break;
        }
        case PY_TK_IMAGE:
            w = py_tk_image_w(obj);
            h = py_tk_image_h(obj);
            break;
        case PY_TK_MENU:
            py_tk_menu_size(obj, &w, &h);
            break;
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
        if (!py_tk_is_layout_child(child) ||
            !(child->gui_state & PY_TK_MAPPED) ||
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
    int is_container = obj->gui_kind == PY_TK_FRAME ||
                       obj->gui_kind == PY_TK_ROOT ||
                       obj->gui_kind == PY_TK_TOPLEVEL;
    int padx = is_container ? py_tk_opt_int(obj, "padx", 0) : 0;
    int pady = is_container ? py_tk_opt_int(obj, "pady", 0) : 0;
    int inset = py_tk_window_inset(obj);
    int content_h = h - inset - pady * 2;
    if (content_h < 0) content_h = 0;
    py_tk_layout_children(obj, x + padx, y + inset + pady, w - padx * 2,
                          content_h);
}

// Position every visible toplevel inside the client frame. Size and
// position come from geometry() when set, else the requested size at
// the stored cascade position; both are clamped to the frame.
static void py_tk_layout_toplevels(void) {
    struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
    int count = py_tk_collect_toplevels(windows);
    for (int i = 0; i < count; ++i) {
        struct PyObj* win = windows[i];
        if (!py_tk_window_visible(win)) continue;
        int req_w = 0;
        int req_h = 0;
        py_tk_req_size(win, &req_w, &req_h);
        int w = py_tk_opt_int(win, "_geo_w", 0);
        int h = py_tk_opt_int(win, "_geo_h", 0);
        if (w <= 0) w = req_w;
        if (h <= 0) h = req_h;
        int min_w = py_tk_opt_int(win, "_min_w", 0);
        int min_h = py_tk_opt_int(win, "_min_h", 0);
        int max_w = py_tk_opt_int(win, "_max_w", 0);
        int max_h = py_tk_opt_int(win, "_max_h", 0);
        if (min_w > 0 && w < min_w) w = min_w;
        if (min_h > 0 && h < min_h) h = min_h;
        if (max_w > 0 && w > max_w) w = max_w;
        if (max_h > 0 && h > max_h) h = max_h;
        if (w < 120) w = 120;
        if (h < 80) h = 80;
        if (py_tk_frame_w > 0 && w > py_tk_frame_w) w = py_tk_frame_w;
        if (py_tk_frame_h > 0 && h > py_tk_frame_h) h = py_tk_frame_h;
        int x = py_tk_opt_int(win, "_geo_x", 40);
        int y = py_tk_opt_int(win, "_geo_y", 40);
        if (py_tk_opt_int(win, "_geo_from_right", 0) && py_tk_frame_w > 0) {
            x = py_tk_frame_w - w - x;
        }
        if (py_tk_opt_int(win, "_geo_from_bottom", 0) && py_tk_frame_h > 0) {
            y = py_tk_frame_h - h - y;
        }
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        if (py_tk_frame_w > 0 && x > py_tk_frame_w - 60) {
            x = py_tk_frame_w - 60;
        }
        if (py_tk_frame_h > 0 && y > py_tk_frame_h - PY_TK_TITLEBAR_H) {
            y = py_tk_frame_h - PY_TK_TITLEBAR_H;
        }
        py_tk_layout(win, x, y, w, h);
    }
}

