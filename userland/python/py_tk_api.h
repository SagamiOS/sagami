// tkinter API surface: constructors, methods, event dispatch and
// the main loop. Rendering and layout live in py_tk_render.h and
// py_tkinter.h.
#pragma once

static void py_tk_pump(int line);
static void py_tk_activate(struct PyObj* obj, int line);

static PyValue py_tk_invoke(PyValue callback, PyValue* args, int argc,
                            int line) {
    if (callback.type != PY_T_FUNC && callback.type != PY_T_BUILTIN) {
        return py_none();
    }
    PyValue result = py_call_value(callback, args, argc, PY_NONE, PY_NONE, 0,
                                   line);
    py_tk_dirty = 1;
    return result;
}

static PyValue py_tk_make_event(struct PyObj* widget, int x, int y,
                                const char* keysym, char ch, int num) {
    struct PyObj* obj = py_new_obj(PY_T_WIDGET);
    obj->gui_kind = PY_TK_EVENT;
    obj->gui_x = x;
    obj->gui_y = y;
    obj->gui_cursor = num;
    obj->gui_parent = widget;
    char text[2] = {ch, '\0'};
    obj->text = py_strndup(text, ch != '\0' ? 1 : 0);
    obj->length = ch != '\0' ? 1 : 0;
    int i = 0;
    while (keysym[i] != '\0' && i < 63) {
        obj->gui_title[i] = keysym[i];
        ++i;
    }
    obj->gui_title[i] = '\0';
    return py_tk_widget_value(obj);
}

// Kernel Key ordinal -> character / keysym (mirrors Ps2Keyboard).
static char py_tk_key_char(int code) {
    if (code >= 11 && code <= 36) return (char)('a' + code - 11);
    if (code >= 37 && code <= 62) return (char)('A' + code - 37);
    if (code >= 63 && code <= 72) return (char)('0' + code - 63);
    static const char punct[] = "/.,-=[];'\\`!@#$%^&*()_+{}:\"|<>?~";
    if (code >= 73 && code <= 104) return punct[code - 73];
    if (code == 7) return '\r';
    if (code == 8) return ' ';
    if (code == 9) return '\b';
    if (code == 10) return 27;
    return 0;
}

static const char* py_tk_key_name(int code, char* buffer) {
    switch (code) {
        case 3: return "Up";
        case 4: return "Down";
        case 5: return "Left";
        case 6: return "Right";
        case 7: return "Return";
        case 8: return "space";
        case 9: return "BackSpace";
        case 10: return "Escape";
        case 1: return "q";
        case 2: return "s";
        default: {
            char c = py_tk_key_char(code);
            buffer[0] = c != '\0' ? c : '?';
            buffer[1] = '\0';
            return buffer;
        }
    }
}

static void py_tk_set_var_text(struct PyObj* var, const char* text,
                               int length, int line);
static void py_tk_sync_entry_var(struct PyObj* entry) {
    if (entry->gui_variable != PY_NONE &&
        entry->gui_variable->type == PY_T_WIDGET) {
        struct PyObj* var = entry->gui_variable->o;
        var->text = py_strndup(entry->text != PY_NONE ? entry->text : "",
                               entry->length);
        var->length = entry->length;
    }
}

static void py_tk_set_var_text(struct PyObj* var, const char* text,
                               int length, int line) {
    var->text = py_strndup(text, length);
    var->length = length;
    py_tk_dirty = 1;
    if (var->gui_command != PY_NONE) {
        PyValue args[3] = {py_str(""), py_str(""), py_str("write")};
        py_tk_invoke(*var->gui_command, args, 3, line);
    }
}


static void py_tk_format_double(double value, char* buffer, int capacity) {
    if (value == (double)(py_i64)value) {
        py_format_int((py_i64)value, buffer, capacity);
        return;
    }
    int pos = 0;
    if (value < 0) {
        if (pos + 1 < capacity) buffer[pos++] = '-';
        value = -value;
    }
    py_i64 whole = (py_i64)value;
    char digits[32];
    py_format_int(whole, digits, (int)sizeof(digits));
    for (int i = 0; digits[i] != '\0' && pos + 1 < capacity; ++i) {
        buffer[pos++] = digits[i];
    }
    if (pos + 1 < capacity) buffer[pos++] = '.';
    double frac = value - (double)whole;
    for (int i = 0; i < 6 && pos + 1 < capacity; ++i) {
        frac *= 10;
        int digit = (int)frac;
        buffer[pos++] = (char)('0' + digit);
        frac -= digit;
    }
    while (pos > 0 && buffer[pos - 1] == '0') --pos;
    if (pos > 0 && buffer[pos - 1] == '.') --pos;
    buffer[pos] = '\0';
}

// ---- widget construction ----
static const char* const py_tk_known_options[] = {
    "text", "bg", "background", "fg", "foreground", "font", "width",
    "height", "command", "variable", "textvariable", "value", "onvalue",
    "offvalue", "state", "anchor", "justify", "padx", "pady", "relief",
    "bd", "borderwidth", "show", "orient", "from_", "to", "resolution",
    "length", "label", "showvalue", "selectmode", "wrap", "cursor",
    "activebackground", "activeforeground", "disabledforeground",
    "highlightthickness", "takefocus", "name", "class_", "screenName",
    "baseName", "useTk", "sync", "visual", "colormap", "container",
    "exportselection", "insertbackground", "selectbackground",
    "selectforeground", "troughcolor", "sliderlength", "tickinterval",
    "digits", "repeatdelay", "repeatinterval", "wraplength", "image",
    "compound", "underline", "default", "overrelief", "aspect",
    "xscrollcommand", "yscrollcommand", "setgrid", "spacing1",
    "spacing2", "spacing3", "tabs", "undo", "maxundo", "autoseparators",
    "inactiveselectbackground", "insertwidth", "insertborderwidth",
    "selectborderwidth", "activestyle", "listvariable", "confine",
    "closeenough", "scrollregion", "xscrollincrement", "yscrollincrement",
    "menu", "tearoff", "data", "file", "format", "maskdata", "maskfile",
    "gamma", "bitmap", "accelerator", "postcommand", "jump",
    "activeborderwidth", "borderwidth", "elementborderwidth",
    "activerelief", "offrelief", "indicatoron", "selectcolor",
    "selectimage", "tristateimage", "tristatevalue", "height",
};

static int py_tk_known_option(const char* name, int length) {
    for (int i = 0;
         i < (int)(sizeof(py_tk_known_options) / sizeof(py_tk_known_options[0]));
         ++i) {
        if (py_slice_eq(name, length, py_tk_known_options[i])) return 1;
    }
    return 0;
}

static void py_tk_apply_options(struct PyObj* obj, struct PyName* kw_names,
                                PyValue* kw_values, int kw_count, int line) {
    for (int i = 0; i < kw_count; ++i) {
        const char* name = kw_names[i].text;
        int length = kw_names[i].length;
        if (!py_tk_known_option(name, length)) {
            py_name_error("TclError", "unknown option \"-", name, length,
                          "\"", line);
            return;
        }
        PyValue value = kw_values[i];
        if (py_slice_eq(name, length, "command")) {
            PyValue* stored = (PyValue*)py_alloc((int)sizeof(PyValue));
            *stored = value;
            obj->gui_command = stored;
        } else if (py_slice_eq(name, length, "variable") ||
                   py_slice_eq(name, length, "textvariable")) {
            PyValue* stored = (PyValue*)py_alloc((int)sizeof(PyValue));
            *stored = value;
            obj->gui_variable = stored;
        } else {
            char key[40];
            int n = length < 39 ? length : 39;
            for (int k = 0; k < n; ++k) key[k] = name[k];
            key[n] = '\0';
            py_tk_opt_set(obj, key, value);
            if (py_slice_eq(name, length, "xscrollcommand")) {
                py_tk_opt_set(obj, "_notified_x_first", py_float(-1));
            }
            if (py_slice_eq(name, length, "yscrollcommand")) {
                py_tk_opt_set(obj, "_notified_y_first", py_float(-1));
            }
        }
    }
    // Recolour a bitmap when foreground/background change after load.
    if (obj->gui_kind == PY_TK_IMAGE && py_tk_image_w(obj) > 0) {
        unsigned int old_fg =
            (unsigned int)py_tk_opt_int(obj, "_bitmap_fg", 0);
        unsigned int old_bg =
            (unsigned int)py_tk_opt_int(obj, "_bitmap_bg", 0);
        unsigned int new_fg = py_tk_color(
            py_tk_opt_get(obj, "foreground"), old_fg);
        PyValue bg_value = py_tk_opt_get(obj, "background");
        unsigned int new_bg =
            bg_value.type == PY_T_NONE ? old_bg
                                       : py_tk_color(bg_value, old_bg);
        if (new_fg != old_fg || new_bg != old_bg) {
            for (int y = 0; y < py_tk_image_h(obj); ++y) {
                for (int x = 0; x < py_tk_image_w(obj); ++x) {
                    unsigned int pixel = py_tk_image_pixel(obj, x, y);
                    if (pixel == old_fg) {
                        py_tk_image_set_pixel(obj, x, y, new_fg);
                    } else if (pixel == old_bg) {
                        py_tk_image_set_pixel(obj, x, y, new_bg);
                    }
                }
            }
            py_tk_opt_set(obj, "_bitmap_fg", py_int((py_i64)new_fg));
            py_tk_opt_set(obj, "_bitmap_bg", py_int((py_i64)new_bg));
        }
    }
    py_tk_dirty = 1;
}

static PyValue py_tk_new_widget(int kind, PyValue* args, int argc,
                                struct PyName* kw_names, PyValue* kw_values,
                                int kw_count, int line) {
    struct PyObj* parent = PY_NONE;
    int first_option_arg = 0;
    if (argc > 0 && args[0].type == PY_T_WIDGET) {
        parent = args[0].o;
        first_option_arg = 1;
    }
    if (kind != PY_TK_ROOT && kind != PY_TK_VAR && kind != PY_TK_IMAGE &&
        parent == PY_NONE) {
        parent = py_tk_root;
    }
    if (kind == PY_TK_ROOT) {
        if (py_tk_root != PY_NONE &&
            !(py_tk_root->gui_state & PY_TK_DESTROYED)) {
            py_set_error("TclError",
                         "only one root window is supported", line);
            return py_none();
        }
    }
    if (kind == PY_TK_TOPLEVEL && py_tk_root == PY_NONE) {
        py_set_error("TclError", "Toplevel needs a root window first",
                     line);
        return py_none();
    }
    // A widget created inside a toplevel/menu belongs to that window;
    // a menu created with another menu as master is its submenu.
    if (parent != PY_NONE && parent->gui_kind == PY_TK_IMAGE) {
        parent = py_tk_root;
    }
    struct PyObj* obj = py_new_obj(PY_T_WIDGET);
    obj->gui_kind = kind;
    obj->items = (PyValue*)py_alloc((int)sizeof(PyValue) * 16);
    obj->dict_vals = (PyValue*)py_alloc((int)sizeof(PyValue) * 16);
    obj->capacity = 16;
    obj->count = 0;
    obj->text = py_strndup("", 0);
    obj->length = 0;
    obj->gui_cursor = kind == PY_TK_LISTBOX ? -1 : 0;
    if (kind == PY_TK_ROOT) {
        py_tk_root = obj;
        py_tk_active_window = obj;
        obj->gui_state |= PY_TK_MAPPED;
        const char* title = "tk";
        for (int i = 0; title[i] != '\0'; ++i) obj->gui_title[i] = title[i];
    } else if (parent != PY_NONE && kind != PY_TK_VAR) {
        obj->gui_parent = parent;
        // Images remember their master but are not child widgets.
        if (kind != PY_TK_IMAGE) {
            if (parent->gui_first_child == PY_NONE) {
                parent->gui_first_child = obj;
            } else {
                struct PyObj* tail = parent->gui_first_child;
                while (tail->gui_next != PY_NONE) tail = tail->gui_next;
                tail->gui_next = obj;
            }
        }
    }
    if (kind == PY_TK_TOPLEVEL) {
        // Visible immediately, cascaded from the previous toplevel.
        obj->gui_state |= PY_TK_MAPPED;
        const char* title = "tk";
        for (int i = 0; title[i] != '\0'; ++i) obj->gui_title[i] = title[i];
        struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
        int count = py_tk_collect_toplevels(windows);
        int slot = count > 0 ? count - 1 : 0;
        py_tk_opt_set(obj, "_geo_x", py_int(48 + (slot % 6) * 28));
        py_tk_opt_set(obj, "_geo_y", py_int(48 + (slot % 6) * 28));
        py_tk_raise_window(obj);
    }
    if (kind == PY_TK_SCROLLBAR) {
        py_tk_opt_set(obj, "_first", py_float(0));
        py_tk_opt_set(obj, "_last", py_float(1));
    }
    if (kind == PY_TK_LISTBOX || kind == PY_TK_CANVAS ||
        kind == PY_TK_MENU) {
        PyValue* items = (PyValue*)py_alloc((int)sizeof(PyValue));
        *items = py_new_seq(PY_T_LIST, 8);
        obj->gui_items = items;
    }
    (void)first_option_arg;
    py_tk_apply_options(obj, kw_names, kw_values, kw_count, line);
    if (py_error) return py_none();
    if (kind == PY_TK_SCALE) {
        double from = 0;
        PyValue v = py_tk_opt_get(obj, "from_");
        if (py_is_number(v)) from = v.type == PY_T_FLOAT ? v.f : (double)v.i;
        obj->range_start = (py_i64)from;
    }
    if (kind == PY_TK_VAR) {
        PyValue initial = py_tk_opt_get(obj, "value");
        if (initial.type != PY_T_NONE) {
            PyValue text = py_to_str(initial);
            obj->text = py_strndup(text.o->text, text.o->length);
            obj->length = text.o->length;
        }
    }
    py_tk_dirty = 1;
    return py_tk_widget_value(obj);
}

static PyValue py_tk_new_var(const char* vartype, PyValue* args, int argc,
                             struct PyName* kw_names, PyValue* kw_values,
                             int kw_count, int line) {
    (void)args;
    (void)argc;
    PyValue value = py_tk_new_widget(PY_TK_VAR, PY_NONE, 0, kw_names,
                                     kw_values, kw_count, line);
    if (py_error) return py_none();
    py_tk_opt_set(value.o, "_vartype", py_str(vartype));
    if (value.o->length == 0) {
        const char* initial = py_streq(vartype, "str") ? "" : "0";
        value.o->text = py_strndup(initial, py_str_len(initial));
        value.o->length = py_str_len(initial);
    }
    return value;
}

#include "py_tk_image.h"

// ---- module surface ----
static const char* const py_tk_constructors[] = {
    "Tk", "Frame", "LabelFrame", "Label", "Button", "Entry", "Text",
    "Checkbutton", "Radiobutton", "Scale", "Listbox", "Canvas",
    "StringVar", "IntVar", "DoubleVar", "BooleanVar", "Variable",
    "Scrollbar", "Menu", "Toplevel", "PhotoImage", "BitmapImage",
    "messagebox", "ttk", "mainloop", "TclError",
    "showinfo", "showerror", "showwarning", "askyesno", "askokcancel",
};

static int py_tk_module_has(const char* name, int length) {
    for (int i = 0;
         i < (int)(sizeof(py_tk_constructors) / sizeof(py_tk_constructors[0]));
         ++i) {
        if (py_slice_eq(name, length, py_tk_constructors[i])) return 1;
    }
    return 0;
}

static PyValue py_tk_module_constant(const char* name, int length, int* found) {
    *found = 1;
    if (py_slice_eq(name, length, "messagebox")) {
        return py_make_module("tkinter.messagebox", 18, 0);
    }
    if (py_slice_eq(name, length, "ttk")) {
        return py_make_module("tkinter.ttk", 11, 0);
    }
    static const struct { const char* name; const char* value; } strings[] = {
        {"END", "end"}, {"INSERT", "insert"}, {"ANCHOR", "anchor"},
        {"ALL", "all"}, {"LEFT", "left"}, {"RIGHT", "right"},
        {"TOP", "top"}, {"BOTTOM", "bottom"}, {"BOTH", "both"},
        {"X", "x"}, {"Y", "y"}, {"NONE", "none"}, {"NORMAL", "normal"},
        {"DISABLED", "disabled"}, {"ACTIVE", "active"},
        {"HORIZONTAL", "horizontal"}, {"VERTICAL", "vertical"},
        {"CENTER", "center"}, {"N", "n"}, {"S", "s"}, {"E", "e"},
        {"W", "w"}, {"NE", "ne"}, {"NW", "nw"}, {"SE", "se"},
        {"SW", "sw"}, {"SINGLE", "single"}, {"MULTIPLE", "multiple"},
        {"EXTENDED", "extended"}, {"BROWSE", "browse"},
        {"RAISED", "raised"}, {"SUNKEN", "sunken"}, {"FLAT", "flat"},
        {"GROOVE", "groove"}, {"RIDGE", "ridge"}, {"WORD", "word"},
        {"CHAR", "char"}, {"CURRENT", "current"}, {"SEL", "sel"},
        {"SEL_FIRST", "sel.first"}, {"SEL_LAST", "sel.last"},
        {"TclVersion", "8.6"}, {"TkVersion", "8.6"},
    };
    for (int i = 0; i < (int)(sizeof(strings) / sizeof(strings[0])); ++i) {
        if (py_slice_eq(name, length, strings[i].name)) {
            return py_str(strings[i].value);
        }
    }
    static const struct { const char* name; py_i64 value; } ints[] = {
        {"TRUE", 1}, {"FALSE", 0}, {"YES", 1}, {"NO", 0},
        {"ON", 1}, {"OFF", 0},
    };
    for (int i = 0; i < (int)(sizeof(ints) / sizeof(ints[0])); ++i) {
        if (py_slice_eq(name, length, ints[i].name)) {
            return py_int(ints[i].value);
        }
    }
    *found = 0;
    return py_none();
}

static int py_tk_star_import(struct PyEnv* env, int line) {
    PyValue module = py_make_module("tkinter", 7, line);
    if (py_error) return 0;
    for (int i = 0;
         i < (int)(sizeof(py_tk_constructors) / sizeof(py_tk_constructors[0]));
         ++i) {
        const char* name = py_tk_constructors[i];
        PyValue value;
        if (!py_get_attr(module, name, py_str_len(name), line, &value)) {
            py_clear_error();
            continue;
        }
        py_env_assign(env, name, py_str_len(name), value);
    }
    static const char* const constants[] = {
        "END", "INSERT", "LEFT", "RIGHT", "TOP", "BOTTOM", "BOTH", "X",
        "Y", "NORMAL", "DISABLED", "HORIZONTAL", "VERTICAL", "CENTER",
        "N", "S", "E", "W", "NE", "NW", "SE", "SW", "SINGLE", "MULTIPLE",
        "EXTENDED", "BROWSE", "RAISED", "SUNKEN", "FLAT", "GROOVE",
        "RIDGE", "WORD", "CHAR", "TRUE", "FALSE",
    };
    for (int i = 0; i < (int)(sizeof(constants) / sizeof(constants[0])); ++i) {
        PyValue value;
        if (py_get_attr(module, constants[i], py_str_len(constants[i]), line,
                        &value)) {
            py_env_assign(env, constants[i], py_str_len(constants[i]), value);
        } else {
            py_clear_error();
        }
    }
    return 1;
}

static PyValue py_tk_dialog(const char* name, PyValue* args, int argc,
                            struct PyName* kw_names, PyValue* kw_values,
                            int kw_count, int line);
static void py_tk_mainloop(int line);

static PyValue py_tk_call(const char* name, PyValue* args, int argc,
                          struct PyName* kw_names, PyValue* kw_values,
                          int kw_count, int line) {
    if (py_streq(name, "showinfo") || py_streq(name, "showerror") ||
        py_streq(name, "showwarning") || py_streq(name, "askyesno") ||
        py_streq(name, "askokcancel")) {
        return py_tk_dialog(name, args, argc, kw_names, kw_values, kw_count,
                            line);
    }
    if (py_streq(name, "mainloop")) {
        py_tk_mainloop(line);
        return py_none();
    }
    if (py_streq(name, "Tk")) {
        return py_tk_new_widget(PY_TK_ROOT, args, argc, kw_names, kw_values,
                                kw_count, line);
    }
    if (py_streq(name, "Toplevel")) {
        return py_tk_new_widget(PY_TK_TOPLEVEL, args, argc, kw_names,
                                kw_values, kw_count, line);
    }
    if (py_streq(name, "Menu")) {
        return py_tk_new_widget(PY_TK_MENU, args, argc, kw_names, kw_values,
                                kw_count, line);
    }
    if (py_streq(name, "Scrollbar")) {
        return py_tk_new_widget(PY_TK_SCROLLBAR, args, argc, kw_names,
                                kw_values, kw_count, line);
    }
    if (py_streq(name, "PhotoImage")) {
        return py_tk_new_image(0, args, argc, kw_names, kw_values, kw_count,
                               line);
    }
    if (py_streq(name, "BitmapImage")) {
        return py_tk_new_image(1, args, argc, kw_names, kw_values, kw_count,
                               line);
    }
    if (py_streq(name, "StringVar")) {
        return py_tk_new_var("str", args, argc, kw_names, kw_values, kw_count,
                             line);
    }
    if (py_streq(name, "IntVar")) {
        return py_tk_new_var("int", args, argc, kw_names, kw_values, kw_count,
                             line);
    }
    if (py_streq(name, "DoubleVar")) {
        return py_tk_new_var("double", args, argc, kw_names, kw_values,
                             kw_count, line);
    }
    if (py_streq(name, "BooleanVar")) {
        return py_tk_new_var("bool", args, argc, kw_names, kw_values,
                             kw_count, line);
    }
    if (py_streq(name, "Variable")) {
        return py_tk_new_var("str", args, argc, kw_names, kw_values, kw_count,
                             line);
    }
    static const struct { const char* name; int kind; } widgets[] = {
        {"Frame", PY_TK_FRAME}, {"LabelFrame", PY_TK_FRAME},
        {"Label", PY_TK_LABEL}, {"Button", PY_TK_BUTTON},
        {"Entry", PY_TK_ENTRY}, {"Text", PY_TK_TEXT},
        {"Checkbutton", PY_TK_CHECK}, {"Radiobutton", PY_TK_RADIO},
        {"Scale", PY_TK_SCALE}, {"Listbox", PY_TK_LISTBOX},
        {"Canvas", PY_TK_CANVAS},
    };
    for (int i = 0; i < (int)(sizeof(widgets) / sizeof(widgets[0])); ++i) {
        if (py_streq(name, widgets[i].name)) {
            return py_tk_new_widget(widgets[i].kind, args, argc, kw_names,
                                    kw_values, kw_count, line);
        }
    }
    py_name_error("AttributeError", "tkinter has no attribute '", name,
                  py_str_len(name), "'", line);
    return py_none();
}

static void py_tk_set_option(PyValue widget, PyValue key, PyValue value,
                             int line) {
    if (key.type != PY_T_STR) {
        py_set_error("TclError", "option name must be a string", line);
        return;
    }
    struct PyName name;
    name.text = key.o->text;
    name.length = key.o->length;
    py_tk_apply_options(widget.o, &name, &value, 1, line);
}

static PyValue py_tk_get_option(PyValue widget, PyValue key, int line) {
    if (key.type != PY_T_STR) {
        py_set_error("TclError", "option name must be a string", line);
        return py_none();
    }
    if (py_streq(key.o->text, "command") && widget.o->gui_command != PY_NONE) {
        return *widget.o->gui_command;
    }
    char name[40];
    int n = key.o->length < 39 ? key.o->length : 39;
    for (int i = 0; i < n; ++i) name[i] = key.o->text[i];
    name[n] = '\0';
    PyValue value = py_tk_opt_get(widget.o, name);
    if (value.type == PY_T_NONE) return py_str("");
    return value;
}

// ---- widget methods ----
static void py_tk_destroy_widget(struct PyObj* obj, int line) {
    if (obj == PY_NONE || (obj->gui_state & PY_TK_DESTROYED)) return;
    // Transient windows die with their master.
    struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
    int count = py_tk_collect_toplevels(windows);
    for (int i = 0; i < count; ++i) {
        PyValue transient = py_tk_opt_get(windows[i], "_transient");
        if (transient.type == PY_T_WIDGET && transient.o == obj &&
            windows[i] != obj && !py_tk_is_descendant(windows[i], obj)) {
            py_tk_destroy_widget(windows[i], line);
        }
    }
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        py_tk_destroy_widget(child, line);
    }
    obj->gui_state |= PY_TK_DESTROYED;
    obj->gui_state &= ~PY_TK_MAPPED;
    if (py_tk_focus != PY_NONE && py_tk_is_descendant(py_tk_focus, obj)) {
        py_tk_focus = PY_NONE;
    }
    if (py_tk_hover != PY_NONE && py_tk_is_descendant(py_tk_hover, obj)) {
        py_tk_hover = PY_NONE;
    }
    if (py_tk_pressed_widget != PY_NONE &&
        py_tk_is_descendant(py_tk_pressed_widget, obj)) {
        py_tk_pressed_widget = PY_NONE;
    }
    if (py_tk_grab_widget != PY_NONE &&
        py_tk_is_descendant(py_tk_grab_widget, obj)) {
        py_tk_grab_widget = PY_NONE;
    }
    if (py_tk_drag_widget != PY_NONE &&
        py_tk_is_descendant(py_tk_drag_widget, obj)) {
        py_tk_drag_widget = PY_NONE;
        py_tk_drag_mode = 0;
    }
    if (py_tk_active_window != PY_NONE &&
        py_tk_is_descendant(py_tk_active_window, obj)) {
        py_tk_active_window = py_tk_root != obj ? py_tk_root : PY_NONE;
    }
    for (int i = 0; i < py_tk_open_menu_count; ++i) {
        if (py_tk_is_descendant(py_tk_open_menus[i].menu, obj) ||
            (py_tk_open_menus[i].window != PY_NONE &&
             py_tk_is_descendant(py_tk_open_menus[i].window, obj))) {
            py_tk_close_menus(i);
            break;
        }
    }
    if (obj == py_tk_root) {
        py_tk_close_menus(0);
        py_tk_grab_widget = PY_NONE;
        py_tk_active_window = PY_NONE;
        py_tk_running = 0;
        if (py_platform != PY_NONE && py_platform->gui_close != PY_NONE &&
            py_tk_pixels != PY_NONE) {
            py_platform->gui_close(py_platform->ctx);
        }
        py_tk_pixels = PY_NONE;
        py_tk_root = PY_NONE;
    }
    py_tk_dirty = 1;
}

static void py_tk_set_focus(struct PyObj* obj) {
    if (py_tk_focus != PY_NONE) py_tk_focus->gui_state &= ~PY_TK_FOCUSED;
    py_tk_focus = obj;
    if (obj != PY_NONE) obj->gui_state |= PY_TK_FOCUSED;
    py_tk_dirty = 1;
}

static void py_tk_entry_set_text(struct PyObj* obj, const char* text,
                                 int length) {
    obj->text = py_strndup(text, length);
    obj->length = length;
    if (obj->gui_cursor > length) obj->gui_cursor = length;
    py_tk_sync_entry_var(obj);
    py_tk_dirty = 1;
}

static int py_tk_after(int delay_ms, PyValue callback, PyValue* args,
                       int argc) {
    struct PyTkTimer* timer =
        (struct PyTkTimer*)py_alloc((int)sizeof(struct PyTkTimer));
    timer->id = py_tk_timer_next_id++;
    timer->due_ms = py_tk_elapsed_ms + (delay_ms > 0 ? delay_ms : 0);
    timer->callback = callback;
    PyValue tuple = py_new_seq(PY_T_TUPLE, argc > 0 ? argc : 1);
    for (int i = 0; i < argc; ++i) py_seq_push(tuple, args[i]);
    timer->args = tuple;
    timer->next = py_tk_timers;
    py_tk_timers = timer;
    return timer->id;
}

static PyValue py_tk_timer_id_value(int id) {
    char buffer[32];
    char digits[16];
    int pos = 0;
    const char* prefix = "after#";
    while (prefix[pos] != '\0') {
        buffer[pos] = prefix[pos];
        ++pos;
    }
    py_format_int(id, digits, (int)sizeof(digits));
    for (int i = 0; digits[i] != '\0'; ++i) buffer[pos++] = digits[i];
    buffer[pos] = '\0';
    return py_str(buffer);
}

// Cancel one timer by the id after()/after_idle() returned.
// Returns 1 when a pending timer was removed.
static int py_tk_after_cancel(PyValue id_value) {
    int id = -1;
    if (py_is_number(id_value)) {
        id = (int)id_value.i;
    } else if (id_value.type == PY_T_STR) {
        const char* text = id_value.o->text;
        int i = 0;
        if (id_value.o->length > 6 && text[0] == 'a' && text[5] == '#') {
            i = 6;
        }
        int value = 0;
        int any = 0;
        while (i < id_value.o->length && text[i] >= '0' && text[i] <= '9') {
            value = value * 10 + (text[i] - '0');
            ++i;
            any = 1;
        }
        if (any && i == id_value.o->length) id = value;
    }
    if (id < 0) return 0;
    struct PyTkTimer** link = &py_tk_timers;
    while (*link != PY_NONE) {
        if ((*link)->id == id) {
            *link = (*link)->next;
            return 1;
        }
        link = &(*link)->next;
    }
    return 0;
}

static void py_tk_run_timers(int line) {
    struct PyTkTimer** link = &py_tk_timers;
    while (*link != PY_NONE) {
        struct PyTkTimer* timer = *link;
        if (timer->due_ms <= py_tk_elapsed_ms) {
            *link = timer->next;
            PyValue args[16];
            int argc = timer->args.o->count;
            if (argc > 16) argc = 16;
            for (int i = 0; i < argc; ++i) args[i] = timer->args.o->items[i];
            py_tk_invoke(timer->callback, args, argc, line);
            if (py_error) return;
        } else {
            link = &timer->next;
        }
    }
}


// Shared xview/yview implementation. Forms: () -> (first, last),
// ("moveto", fraction), ("scroll", n, "units"|"pages"), and the
// xview_moveto/yview_scroll style single-purpose variants.
static PyValue py_tk_view_method(struct PyObj* obj, int axis,
                                 const char* form, PyValue* args, int argc,
                                 int line) {
    int total = 1;
    int visible = 1;
    int offset = 0;
    py_tk_view_metrics(obj, axis, &total, &visible, &offset);
    const char* action = form;
    int arg_index = 0;
    if (action == PY_NONE) {
        if (argc == 0) {
            double first = 0;
            double last = 1;
            py_tk_view_fractions(obj, axis, &first, &last);
            PyValue out = py_new_seq(PY_T_TUPLE, 2);
            py_seq_push(out, py_float(first));
            py_seq_push(out, py_float(last));
            return out;
        }
        if (args[0].type == PY_T_STR) {
            action = args[0].o->text;
            arg_index = 1;
        } else if (py_is_number(args[0])) {
            // Canvas/Text also accept a bare fraction in some code.
            action = "moveto";
        }
    }
    if (action != PY_NONE && py_streq(action, "moveto")) {
        double fraction = argc > arg_index
                              ? py_tk_arg_double(args[arg_index], 0) : 0;
        int target = (int)(fraction * (double)total + 0.5);
        py_tk_set_view_offset(obj, axis, target, line);
        return py_none();
    }
    if (action != PY_NONE && py_streq(action, "scroll")) {
        int amount = argc > arg_index
                         ? (int)py_tk_arg_double(args[arg_index], 0) : 0;
        const char* unit = argc > arg_index + 1 &&
                                   args[arg_index + 1].type == PY_T_STR
                               ? args[arg_index + 1].o->text : "units";
        int step = amount;
        if (py_streq(unit, "pages")) {
            step = amount * (visible > 1 ? visible - 1 : 1);
        } else if (obj->gui_kind == PY_TK_CANVAS) {
            int increment = py_tk_opt_int(
                obj, axis == 1 ? "yscrollincrement" : "xscrollincrement", 0);
            if (increment > 0) step = amount * increment;
        }
        py_tk_set_view_offset(obj, axis, offset + step, line);
        return py_none();
    }
    py_set_error("TclError", "bad view action", line);
    return py_none();
}

// Ask a scrollbar's command to move, or move its thumb directly when
// it has no command (standalone scrollbar).
static void py_tk_scrollbar_command(struct PyObj* obj, const char* action,
                                    double amount, const char* unit,
                                    int line) {
    if (obj->gui_command != PY_NONE &&
        (obj->gui_command->type == PY_T_FUNC ||
         obj->gui_command->type == PY_T_BUILTIN)) {
        char amount_text[32];
        if (py_streq(action, "moveto")) {
            py_tk_format_fraction(amount, amount_text,
                                  (int)sizeof(amount_text));
            PyValue args[2] = {py_str("moveto"), py_str(amount_text)};
            py_tk_invoke(*obj->gui_command, args, 2, line);
        } else {
            py_format_int((py_i64)amount, amount_text,
                          (int)sizeof(amount_text));
            PyValue args[3] = {py_str("scroll"), py_str(amount_text),
                               py_str(unit)};
            py_tk_invoke(*obj->gui_command, args, 3, line);
        }
        return;
    }
    double first = py_tk_opt_double(obj, "_first", 0);
    double last = py_tk_opt_double(obj, "_last", 1);
    double size = last - first;
    if (py_streq(action, "moveto")) {
        first = amount;
    } else if (py_streq(unit, "pages")) {
        first += amount * (size > 0.05 ? size : 0.1);
    } else {
        first += amount * 0.05;
    }
    if (first < 0) first = 0;
    if (first > 1.0 - size) first = 1.0 - size;
    if (first < 0) first = 0;
    py_tk_opt_set(obj, "_first", py_float(first));
    py_tk_opt_set(obj, "_last", py_float(first + size));
    py_tk_dirty = 1;
}

// ---- menu entries ----
static PyValue py_tk_menu_make_item(const char* type,
                                    struct PyName* kw_names,
                                    PyValue* kw_values, int kw_count) {
    PyValue item = py_new_seq(PY_T_LIST, 8);
    PyValue label = py_str("");
    PyValue command = py_none();
    PyValue submenu = py_none();
    PyValue state = py_str("normal");
    PyValue accelerator = py_str("");
    PyValue variable = py_none();
    PyValue value = py_none();
    py_kw_find(kw_names, kw_values, kw_count, "label", &label);
    py_kw_find(kw_names, kw_values, kw_count, "command", &command);
    py_kw_find(kw_names, kw_values, kw_count, "menu", &submenu);
    py_kw_find(kw_names, kw_values, kw_count, "state", &state);
    py_kw_find(kw_names, kw_values, kw_count, "accelerator", &accelerator);
    py_kw_find(kw_names, kw_values, kw_count, "variable", &variable);
    if (!py_kw_find(kw_names, kw_values, kw_count, "value", &value)) {
        py_kw_find(kw_names, kw_values, kw_count, "onvalue", &value);
    }
    py_seq_push(item, py_str(type));
    py_seq_push(item, label.type == PY_T_STR ? label : py_to_str(label));
    py_seq_push(item, command);
    py_seq_push(item, submenu);
    py_seq_push(item, state);
    py_seq_push(item, accelerator.type == PY_T_STR ? accelerator
                                                  : py_str(""));
    py_seq_push(item, variable);
    py_seq_push(item, value);
    return item;
}

static void py_tk_menu_add(struct PyObj* menu, const char* type, int at,
                           struct PyName* kw_names, PyValue* kw_values,
                           int kw_count) {
    PyValue item = py_tk_menu_make_item(type, kw_names, kw_values, kw_count);
    PyValue items = *menu->gui_items;
    if (at < 0 || at >= items.o->count) {
        py_seq_push(items, item);
    } else {
        PyValue out = py_new_seq(PY_T_LIST, items.o->count + 1);
        for (int i = 0; i < at; ++i) py_seq_push(out, items.o->items[i]);
        py_seq_push(out, item);
        for (int i = at; i < items.o->count; ++i) {
            py_seq_push(out, items.o->items[i]);
        }
        items.o->items = out.o->items;
        items.o->count = out.o->count;
        items.o->capacity = out.o->capacity;
    }
    py_tk_dirty = 1;
}

// Resolve a menu index argument (int, "end", "last", label text).
static int py_tk_menu_index(struct PyObj* menu, PyValue value) {
    int count = py_tk_menu_count(menu);
    if (py_is_number(value)) {
        int index = (int)value.i;
        return index >= 0 && index < count ? index : -1;
    }
    if (value.type == PY_T_STR) {
        if (py_streq(value.o->text, "end") ||
            py_streq(value.o->text, "last")) {
            return count - 1;
        }
        if (py_streq(value.o->text, "none")) return -1;
        for (int i = 0; i < count; ++i) {
            int label_len = 0;
            const char* label =
                py_tk_menu_item_label(py_tk_menu_item(menu, i), &label_len);
            if (label_len == value.o->length &&
                py_slice_eq(label, label_len, value.o->text)) {
                return i;
            }
        }
    }
    return -1;
}

static int py_tk_menu_item_disabled(PyValue item) {
    return item.type == PY_T_LIST && item.o->count > 4 &&
           item.o->items[4].type == PY_T_STR &&
           py_streq(item.o->items[4].o->text, "disabled");
}

// Run one menu entry (command/checkbutton/radiobutton). Cascades and
// separators do nothing here; opening cascades is event handling.
static void py_tk_menu_invoke_item(struct PyObj* menu, int index, int line) {
    if (index < 0 || index >= py_tk_menu_count(menu)) return;
    PyValue item = py_tk_menu_item(menu, index);
    const char* type = py_tk_menu_item_type(item);
    if (py_tk_menu_item_disabled(item)) return;
    if (py_streq(type, "checkbutton") && item.o->count > 6 &&
        item.o->items[6].type == PY_T_WIDGET) {
        struct PyObj* var = item.o->items[6].o;
        int checked = var->length > 0 &&
                      !(var->length == 1 && var->text[0] == '0');
        PyValue on = item.o->count > 7 && item.o->items[7].type != PY_T_NONE
                         ? item.o->items[7] : py_int(1);
        PyValue text = py_to_str(checked ? py_int(0) : on);
        py_tk_set_var_text(var, text.o->text, text.o->length, line);
    } else if (py_streq(type, "radiobutton") && item.o->count > 7 &&
               item.o->items[6].type == PY_T_WIDGET) {
        struct PyObj* var = item.o->items[6].o;
        PyValue text = py_to_str(item.o->items[7]);
        py_tk_set_var_text(var, text.o->text, text.o->length, line);
    }
    if (item.o->count > 2 &&
        (item.o->items[2].type == PY_T_FUNC ||
         item.o->items[2].type == PY_T_BUILTIN)) {
        py_tk_invoke(item.o->items[2], PY_NONE, 0, line);
    }
    py_tk_dirty = 1;
}

// Text index ("1.0", "end", "insert", int offset) -> byte offset.
static int py_tk_text_index(struct PyObj* obj, PyValue value) {
    if (py_is_number(value)) {
        int at = (int)value.i;
        if (at < 0) at = 0;
        if (at > obj->length) at = obj->length;
        return at;
    }
    if (value.type != PY_T_STR) return obj->length;
    const char* text = value.o->text;
    if (py_streq(text, "end")) return obj->length;
    if (py_streq(text, "insert")) {
        int at = obj->gui_cursor;
        if (at < 0) at = 0;
        if (at > obj->length) at = obj->length;
        return at;
    }
    int numbers[2] = {1, 0};
    {
        int i = 0;
        int any = 0;
        int line_value = 0;
        while (i < value.o->length && text[i] >= '0' && text[i] <= '9') {
            line_value = line_value * 10 + (text[i] - '0');
            ++i;
            any = 1;
        }
        if (!any) return obj->length;
        numbers[0] = line_value;
        if (i < value.o->length && text[i] == '.') {
            ++i;
            int col_value = 0;
            while (i < value.o->length && text[i] >= '0' &&
                   text[i] <= '9') {
                col_value = col_value * 10 + (text[i] - '0');
                ++i;
            }
            numbers[1] = col_value;
        }
    }
    int target_line = numbers[0] > 0 ? numbers[0] - 1 : 0;
    int target_col = numbers[1] > 0 ? numbers[1] : 0;
    const char* body = obj->text != PY_NONE ? obj->text : "";
    int line_no = 0;
    int i = 0;
    while (i < obj->length && line_no < target_line) {
        if (body[i] == '\n') ++line_no;
        ++i;
    }
    int col = 0;
    while (i < obj->length && col < target_col && body[i] != '\n') {
        ++i;
        ++col;
    }
    return i;
}

static PyValue py_tk_call_method(PyValue self, const char* name, PyValue* args,
                                 int argc, struct PyName* kw_names,
                                 PyValue* kw_values, int kw_count, int line) {
    struct PyObj* obj = self.o;
    // Variable get/set/trace.
    if (obj->gui_kind == PY_TK_VAR) {
        if (py_streq(name, "get")) {
            const char* vartype = py_tk_opt_str(obj, "_vartype", "str");
            if (py_streq(vartype, "int")) {
                return py_int((py_i64)py_tk_parse_double(
                    obj->text != PY_NONE ? obj->text : "", obj->length));
            }
            if (py_streq(vartype, "double")) {
                return py_float(py_tk_parse_double(
                    obj->text != PY_NONE ? obj->text : "", obj->length));
            }
            if (py_streq(vartype, "bool")) {
                return py_bool(obj->length > 0 &&
                               !(obj->length == 1 && obj->text[0] == '0'));
            }
            return py_strn(obj->text != PY_NONE ? obj->text : "", obj->length);
        }
        if (py_streq(name, "set")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue text = py_to_str(args[0]);
            py_tk_set_var_text(obj, text.o->text, text.o->length, line);
            return py_none();
        }
        if (py_streq(name, "trace_add") || py_streq(name, "trace")) {
            PyValue callback = py_none();
            if (argc >= 2) callback = args[1];
            PyValue kw;
            if (py_kw_find(kw_names, kw_values, kw_count, "callback", &kw)) {
                callback = kw;
            }
            PyValue* stored = (PyValue*)py_alloc((int)sizeof(PyValue));
            *stored = callback;
            obj->gui_command = stored;
            return py_str("trace");
        }
        py_name_error("AttributeError", "variable has no method '", name,
                      py_str_len(name), "'", line);
        return py_none();
    }
    if (obj->gui_kind == PY_TK_EVENT) {
        py_name_error("AttributeError", "event has no method '", name,
                      py_str_len(name), "'", line);
        return py_none();
    }

    // Images.
    if (obj->gui_kind == PY_TK_IMAGE) {
        if (py_streq(name, "width")) return py_int(py_tk_image_w(obj));
        if (py_streq(name, "height")) return py_int(py_tk_image_h(obj));
        if (py_streq(name, "type")) {
            return py_str(py_tk_opt_str(obj, "_image_kind", "photo"));
        }
        if (py_streq(name, "subsample") || py_streq(name, "zoom")) {
            int x = argc > 0 ? (int)py_tk_arg_double(args[0], 1) : 1;
            int y = argc > 1 ? (int)py_tk_arg_double(args[1], x) : x;
            if (py_streq(name, "subsample")) {
                return py_tk_image_transform(obj, 1, 1, x, y, line);
            }
            return py_tk_image_transform(obj, x, y, 1, 1, line);
        }
        if (py_streq(name, "copy")) {
            return py_tk_image_transform(obj, 1, 1, 1, 1, line);
        }
        if (py_streq(name, "blank")) {
            for (int i = 0; i < obj->length; ++i) obj->text[i] = 0;
            py_tk_dirty = 1;
            return py_none();
        }
        if (py_streq(name, "get")) {
            int x = argc > 0 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int y = argc > 1 ? (int)py_tk_arg_double(args[1], 0) : 0;
            unsigned int pixel = py_tk_image_pixel(obj, x, y);
            PyValue out = py_new_seq(PY_T_TUPLE, 3);
            py_seq_push(out, py_int((pixel >> 16) & 0xFF));
            py_seq_push(out, py_int((pixel >> 8) & 0xFF));
            py_seq_push(out, py_int(pixel & 0xFF));
            return out;
        }
        if (py_streq(name, "put")) {
            // put(color, (x, y)) or put(color, to=(x, y)).
            if (argc >= 1) {
                unsigned int color = py_tk_color(args[0], 0xFF000000u);
                int x = 0;
                int y = 0;
                PyValue to;
                PyValue where = py_none();
                if (argc >= 2) where = args[1];
                if (py_kw_find(kw_names, kw_values, kw_count, "to", &to)) {
                    where = to;
                }
                if ((where.type == PY_T_TUPLE || where.type == PY_T_LIST) &&
                    where.o->count >= 2) {
                    x = (int)py_tk_arg_double(where.o->items[0], 0);
                    y = (int)py_tk_arg_double(where.o->items[1], 0);
                }
                py_tk_image_set_pixel(obj, x, y, color);
                py_tk_dirty = 1;
            }
            return py_none();
        }
        if (py_streq(name, "config") || py_streq(name, "configure")) {
            py_tk_apply_options(obj, kw_names, kw_values, kw_count, line);
            return py_none();
        }
        if (py_streq(name, "cget")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_STR &&
                py_streq(args[0].o->text, "width")) {
                return py_int(py_tk_image_w(obj));
            }
            if (args[0].type == PY_T_STR &&
                py_streq(args[0].o->text, "height")) {
                return py_int(py_tk_image_h(obj));
            }
            return py_tk_get_option(self, args[0], line);
        }
        py_name_error("AttributeError", "image has no method '", name,
                      py_str_len(name), "'", line);
        return py_none();
    }
    // Menus.
    if (obj->gui_kind == PY_TK_MENU) {
        static const struct { const char* method; const char* type; }
            adders[] = {
                {"add_command", "command"},
                {"add_separator", "separator"},
                {"add_cascade", "cascade"},
                {"add_checkbutton", "checkbutton"},
                {"add_radiobutton", "radiobutton"},
            };
        for (int i = 0; i < (int)(sizeof(adders) / sizeof(adders[0])); ++i) {
            if (py_streq(name, adders[i].method)) {
                py_tk_menu_add(obj, adders[i].type, -1, kw_names, kw_values,
                               kw_count);
                return py_none();
            }
        }
        static const struct { const char* method; const char* type; }
            inserters[] = {
                {"insert_command", "command"},
                {"insert_separator", "separator"},
                {"insert_cascade", "cascade"},
                {"insert_checkbutton", "checkbutton"},
                {"insert_radiobutton", "radiobutton"},
            };
        for (int i = 0; i < (int)(sizeof(inserters) / sizeof(inserters[0]));
             ++i) {
            if (py_streq(name, inserters[i].method)) {
                int at = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
                py_tk_menu_add(obj, inserters[i].type, at, kw_names,
                               kw_values, kw_count);
                return py_none();
            }
        }
        if (py_streq(name, "delete")) {
            int first = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            int last = argc > 1 ? py_tk_menu_index(obj, args[1]) : first;
            if (first >= 0) {
                if (last < first) last = first;
                PyValue items = *obj->gui_items;
                PyValue out = py_new_seq(PY_T_LIST, items.o->count);
                for (int i = 0; i < items.o->count; ++i) {
                    if (i < first || i > last) {
                        py_seq_push(out, items.o->items[i]);
                    }
                }
                items.o->items = out.o->items;
                items.o->count = out.o->count;
                items.o->capacity = out.o->capacity;
                py_tk_dirty = 1;
            }
            return py_none();
        }
        if (py_streq(name, "entryconfig") ||
            py_streq(name, "entryconfigure")) {
            int index = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            if (index >= 0) {
                PyValue item = py_tk_menu_item(obj, index);
                PyValue v;
                if (py_kw_find(kw_names, kw_values, kw_count, "label", &v)) {
                    item.o->items[1] = v.type == PY_T_STR ? v : py_to_str(v);
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "command",
                               &v)) {
                    item.o->items[2] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "menu", &v)) {
                    item.o->items[3] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "state", &v)) {
                    item.o->items[4] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "accelerator",
                               &v)) {
                    item.o->items[5] = v;
                }
                py_tk_dirty = 1;
            }
            return py_none();
        }
        if (py_streq(name, "entrycget")) {
            int index = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            const char* option = argc > 1 && args[1].type == PY_T_STR
                                     ? args[1].o->text : "";
            if (index < 0) return py_str("");
            PyValue item = py_tk_menu_item(obj, index);
            if (py_streq(option, "label")) return item.o->items[1];
            if (py_streq(option, "command")) return item.o->items[2];
            if (py_streq(option, "menu")) return item.o->items[3];
            if (py_streq(option, "state")) return item.o->items[4];
            if (py_streq(option, "accelerator")) return item.o->items[5];
            return py_str("");
        }
        if (py_streq(name, "index")) {
            if (argc > 0 && args[0].type == PY_T_STR &&
                py_streq(args[0].o->text, "end")) {
                int count = py_tk_menu_count(obj);
                return count > 0 ? py_int(count - 1) : py_none();
            }
            int index = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            return index >= 0 ? py_int(index) : py_none();
        }
        if (py_streq(name, "type")) {
            int index = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            return index >= 0
                       ? py_str(py_tk_menu_item_type(
                             py_tk_menu_item(obj, index)))
                       : py_none();
        }
        if (py_streq(name, "invoke")) {
            int index = argc > 0 ? py_tk_menu_index(obj, args[0]) : -1;
            py_tk_menu_invoke_item(obj, index, line);
            return py_none();
        }
        if (py_streq(name, "post")) {
            int x = argc > 0 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int y = argc > 1 ? (int)py_tk_arg_double(args[1], 0) : 0;
            int w = 0;
            int h = 0;
            py_tk_menu_size(obj, &w, &h);
            if (py_tk_frame_w > 0 && x + w > py_tk_frame_w) {
                x = py_tk_frame_w - w;
            }
            if (py_tk_frame_h > 0 && y + h > py_tk_frame_h) {
                y = py_tk_frame_h - h;
            }
            if (x < 0) x = 0;
            if (y < 0) y = 0;
            py_tk_open_menus[0].menu = obj;
            py_tk_open_menus[0].window = py_tk_window_of(obj);
            py_tk_open_menus[0].x = x;
            py_tk_open_menus[0].y = y;
            py_tk_open_menus[0].w = w;
            py_tk_open_menus[0].h = h;
            py_tk_open_menus[0].highlight = -1;
            py_tk_open_menu_count = 1;
            py_tk_menu_bar_index = -1;
            py_tk_dirty = 1;
            return py_none();
        }
        if (py_streq(name, "unpost")) {
            for (int i = 0; i < py_tk_open_menu_count; ++i) {
                if (py_tk_open_menus[i].menu == obj) {
                    py_tk_close_menus(i);
                    break;
                }
            }
            return py_none();
        }
        if (py_streq(name, "config") || py_streq(name, "configure")) {
            py_tk_apply_options(obj, kw_names, kw_values, kw_count, line);
            return py_none();
        }
        if (py_streq(name, "cget")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            return py_tk_get_option(self, args[0], line);
        }
        if (py_streq(name, "destroy")) {
            py_tk_destroy_widget(obj, line);
            return py_none();
        }
        if (py_streq(name, "after") || py_streq(name, "after_idle") ||
            py_streq(name, "after_cancel") || py_streq(name, "bind") ||
            py_streq(name, "winfo_exists")) {
            // Fall through to the generic handling below.
        } else {
            py_name_error("AttributeError", "menu has no method '", name,
                          py_str_len(name), "'", line);
            return py_none();
        }
    }

    // Geometry managers.
    if (py_streq(name, "pack") || py_streq(name, "grid") ||
        py_streq(name, "place")) {
        if (obj->gui_kind == PY_TK_TOPLEVEL || obj->gui_kind == PY_TK_ROOT) {
            py_set_error("TclError",
                         "can't use geometry manager on a window", line);
            return py_none();
        }
        py_tk_opt_set(obj, "_manager", py_str(name));
        for (int i = 0; i < kw_count; ++i) {
            // pack/grid/place(in_=other) reparents the widget, as in
            // tkinter; the PyQt layer relies on this because Qt
            // layouts reparent widgets added to them.
            if (py_slice_eq(kw_names[i].text, kw_names[i].length, "in_") &&
                kw_values[i].type == PY_T_WIDGET &&
                kw_values[i].o != obj &&
                kw_values[i].o != obj->gui_parent) {
                struct PyObj* new_parent = kw_values[i].o;
                struct PyObj* old_parent = obj->gui_parent;
                if (old_parent != PY_NONE) {
                    struct PyObj** link = &old_parent->gui_first_child;
                    while (*link != PY_NONE && *link != obj) {
                        link = &(*link)->gui_next;
                    }
                    if (*link == obj) *link = obj->gui_next;
                }
                obj->gui_next = PY_NONE;
                obj->gui_parent = new_parent;
                if (new_parent->gui_first_child == PY_NONE) {
                    new_parent->gui_first_child = obj;
                } else {
                    struct PyObj* tail = new_parent->gui_first_child;
                    while (tail->gui_next != PY_NONE) tail = tail->gui_next;
                    tail->gui_next = obj;
                }
                continue;
            }
            char key[40];
            key[0] = '_';
            int n = kw_names[i].length < 38 ? kw_names[i].length : 38;
            for (int k = 0; k < n; ++k) key[k + 1] = kw_names[i].text[k];
            key[n + 1] = '\0';
            py_tk_opt_set(obj, key, kw_values[i]);
        }
        obj->gui_state |= PY_TK_MAPPED;
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "pack_forget") || py_streq(name, "grid_forget") ||
        py_streq(name, "place_forget") || py_streq(name, "forget")) {
        obj->gui_state &= ~PY_TK_MAPPED;
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "pack_propagate") || py_streq(name, "grid_propagate")) {
        return py_none();
    }
    if (py_streq(name, "grid_columnconfigure") ||
        py_streq(name, "grid_rowconfigure") ||
        py_streq(name, "columnconfigure") || py_streq(name, "rowconfigure")) {
        int index = argc > 0 && py_is_number(args[0]) ? (int)args[0].i : 0;
        PyValue weight;
        int w = 0;
        if (py_kw_find(kw_names, kw_values, kw_count, "weight", &weight) &&
            py_is_number(weight)) {
            w = (int)weight.i;
        }
        char key[24];
        const char* prefix = (name[0] == 'g' && name[5] == 'c') ||
                                     py_streq(name, "columnconfigure")
                                 ? "_colweight_" : "_rowweight_";
        int pos = 0;
        while (prefix[pos] != '\0') { key[pos] = prefix[pos]; ++pos; }
        if (index >= 10) key[pos++] = (char)('0' + index / 10);
        key[pos++] = (char)('0' + index % 10);
        key[pos] = '\0';
        py_tk_opt_set(obj, key, py_int(w));
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "config") || py_streq(name, "configure")) {
        if (kw_count == 0 && argc == 0) return py_new_dict();
        py_tk_apply_options(obj, kw_names, kw_values, kw_count, line);
        return py_none();
    }
    if (py_streq(name, "cget")) {
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        return py_tk_get_option(self, args[0], line);
    }
    if (py_streq(name, "destroy")) {
        py_tk_destroy_widget(obj, line);
        return py_none();
    }
    if (py_streq(name, "quit")) {
        if (py_tk_root != PY_NONE) py_tk_destroy_widget(py_tk_root, line);
        return py_none();
    }
    if (py_streq(name, "mainloop")) {
        py_tk_mainloop(line);
        return py_none();
    }
    if (py_streq(name, "update") || py_streq(name, "update_idletasks")) {
        py_tk_pump(line);
        return py_none();
    }
    if (py_streq(name, "after")) {
        if (argc >= 2 && py_is_number(args[0])) {
            int id = py_tk_after((int)py_tk_arg_double(args[0], 0), args[1],
                                 args + 2, argc - 2);
            return py_tk_timer_id_value(id);
        }
        if (argc == 1 && py_is_number(args[0])) {
            // after(ms) with no callback waits, pumping events.
            int wait_ms = (int)py_tk_arg_double(args[0], 0);
            int waited = 0;
            while (waited < wait_ms && !py_error &&
                   py_tk_root != PY_NONE) {
                py_tk_pump(line);
                if (py_platform != PY_NONE &&
                    py_platform->sleep_ms != PY_NONE) {
                    py_platform->sleep_ms(py_platform->ctx, 16);
                }
                waited += 16;
            }
            return py_none();
        }
        py_set_error("TclError", "after needs a delay and a callback",
                     line);
        return py_none();
    }
    if (py_streq(name, "after_idle")) {
        if (argc >= 1) {
            int id = py_tk_after(0, args[0], args + 1, argc - 1);
            return py_tk_timer_id_value(id);
        }
        py_set_error("TclError", "after_idle needs a callback", line);
        return py_none();
    }
    if (py_streq(name, "after_cancel")) {
        if (argc >= 1 && !py_tk_after_cancel(args[0])) {
            py_set_error("TclError", "no such after event", line);
        }
        return py_none();
    }
    if (py_streq(name, "after_info")) {
        PyValue out = py_new_seq(PY_T_TUPLE, 4);
        for (struct PyTkTimer* timer = py_tk_timers; timer != PY_NONE;
             timer = timer->next) {
            py_seq_push(out, py_tk_timer_id_value(timer->id));
        }
        return out;
    }
    if (py_streq(name, "bind") || py_streq(name, "bind_all")) {
        if (argc >= 2 && args[0].type == PY_T_STR) {
            struct PyObj* target =
                py_streq(name, "bind_all") && py_tk_root != PY_NONE
                    ? py_tk_root : obj;
            if (target->gui_bindings == PY_NONE) {
                PyValue* dict = (PyValue*)py_alloc((int)sizeof(PyValue));
                *dict = py_new_dict();
                target->gui_bindings = dict;
            }
            py_dict_set(*target->gui_bindings, args[0], args[1]);
        }
        return py_none();
    }
    if (py_streq(name, "unbind") || py_streq(name, "unbind_all")) {
        struct PyObj* target =
            py_streq(name, "unbind_all") && py_tk_root != PY_NONE
                ? py_tk_root : obj;
        if (argc >= 1 && args[0].type == PY_T_STR &&
            target->gui_bindings != PY_NONE) {
            int index = py_dict_find(*target->gui_bindings, args[0]);
            if (index >= 0) {
                target->gui_bindings->o->dict_vals[index] = py_none();
            }
        }
        return py_none();
    }
    if (py_streq(name, "focus_set") || py_streq(name, "focus") ||
        py_streq(name, "focus_force")) {
        py_tk_set_focus(obj);
        struct PyObj* window = py_tk_window_of(obj);
        if (window != PY_NONE && window->gui_kind == PY_TK_TOPLEVEL) {
            py_tk_raise_window(window);
        } else if (window != PY_NONE) {
            py_tk_active_window = window;
        }
        return py_none();
    }
    if (py_streq(name, "focus_get")) {
        return py_tk_focus != PY_NONE ? py_tk_widget_value(py_tk_focus)
                                      : py_none();
    }
    if (py_streq(name, "winfo_width")) return py_int(obj->gui_w);
    if (py_streq(name, "winfo_height")) return py_int(obj->gui_h);
    if (py_streq(name, "winfo_x")) return py_int(obj->gui_x);
    if (py_streq(name, "winfo_y")) return py_int(obj->gui_y);
    if (py_streq(name, "winfo_rootx")) return py_int(obj->gui_x);
    if (py_streq(name, "winfo_rooty")) return py_int(obj->gui_y);
    if (py_streq(name, "winfo_reqwidth") || py_streq(name, "winfo_reqheight")) {
        int w = 0, h = 0;
        py_tk_req_size(obj, &w, &h);
        return py_int(py_streq(name, "winfo_reqwidth") ? w : h);
    }
    if (py_streq(name, "winfo_exists")) {
        return py_bool(!(obj->gui_state & PY_TK_DESTROYED));
    }
    if (py_streq(name, "winfo_ismapped") || py_streq(name, "winfo_viewable")) {
        struct PyObj* window = py_tk_window_of(obj);
        int visible = (obj->gui_state & PY_TK_MAPPED) &&
                      !(obj->gui_state & PY_TK_DESTROYED) &&
                      !(obj->gui_state & PY_TK_WITHDRAWN) &&
                      (window == PY_NONE || py_tk_window_visible(window));
        return py_bool(visible);
    }
    if (py_streq(name, "winfo_toplevel")) {
        struct PyObj* window = py_tk_window_of(obj);
        return window != PY_NONE ? py_tk_widget_value(window) : py_none();
    }
    if (py_streq(name, "winfo_parent")) {
        return obj->gui_parent != PY_NONE
                   ? py_tk_widget_value(obj->gui_parent) : py_none();
    }
    if (py_streq(name, "winfo_children")) {
        PyValue out = py_new_seq(PY_T_LIST, 8);
        for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
             child = child->gui_next) {
            if (!(child->gui_state & PY_TK_DESTROYED)) {
                py_seq_push(out, py_tk_widget_value(child));
            }
        }
        return out;
    }
    if (py_streq(name, "winfo_class")) {
        static const char* const class_names[] = {
            "", "Tk", "Frame", "Label", "Button", "Entry", "Text",
            "Checkbutton", "Radiobutton", "Scale", "Listbox", "Canvas",
            "Variable", "Event", "Toplevel", "Menu", "Scrollbar", "Image",
        };
        int kind = obj->gui_kind;
        if (kind < 0 ||
            kind >= (int)(sizeof(class_names) / sizeof(class_names[0]))) {
            kind = 0;
        }
        return py_str(class_names[kind]);
    }
    if (py_streq(name, "winfo_screenwidth")) {
        return py_int(py_tk_frame_w > 0 ? py_tk_frame_w : 1280);
    }
    if (py_streq(name, "winfo_screenheight")) {
        return py_int(py_tk_frame_h > 0 ? py_tk_frame_h : 800);
    }
    // Window controls (root and toplevel; harmless on other widgets
    // where Tk would route them to the containing window).
    if (py_streq(name, "title") || py_streq(name, "wm_title")) {
        struct PyObj* window = py_tk_is_window(obj) ? obj
                                                    : py_tk_window_of(obj);
        if (argc > 0) {
            PyValue text = py_to_str(args[0]);
            int n = text.o->length < 63 ? text.o->length : 63;
            for (int i = 0; i < n; ++i) window->gui_title[i] = text.o->text[i];
            window->gui_title[n] = '\0';
            if (window == py_tk_root && py_tk_pixels != PY_NONE &&
                py_platform != PY_NONE &&
                py_platform->gui_set_title != PY_NONE) {
                py_platform->gui_set_title(py_platform->ctx,
                                           window->gui_title);
            }
            py_tk_dirty = 1;
            return py_none();
        }
        return py_str(window->gui_title);
    }
    if (py_streq(name, "geometry") || py_streq(name, "wm_geometry")) {
        struct PyObj* window = py_tk_is_window(obj) ? obj
                                                    : py_tk_window_of(obj);
        if (argc > 0 && args[0].type == PY_T_STR) {
            // [WxH][+X+Y] with optional -X/-Y from the right/bottom.
            const char* text = args[0].o->text;
            int length = args[0].o->length;
            int i = 0;
            int w = 0;
            int h = 0;
            int have_size = 0;
            while (i < length && text[i] >= '0' && text[i] <= '9') {
                w = w * 10 + text[i++] - '0';
            }
            if (i < length && text[i] == 'x') {
                ++i;
                while (i < length && text[i] >= '0' && text[i] <= '9') {
                    h = h * 10 + text[i++] - '0';
                }
                have_size = w > 0 && h > 0;
            } else {
                w = 0;
            }
            if (have_size) {
                py_tk_opt_set(window, "_geo_w", py_int(w));
                py_tk_opt_set(window, "_geo_h", py_int(h));
            }
            for (int axis = 0; axis < 2 && i < length; ++axis) {
                int sign = text[i];
                if (sign != '+' && sign != '-') break;
                ++i;
                int value = 0;
                int any = 0;
                while (i < length && text[i] >= '0' && text[i] <= '9') {
                    value = value * 10 + text[i++] - '0';
                    any = 1;
                }
                if (!any) break;
                if (axis == 0) {
                    py_tk_opt_set(window, "_geo_x", py_int(value));
                    py_tk_opt_set(window, "_geo_from_right",
                                  py_int(sign == '-'));
                } else {
                    py_tk_opt_set(window, "_geo_y", py_int(value));
                    py_tk_opt_set(window, "_geo_from_bottom",
                                  py_int(sign == '-'));
                }
            }
            py_tk_dirty = 1;
            return py_none();
        }
        int w = window->gui_w;
        int h = window->gui_h;
        if (window == py_tk_root) {
            if (py_tk_frame_w > 0) w = py_tk_frame_w;
            if (py_tk_frame_h > 0) h = py_tk_frame_h;
        } else {
            int geo_w = py_tk_opt_int(window, "_geo_w", 0);
            int geo_h = py_tk_opt_int(window, "_geo_h", 0);
            if (w <= 0 && geo_w > 0) w = geo_w;
            if (h <= 0 && geo_h > 0) h = geo_h;
            if (w <= 0 || h <= 0) {
                int req_w = 0;
                int req_h = 0;
                py_tk_req_size(window, &req_w, &req_h);
                if (w <= 0) w = req_w;
                if (h <= 0) h = req_h;
            }
        }
        char buffer[64];
        int pos = 0;
        int pos_x = window->gui_x;
        int pos_y = window->gui_y;
        if (window->gui_kind == PY_TK_TOPLEVEL && window->gui_w <= 0) {
            pos_x = py_tk_opt_int(window, "_geo_x", 0);
            pos_y = py_tk_opt_int(window, "_geo_y", 0);
        }
        int parts[4] = {w, h, pos_x, pos_y};
        for (int part = 0; part < 4; ++part) {
            if (part == 1) buffer[pos++] = 'x';
            if (part >= 2) buffer[pos++] = '+';
            char digits[16];
            py_format_int(parts[part], digits, (int)sizeof(digits));
            for (int i = 0; digits[i] != '\0'; ++i) buffer[pos++] = digits[i];
        }
        buffer[pos] = '\0';
        return py_str(buffer);
    }
    if (py_streq(name, "resizable") || py_streq(name, "wm_resizable")) {
        if (argc >= 2) {
            py_tk_opt_set(obj, "_resizable_w",
                          py_int(py_tk_arg_double(args[0], 1) != 0));
            py_tk_opt_set(obj, "_resizable_h",
                          py_int(py_tk_arg_double(args[1], 1) != 0));
            return py_none();
        }
        PyValue out = py_new_seq(PY_T_TUPLE, 2);
        py_seq_push(out, py_int(py_tk_opt_int(obj, "_resizable_w", 1)));
        py_seq_push(out, py_int(py_tk_opt_int(obj, "_resizable_h", 1)));
        return out;
    }
    if (py_streq(name, "minsize") || py_streq(name, "maxsize") ||
        py_streq(name, "wm_minsize") || py_streq(name, "wm_maxsize")) {
        int is_min = (name[0] == 'm' && name[1] == 'i') ||
                     (name[0] == 'w' && name[3] == 'i');
        if (argc >= 2) {
            py_tk_opt_set(obj, is_min ? "_min_w" : "_max_w",
                          py_int((int)py_tk_arg_double(args[0], 0)));
            py_tk_opt_set(obj, is_min ? "_min_h" : "_max_h",
                          py_int((int)py_tk_arg_double(args[1], 0)));
            py_tk_dirty = 1;
            return py_none();
        }
        PyValue out = py_new_seq(PY_T_TUPLE, 2);
        py_seq_push(out, py_int(py_tk_opt_int(
                             obj, is_min ? "_min_w" : "_max_w", 0)));
        py_seq_push(out, py_int(py_tk_opt_int(
                             obj, is_min ? "_min_h" : "_max_h", 0)));
        return out;
    }
    if (py_streq(name, "protocol") || py_streq(name, "wm_protocol")) {
        if (argc >= 2 && args[0].type == PY_T_STR) {
            char key[48];
            const char* prefix = "_protocol_";
            int pos = 0;
            while (prefix[pos] != '\0') {
                key[pos] = prefix[pos];
                ++pos;
            }
            for (int i = 0; i < args[0].o->length && pos < 47; ++i) {
                key[pos++] = args[0].o->text[i];
            }
            key[pos] = '\0';
            py_tk_opt_set(obj, key, args[1]);
            return py_none();
        }
        if (argc >= 1 && args[0].type == PY_T_STR) {
            char key[48];
            const char* prefix = "_protocol_";
            int pos = 0;
            while (prefix[pos] != '\0') {
                key[pos] = prefix[pos];
                ++pos;
            }
            for (int i = 0; i < args[0].o->length && pos < 47; ++i) {
                key[pos++] = args[0].o->text[i];
            }
            key[pos] = '\0';
            PyValue handler = py_tk_opt_get(obj, key);
            return handler.type == PY_T_NONE ? py_str("") : handler;
        }
        return py_none();
    }
    if (py_streq(name, "transient") || py_streq(name, "wm_transient")) {
        if (argc >= 1) {
            py_tk_opt_set(obj, "_transient", args[0]);
            if (args[0].type == PY_T_WIDGET &&
                args[0].o->gui_kind == PY_TK_TOPLEVEL) {
                // Stay above the master window.
                py_tk_opt_set(obj, "_z",
                              py_int(py_tk_opt_int(args[0].o, "_z", 0) + 1));
                if (py_tk_z_counter <= py_tk_opt_int(obj, "_z", 0)) {
                    py_tk_z_counter = py_tk_opt_int(obj, "_z", 0);
                }
            }
            py_tk_dirty = 1;
            return py_none();
        }
        PyValue master = py_tk_opt_get(obj, "_transient");
        return master.type == PY_T_WIDGET ? master : py_none();
    }
    if (py_streq(name, "overrideredirect") ||
        py_streq(name, "wm_overrideredirect")) {
        if (argc >= 1) {
            py_tk_opt_set(obj, "_overrideredirect",
                          py_int(py_tk_arg_double(args[0], 0) != 0));
            py_tk_dirty = 1;
            return py_none();
        }
        return py_int(py_tk_opt_int(obj, "_overrideredirect", 0));
    }
    if (py_streq(name, "grab_set") || py_streq(name, "grab_set_global")) {
        py_tk_grab_widget = obj;
        struct PyObj* window = py_tk_window_of(obj);
        if (window != PY_NONE && window->gui_kind == PY_TK_TOPLEVEL) {
            py_tk_raise_window(window);
        }
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "grab_release")) {
        if (py_tk_grab_widget == obj ||
            (py_tk_grab_widget != PY_NONE &&
             py_tk_is_descendant(py_tk_grab_widget, obj))) {
            py_tk_grab_widget = PY_NONE;
        }
        return py_none();
    }
    if (py_streq(name, "grab_current")) {
        return py_tk_grab_widget != PY_NONE
                   ? py_tk_widget_value(py_tk_grab_widget) : py_none();
    }
    if (py_streq(name, "grab_status")) {
        return py_str(py_tk_grab_widget == obj ? "local" : "none");
    }
    if (py_streq(name, "withdraw") || py_streq(name, "iconify") ||
        py_streq(name, "wm_withdraw") || py_streq(name, "wm_iconify")) {
        struct PyObj* window = py_tk_is_window(obj) ? obj
                                                    : py_tk_window_of(obj);
        if (window != PY_NONE && window->gui_kind == PY_TK_TOPLEVEL) {
            window->gui_state |= PY_TK_WITHDRAWN;
            py_tk_close_menus(0);
            if (py_tk_active_window == window) {
                py_tk_active_window = py_tk_root;
            }
            py_tk_dirty = 1;
        } else if (window == py_tk_root) {
            window->gui_state |= PY_TK_WITHDRAWN;
            if (py_platform != PY_NONE && py_platform->gui_close != PY_NONE &&
                py_tk_pixels != PY_NONE) {
                py_platform->gui_close(py_platform->ctx);
                py_tk_pixels = PY_NONE;
            }
        }
        return py_none();
    }
    if (py_streq(name, "deiconify") || py_streq(name, "wm_deiconify") ||
        py_streq(name, "lift") || py_streq(name, "tkraise")) {
        struct PyObj* window = py_tk_is_window(obj) ? obj
                                                    : py_tk_window_of(obj);
        if (window != PY_NONE) {
            window->gui_state &= ~PY_TK_WITHDRAWN;
            window->gui_state |= PY_TK_MAPPED;
            py_tk_raise_window(window);
        }
        if (py_tk_root != PY_NONE &&
            !(py_tk_root->gui_state & PY_TK_WITHDRAWN)) {
            py_tk_ensure_window(line);
        }
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "lower") && obj->gui_kind == PY_TK_TOPLEVEL) {
        {
            py_tk_opt_set(obj, "_z", py_int(0));
            if (py_tk_active_window == obj) py_tk_active_window = py_tk_root;
            py_tk_dirty = 1;
        }
        return py_none();
    }
    if (py_streq(name, "state") || py_streq(name, "wm_state")) {
        if (obj->gui_state & PY_TK_DESTROYED) return py_str("withdrawn");
        if (obj->gui_state & PY_TK_WITHDRAWN) {
            return py_str(py_streq(name, "state") ? "withdrawn" : "iconic");
        }
        return py_str("normal");
    }
    if (py_streq(name, "iconbitmap") || py_streq(name, "attributes") ||
        py_streq(name, "wm_attributes") || py_streq(name, "iconphoto") ||
        py_streq(name, "wm_iconphoto")) {
        return py_none();
    }
    // Scrollbar.
    if (obj->gui_kind == PY_TK_SCROLLBAR) {
        if (py_streq(name, "set")) {
            double first = argc > 0 ? py_tk_arg_double(args[0], 0) : 0;
            double last = argc > 1 ? py_tk_arg_double(args[1], 1) : 1;
            if (first < 0) first = 0;
            if (last > 1) last = 1;
            if (last < first) last = first;
            py_tk_opt_set(obj, "_first", py_float(first));
            py_tk_opt_set(obj, "_last", py_float(last));
            py_tk_dirty = 1;
            return py_none();
        }
        if (py_streq(name, "get")) {
            PyValue out = py_new_seq(PY_T_TUPLE, 2);
            py_seq_push(out, py_float(py_tk_opt_double(obj, "_first", 0)));
            py_seq_push(out, py_float(py_tk_opt_double(obj, "_last", 1)));
            return out;
        }
        if (py_streq(name, "identify") || py_streq(name, "activate")) {
            int x = argc > 0 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int y = argc > 1 ? (int)py_tk_arg_double(args[1], 0) : 0;
            int vertical = !py_streq(
                py_tk_opt_str(obj, "orient", "vertical"), "horizontal");
            int along = vertical ? y : x;
            int extent = vertical ? obj->gui_h : obj->gui_w;
            const char* part = "trough2";
            int tx = 0, ty = 0, tw = 0, th = 0;
            py_tk_scrollbar_thumb(obj, &tx, &ty, &tw, &th);
            int thumb_start = vertical ? ty - obj->gui_y : tx - obj->gui_x;
            int thumb_end = thumb_start + (vertical ? th : tw);
            if (along < 14) part = "arrow1";
            else if (along >= extent - 14) part = "arrow2";
            else if (along >= thumb_start && along < thumb_end) {
                part = "slider";
            } else if (along < thumb_start) part = "trough1";
            return py_str(part);
        }
        if (py_streq(name, "fraction")) {
            int x = argc > 0 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int y = argc > 1 ? (int)py_tk_arg_double(args[1], 0) : 0;
            int vertical = !py_streq(
                py_tk_opt_str(obj, "orient", "vertical"), "horizontal");
            int extent = vertical ? obj->gui_h : obj->gui_w;
            int along = vertical ? y : x;
            double fraction = extent > 28
                                  ? (double)(along - 14) / (extent - 28)
                                  : 0;
            if (fraction < 0) fraction = 0;
            if (fraction > 1) fraction = 1;
            return py_float(fraction);
        }
        if (py_streq(name, "delta")) {
            double dx = argc > 0 ? py_tk_arg_double(args[0], 0) : 0;
            double dy = argc > 1 ? py_tk_arg_double(args[1], 0) : 0;
            int vertical = !py_streq(
                py_tk_opt_str(obj, "orient", "vertical"), "horizontal");
            int extent = vertical ? obj->gui_h : obj->gui_w;
            double delta = extent > 28
                               ? (vertical ? dy : dx) / (extent - 28) : 0;
            return py_float(delta);
        }
    }
    // xview/yview for scrollable widgets.
    if (obj->gui_kind == PY_TK_TEXT || obj->gui_kind == PY_TK_LISTBOX ||
        obj->gui_kind == PY_TK_CANVAS || obj->gui_kind == PY_TK_ENTRY) {
        if (py_streq(name, "xview")) {
            return py_tk_view_method(obj, 0, PY_NONE, args, argc, line);
        }
        if (py_streq(name, "yview") && obj->gui_kind != PY_TK_ENTRY) {
            return py_tk_view_method(obj, 1, PY_NONE, args, argc, line);
        }
        if (py_streq(name, "xview_moveto")) {
            return py_tk_view_method(obj, 0, "moveto", args, argc, line);
        }
        if (py_streq(name, "yview_moveto")) {
            return py_tk_view_method(obj, 1, "moveto", args, argc, line);
        }
        if (py_streq(name, "xview_scroll")) {
            return py_tk_view_method(obj, 0, "scroll", args, argc, line);
        }
        if (py_streq(name, "yview_scroll")) {
            return py_tk_view_method(obj, 1, "scroll", args, argc, line);
        }
    }
    // Entry / Text.
    if (obj->gui_kind == PY_TK_ENTRY || obj->gui_kind == PY_TK_TEXT) {
        if (py_streq(name, "get")) {
            if (obj->gui_kind == PY_TK_ENTRY &&
                obj->gui_variable != PY_NONE &&
                obj->gui_variable->type == PY_T_WIDGET) {
                struct PyObj* var = obj->gui_variable->o;
                return py_strn(var->text != PY_NONE ? var->text : "",
                               var->length);
            }
            if (obj->gui_kind == PY_TK_TEXT && argc >= 1) {
                int first = py_tk_text_index(obj, args[0]);
                int last = argc >= 2 ? py_tk_text_index(obj, args[1])
                                     : obj->length;
                if (last < first) last = first;
                return py_strn((obj->text != PY_NONE ? obj->text : "") +
                                   first,
                               last - first);
            }
            return py_strn(obj->text != PY_NONE ? obj->text : "", obj->length);
        }
        if (py_streq(name, "insert")) {
            if (argc >= 2) {
                PyValue text = py_to_str(args[1]);
                int at = obj->gui_kind == PY_TK_TEXT
                             ? py_tk_text_index(obj, args[0])
                             : (args[0].type == PY_T_STR &&
                                        py_streq(args[0].o->text, "end")
                                    ? obj->length
                                    : (int)py_tk_arg_double(args[0],
                                                            obj->length));
                if (at < 0) at = 0;
                if (at > obj->length) at = obj->length;
                int new_len = obj->length + text.o->length;
                char* buffer = (char*)py_alloc(new_len + 1);
                int pos = 0;
                for (int i = 0; i < at; ++i) buffer[pos++] = obj->text[i];
                for (int i = 0; i < text.o->length; ++i) {
                    buffer[pos++] = text.o->text[i];
                }
                for (int i = at; i < obj->length; ++i) {
                    buffer[pos++] = obj->text[i];
                }
                buffer[pos] = '\0';
                obj->gui_cursor = at + text.o->length;
                py_tk_entry_set_text(obj, buffer, new_len);
                py_tk_notify_scroll_both(obj, line);
            }
            return py_none();
        }
        if (py_streq(name, "delete")) {
            int first = 0;
            int last = obj->length;
            if (obj->gui_kind == PY_TK_TEXT) {
                if (argc >= 1) first = py_tk_text_index(obj, args[0]);
                last = argc >= 2 ? py_tk_text_index(obj, args[1])
                                 : (first < obj->length ? first + 1 : first);
            } else {
                if (argc >= 1) {
                    first = args[0].type == PY_T_STR &&
                                    py_streq(args[0].o->text, "end")
                                ? obj->length
                                : (int)py_tk_arg_double(args[0], 0);
                }
                if (argc >= 2) {
                    last = args[1].type == PY_T_STR &&
                                   py_streq(args[1].o->text, "end")
                               ? obj->length
                               : (int)py_tk_arg_double(args[1], last);
                } else {
                    last = first < obj->length ? first + 1 : first;
                }
            }
            if (first < 0) first = 0;
            if (last > obj->length) last = obj->length;
            if (last < first) last = first;
            int new_len = obj->length - (last - first);
            char* buffer = (char*)py_alloc(new_len + 1);
            int pos = 0;
            for (int i = 0; i < first; ++i) buffer[pos++] = obj->text[i];
            for (int i = last; i < obj->length; ++i) buffer[pos++] = obj->text[i];
            buffer[pos] = '\0';
            obj->gui_cursor = first;
            py_tk_entry_set_text(obj, buffer, new_len);
            py_tk_notify_scroll_both(obj, line);
            return py_none();
        }
        if (py_streq(name, "icursor")) {
            if (argc >= 1 && py_is_number(args[0])) {
                obj->gui_cursor = (int)args[0].i;
            }
            return py_none();
        }
        if (py_streq(name, "index")) {
            if (obj->gui_kind == PY_TK_TEXT && argc >= 1) {
                int at = py_tk_text_index(obj, args[0]);
                const char* body = obj->text != PY_NONE ? obj->text : "";
                int line_no = 1;
                int line_start = 0;
                for (int i = 0; i < at; ++i) {
                    if (body[i] == '\n') {
                        ++line_no;
                        line_start = i + 1;
                    }
                }
                char buffer[32];
                char digits[16];
                int pos = 0;
                py_format_int(line_no, digits, (int)sizeof(digits));
                for (int i = 0; digits[i] != '\0'; ++i) {
                    buffer[pos++] = digits[i];
                }
                buffer[pos++] = '.';
                py_format_int(at - line_start, digits,
                              (int)sizeof(digits));
                for (int i = 0; digits[i] != '\0'; ++i) {
                    buffer[pos++] = digits[i];
                }
                buffer[pos] = '\0';
                return py_str(buffer);
            }
            return py_int(obj->gui_cursor);
        }
        if (py_streq(name, "see")) {
            if (obj->gui_kind == PY_TK_TEXT && argc >= 1) {
                int at = py_tk_text_index(obj, args[0]);
                const char* body = obj->text != PY_NONE ? obj->text : "";
                int line_no = 0;
                for (int i = 0; i < at; ++i) {
                    if (body[i] == '\n') ++line_no;
                }
                int total = 1, visible = 1, offset = 0;
                py_tk_view_metrics(obj, 1, &total, &visible, &offset);
                if (line_no < offset) {
                    py_tk_set_view_offset(obj, 1, line_no, line);
                } else if (line_no >= offset + visible) {
                    py_tk_set_view_offset(obj, 1,
                                          line_no - visible + 1, line);
                }
            }
            return py_none();
        }
        if (py_streq(name, "mark_set")) {
            if (argc >= 2 && args[0].type == PY_T_STR &&
                py_streq(args[0].o->text, "insert")) {
                obj->gui_cursor = py_tk_text_index(obj, args[1]);
                py_tk_dirty = 1;
            }
            return py_none();
        }
    }
    // Listbox.
    if (obj->gui_kind == PY_TK_LISTBOX) {
        PyValue rows = *obj->gui_items;
        if (py_streq(name, "insert")) {
            int at = rows.o->count;
            if (argc >= 1 && args[0].type == PY_T_INT) at = (int)args[0].i;
            for (int i = 1; i < argc; ++i) {
                if (at >= rows.o->count) {
                    py_seq_push(rows, args[i]);
                } else {
                    // Shift right by rebuilding.
                    PyValue out = py_new_seq(PY_T_LIST, rows.o->count + 1);
                    for (int k = 0; k < at; ++k) {
                        py_seq_push(out, rows.o->items[k]);
                    }
                    py_seq_push(out, args[i]);
                    for (int k = at; k < rows.o->count; ++k) {
                        py_seq_push(out, rows.o->items[k]);
                    }
                    rows.o->items = out.o->items;
                    rows.o->count = out.o->count;
                    rows.o->capacity = out.o->capacity;
                }
                ++at;
            }
            py_tk_dirty = 1;
            py_tk_notify_scroll_both(obj, line);
            return py_none();
        }
        if (py_streq(name, "delete")) {
            int first = argc >= 1 && args[0].type == PY_T_INT
                            ? (int)args[0].i : 0;
            int last = argc >= 2 && args[1].type == PY_T_INT
                           ? (int)args[1].i : first;
            if (argc >= 2 && args[1].type == PY_T_STR) last = rows.o->count - 1;
            PyValue out = py_new_seq(PY_T_LIST, rows.o->count);
            for (int i = 0; i < rows.o->count; ++i) {
                if (i < first || i > last) py_seq_push(out, rows.o->items[i]);
            }
            rows.o->items = out.o->items;
            rows.o->count = out.o->count;
            rows.o->capacity = out.o->capacity;
            py_tk_dirty = 1;
            py_tk_notify_scroll_both(obj, line);
            return py_none();
        }
        if (py_streq(name, "get")) {
            int first = argc >= 1 && args[0].type == PY_T_INT
                            ? (int)args[0].i : obj->gui_cursor;
            if (argc >= 2) {
                int last = args[1].type == PY_T_STR
                               ? rows.o->count - 1
                               : (int)py_tk_arg_double(args[1], first);
                PyValue out = py_new_seq(PY_T_TUPLE, 4);
                for (int i = first; i <= last && i < rows.o->count; ++i) {
                    if (i >= 0) py_seq_push(out, rows.o->items[i]);
                }
                return out;
            }
            if (first < 0 || first >= rows.o->count) return py_str("");
            return rows.o->items[first];
        }
        if (py_streq(name, "see")) {
            int index = argc >= 1 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(obj, 1, &total, &visible, &offset);
            if (index < offset) {
                py_tk_set_view_offset(obj, 1, index, line);
            } else if (index >= offset + visible) {
                py_tk_set_view_offset(obj, 1, index - visible + 1, line);
            }
            return py_none();
        }
        if (py_streq(name, "nearest")) {
            int y = argc >= 1 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(obj, 1, &total, &visible, &offset);
            int index = offset + (y - 5) / SAGAMI_FONT_HEIGHT;
            if (index < 0) index = 0;
            if (index >= rows.o->count) index = rows.o->count - 1;
            if (index < 0) index = 0;
            return py_int(index);
        }
        if (py_streq(name, "bbox")) {
            int index = argc >= 1 ? (int)py_tk_arg_double(args[0], 0) : 0;
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(obj, 1, &total, &visible, &offset);
            PyValue out = py_new_seq(PY_T_TUPLE, 4);
            py_seq_push(out, py_int(1));
            py_seq_push(out, py_int(5 + (index - offset) *
                                            SAGAMI_FONT_HEIGHT));
            py_seq_push(out, py_int(obj->gui_w - 2));
            py_seq_push(out, py_int(SAGAMI_FONT_HEIGHT));
            return out;
        }
        if (py_streq(name, "curselection")) {
            PyValue out = py_new_seq(PY_T_TUPLE, 1);
            if (obj->gui_cursor >= 0) py_seq_push(out, py_int(obj->gui_cursor));
            return out;
        }
        if (py_streq(name, "size")) return py_int(rows.o->count);
        if (py_streq(name, "selection_set") || py_streq(name, "activate")) {
            if (argc >= 1 && py_is_number(args[0])) {
                obj->gui_cursor = (int)args[0].i;
                int total = 1, visible = 1, offset = 0;
                py_tk_view_metrics(obj, 1, &total, &visible, &offset);
                if (obj->gui_cursor < offset) {
                    py_tk_set_view_offset(obj, 1, obj->gui_cursor, line);
                } else if (obj->gui_cursor >= offset + visible) {
                    py_tk_set_view_offset(
                        obj, 1, obj->gui_cursor - visible + 1, line);
                }
                py_tk_dirty = 1;
            }
            return py_none();
        }
        if (py_streq(name, "selection_clear")) {
            obj->gui_cursor = -1;
            py_tk_dirty = 1;
            return py_none();
        }
    }
    // Canvas. Items are lists:
    // [kind, x0, y0, x1, y1, fill, outline, width, text,
    //  extra, anchor, tags] where extra is the full coordinate list
    // for polygons and the image object for image/bitmap items.
    if (obj->gui_kind == PY_TK_CANVAS) {
        if (py_streq(name, "create_line") ||
            py_streq(name, "create_rectangle") ||
            py_streq(name, "create_oval") || py_streq(name, "create_text") ||
            py_streq(name, "create_polygon") ||
            py_streq(name, "create_image") ||
            py_streq(name, "create_bitmap") ||
            py_streq(name, "create_arc")) {
            const char* kind = name + 7;
            int all_coords[128];
            int coord_count = 0;
            for (int i = 0; i < argc && coord_count < 128; ++i) {
                if (py_is_number(args[i])) {
                    all_coords[coord_count++] =
                        (int)py_tk_arg_double(args[i], 0);
                } else if (args[i].type == PY_T_TUPLE ||
                           args[i].type == PY_T_LIST) {
                    for (int k = 0; k < args[i].o->count &&
                                    coord_count < 128; ++k) {
                        if (py_is_number(args[i].o->items[k])) {
                            all_coords[coord_count++] = (int)py_tk_arg_double(
                                args[i].o->items[k], 0);
                        }
                    }
                }
            }
            PyValue item = py_new_seq(PY_T_LIST, 12);
            py_seq_push(item, py_str(kind));
            for (int i = 0; i < 4; ++i) {
                py_seq_push(item,
                            py_int(i < coord_count ? all_coords[i] : 0));
            }
            PyValue fill = py_str("");
            PyValue outline = py_str("");
            PyValue width = py_int(1);
            PyValue label = py_str("");
            PyValue image = py_none();
            PyValue anchor = py_str("center");
            PyValue tags = py_str("");
            py_kw_find(kw_names, kw_values, kw_count, "fill", &fill);
            py_kw_find(kw_names, kw_values, kw_count, "outline", &outline);
            py_kw_find(kw_names, kw_values, kw_count, "width", &width);
            py_kw_find(kw_names, kw_values, kw_count, "text", &label);
            py_kw_find(kw_names, kw_values, kw_count, "image", &image);
            py_kw_find(kw_names, kw_values, kw_count, "bitmap", &image);
            py_kw_find(kw_names, kw_values, kw_count, "anchor", &anchor);
            py_kw_find(kw_names, kw_values, kw_count, "tags", &tags);
            py_seq_push(item, fill);
            py_seq_push(item, outline);
            py_seq_push(item, width);
            py_seq_push(item, label);
            if (py_streq(kind, "polygon") || py_streq(kind, "line")) {
                PyValue points = py_new_seq(PY_T_LIST, coord_count);
                for (int i = 0; i < coord_count; ++i) {
                    py_seq_push(points, py_int(all_coords[i]));
                }
                py_seq_push(item, points);
            } else {
                py_seq_push(item, image);
            }
            py_seq_push(item, anchor);
            py_seq_push(item, tags);
            PyValue items = *obj->gui_items;
            py_seq_push(items, item);
            py_tk_dirty = 1;
            py_tk_notify_scroll_both(obj, line);
            return py_int(items.o->count);
        }
        if (py_streq(name, "delete")) {
            PyValue items = *obj->gui_items;
            for (int a = 0; a < argc; ++a) {
                if (args[a].type == PY_T_STR &&
                    py_streq(args[a].o->text, "all")) {
                    items.o->count = 0;
                } else if (py_is_number(args[a])) {
                    int index = (int)args[a].i - 1;
                    if (index >= 0 && index < items.o->count) {
                        items.o->items[index] = py_none();
                    }
                } else if (args[a].type == PY_T_STR) {
                    for (int i = 0; i < items.o->count; ++i) {
                        PyValue item = items.o->items[i];
                        if (item.type == PY_T_LIST && item.o->count > 11 &&
                            item.o->items[11].type == PY_T_STR &&
                            py_streq(item.o->items[11].o->text,
                                     args[a].o->text)) {
                            items.o->items[i] = py_none();
                        }
                    }
                }
            }
            py_tk_dirty = 1;
            py_tk_notify_scroll_both(obj, line);
            return py_none();
        }
        if (py_streq(name, "coords")) {
            PyValue items = *obj->gui_items;
            int index = argc >= 1 && py_is_number(args[0])
                            ? (int)args[0].i - 1 : -1;
            if (index < 0 || index >= items.o->count ||
                items.o->items[index].type != PY_T_LIST) {
                return py_new_seq(PY_T_LIST, 0);
            }
            PyValue item = items.o->items[index];
            int have_points = item.o->count > 9 &&
                              item.o->items[9].type == PY_T_LIST;
            if (argc >= 3) {
                int coords[128];
                int coord_count = 0;
                for (int i = 1; i < argc && coord_count < 128; ++i) {
                    if (py_is_number(args[i])) {
                        coords[coord_count++] =
                            (int)py_tk_arg_double(args[i], 0);
                    } else if (args[i].type == PY_T_TUPLE ||
                               args[i].type == PY_T_LIST) {
                        for (int k = 0; k < args[i].o->count &&
                                        coord_count < 128; ++k) {
                            coords[coord_count++] = (int)py_tk_arg_double(
                                args[i].o->items[k], 0);
                        }
                    }
                }
                for (int i = 0; i < 4 && i < coord_count; ++i) {
                    item.o->items[i + 1] = py_int(coords[i]);
                }
                if (have_points) {
                    PyValue points = py_new_seq(PY_T_LIST, coord_count);
                    for (int i = 0; i < coord_count; ++i) {
                        py_seq_push(points, py_int(coords[i]));
                    }
                    item.o->items[9] = points;
                }
                py_tk_dirty = 1;
                py_tk_notify_scroll_both(obj, line);
                return py_none();
            }
            if (have_points) {
                PyValue points = item.o->items[9];
                PyValue out = py_new_seq(PY_T_LIST, points.o->count);
                for (int i = 0; i < points.o->count; ++i) {
                    py_seq_push(out, points.o->items[i]);
                }
                return out;
            }
            PyValue out = py_new_seq(PY_T_LIST, 4);
            const char* kind = item.o->items[0].o->text;
            int count = py_streq(kind, "text") || py_streq(kind, "image") ||
                                py_streq(kind, "bitmap")
                            ? 2 : 4;
            for (int i = 0; i < count; ++i) {
                py_seq_push(out, item.o->items[i + 1]);
            }
            return out;
        }
        if (py_streq(name, "itemconfig") || py_streq(name, "itemconfigure")) {
            PyValue items = *obj->gui_items;
            int index = argc >= 1 && py_is_number(args[0])
                            ? (int)args[0].i - 1 : -1;
            if (index >= 0 && index < items.o->count &&
                items.o->items[index].type == PY_T_LIST) {
                PyValue item = items.o->items[index];
                while (item.o->count < 12) py_seq_push(item, py_str(""));
                PyValue v;
                if (py_kw_find(kw_names, kw_values, kw_count, "fill", &v)) {
                    item.o->items[5] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "outline",
                               &v)) {
                    item.o->items[6] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "width", &v)) {
                    item.o->items[7] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "text", &v)) {
                    item.o->items[8] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "image", &v)) {
                    item.o->items[9] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "anchor",
                               &v)) {
                    item.o->items[10] = v;
                }
                if (py_kw_find(kw_names, kw_values, kw_count, "tags", &v)) {
                    item.o->items[11] = v;
                }
                py_tk_dirty = 1;
            }
            return py_none();
        }
        if (py_streq(name, "itemcget")) {
            PyValue items = *obj->gui_items;
            int index = argc >= 1 && py_is_number(args[0])
                            ? (int)args[0].i - 1 : -1;
            const char* option = argc >= 2 && args[1].type == PY_T_STR
                                     ? args[1].o->text : "";
            if (index < 0 || index >= items.o->count ||
                items.o->items[index].type != PY_T_LIST) {
                return py_str("");
            }
            PyValue item = items.o->items[index];
            if (py_streq(option, "fill")) return item.o->items[5];
            if (py_streq(option, "outline")) return item.o->items[6];
            if (py_streq(option, "width")) return item.o->items[7];
            if (py_streq(option, "text")) return item.o->items[8];
            if (py_streq(option, "image") && item.o->count > 9) {
                return item.o->items[9];
            }
            if (py_streq(option, "anchor") && item.o->count > 10) {
                return item.o->items[10];
            }
            return py_str("");
        }
        if (py_streq(name, "move")) {
            PyValue items = *obj->gui_items;
            int dx = argc >= 2 ? (int)py_tk_arg_double(args[1], 0) : 0;
            int dy = argc >= 3 ? (int)py_tk_arg_double(args[2], 0) : 0;
            for (int i = 0; i < items.o->count; ++i) {
                int wanted = 0;
                if (argc >= 1 && py_is_number(args[0])) {
                    wanted = i == (int)args[0].i - 1;
                } else if (argc >= 1 && args[0].type == PY_T_STR) {
                    PyValue item = items.o->items[i];
                    wanted = py_streq(args[0].o->text, "all") ||
                             (item.type == PY_T_LIST &&
                              item.o->count > 11 &&
                              item.o->items[11].type == PY_T_STR &&
                              py_streq(item.o->items[11].o->text,
                                       args[0].o->text));
                }
                if (!wanted || items.o->items[i].type != PY_T_LIST) continue;
                PyValue item = items.o->items[i];
                item.o->items[1] = py_int(item.o->items[1].i + dx);
                item.o->items[2] = py_int(item.o->items[2].i + dy);
                item.o->items[3] = py_int(item.o->items[3].i + dx);
                item.o->items[4] = py_int(item.o->items[4].i + dy);
                if (item.o->count > 9 &&
                    item.o->items[9].type == PY_T_LIST) {
                    PyValue points = item.o->items[9];
                    for (int k = 0; k + 1 < points.o->count; k += 2) {
                        points.o->items[k] =
                            py_int(points.o->items[k].i + dx);
                        points.o->items[k + 1] =
                            py_int(points.o->items[k + 1].i + dy);
                    }
                }
            }
            py_tk_dirty = 1;
            py_tk_notify_scroll_both(obj, line);
            return py_none();
        }
        if (py_streq(name, "bbox")) {
            int region[4];
            py_tk_canvas_region(obj, region);
            PyValue out = py_new_seq(PY_T_TUPLE, 4);
            for (int i = 0; i < 4; ++i) py_seq_push(out, py_int(region[i]));
            return out;
        }
        if (py_streq(name, "canvasx") || py_streq(name, "canvasy")) {
            int axis = py_streq(name, "canvasy") ? 1 : 0;
            int region[4];
            py_tk_canvas_region(obj, region);
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(obj, axis, &total, &visible, &offset);
            double at = argc >= 1 ? py_tk_arg_double(args[0], 0) : 0;
            return py_float(region[axis] + offset + at);
        }
        if (py_streq(name, "tag_raise") || py_streq(name, "tag_lower") ||
            py_streq(name, "raise") || py_streq(name, "lower")) {
            // Reorder one item to the top/bottom of the stacking order.
            PyValue items = *obj->gui_items;
            int index = argc >= 1 && py_is_number(args[0])
                            ? (int)args[0].i - 1 : -1;
            int to_top = py_streq(name, "tag_raise") ||
                         py_streq(name, "raise");
            if (index >= 0 && index < items.o->count) {
                PyValue moved = items.o->items[index];
                PyValue out = py_new_seq(PY_T_LIST, items.o->count);
                if (!to_top) py_seq_push(out, moved);
                for (int i = 0; i < items.o->count; ++i) {
                    if (i != index) py_seq_push(out, items.o->items[i]);
                }
                if (to_top) py_seq_push(out, moved);
                items.o->items = out.o->items;
                items.o->count = out.o->count;
                items.o->capacity = out.o->capacity;
                py_tk_dirty = 1;
            }
            return py_none();
        }
    }
    // Scale.
    if (obj->gui_kind == PY_TK_SCALE) {
        if (py_streq(name, "get")) {
            if (obj->gui_variable != PY_NONE &&
                obj->gui_variable->type == PY_T_WIDGET) {
                struct PyObj* var = obj->gui_variable->o;
                return py_float(py_tk_parse_double(
                    var->text != PY_NONE ? var->text : "", var->length));
            }
            return py_float((double)obj->range_start);
        }
        if (py_streq(name, "set")) {
            if (argc >= 1 && py_is_number(args[0])) {
                double value = args[0].type == PY_T_FLOAT
                                   ? args[0].f : (double)args[0].i;
                obj->range_start = (py_i64)value;
                if (obj->gui_variable != PY_NONE &&
                    obj->gui_variable->type == PY_T_WIDGET) {
                    char buffer[32];
                    py_tk_format_double(value, buffer, (int)sizeof(buffer));
                    py_tk_set_var_text(obj->gui_variable->o, buffer,
                                       py_str_len(buffer), line);
                }
                py_tk_dirty = 1;
            }
            return py_none();
        }
    }
    // Button / check / radio activation.
    if (py_streq(name, "invoke")) {
        py_tk_activate(obj, line);
        return py_none();
    }
    if (py_streq(name, "select") || py_streq(name, "deselect") ||
        py_streq(name, "toggle")) {
        int checked = py_tk_var_checked(obj);
        if (py_streq(name, "select")) checked = 1;
        if (py_streq(name, "deselect")) checked = 0;
        if (py_streq(name, "toggle")) checked = !checked;
        if (checked) obj->gui_state |= PY_TK_CHECKED;
        else obj->gui_state &= ~PY_TK_CHECKED;
        py_tk_dirty = 1;
        return py_none();
    }
    if (py_streq(name, "flash")) return py_none();

    py_name_error("AttributeError", "widget has no method '", name,
                  py_str_len(name), "'", line);
    return py_none();
}

static int py_tk_get_attr(PyValue value, const char* name, int length,
                          int line, PyValue* out) {
    struct PyObj* obj = value.o;
    if (obj->gui_kind == PY_TK_EVENT) {
        if (py_slice_eq(name, length, "x")) { *out = py_int(obj->gui_x); return 1; }
        if (py_slice_eq(name, length, "y")) { *out = py_int(obj->gui_y); return 1; }
        if (py_slice_eq(name, length, "num")) {
            *out = py_int(obj->gui_cursor);
            return 1;
        }
        if (py_slice_eq(name, length, "char")) {
            *out = py_strn(obj->text != PY_NONE ? obj->text : "", obj->length);
            return 1;
        }
        if (py_slice_eq(name, length, "keysym")) {
            *out = py_str(obj->gui_title);
            return 1;
        }
        if (py_slice_eq(name, length, "widget")) {
            *out = obj->gui_parent != PY_NONE
                       ? py_tk_widget_value(obj->gui_parent) : py_none();
            return 1;
        }
        py_name_error("AttributeError", "event has no attribute '", name,
                      length, "'", line);
        return 0;
    }
    if (py_slice_eq(name, length, "master")) {
        *out = obj->gui_parent != PY_NONE
                   ? py_tk_widget_value(obj->gui_parent) : py_none();
        return 1;
    }
    static const char* const methods[] = {
        "pack", "grid", "place", "pack_forget", "grid_forget",
        "place_forget", "forget", "pack_propagate", "grid_propagate",
        "grid_columnconfigure", "grid_rowconfigure", "columnconfigure",
        "rowconfigure", "config", "configure", "cget", "destroy", "quit",
        "mainloop", "update", "update_idletasks", "after", "after_cancel",
        "bind", "bind_all", "unbind", "focus_set", "focus", "focus_get",
        "winfo_width", "winfo_height", "winfo_reqwidth", "winfo_reqheight",
        "winfo_exists", "winfo_children", "title", "geometry", "resizable",
        "minsize", "maxsize", "protocol", "iconbitmap", "attributes",
        "withdraw", "iconify", "deiconify", "lift", "get", "set", "insert",
        "delete", "icursor", "index", "see", "xview", "yview",
        "curselection", "size", "selection_set", "selection_clear",
        "activate", "create_line", "create_rectangle", "create_oval",
        "create_text", "create_polygon", "coords", "itemconfig",
        "itemconfigure", "move", "invoke", "select", "deselect", "toggle",
        "flash", "trace_add", "trace", "after_idle", "after_info",
        "unbind_all", "focus_force", "winfo_x", "winfo_y", "winfo_rootx",
        "winfo_rooty", "winfo_ismapped", "winfo_viewable", "winfo_toplevel",
        "winfo_parent", "winfo_class", "winfo_screenwidth",
        "winfo_screenheight", "wm_title", "wm_geometry", "wm_resizable",
        "wm_minsize", "wm_maxsize", "wm_protocol", "transient",
        "wm_transient", "overrideredirect", "wm_overrideredirect",
        "grab_set", "grab_set_global", "grab_release", "grab_current",
        "grab_status", "wm_withdraw", "wm_iconify", "wm_deiconify",
        "tkraise", "lower", "state", "wm_state", "wm_attributes",
        "iconphoto", "wm_iconphoto", "identify", "fraction", "delta",
        "xview_moveto", "yview_moveto", "xview_scroll", "yview_scroll",
        "mark_set", "nearest", "bbox", "create_image", "create_bitmap",
        "create_arc", "itemcget", "canvasx", "canvasy", "tag_raise",
        "tag_lower", "add_command", "add_separator", "add_cascade",
        "add_checkbutton", "add_radiobutton", "insert_command",
        "insert_separator", "insert_cascade", "insert_checkbutton",
        "insert_radiobutton", "entryconfig", "entryconfigure", "entrycget",
        "type", "post", "unpost", "width", "height", "subsample", "zoom",
        "copy", "blank", "put",
    };
    for (int i = 0; i < (int)(sizeof(methods) / sizeof(methods[0])); ++i) {
        if (py_slice_eq(name, length, methods[i])) {
            *out = py_make_builtin(PY_B_METHOD, name, length, &value);
            return 1;
        }
    }
    py_name_error("AttributeError", "widget has no attribute '", name, length,
                  "'", line);
    return 0;
}
