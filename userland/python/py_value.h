// SagamiOS Python subset interpreter: values, arena, formatting.
//
// This is an original, small interpreter for a practical subset of
// Python 3 (see userland/python/README.md for the supported range).
// It is not CPython and not MicroPython; no third-party code is used.
//
// Memory model: everything a session allocates (AST, strings, lists,
// environments) comes from one bump arena that is reset when the
// `python` command exits. There is no per-object free and no GC, so
// long-running programs that allocate without bound will eventually
// report MemoryError instead of leaking into the rest of the shell.
#pragma once

// 8 MiB: the bundled tkinter apps (5-8 KiB of source each) need
// most of 1 MiB just for their ASTs in this tree-walking design.
// Sized for the PyQt shim module (a large Python-level library)
// plus a user program; see py_pyqt.h.
#define PY_ARENA_SIZE (24 * 1024 * 1024)
#define PY_MAX_DEPTH 100
#define PY_NONE ((void*)0)

typedef long long py_i64;
typedef unsigned long long py_u64;

struct PyNode;
struct PyEnv;

// GUI event from the platform (tkinter module). type 1 = key
// (code is a kernel Key ordinal), type 3 = pointer (x/y absolute in
// window-frame coordinates, buttons bitfield 1/2/4).
struct PyGuiEvent {
    int type;
    int code;
    int x;
    int y;
    int buttons;
};

// Platform hooks supplied by the host (terminal shell or host test).
// All callbacks may be PY_NONE except write_text.
struct PyPlatform {
    void* ctx;
    void (*write_text)(void* ctx, const char* text, int length);
    // Read one line (without newline) into buffer; return length or -1 on EOF.
    int (*read_line)(void* ctx, char* buffer, int capacity);
    // File access for open(): return handle >= 0 or -1. mode: 0 read,
    // 1 write/truncate, 2 append.
    int (*file_open)(void* ctx, const char* path, int mode);
    int (*file_read)(void* ctx, int handle, char* buffer, int capacity);
    int (*file_write)(void* ctx, int handle, const char* text, int length);
    void (*file_close)(void* ctx, int handle);
    // Return 1 when the user asked to interrupt (Ctrl-C), else 0.
    int (*poll_interrupt)(void* ctx);
    // Seconds since boot / wall clock for time.time(); 0 when unknown.
    double (*now_seconds)(void* ctx);
    void (*sleep_ms)(void* ctx, int milliseconds);
    const char* cwd;
    // Fill names (NUL separated, double NUL at end) for os.listdir.
    int (*list_dir)(void* ctx, const char* path, char* buffer, int capacity);
    // Filesystem mutation for os.remove/mkdir/rename: 0 on success.
    int (*file_remove)(void* ctx, const char* path);
    int (*file_mkdir)(void* ctx, const char* path);
    int (*file_rename)(void* ctx, const char* old_path, const char* new_path);
    // Path type for os.path: 0 missing, 1 file, 2 directory.
    int (*file_type)(void* ctx, const char* path);
    // Broken-down wall clock (RTC) for time.localtime/strftime.
    // Fill fields[0..5] = year, month, day, hour, minute, second;
    // return 0 on success, -1 when no clock is available.
    int (*wall_clock)(void* ctx, int* fields);
    // GUI window for the tkinter module. gui_open allocates the frame
    // and returns its pixel buffer (tightly packed 0xAARRGGBB);
    // gui_poll returns 1 when an event was read. All may be PY_NONE
    // on hosts without a display; tkinter then raises TclError.
    int (*gui_open)(void* ctx, int width, int height, const char* title,
                    unsigned int** pixels);
    int (*gui_present)(void* ctx);
    void (*gui_set_title)(void* ctx, const char* title);
    void (*gui_close)(void* ctx);
    int (*gui_poll)(void* ctx, struct PyGuiEvent* event);
};

enum PyType {
    PY_T_NONE = 0,
    PY_T_BOOL,
    PY_T_INT,
    PY_T_FLOAT,
    PY_T_STR,
    PY_T_LIST,
    PY_T_TUPLE,
    PY_T_SET,
    PY_T_DICT,
    PY_T_RANGE,
    PY_T_FUNC,
    PY_T_BUILTIN,
    PY_T_MODULE,
    PY_T_FILE,
    PY_T_WIDGET,
    PY_T_CLASS,
    PY_T_INSTANCE,
    PY_T_SUPER,
    PY_T_ITERATOR // items are in aux_value (a list), index in length
};

struct PyValue;
struct PyObj {
    int type;
    // str / module name / file path
    int length;
    char* text;
    // list / tuple / set items; dict keys (vals in dict_vals)
    struct PyValue* items;
    struct PyValue* dict_vals;
    int count;
    int capacity;
    // range
    py_i64 range_start;
    py_i64 range_stop;
    py_i64 range_step;
    // function
    struct PyNode* func_node;
    struct PyEnv* closure;
    // builtin (id) and bound-method receiver
    int builtin_id;
    struct PyValue* bound_self;
    // file
    int file_handle;
    int file_writable;
    int file_closed;
    // tkinter widget (options live in the dict storage above; entry
    // text and variable values live in text/length)
    int gui_kind;
    int gui_x;
    int gui_y;
    int gui_w;
    int gui_h;
    int gui_state; // flags: mapped, destroyed, checked, ...
    int gui_cursor;
    struct PyObj* gui_parent;
    struct PyObj* gui_first_child;
    struct PyObj* gui_next;
    struct PyValue* gui_command;
    struct PyValue* gui_variable;
    struct PyValue* gui_items;    // canvas items / listbox rows (list)
    struct PyValue* gui_bindings; // event name -> handler (dict)
    char gui_title[64];
    // classes and instances (py_class.h). A class namespace and an
    // instance __dict__ live in the dict storage above (items are the
    // string keys, dict_vals the values). `cls` is an instance's
    // class, a method's defining class, or a super proxy's start
    // class. `widget` is the real tkinter widget an instance of a
    // widget subclass delegates to, once its __init__ created one.
    struct PyObj* cls;
    struct PyValue* cls_bases;
    int cls_base_count;
    struct PyValue* cls_mro;
    int cls_mro_count;
    struct PyValue* widget;
    struct PyValue* aux_value;  // property setter / unbound widget base
    struct PyValue* aux_value2; // property deleter
    int is_static;              // function wrapped by @staticmethod
};

struct PyValue {
    int type;
    py_i64 i;
    double f;
    struct PyObj* o;
};
typedef struct PyValue PyValue;

// ---- session-wide state (single interpreter instance) ----
static unsigned char py_arena[PY_ARENA_SIZE];
static int py_arena_used;
static struct PyPlatform* py_platform;
static int py_error;
static char py_error_kind[32];
static char py_error_msg[192];
static int py_error_line;
static const char* py_current_file;
static int py_depth;
static py_u64 py_rng_state;

static void py_set_error(const char* kind, const char* msg, int line);
static int py_str_len(const char* s);
static void py_copy(char* dst, const char* src, int capacity);

static void* py_alloc(int size) {
    if (size < 0) size = 0;
    int aligned = (size + 7) & ~7;
    if (py_arena_used + aligned > PY_ARENA_SIZE) {
        if (!py_error) py_set_error("MemoryError", "interpreter arena exhausted", 0);
        // Hand back a scratch block so callers can unwind safely.
        static unsigned char scratch[256];
        for (int i = 0; i < 256; ++i) scratch[i] = 0;
        return scratch;
    }
    void* p = py_arena + py_arena_used;
    py_arena_used += aligned;
    unsigned char* bytes = (unsigned char*)p;
    for (int i = 0; i < aligned; ++i) bytes[i] = 0;
    return p;
}

static int py_str_len(const char* s) {
    int n = 0;
    while (s[n] != '\0') ++n;
    return n;
}

static void py_copy(char* dst, const char* src, int capacity) {
    int i = 0;
    while (i + 1 < capacity && src[i] != '\0') {
        dst[i] = src[i];
        ++i;
    }
    if (capacity > 0) dst[i] = '\0';
}

static int py_streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] == b[i]) {
        if (a[i] == '\0') return 1;
        ++i;
    }
    return 0;
}

static int py_slice_eq(const char* a, int a_len, const char* b) {
    if (py_str_len(b) != a_len) return 0;
    for (int i = 0; i < a_len; ++i) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

static char* py_strndup(const char* s, int length) {
    char* out = (char*)py_alloc(length + 1);
    for (int i = 0; i < length; ++i) out[i] = s[i];
    out[length] = '\0';
    return out;
}

static void py_set_error(const char* kind, const char* msg, int line) {
    if (py_error) return;
    py_error = 1;
    py_copy(py_error_kind, kind, (int)sizeof(py_error_kind));
    py_copy(py_error_msg, msg, (int)sizeof(py_error_msg));
    py_error_line = line;
}

static void py_clear_error(void) {
    py_error = 0;
    py_error_kind[0] = '\0';
    py_error_msg[0] = '\0';
    py_error_line = 0;
}

// Error with one interpolated name, e.g. NameError: name 'x' is not defined
static void py_name_error(const char* kind, const char* prefix, const char* name, int name_len,
                          const char* suffix, int line) {
    char buffer[192];
    int pos = 0;
    const char* parts[3];
    parts[0] = prefix;
    parts[2] = suffix;
    for (int i = 0; parts[0][i] != '\0' && pos < 180; ++i) buffer[pos++] = parts[0][i];
    for (int i = 0; i < name_len && pos < 180; ++i) buffer[pos++] = name[i];
    for (int i = 0; parts[2][i] != '\0' && pos < 190; ++i) buffer[pos++] = parts[2][i];
    buffer[pos] = '\0';
    py_set_error(kind, buffer, line);
}

// ---- output ----
static void py_write(const char* text, int length) {
    if (py_platform != PY_NONE && py_platform->write_text != PY_NONE) {
        py_platform->write_text(py_platform->ctx, text, length);
    }
}
static void py_puts(const char* text) { py_write(text, py_str_len(text)); }

// ---- value constructors ----
static PyValue py_none(void) {
    PyValue v;
    v.type = PY_T_NONE; v.i = 0; v.f = 0; v.o = PY_NONE;
    return v;
}
static PyValue py_bool(int b) {
    PyValue v;
    v.type = PY_T_BOOL; v.i = b ? 1 : 0; v.f = 0; v.o = PY_NONE;
    return v;
}
static PyValue py_int(py_i64 i) {
    PyValue v;
    v.type = PY_T_INT; v.i = i; v.f = 0; v.o = PY_NONE;
    return v;
}
static PyValue py_float(double f) {
    PyValue v;
    v.type = PY_T_FLOAT; v.i = 0; v.f = f; v.o = PY_NONE;
    return v;
}
static struct PyObj* py_new_obj(int type) {
    struct PyObj* o = (struct PyObj*)py_alloc((int)sizeof(struct PyObj));
    o->type = type;
    o->file_handle = -1;
    return o;
}
static PyValue py_strn(const char* s, int length) {
    struct PyObj* o = py_new_obj(PY_T_STR);
    o->text = py_strndup(s, length);
    o->length = length;
    PyValue v;
    v.type = PY_T_STR; v.i = 0; v.f = 0; v.o = o;
    return v;
}
static PyValue py_str(const char* s) { return py_strn(s, py_str_len(s)); }

static PyValue py_new_seq(int type, int capacity) {
    struct PyObj* o = py_new_obj(type);
    if (capacity < 4) capacity = 4;
    o->items = (PyValue*)py_alloc((int)sizeof(PyValue) * capacity);
    o->capacity = capacity;
    o->count = 0;
    PyValue v;
    v.type = type; v.i = 0; v.f = 0; v.o = o;
    return v;
}
static void py_seq_reserve(struct PyObj* o, int needed) {
    if (needed <= o->capacity) return;
    int cap = o->capacity > 0 ? o->capacity : 4;
    while (cap < needed) cap *= 2;
    PyValue* items = (PyValue*)py_alloc((int)sizeof(PyValue) * cap);
    for (int i = 0; i < o->count; ++i) items[i] = o->items[i];
    o->items = items;
    if (o->type == PY_T_DICT || o->dict_vals != PY_NONE) {
        PyValue* vals = (PyValue*)py_alloc((int)sizeof(PyValue) * cap);
        for (int i = 0; i < o->count; ++i) vals[i] = o->dict_vals[i];
        o->dict_vals = vals;
    }
    o->capacity = cap;
}
static void py_seq_push(PyValue seq, PyValue item) {
    py_seq_reserve(seq.o, seq.o->count + 1);
    seq.o->items[seq.o->count++] = item;
}

static const char* py_type_name(int type) {
    switch (type) {
        case PY_T_NONE: return "NoneType";
        case PY_T_BOOL: return "bool";
        case PY_T_INT: return "int";
        case PY_T_FLOAT: return "float";
        case PY_T_STR: return "str";
        case PY_T_LIST: return "list";
        case PY_T_TUPLE: return "tuple";
        case PY_T_SET: return "set";
        case PY_T_DICT: return "dict";
        case PY_T_RANGE: return "range";
        case PY_T_FUNC: return "function";
        case PY_T_BUILTIN: return "builtin_function_or_method";
        case PY_T_MODULE: return "module";
        case PY_T_FILE: return "file";
        case PY_T_WIDGET: return "widget";
        case PY_T_CLASS: return "type";
        case PY_T_SUPER: return "super";
        case PY_T_ITERATOR: return "list_iterator";
        default: return "object";
    }
}

// Name of a value's type for messages; instances report their class.
static const char* py_value_type_name(PyValue v) {
    if (v.type == PY_T_INSTANCE && v.o != PY_NONE && v.o->cls != PY_NONE &&
        v.o->cls->text != PY_NONE) {
        return v.o->cls->text;
    }
    if (v.type == PY_T_CLASS && v.o != PY_NONE && v.o->text != PY_NONE) {
        return v.o->text;
    }
    return py_type_name(v.type);
}

// Resolve a value to the real tkinter widget behind it, if any: a
// widget resolves to itself, an instance of a widget subclass (once
// super().__init__() created its widget) resolves to that widget,
// and a super proxy resolves through its instance. Anything else is
// returned unchanged. The tkinter layer can use this wherever it
// accepts a parent widget, a variable, or a command target, so that
// e.g. tk.Label(app) works when app is a tk.Tk subclass instance.
static PyValue py_resolve_widget(PyValue v) {
    if (v.type == PY_T_INSTANCE && v.o != PY_NONE &&
        v.o->widget != PY_NONE) {
        return *v.o->widget;
    }
    if (v.type == PY_T_SUPER && v.o != PY_NONE &&
        v.o->bound_self != PY_NONE) {
        return py_resolve_widget(*v.o->bound_self);
    }
    return v;
}
__attribute__((unused)) static int py_is_widget_like(PyValue v) {
    return py_resolve_widget(v).type == PY_T_WIDGET;
}
__attribute__((unused)) static struct PyObj* py_widget_obj(PyValue v) {
    PyValue resolved = py_resolve_widget(v);
    return resolved.type == PY_T_WIDGET ? resolved.o : PY_NONE;
}

// Instance hooks defined in py_class.h (included later). Each sets
// *handled when the class defines the matching dunder method.
static int py_instance_truthy(PyValue v, int* handled);
static int py_instance_to_str(PyValue v, int is_repr, PyValue* out);
static int py_instance_equal(PyValue a, PyValue b, int* handled);
static int py_instance_compare(const char* op, PyValue a, PyValue b, int line,
                               int* result);

static int py_is_number(PyValue v) {
    return v.type == PY_T_INT || v.type == PY_T_FLOAT || v.type == PY_T_BOOL;
}
static double py_as_double(PyValue v) {
    return v.type == PY_T_FLOAT ? v.f : (double)v.i;
}
static int py_truthy(PyValue v) {
    switch (v.type) {
        case PY_T_NONE: return 0;
        case PY_T_BOOL:
        case PY_T_INT: return v.i != 0;
        case PY_T_FLOAT: return v.f != 0.0;
        case PY_T_STR: return v.o->length > 0;
        case PY_T_LIST:
        case PY_T_TUPLE:
        case PY_T_SET:
        case PY_T_DICT: return v.o->count > 0;
        case PY_T_INSTANCE: {
            int handled = 0;
            int result = py_instance_truthy(v, &handled);
            return handled ? result : 1;
        }
        default: return 1;
    }
}

// ---- number formatting (no libc printf in freestanding userland) ----
static int py_format_int(py_i64 value, char* out, int capacity) {
    char digits[24];
    int count = 0;
    int negative = value < 0;
    py_u64 magnitude = negative ? (py_u64)(-(value + 1)) + 1 : (py_u64)value;
    if (magnitude == 0) digits[count++] = '0';
    while (magnitude > 0) {
        digits[count++] = (char)('0' + (magnitude % 10));
        magnitude /= 10;
    }
    int pos = 0;
    if (negative && pos + 1 < capacity) out[pos++] = '-';
    while (count > 0 && pos + 1 < capacity) out[pos++] = digits[--count];
    if (capacity > 0) out[pos] = '\0';
    return pos;
}

static double py_fabs(double x) { return x < 0 ? -x : x; }

// Lay out significant digits (value = d.ddd * 10^exponent) in Python
// repr style: fixed notation inside [1e-4, 1e16), exponent outside.
static int py_format_float_layout(int negative, const char* digits, int ndigits,
                                  int exponent, char* out, int capacity) {
    int pos = 0;
    if (negative && pos + 1 < capacity) out[pos++] = '-';
    if (exponent >= 16 || exponent < -4) {
        if (pos + 1 < capacity) out[pos++] = digits[0];
        if (pos + 1 < capacity) out[pos++] = '.';
        if (ndigits == 1 && pos + 1 < capacity) out[pos++] = '0';
        for (int i = 1; i < ndigits && pos + 1 < capacity; ++i) out[pos++] = digits[i];
        if (pos + 1 < capacity) out[pos++] = 'e';
        if (pos + 1 < capacity) out[pos++] = exponent < 0 ? '-' : '+';
        int e = exponent < 0 ? -exponent : exponent;
        if (e < 10 && pos + 1 < capacity) out[pos++] = '0';
        char ebuf[8];
        int elen = py_format_int(e, ebuf, (int)sizeof(ebuf));
        for (int i = 0; i < elen && pos + 1 < capacity; ++i) out[pos++] = ebuf[i];
    } else if (exponent >= 0) {
        int int_digits = exponent + 1;
        for (int i = 0; i < int_digits && pos + 1 < capacity; ++i) {
            out[pos++] = i < ndigits ? digits[i] : '0';
        }
        if (pos + 1 < capacity) out[pos++] = '.';
        if (ndigits <= int_digits && pos + 1 < capacity) out[pos++] = '0';
        for (int i = int_digits; i < ndigits && pos + 1 < capacity; ++i) {
            out[pos++] = digits[i];
        }
    } else {
        if (pos + 1 < capacity) out[pos++] = '0';
        if (pos + 1 < capacity) out[pos++] = '.';
        for (int i = 0; i < -exponent - 1 && pos + 1 < capacity; ++i) {
            out[pos++] = '0';
        }
        for (int i = 0; i < ndigits && pos + 1 < capacity; ++i) out[pos++] = digits[i];
    }
    if (capacity > 0) out[pos] = '\0';
    return pos;
}

// Parse back a formatted float for the shortest-repr round-trip check.
// The mantissa is accumulated as an integer and scaled by a single
// multiplication/division so the result is correctly rounded.
static double py_parse_double_simple(const char* text) {
    int i = 0;
    int sign = 1;
    if (text[i] == '-') { sign = -1; ++i; }
    py_u64 mantissa = 0;
    int exponent10 = 0;
    while (text[i] >= '0' && text[i] <= '9') {
        mantissa = mantissa * 10 + (py_u64)(text[i] - '0');
        ++i;
    }
    if (text[i] == '.') {
        ++i;
        while (text[i] >= '0' && text[i] <= '9') {
            mantissa = mantissa * 10 + (py_u64)(text[i] - '0');
            --exponent10;
            ++i;
        }
    }
    if (text[i] == 'e' || text[i] == 'E') {
        ++i;
        int exp_sign = 1;
        if (text[i] == '+' || text[i] == '-') {
            if (text[i] == '-') exp_sign = -1;
            ++i;
        }
        int exponent = 0;
        while (text[i] >= '0' && text[i] <= '9') {
            exponent = exponent * 10 + (text[i] - '0');
            ++i;
        }
        exponent10 += exp_sign * exponent;
    }
    double value = (double)mantissa;
    double scale = 1.0;
    int steps = exponent10 < 0 ? -exponent10 : exponent10;
    for (int k = 0; k < steps; ++k) scale *= 10.0;
    value = exponent10 < 0 ? value / scale : value * scale;
    return sign * value;
}

// Format like Python repr for float: the shortest decimal (15-17
// significant digits) that round-trips to the same double.
static int py_format_float(double value, char* out, int capacity) {
    if (value != value) { py_copy(out, "nan", capacity); return py_str_len(out); }
    if (value > 1.7976931348623157e308) { py_copy(out, "inf", capacity); return 3; }
    if (value < -1.7976931348623157e308) { py_copy(out, "-inf", capacity); return 4; }
    if (value == 0.0) { py_copy(out, "0.0", capacity); return 3; }
    int negative = value < 0;
    double magnitude = negative ? -value : value;
    // Normalize to [1, 10) tracking the decimal exponent.
    double normalized = magnitude;
    int exponent = 0;
    while (normalized >= 10.0) { normalized /= 10.0; ++exponent; }
    while (normalized < 1.0) { normalized *= 10.0; --exponent; }
    // Extract 18 significant digits; the 18th drives rounding.
    char digits[24];
    double rest = normalized;
    for (int i = 0; i < 18; ++i) {
        int digit = (int)rest;
        if (digit > 9) digit = 9;
        digits[i] = (char)('0' + digit);
        rest = (rest - digit) * 10.0;
    }
    for (int precision = 15; precision <= 17; ++precision) {
        char rounded[24];
        for (int i = 0; i < precision; ++i) rounded[i] = digits[i];
        int exp = exponent;
        if (digits[precision] >= '5') {
            int i = precision - 1;
            while (i >= 0 && rounded[i] == '9') rounded[i--] = '0';
            if (i < 0) {
                rounded[0] = '1';
                ++exp;
            } else {
                rounded[i] = (char)(rounded[i] + 1);
            }
        }
        int ndigits = precision;
        while (ndigits > 1 && rounded[ndigits - 1] == '0') --ndigits;
        char candidate[64];
        py_format_float_layout(negative, rounded, ndigits, exp, candidate,
                               (int)sizeof(candidate));
        if (precision == 17 || py_parse_double_simple(candidate) == value) {
            py_copy(out, candidate, capacity);
            return py_str_len(out);
        }
    }
    return 0;
}

// Fixed-point formatting for format(x, ".2f") and f-string specs.
static int py_format_float_fixed(double value, int decimals, char* out, int capacity) {
    if (decimals < 0) decimals = 0;
    if (decimals > 12) decimals = 12;
    int pos = 0;
    if (value < 0) {
        if (pos + 1 < capacity) out[pos++] = '-';
        value = -value;
    }
    double scale = 1.0;
    for (int i = 0; i < decimals; ++i) scale *= 10.0;
    double rounded = value * scale + 0.5;
    py_i64 scaled = (py_i64)rounded;
    py_i64 whole = decimals > 0 ? scaled / (py_i64)scale : scaled;
    py_i64 frac = decimals > 0 ? scaled % (py_i64)scale : 0;
    char buf[32];
    int len = py_format_int(whole, buf, (int)sizeof(buf));
    for (int i = 0; i < len && pos + 1 < capacity; ++i) out[pos++] = buf[i];
    if (decimals > 0) {
        if (pos + 1 < capacity) out[pos++] = '.';
        char fbuf[16];
        py_format_int(frac, fbuf, (int)sizeof(fbuf));
        int flen = py_str_len(fbuf);
        for (int i = flen; i < decimals && pos + 1 < capacity; ++i) out[pos++] = '0';
        for (int i = 0; i < flen && pos + 1 < capacity; ++i) out[pos++] = fbuf[i];
    }
    if (capacity > 0) out[pos] = '\0';
    return pos;
}

// ---- repr / str ----
static void py_repr_into(PyValue v, char* out, int capacity, int* pos, int depth);
static void py_append_text(char* out, int capacity, int* pos, const char* text, int length) {
    for (int i = 0; i < length && *pos + 1 < capacity; ++i) {
        out[(*pos)++] = text[i];
    }
    if (capacity > 0) out[*pos] = '\0';
}
static void py_append_str(char* out, int capacity, int* pos, const char* text) {
    py_append_text(out, capacity, pos, text, py_str_len(text));
}

static void py_repr_into(PyValue v, char* out, int capacity, int* pos, int depth) {
    char buf[64];
    if (depth > 24) {
        py_append_str(out, capacity, pos, "...");
        return;
    }
    switch (v.type) {
        case PY_T_NONE: py_append_str(out, capacity, pos, "None"); return;
        case PY_T_BOOL: py_append_str(out, capacity, pos, v.i ? "True" : "False"); return;
        case PY_T_INT:
            py_format_int(v.i, buf, (int)sizeof(buf));
            py_append_str(out, capacity, pos, buf);
            return;
        case PY_T_FLOAT:
            py_format_float(v.f, buf, (int)sizeof(buf));
            py_append_str(out, capacity, pos, buf);
            return;
        case PY_T_STR: {
            py_append_str(out, capacity, pos, "'");
            for (int i = 0; i < v.o->length; ++i) {
                char c = v.o->text[i];
                if (c == '\n') py_append_str(out, capacity, pos, "\\n");
                else if (c == '\t') py_append_str(out, capacity, pos, "\\t");
                else if (c == '\r') py_append_str(out, capacity, pos, "\\r");
                else if (c == '\\') py_append_str(out, capacity, pos, "\\\\");
                else if (c == '\'') py_append_str(out, capacity, pos, "\\'");
                else py_append_text(out, capacity, pos, &c, 1);
            }
            py_append_str(out, capacity, pos, "'");
            return;
        }
        case PY_T_LIST:
        case PY_T_TUPLE:
        case PY_T_SET: {
            if (v.type == PY_T_SET && v.o->count == 0) {
                py_append_str(out, capacity, pos, "set()");
                return;
            }
            py_append_str(out, capacity, pos,
                          v.type == PY_T_LIST ? "[" : v.type == PY_T_TUPLE ? "(" : "{");
            for (int i = 0; i < v.o->count; ++i) {
                if (i > 0) py_append_str(out, capacity, pos, ", ");
                py_repr_into(v.o->items[i], out, capacity, pos, depth + 1);
            }
            if (v.type == PY_T_TUPLE && v.o->count == 1) {
                py_append_str(out, capacity, pos, ",");
            }
            py_append_str(out, capacity, pos,
                          v.type == PY_T_LIST ? "]" : v.type == PY_T_TUPLE ? ")" : "}");
            return;
        }
        case PY_T_DICT: {
            py_append_str(out, capacity, pos, "{");
            for (int i = 0; i < v.o->count; ++i) {
                if (i > 0) py_append_str(out, capacity, pos, ", ");
                py_repr_into(v.o->items[i], out, capacity, pos, depth + 1);
                py_append_str(out, capacity, pos, ": ");
                py_repr_into(v.o->dict_vals[i], out, capacity, pos, depth + 1);
            }
            py_append_str(out, capacity, pos, "}");
            return;
        }
        case PY_T_RANGE: {
            py_append_str(out, capacity, pos, "range(");
            py_format_int(v.o->range_start, buf, (int)sizeof(buf));
            py_append_str(out, capacity, pos, buf);
            py_append_str(out, capacity, pos, ", ");
            py_format_int(v.o->range_stop, buf, (int)sizeof(buf));
            py_append_str(out, capacity, pos, buf);
            if (v.o->range_step != 1) {
                py_append_str(out, capacity, pos, ", ");
                py_format_int(v.o->range_step, buf, (int)sizeof(buf));
                py_append_str(out, capacity, pos, buf);
            }
            py_append_str(out, capacity, pos, ")");
            return;
        }
        case PY_T_FUNC:
            if (v.o->bound_self != PY_NONE) {
                py_append_str(out, capacity, pos, "<bound method ");
                if (v.o->cls != PY_NONE && v.o->cls->text != PY_NONE) {
                    py_append_str(out, capacity, pos, v.o->cls->text);
                    py_append_str(out, capacity, pos, ".");
                }
                if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
                py_append_str(out, capacity, pos, ">");
                return;
            }
            py_append_str(out, capacity, pos, "<function ");
            if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
            py_append_str(out, capacity, pos, ">");
            return;
        case PY_T_CLASS:
            py_append_str(out, capacity, pos, "<class '");
            if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
            py_append_str(out, capacity, pos, "'>");
            return;
        case PY_T_INSTANCE: {
            PyValue text;
            if (py_instance_to_str(v, 1, &text)) {
                if (text.type == PY_T_STR) {
                    py_append_text(out, capacity, pos, text.o->text,
                                   text.o->length);
                }
                return;
            }
            py_append_str(out, capacity, pos, "<");
            py_append_str(out, capacity, pos, py_value_type_name(v));
            py_append_str(out, capacity, pos, " object>");
            return;
        }
        case PY_T_ITERATOR:
            py_append_str(out, capacity, pos, "<list_iterator object>");
            return;
        case PY_T_SUPER:
            py_append_str(out, capacity, pos, "<super: <class '");
            if (v.o->cls != PY_NONE && v.o->cls->text != PY_NONE) {
                py_append_str(out, capacity, pos, v.o->cls->text);
            }
            py_append_str(out, capacity, pos, "'>, ");
            if (v.o->bound_self != PY_NONE) {
                py_repr_into(*v.o->bound_self, out, capacity, pos, depth + 1);
            } else {
                py_append_str(out, capacity, pos, "None");
            }
            py_append_str(out, capacity, pos, ">");
            return;
        case PY_T_BUILTIN:
            if (v.o->text != PY_NONE && py_streq(v.o->text, "NotImplemented")) {
                py_append_str(out, capacity, pos, "NotImplemented");
                return;
            }
            if (v.o->file_writable) {
                py_append_str(out, capacity, pos, "<class '");
                if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
                py_append_str(out, capacity, pos, "'>");
                return;
            }
            py_append_str(out, capacity, pos, "<built-in ");
            if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
            py_append_str(out, capacity, pos, ">");
            return;
        case PY_T_MODULE:
            py_append_str(out, capacity, pos, "<module '");
            if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
            py_append_str(out, capacity, pos, "'>");
            return;
        case PY_T_FILE:
            py_append_str(out, capacity, pos, "<file '");
            if (v.o->text != PY_NONE) py_append_str(out, capacity, pos, v.o->text);
            py_append_str(out, capacity, pos, "'>");
            return;
        default:
            py_append_str(out, capacity, pos, "<object>");
            return;
    }
}

// String form used by print()/str(): strings print as themselves.
// Depth-indexed buffers: formatting an instance can run user code
// (__str__/__repr__) that formats other values, so a single shared
// buffer would be clobbered by the nested call.
static char py_repr_buffers[16][8192];
static int py_repr_depth;
static PyValue py_repr_value(PyValue v) {
    int slot = py_repr_depth++;
    char* buffer = slot < 16 ? py_repr_buffers[slot]
                             : (char*)py_alloc(8192);
    int pos = 0;
    buffer[0] = '\0';
    py_repr_into(v, buffer, 8192, &pos, 0);
    PyValue out = py_strn(buffer, pos);
    py_repr_depth--;
    return out;
}
static PyValue py_to_str(PyValue v) {
    if (v.type == PY_T_STR) return v;
    if (v.type == PY_T_INSTANCE) {
        PyValue text;
        if (py_instance_to_str(v, 0, &text)) return text;
    }
    return py_repr_value(v);
}
static PyValue py_to_repr(PyValue v) {
    return py_repr_value(v);
}

// ---- equality / ordering ----
static int py_values_equal(PyValue a, PyValue b, int depth) {
    if ((a.type == PY_T_INSTANCE || b.type == PY_T_INSTANCE) && depth <= 24) {
        int handled = 0;
        int result = py_instance_equal(a, b, &handled);
        if (handled) return result;
    }
    if (py_is_number(a) && py_is_number(b)) {
        if (a.type == PY_T_FLOAT || b.type == PY_T_FLOAT) {
            return py_as_double(a) == py_as_double(b);
        }
        return a.i == b.i;
    }
    if (a.type != b.type) return 0;
    switch (a.type) {
        case PY_T_NONE: return 1;
        case PY_T_STR:
            if (a.o->length != b.o->length) return 0;
            for (int i = 0; i < a.o->length; ++i) {
                if (a.o->text[i] != b.o->text[i]) return 0;
            }
            return 1;
        case PY_T_LIST:
        case PY_T_TUPLE:
            if (a.o->count != b.o->count || depth > 24) return 0;
            for (int i = 0; i < a.o->count; ++i) {
                if (!py_values_equal(a.o->items[i], b.o->items[i], depth + 1)) return 0;
            }
            return 1;
        case PY_T_SET: {
            if (a.o->count != b.o->count) return 0;
            for (int i = 0; i < a.o->count; ++i) {
                int found = 0;
                for (int j = 0; j < b.o->count; ++j) {
                    if (py_values_equal(a.o->items[i], b.o->items[j], depth + 1)) found = 1;
                }
                if (!found) return 0;
            }
            return 1;
        }
        case PY_T_DICT: {
            if (a.o->count != b.o->count || depth > 24) return 0;
            for (int i = 0; i < a.o->count; ++i) {
                int found = 0;
                for (int j = 0; j < b.o->count; ++j) {
                    if (py_values_equal(a.o->items[i], b.o->items[j], depth + 1)) {
                        found = py_values_equal(a.o->dict_vals[i], b.o->dict_vals[j], depth + 1);
                    }
                }
                if (!found) return 0;
            }
            return 1;
        }
        default: return a.o == b.o;
    }
}

// Returns -1/0/1, or 2 when the types cannot be ordered.
static int py_values_compare(PyValue a, PyValue b) {
    if (a.type == PY_T_INSTANCE || b.type == PY_T_INSTANCE) {
        int less = 0;
        if (py_instance_compare("<", a, b, 0, &less)) {
            if (py_error) return 2;
            if (less) return -1;
            return py_values_equal(a, b, 0) ? 0 : 1;
        }
        if (py_error) return 2;
    }
    if (py_is_number(a) && py_is_number(b)) {
        double x = py_as_double(a);
        double y = py_as_double(b);
        if (x < y) return -1;
        if (x > y) return 1;
        return 0;
    }
    if (a.type == PY_T_STR && b.type == PY_T_STR) {
        int n = a.o->length < b.o->length ? a.o->length : b.o->length;
        for (int i = 0; i < n; ++i) {
            unsigned char x = (unsigned char)a.o->text[i];
            unsigned char y = (unsigned char)b.o->text[i];
            if (x != y) return x < y ? -1 : 1;
        }
        if (a.o->length == b.o->length) return 0;
        return a.o->length < b.o->length ? -1 : 1;
    }
    if ((a.type == PY_T_LIST || a.type == PY_T_TUPLE) && a.type == b.type) {
        int n = a.o->count < b.o->count ? a.o->count : b.o->count;
        for (int i = 0; i < n; ++i) {
            if (!py_values_equal(a.o->items[i], b.o->items[i], 0)) {
                return py_values_compare(a.o->items[i], b.o->items[i]);
            }
        }
        if (a.o->count == b.o->count) return 0;
        return a.o->count < b.o->count ? -1 : 1;
    }
    return 2;
}

static int py_dict_find(PyValue dict, PyValue key) {
    for (int i = 0; i < dict.o->count; ++i) {
        if (py_values_equal(dict.o->items[i], key, 0)) return i;
    }
    return -1;
}
static void py_dict_set(PyValue dict, PyValue key, PyValue value) {
    int index = py_dict_find(dict, key);
    if (index >= 0) {
        dict.o->dict_vals[index] = value;
        return;
    }
    py_seq_reserve(dict.o, dict.o->count + 1);
    dict.o->items[dict.o->count] = key;
    dict.o->dict_vals[dict.o->count] = value;
    dict.o->count++;
}
static PyValue py_new_dict(void) {
    struct PyObj* o = py_new_obj(PY_T_DICT);
    o->items = (PyValue*)py_alloc((int)sizeof(PyValue) * 8);
    o->dict_vals = (PyValue*)py_alloc((int)sizeof(PyValue) * 8);
    o->capacity = 8;
    o->count = 0;
    PyValue v;
    v.type = PY_T_DICT; v.i = 0; v.f = 0; v.o = o;
    return v;
}
