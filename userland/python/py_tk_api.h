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
    if (kind != PY_TK_ROOT && kind != PY_TK_VAR && parent == PY_NONE) {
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
        obj->gui_state |= PY_TK_MAPPED;
        const char* title = "tk";
        for (int i = 0; title[i] != '\0'; ++i) obj->gui_title[i] = title[i];
    } else if (parent != PY_NONE && kind != PY_TK_VAR) {
        obj->gui_parent = parent;
        if (parent->gui_first_child == PY_NONE) {
            parent->gui_first_child = obj;
        } else {
            struct PyObj* tail = parent->gui_first_child;
            while (tail->gui_next != PY_NONE) tail = tail->gui_next;
            tail->gui_next = obj;
        }
    }
    if (kind == PY_TK_LISTBOX || kind == PY_TK_CANVAS) {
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
        py_set_error("TclError",
                     "Toplevel is not supported (one window at a time)",
                     line);
        return py_none();
    }
    if (py_streq(name, "PhotoImage") || py_streq(name, "BitmapImage") ||
        py_streq(name, "Menu") || py_streq(name, "Scrollbar")) {
        py_name_error("TclError", "", name, py_str_len(name),
                      " is not supported yet", line);
        return py_none();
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
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        py_tk_destroy_widget(child, line);
    }
    obj->gui_state |= PY_TK_DESTROYED;
    obj->gui_state &= ~PY_TK_MAPPED;
    if (py_tk_focus == obj) py_tk_focus = PY_NONE;
    if (obj == py_tk_root) {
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

static void py_tk_after(int delay_ms, PyValue callback, PyValue* args,
                        int argc) {
    struct PyTkTimer* timer =
        (struct PyTkTimer*)py_alloc((int)sizeof(struct PyTkTimer));
    timer->due_ms = py_tk_elapsed_ms + (delay_ms > 0 ? delay_ms : 0);
    timer->callback = callback;
    PyValue tuple = py_new_seq(PY_T_TUPLE, argc > 0 ? argc : 1);
    for (int i = 0; i < argc; ++i) py_seq_push(tuple, args[i]);
    timer->args = tuple;
    timer->next = py_tk_timers;
    py_tk_timers = timer;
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

    // Geometry managers.
    if (py_streq(name, "pack") || py_streq(name, "grid") ||
        py_streq(name, "place")) {
        py_tk_opt_set(obj, "_manager", py_str(name));
        for (int i = 0; i < kw_count; ++i) {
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
            py_tk_after((int)args[0].i, args[1], args + 2, argc - 2);
        }
        return py_str("after");
    }
    if (py_streq(name, "after_cancel")) return py_none();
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
    if (py_streq(name, "unbind")) return py_none();
    if (py_streq(name, "focus_set") || py_streq(name, "focus")) {
        py_tk_set_focus(obj);
        return py_none();
    }
    if (py_streq(name, "focus_get")) {
        return py_tk_focus != PY_NONE ? py_tk_widget_value(py_tk_focus)
                                      : py_none();
    }
    if (py_streq(name, "winfo_width")) return py_int(obj->gui_w);
    if (py_streq(name, "winfo_height")) return py_int(obj->gui_h);
    if (py_streq(name, "winfo_reqwidth") || py_streq(name, "winfo_reqheight")) {
        int w = 0, h = 0;
        py_tk_req_size(obj, &w, &h);
        return py_int(py_streq(name, "winfo_reqwidth") ? w : h);
    }
    if (py_streq(name, "winfo_exists")) {
        return py_bool(!(obj->gui_state & PY_TK_DESTROYED));
    }
    if (py_streq(name, "winfo_children")) {
        PyValue out = py_new_seq(PY_T_LIST, 8);
        for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
             child = child->gui_next) {
            py_seq_push(out, py_tk_widget_value(child));
        }
        return out;
    }
    // Root window controls.
    if (py_streq(name, "title")) {
        if (argc > 0) {
            PyValue text = py_to_str(args[0]);
            int n = text.o->length < 63 ? text.o->length : 63;
            for (int i = 0; i < n; ++i) obj->gui_title[i] = text.o->text[i];
            obj->gui_title[n] = '\0';
            if (py_tk_pixels != PY_NONE && py_platform != PY_NONE &&
                py_platform->gui_set_title != PY_NONE) {
                py_platform->gui_set_title(py_platform->ctx, obj->gui_title);
            }
            return py_none();
        }
        return py_str(obj->gui_title);
    }
    if (py_streq(name, "geometry")) {
        if (argc > 0 && args[0].type == PY_T_STR) {
            int w = 0, h = 0;
            const char* s = args[0].o->text;
            int i = 0;
            while (s[i] >= '0' && s[i] <= '9') w = w * 10 + s[i++] - '0';
            if (s[i] == 'x') {
                ++i;
                while (s[i] >= '0' && s[i] <= '9') h = h * 10 + s[i++] - '0';
            }
            if (w > 0) py_tk_opt_set(obj, "_geo_w", py_int(w));
            if (h > 0) py_tk_opt_set(obj, "_geo_h", py_int(h));
            py_tk_dirty = 1;
            return py_none();
        }
        char buffer[32];
        int pos = 0;
        char digits[16];
        py_format_int(py_tk_frame_w, digits, (int)sizeof(digits));
        for (int i = 0; digits[i] != '\0'; ++i) buffer[pos++] = digits[i];
        buffer[pos++] = 'x';
        py_format_int(py_tk_frame_h, digits, (int)sizeof(digits));
        for (int i = 0; digits[i] != '\0'; ++i) buffer[pos++] = digits[i];
        buffer[pos] = '\0';
        return py_str(buffer);
    }
    if (py_streq(name, "resizable") || py_streq(name, "minsize") ||
        py_streq(name, "maxsize") || py_streq(name, "protocol") ||
        py_streq(name, "iconbitmap") || py_streq(name, "attributes")) {
        return py_none();
    }
    if (py_streq(name, "withdraw") || py_streq(name, "iconify")) {
        if (py_platform != PY_NONE && py_platform->gui_close != PY_NONE &&
            py_tk_pixels != PY_NONE) {
            py_platform->gui_close(py_platform->ctx);
            py_tk_pixels = PY_NONE;
        }
        return py_none();
    }
    if (py_streq(name, "deiconify") || py_streq(name, "lift")) {
        py_tk_ensure_window(line);
        py_tk_dirty = 1;
        return py_none();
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
            return py_strn(obj->text != PY_NONE ? obj->text : "", obj->length);
        }
        if (py_streq(name, "insert")) {
            if (argc >= 2) {
                PyValue text = py_to_str(args[1]);
                int at = obj->length;
                if (args[0].type == PY_T_INT) at = (int)args[0].i;
                if (args[0].type == PY_T_STR &&
                    py_streq(args[0].o->text, "end")) {
                    at = obj->length;
                }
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
            }
            return py_none();
        }
        if (py_streq(name, "delete")) {
            int first = 0;
            int last = obj->length;
            if (argc >= 1 && args[0].type == PY_T_INT) first = (int)args[0].i;
            if (argc >= 2 && args[1].type == PY_T_INT) last = (int)args[1].i;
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
            return py_none();
        }
        if (py_streq(name, "icursor")) {
            if (argc >= 1 && py_is_number(args[0])) {
                obj->gui_cursor = (int)args[0].i;
            }
            return py_none();
        }
        if (py_streq(name, "index")) return py_int(obj->gui_cursor);
        if (py_streq(name, "see") || py_streq(name, "xview") ||
            py_streq(name, "yview")) {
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
            return py_none();
        }
        if (py_streq(name, "get")) {
            int index = argc >= 1 && args[0].type == PY_T_INT
                            ? (int)args[0].i : obj->gui_cursor;
            if (index < 0 || index >= rows.o->count) return py_str("");
            return rows.o->items[index];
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
    // Canvas.
    if (obj->gui_kind == PY_TK_CANVAS) {
        if (py_streq(name, "create_line") || py_streq(name, "create_rectangle") ||
            py_streq(name, "create_oval") || py_streq(name, "create_text") ||
            py_streq(name, "create_polygon")) {
            const char* kind = name + 7;
            PyValue item = py_new_seq(PY_T_LIST, 9);
            py_seq_push(item, py_str(kind));
            int coords[4] = {0, 0, 0, 0};
            int coord_count = 0;
            for (int i = 0; i < argc && coord_count < 4; ++i) {
                if (py_is_number(args[i])) {
                    coords[coord_count++] =
                        (int)(args[i].type == PY_T_FLOAT ? args[i].f
                                                         : (double)args[i].i);
                } else if (args[i].type == PY_T_TUPLE ||
                           args[i].type == PY_T_LIST) {
                    for (int k = 0; k < args[i].o->count && coord_count < 4;
                         ++k) {
                        PyValue c = args[i].o->items[k];
                        if (py_is_number(c)) coords[coord_count++] = (int)c.i;
                    }
                }
            }
            for (int i = 0; i < 4; ++i) py_seq_push(item, py_int(coords[i]));
            PyValue fill = py_str("");
            PyValue outline = py_str("");
            PyValue width = py_int(1);
            PyValue label = py_str("");
            py_kw_find(kw_names, kw_values, kw_count, "fill", &fill);
            py_kw_find(kw_names, kw_values, kw_count, "outline", &outline);
            py_kw_find(kw_names, kw_values, kw_count, "width", &width);
            py_kw_find(kw_names, kw_values, kw_count, "text", &label);
            py_seq_push(item, fill);
            py_seq_push(item, outline);
            py_seq_push(item, width);
            py_seq_push(item, label);
            PyValue items = *obj->gui_items;
            py_seq_push(items, item);
            py_tk_dirty = 1;
            return py_int(items.o->count);
        }
        if (py_streq(name, "delete")) {
            PyValue items = *obj->gui_items;
            if (argc >= 1 && args[0].type == PY_T_STR) {
                items.o->count = 0;
            } else if (argc >= 1 && py_is_number(args[0])) {
                int index = (int)args[0].i - 1;
                if (index >= 0 && index < items.o->count) {
                    items.o->items[index] = py_none();
                }
            }
            py_tk_dirty = 1;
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
            if (argc >= 5) {
                for (int i = 0; i < 4; ++i) {
                    if (py_is_number(args[i + 1])) {
                        item.o->items[i + 1] = py_int(args[i + 1].i);
                    }
                }
                py_tk_dirty = 1;
                return py_none();
            }
            PyValue out = py_new_seq(PY_T_LIST, 4);
            for (int i = 0; i < 4; ++i) py_seq_push(out, item.o->items[i + 1]);
            return out;
        }
        if (py_streq(name, "itemconfig") || py_streq(name, "itemconfigure")) {
            py_tk_dirty = 1;
            return py_none();
        }
        if (py_streq(name, "move")) {
            py_tk_dirty = 1;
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
        "flash", "trace_add", "trace",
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
