// Built-in functions, methods of str/list/dict/set/file, and the small
// standard modules (math, sys, os, time, random, string).
#pragma once

enum PyBuiltinId {
    PY_B_METHOD = 1,
    PY_B_MODULE_FUNC,
    PY_B_EXCEPTION,
    PY_B_PRINT,
    PY_B_INPUT,
    PY_B_LEN,
    PY_B_RANGE,
    PY_B_ENUMERATE,
    PY_B_ZIP,
    PY_B_MAP,
    PY_B_FILTER,
    PY_B_SORTED,
    PY_B_REVERSED,
    PY_B_SUM,
    PY_B_MIN,
    PY_B_MAX,
    PY_B_ABS,
    PY_B_ROUND,
    PY_B_POW,
    PY_B_DIVMOD,
    PY_B_INT,
    PY_B_FLOAT,
    PY_B_STR,
    PY_B_BOOL,
    PY_B_LIST,
    PY_B_TUPLE,
    PY_B_SET,
    PY_B_DICT,
    PY_B_TYPE,
    PY_B_ISINSTANCE,
    PY_B_REPR,
    PY_B_CHR,
    PY_B_ORD,
    PY_B_HEX,
    PY_B_OCT,
    PY_B_BIN,
    PY_B_ID,
    PY_B_HASH,
    PY_B_CALLABLE,
    PY_B_HASATTR,
    PY_B_GETATTR,
    PY_B_OPEN,
    PY_B_EXIT,
    PY_B_HELP,
    PY_B_DIR,
    PY_B_GLOBALS,
    PY_B_LOCALS,
    PY_B_EVAL,
    PY_B_EXEC,
    PY_B_FORMAT,
    PY_B_ANY,
    PY_B_ALL,
    PY_B_IMPORT,
    PY_B_ITER,
    PY_B_NEXT,
    // Classes (py_class.h). Descriptor wrappers keep the wrapped
    // function in bound_self; property keeps fget there, fset in
    // aux_value and fdel in aux_value2.
    PY_B_SUPER,
    PY_B_OBJECT,
    PY_B_STATICMETHOD,
    PY_B_CLASSMETHOD,
    PY_B_PROPERTY,
    PY_B_PROPERTY_ACCESSOR, // .setter/.getter/.deleter of a property
    PY_B_WIDGET_INIT,       // __init__ of a tkinter widget base class
    PY_B_WIDGET_UNBOUND,    // e.g. tk.Tk.title, called with the instance
    PY_B_SETATTR,
    PY_B_DELATTR,
    PY_B_VARS,
    PY_B_ISSUBCLASS,
    PY_B_NOTIMPLEMENTED,
    PY_B_OBJECT_NEW,
    PY_B_OBJECT_SETATTR,
    PY_B_OBJECT_GETATTR
};

static PyValue py_make_builtin(int id, const char* name, int name_length,
                               PyValue* bound_self) {
    struct PyObj* o = py_new_obj(PY_T_BUILTIN);
    o->builtin_id = id;
    o->text = py_strndup(name, name_length);
    if (bound_self != PY_NONE) {
        o->bound_self = (PyValue*)py_alloc((int)sizeof(PyValue));
        *o->bound_self = *bound_self;
    }
    PyValue v;
    v.type = PY_T_BUILTIN; v.i = 0; v.f = 0; v.o = o;
    return v;
}

static PyValue py_make_type_object(const char* name) {
    int id = PY_B_TYPE;
    if (py_streq(name, "int")) id = PY_B_INT;
    else if (py_streq(name, "float")) id = PY_B_FLOAT;
    else if (py_streq(name, "str")) id = PY_B_STR;
    else if (py_streq(name, "bool")) id = PY_B_BOOL;
    else if (py_streq(name, "list")) id = PY_B_LIST;
    else if (py_streq(name, "tuple")) id = PY_B_TUPLE;
    else if (py_streq(name, "set")) id = PY_B_SET;
    else if (py_streq(name, "dict")) id = PY_B_DICT;
    else if (py_streq(name, "range")) id = PY_B_RANGE;
    PyValue v = py_make_builtin(id, name, py_str_len(name), PY_NONE);
    v.o->file_writable = 1; // marks a type object for repr()
    return v;
}

struct PyBuiltinEntry {
    const char* name;
    int id;
};
static const struct PyBuiltinEntry py_builtin_table[] = {
    {"print", PY_B_PRINT}, {"input", PY_B_INPUT}, {"len", PY_B_LEN},
    {"range", PY_B_RANGE}, {"enumerate", PY_B_ENUMERATE}, {"zip", PY_B_ZIP},
    {"map", PY_B_MAP}, {"filter", PY_B_FILTER}, {"sorted", PY_B_SORTED},
    {"reversed", PY_B_REVERSED}, {"sum", PY_B_SUM}, {"min", PY_B_MIN},
    {"max", PY_B_MAX}, {"abs", PY_B_ABS}, {"round", PY_B_ROUND},
    {"pow", PY_B_POW}, {"divmod", PY_B_DIVMOD}, {"int", PY_B_INT},
    {"float", PY_B_FLOAT}, {"str", PY_B_STR}, {"bool", PY_B_BOOL},
    {"list", PY_B_LIST}, {"tuple", PY_B_TUPLE}, {"set", PY_B_SET},
    {"dict", PY_B_DICT}, {"type", PY_B_TYPE}, {"isinstance", PY_B_ISINSTANCE},
    {"repr", PY_B_REPR}, {"chr", PY_B_CHR}, {"ord", PY_B_ORD},
    {"hex", PY_B_HEX}, {"oct", PY_B_OCT}, {"bin", PY_B_BIN},
    {"id", PY_B_ID}, {"hash", PY_B_HASH}, {"callable", PY_B_CALLABLE},
    {"hasattr", PY_B_HASATTR}, {"getattr", PY_B_GETATTR}, {"open", PY_B_OPEN},
    {"exit", PY_B_EXIT}, {"quit", PY_B_EXIT}, {"help", PY_B_HELP},
    {"dir", PY_B_DIR}, {"globals", PY_B_GLOBALS}, {"locals", PY_B_LOCALS},
    {"eval", PY_B_EVAL}, {"exec", PY_B_EXEC}, {"format", PY_B_FORMAT},
    {"any", PY_B_ANY}, {"all", PY_B_ALL}, {"__import__", PY_B_IMPORT},
    {"super", PY_B_SUPER}, {"object", PY_B_OBJECT},
    {"staticmethod", PY_B_STATICMETHOD},
    {"classmethod", PY_B_CLASSMETHOD}, {"property", PY_B_PROPERTY},
    {"setattr", PY_B_SETATTR}, {"delattr", PY_B_DELATTR},
    {"vars", PY_B_VARS}, {"issubclass", PY_B_ISSUBCLASS},
    {"iter", PY_B_ITER}, {"next", PY_B_NEXT},
};

static const char* const py_exception_names[] = {
    "Exception", "BaseException", "ValueError", "TypeError", "KeyError",
    "IndexError", "NameError", "AttributeError", "ZeroDivisionError",
    "RuntimeError", "StopIteration", "ImportError", "OSError", "IOError",
    "FileNotFoundError", "AssertionError", "SyntaxError", "IndentationError",
    "MemoryError", "RecursionError", "KeyboardInterrupt", "SystemExit",
    "EOFError", "NotImplementedError", "OverflowError", "LookupError",
    "ArithmeticError"
};

static int py_lookup_builtin(const char* name, int length, PyValue* out) {
    for (int i = 0; i < (int)(sizeof(py_builtin_table) / sizeof(py_builtin_table[0])); ++i) {
        if (py_slice_eq(name, length, py_builtin_table[i].name)) {
            int id = py_builtin_table[i].id;
            if (id == PY_B_INT || id == PY_B_FLOAT || id == PY_B_STR ||
                id == PY_B_BOOL || id == PY_B_LIST || id == PY_B_TUPLE ||
                id == PY_B_SET || id == PY_B_DICT || id == PY_B_RANGE) {
                *out = py_make_type_object(py_builtin_table[i].name);
            } else {
                *out = py_make_builtin(id, name, length, PY_NONE);
                if (id == PY_B_OBJECT) out->o->file_writable = 1;
            }
            return 1;
        }
    }
    if (py_slice_eq(name, length, "NotImplemented")) {
        *out = py_make_builtin(PY_B_NOTIMPLEMENTED, name, length, PY_NONE);
        return 1;
    }
    for (int i = 0;
         i < (int)(sizeof(py_exception_names) / sizeof(py_exception_names[0])); ++i) {
        if (py_slice_eq(name, length, py_exception_names[i])) {
            *out = py_make_builtin(PY_B_EXCEPTION, name, length, PY_NONE);
            out->o->file_writable = 1;
            return 1;
        }
    }
    return 0;
}

static int py_kw_find(struct PyName* kw_names, PyValue* kw_values, int kw_count,
                      const char* name, PyValue* out) {
    for (int i = 0; i < kw_count; ++i) {
        if (py_slice_eq(kw_names[i].text, kw_names[i].length, name)) {
            *out = kw_values[i];
            return 1;
        }
    }
    return 0;
}

static int py_check_argc(const char* name, int argc, int min, int max, int line) {
    if (argc >= min && (max < 0 || argc <= max)) return 1;
    char buffer[128];
    int pos = 0;
    for (int i = 0; name[i] != '\0' && pos < 60; ++i) buffer[pos++] = name[i];
    const char* suffix = "() got an unexpected number of arguments";
    for (int i = 0; suffix[i] != '\0' && pos < 126; ++i) buffer[pos++] = suffix[i];
    buffer[pos] = '\0';
    py_set_error("TypeError", buffer, line);
    return 0;
}

// Parse an int from a string (optional sign, base 0 = auto-detect).
static int py_parse_int_string(const char* text, int length, int base, py_i64* out) {
    int i = 0;
    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;
    int sign = 1;
    if (i < length && (text[i] == '+' || text[i] == '-')) {
        if (text[i] == '-') sign = -1;
        ++i;
    }
    if (base == 0) {
        base = 10;
        if (i + 1 < length && text[i] == '0') {
            if (text[i + 1] == 'x' || text[i + 1] == 'X') { base = 16; i += 2; }
            else if (text[i + 1] == 'o' || text[i + 1] == 'O') { base = 8; i += 2; }
            else if (text[i + 1] == 'b' || text[i + 1] == 'B') { base = 2; i += 2; }
        }
    } else if (base == 16 && i + 1 < length && text[i] == '0' &&
               (text[i + 1] == 'x' || text[i + 1] == 'X')) {
        i += 2;
    }
    if (i >= length) return 0;
    py_i64 value = 0;
    int digits = 0;
    while (i < length) {
        char c = text[i];
        if (c == '_') { ++i; continue; }
        if (c == ' ' || c == '\t') break;
        int d = -1;
        if (c >= '0' && c <= '9') d = c - '0';
        else if (c >= 'a' && c <= 'z') d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'Z') d = c - 'A' + 10;
        if (d < 0 || d >= base) return 0;
        value = value * base + d;
        ++digits;
        ++i;
    }
    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (digits == 0 || i != length) return 0;
    *out = sign * value;
    return 1;
}

static int py_parse_float_string(const char* text, int length, double* out) {
    int i = 0;
    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;
    int sign = 1;
    if (i < length && (text[i] == '+' || text[i] == '-')) {
        if (text[i] == '-') sign = -1;
        ++i;
    }
    if (i + 3 <= length && text[i] == 'i' && text[i + 1] == 'n' && text[i + 2] == 'f') {
        *out = sign * (1.0 / 0.0);
        return 1;
    }
    if (i + 3 <= length && text[i] == 'n' && text[i + 1] == 'a' && text[i + 2] == 'n') {
        *out = 0.0 / 0.0;
        return 1;
    }
    double value = 0;
    int digits = 0;
    while (i < length && py_is_digit(text[i])) {
        value = value * 10 + (text[i] - '0');
        ++digits;
        ++i;
    }
    if (i < length && text[i] == '.') {
        ++i;
        double scale = 0.1;
        while (i < length && py_is_digit(text[i])) {
            value += (text[i] - '0') * scale;
            scale /= 10.0;
            ++digits;
            ++i;
        }
    }
    if (digits == 0) return 0;
    if (i < length && (text[i] == 'e' || text[i] == 'E')) {
        ++i;
        int exp_sign = 1;
        if (i < length && (text[i] == '+' || text[i] == '-')) {
            if (text[i] == '-') exp_sign = -1;
            ++i;
        }
        int exponent = 0;
        int exp_digits = 0;
        while (i < length && py_is_digit(text[i])) {
            exponent = exponent * 10 + (text[i] - '0');
            ++exp_digits;
            ++i;
        }
        if (exp_digits == 0) return 0;
        double factor = 1;
        for (int k = 0; k < exponent; ++k) factor *= 10.0;
        value = exp_sign > 0 ? value * factor : value / factor;
    }
    while (i < length && (text[i] == ' ' || text[i] == '\t')) ++i;
    if (i != length) return 0;
    *out = sign * value;
    return 1;
}

// Sort a list value in place (insertion sort; lists here are small).
static void py_sort_list(PyValue list, PyValue key_func, int reverse, int line) {
    int count = list.o->count;
    PyValue* keys = (PyValue*)py_alloc((int)sizeof(PyValue) * (count > 0 ? count : 1));
    for (int i = 0; i < count; ++i) {
        if (key_func.type == PY_T_NONE) {
            keys[i] = list.o->items[i];
        } else {
            keys[i] = py_call_value(key_func, &list.o->items[i], 1, PY_NONE, PY_NONE,
                                    0, line);
            if (py_error) return;
        }
    }
    for (int i = 1; i < count; ++i) {
        PyValue item = list.o->items[i];
        PyValue key = keys[i];
        int j = i - 1;
        while (j >= 0) {
            int cmp = py_values_compare(keys[j], key);
            if (cmp == 2) {
                if (!py_values_equal(keys[j], key, 0)) {
                    py_type_error_op("<", keys[j], key, line);
                    return;
                }
                cmp = 0;
            }
            if (reverse ? cmp >= 0 : cmp <= 0) break;
            list.o->items[j + 1] = list.o->items[j];
            keys[j + 1] = keys[j];
            --j;
        }
        list.o->items[j + 1] = item;
        keys[j + 1] = key;
    }
}

static py_u64 py_rng_next(void) {
    if (py_rng_state == 0) py_rng_state = 0x9e3779b97f4a7c15ULL;
    py_u64 x = py_rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    py_rng_state = x;
    return x;
}

// ---- attribute access ----
static int py_is_method_name(int type, const char* name, int length) {
    static const char* const str_methods[] = {
        "upper", "lower", "title", "capitalize", "strip", "lstrip", "rstrip",
        "split", "rsplit", "splitlines", "join", "replace", "startswith",
        "endswith", "find", "rfind", "index", "count", "format", "zfill",
        "center", "ljust", "rjust", "isdigit", "isalpha", "isalnum",
        "isspace", "isupper", "islower", "partition", "removeprefix",
        "removesuffix"
    };
    static const char* const list_methods[] = {
        "append", "extend", "insert", "pop", "remove", "index", "count",
        "sort", "reverse", "copy", "clear"
    };
    static const char* const dict_methods[] = {
        "get", "keys", "values", "items", "pop", "setdefault", "update",
        "copy", "clear"
    };
    static const char* const set_methods[] = {
        "add", "discard", "remove", "union", "intersection", "difference",
        "copy", "clear", "issubset", "issuperset"
    };
    static const char* const file_methods[] = {
        "read", "readline", "readlines", "write", "close", "flush"
    };
    const char* const* table = PY_NONE;
    int count = 0;
    if (type == PY_T_STR) { table = str_methods; count = 31; }
    else if (type == PY_T_LIST) { table = list_methods; count = 11; }
    else if (type == PY_T_DICT) { table = dict_methods; count = 9; }
    else if (type == PY_T_SET) { table = set_methods; count = 10; }
    else if (type == PY_T_FILE) { table = file_methods; count = 6; }
    else if (type == PY_T_TUPLE) { table = list_methods; count = 0; }
    if (type == PY_T_TUPLE) {
        return py_slice_eq(name, length, "index") || py_slice_eq(name, length, "count");
    }
    for (int i = 0; i < count; ++i) {
        if (py_slice_eq(name, length, table[i])) return 1;
    }
    return 0;
}

static PyValue py_module_constant(const char* module, const char* name, int length,
                                  int* found);
static int py_module_has_function(const char* module, const char* name, int length);
// tkinter module (py_tkinter.h / py_tk_api.h, included later).
static int py_tk_module_has(const char* name, int length);
static PyValue py_tk_module_constant(const char* name, int length, int* found);
static PyValue py_tk_call(const char* name, PyValue* args, int argc,
                          struct PyName* kw_names, PyValue* kw_values,
                          int kw_count, int line);
static int py_tk_get_attr(PyValue value, const char* name, int length,
                          int line, PyValue* out);
// PyQt5/PyQt6 shim (py_pyqt.h, included later).
static int py_qt_is_module(const char* name);
static PyValue py_qt_module_constant(const char* module, const char* name,
                                     int length, int* found);
// Stdlib / GUI shims (py_shims.h, included later).
static int py_shim_is_module(const char* name);
static PyValue py_shim_module_constant(const char* module,
                                       const char* name, int length,
                                       int* found);

static int py_get_attr(PyValue value, const char* name, int length, int line,
                       PyValue* out) {
    if (value.type == PY_T_WIDGET) {
        return py_tk_get_attr(value, name, length, line, out);
    }
    if (value.type == PY_T_CLASS || value.type == PY_T_INSTANCE ||
        value.type == PY_T_SUPER) {
        return py_class_get_attr(value, name, length, line, out);
    }
    if (value.type == PY_T_BUILTIN &&
        (value.o->builtin_id == PY_B_STATICMETHOD ||
         value.o->builtin_id == PY_B_CLASSMETHOD ||
         value.o->builtin_id == PY_B_PROPERTY)) {
        return py_descriptor_get_attr(value, name, length, line, out);
    }
    if (value.type == PY_T_BUILTIN &&
        value.o->builtin_id == PY_B_MODULE_FUNC &&
        value.o->bound_self != PY_NONE &&
        value.o->bound_self->type == PY_T_MODULE &&
        value.o->bound_self->o->text != PY_NONE &&
        py_slice_eq(value.o->bound_self->o->text, 7, "tkinter") &&
        !py_slice_eq(name, length, "__name__")) {
        // tk.Tk.__init__(self, ...) and unbound widget methods such
        // as tk.Tk.title(self, ...) in widget subclasses.
        if (py_slice_eq(name, length, "__init__")) {
            *out = py_make_builtin(PY_B_WIDGET_INIT, name, length, &value);
            return 1;
        }
        *out = py_make_builtin(PY_B_WIDGET_UNBOUND, name, length, PY_NONE);
        out->o->aux_value = (PyValue*)py_alloc((int)sizeof(PyValue));
        *out->o->aux_value = value;
        return 1;
    }
    if (value.type == PY_T_MODULE) {
        int found = 0;
        PyValue constant = py_module_constant(value.o->text, name, length, &found);
        if (found) {
            *out = constant;
            return 1;
        }
        if (py_module_has_function(value.o->text, name, length)) {
            *out = py_make_builtin(PY_B_MODULE_FUNC, name, length, &value);
            return 1;
        }
        // os.path / sys.stdout sub-objects
        if (py_streq(value.o->text, "os") && py_slice_eq(name, length, "path")) {
            *out = py_make_module("os.path", 7, line);
            return !py_error;
        }
        if (py_streq(value.o->text, "sys") &&
            (py_slice_eq(name, length, "stdout") ||
             py_slice_eq(name, length, "stderr"))) {
            *out = py_make_module("sys.stdout", 10, line);
            return !py_error;
        }
        py_name_error("AttributeError", "module has no attribute '", name, length,
                      "'", line);
        return 0;
    }
    if (py_slice_eq(name, length, "__name__")) {
        if (value.type == PY_T_FUNC || value.type == PY_T_BUILTIN ||
            value.type == PY_T_MODULE) {
            *out = py_str(value.o->text != PY_NONE ? value.o->text : "");
            return 1;
        }
    }
    if (value.type == PY_T_FUNC) {
        if (py_slice_eq(name, length, "__self__") &&
            value.o->bound_self != PY_NONE) {
            *out = *value.o->bound_self;
            return 1;
        }
        if (py_slice_eq(name, length, "__func__") &&
            value.o->bound_self != PY_NONE) {
            PyValue unbound = value;
            struct PyObj* copy = py_new_obj(PY_T_FUNC);
            *copy = *value.o;
            copy->bound_self = PY_NONE;
            unbound.o = copy;
            *out = unbound;
            return 1;
        }
        if (py_slice_eq(name, length, "__qualname__")) {
            *out = py_str(value.o->text != PY_NONE ? value.o->text : "");
            return 1;
        }
        py_name_error("AttributeError", "function has no attribute '", name, length,
                      "'", line);
        return 0;
    }
    if (value.type == PY_T_BUILTIN &&
        (value.o->builtin_id == PY_B_OBJECT ||
         value.o->builtin_id == PY_B_EXCEPTION)) {
        if (py_slice_eq(name, length, "__init__")) {
            *out = py_make_builtin(PY_B_WIDGET_INIT, name, length, &value);
            return 1;
        }
        if (py_slice_eq(name, length, "__new__")) {
            *out = py_make_builtin(PY_B_OBJECT_NEW, name, length, &value);
            return 1;
        }
        if (py_slice_eq(name, length, "__setattr__")) {
            *out = py_make_builtin(PY_B_OBJECT_SETATTR, name, length,
                                   &value);
            return 1;
        }
        if (py_slice_eq(name, length, "__getattribute__")) {
            *out = py_make_builtin(PY_B_OBJECT_GETATTR, name, length,
                                   &value);
            return 1;
        }
    }
    if (value.type == PY_T_BUILTIN) {
        py_name_error("AttributeError", "function has no attribute '", name, length,
                      "'", line);
        return 0;
    }
    if (py_is_method_name(value.type, name, length)) {
        *out = py_make_builtin(PY_B_METHOD, name, length, &value);
        return 1;
    }
    char buffer[128];
    int pos = 0;
    buffer[pos++] = '\'';
    const char* type_name = py_value_type_name(value);
    for (int i = 0; type_name[i] != '\0' && pos < 60; ++i) buffer[pos++] = type_name[i];
    const char* middle = "' object has no attribute '";
    for (int i = 0; middle[i] != '\0' && pos < 100; ++i) buffer[pos++] = middle[i];
    for (int i = 0; i < length && pos < 125; ++i) buffer[pos++] = name[i];
    buffer[pos++] = '\'';
    buffer[pos] = '\0';
    py_set_error("AttributeError", buffer, line);
    return 0;
}

// ---- modules ----
static const char* const py_known_modules[] = {
    "math", "sys", "os", "os.path", "sys.stdout", "time", "random", "string",
    "tkinter", "tkinter.ttk", "tkinter.messagebox",
    "PyQt5", "PyQt6", "PyQt5.QtWidgets", "PyQt6.QtWidgets",
    "PyQt5.QtCore", "PyQt6.QtCore", "PyQt5.QtGui", "PyQt6.QtGui",
    "json", "re", "collections", "itertools", "functools", "datetime",
    "pathlib", "csv", "urllib", "urllib.parse", "urllib.request",
    "urllib.error", "textwrap", "statistics", "heapq", "bisect",
    "base64", "binascii", "hashlib", "copy", "operator", "io",
    "enum", "dataclasses", "typing",
    "pygame", "pygame.display", "pygame.event", "pygame.draw",
    "pygame.font", "pygame.time", "pygame.key", "pygame.mouse",
    "pygame.locals", "customtkinter", "wx", "PySimpleGUI",
    "dearpygui", "dearpygui.dearpygui", "kivy", "kivy.app",
    "kivy.uix.widget", "kivy.uix.label", "kivy.uix.button",
    "kivy.uix.textinput", "kivy.uix.boxlayout", "kivy.clock",
    "kivy.core.window"
};

static PyValue py_make_module(const char* name, int length, int line) {
    for (int i = 0; i < (int)(sizeof(py_known_modules) / sizeof(py_known_modules[0])); ++i) {
        if (py_slice_eq(name, length, py_known_modules[i])) {
            struct PyObj* o = py_new_obj(PY_T_MODULE);
            o->text = py_strndup(name, length);
            o->length = length;
            PyValue v;
            v.type = PY_T_MODULE; v.i = 0; v.f = 0; v.o = o;
            return v;
        }
    }
    py_name_error("ModuleNotFoundError", "No module named '", name, length, "'", line);
    return py_none();
}

static PyValue py_module_constant(const char* module, const char* name, int length,
                                  int* found) {
    *found = 1;
    if (py_streq(module, "math")) {
        if (py_slice_eq(name, length, "pi")) return py_float(3.141592653589793);
        if (py_slice_eq(name, length, "e")) return py_float(2.718281828459045);
        if (py_slice_eq(name, length, "tau")) return py_float(6.283185307179586);
        if (py_slice_eq(name, length, "inf")) return py_float(1.0 / 0.0);
        if (py_slice_eq(name, length, "nan")) return py_float(0.0 / 0.0);
    } else if (py_streq(module, "sys")) {
        if (py_slice_eq(name, length, "argv")) return py_argv_value;
        if (py_slice_eq(name, length, "version")) {
            return py_str("3.11.0 (SagamiOS Python subset)");
        }
        if (py_slice_eq(name, length, "platform")) return py_str("sagamios");
        if (py_slice_eq(name, length, "maxsize")) return py_int(9223372036854775807LL);
    } else if (py_streq(module, "os")) {
        if (py_slice_eq(name, length, "name")) return py_str("posix");
        if (py_slice_eq(name, length, "sep")) return py_str("/");
        if (py_slice_eq(name, length, "linesep")) return py_str("\n");
    } else if (py_streq(module, "tkinter") ||
               py_streq(module, "tkinter.ttk") ||
               py_streq(module, "tkinter.messagebox")) {
        return py_tk_module_constant(name, length, found);
    } else if (py_qt_is_module(module)) {
        return py_qt_module_constant(module, name, length, found);
    } else if (py_shim_is_module(module)) {
        return py_shim_module_constant(module, name, length, found);
    } else if (py_streq(module, "string")) {
        if (py_slice_eq(name, length, "ascii_lowercase")) {
            return py_str("abcdefghijklmnopqrstuvwxyz");
        }
        if (py_slice_eq(name, length, "ascii_uppercase")) {
            return py_str("ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        }
        if (py_slice_eq(name, length, "ascii_letters")) {
            return py_str("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ");
        }
        if (py_slice_eq(name, length, "digits")) return py_str("0123456789");
        if (py_slice_eq(name, length, "hexdigits")) {
            return py_str("0123456789abcdefABCDEF");
        }
        if (py_slice_eq(name, length, "whitespace")) return py_str(" \t\n\r\x0b\x0c");
        if (py_slice_eq(name, length, "punctuation")) {
            return py_str("!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~");
        }
    }
    *found = 0;
    return py_none();
}

static int py_module_has_function(const char* module, const char* name, int length) {
    static const char* const math_funcs[] = {
        "sqrt", "floor", "ceil", "fabs", "sin", "cos", "tan", "asin", "acos",
        "atan", "atan2", "exp", "log", "log2", "log10", "pow", "hypot",
        "radians", "degrees", "gcd", "factorial", "isqrt", "trunc", "isfinite",
        "isinf", "isnan", "fmod", "copysign", "prod"
    };
    static const char* const sys_funcs[] = {"exit"};
    static const char* const os_funcs[] = {"getcwd", "listdir", "remove", "unlink",
                                           "mkdir", "rename"};
    static const char* const path_funcs[] = {
        "join", "basename", "dirname", "exists", "isfile", "isdir", "splitext"
    };
    static const char* const stdout_funcs[] = {"write", "flush"};
    static const char* const time_funcs[] = {"time", "sleep", "monotonic",
                                             "localtime", "gmtime", "strftime"};
    static const char* const random_funcs[] = {
        "seed", "random", "randint", "randrange", "choice", "shuffle", "uniform"
    };
    const char* const* table = PY_NONE;
    int count = 0;
    if (py_streq(module, "math")) { table = math_funcs; count = 31; }
    else if (py_streq(module, "sys")) { table = sys_funcs; count = 1; }
    else if (py_streq(module, "os")) { table = os_funcs; count = 6; }
    else if (py_streq(module, "os.path")) { table = path_funcs; count = 7; }
    else if (py_streq(module, "sys.stdout")) { table = stdout_funcs; count = 2; }
    else if (py_streq(module, "time")) { table = time_funcs; count = 6; }
    else if (py_streq(module, "random")) { table = random_funcs; count = 7; }
    else if (py_streq(module, "tkinter") || py_streq(module, "tkinter.ttk") ||
             py_streq(module, "tkinter.messagebox")) {
        return py_tk_module_has(name, length);
    }
    for (int i = 0; i < count; ++i) {
        if (py_slice_eq(name, length, table[i])) return 1;
    }
    return 0;
}

static PyValue py_call_module_function(PyValue module, const char* name, PyValue* args,
                                       int argc, struct PyName* kw_names,
                                       PyValue* kw_values, int kw_count,
                                       int line) {
    const char* mod = module.o->text;
    if (py_streq(mod, "tkinter") || py_streq(mod, "tkinter.ttk") ||
        py_streq(mod, "tkinter.messagebox")) {
        return py_tk_call(name, args, argc, kw_names, kw_values, kw_count,
                          line);
    }
    if (py_streq(mod, "sys") && py_streq(name, "exit")) {
        if (argc > 0 && args[0].type != PY_T_NONE) {
            PyValue text = py_to_str(args[0]);
            if (py_is_number(args[0])) {
                py_set_error("SystemExit", "", line);
            } else {
                py_set_error("SystemExit", text.o->text, line);
            }
        } else {
            py_set_error("SystemExit", "", line);
        }
        return py_none();
    }
    if (py_streq(mod, "sys.stdout")) {
        if (py_streq(name, "write")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue text = py_to_str(args[0]);
            py_write(text.o->text, text.o->length);
            return py_int(text.o->length);
        }
        return py_none(); // flush
    }
    if (py_streq(mod, "math")) {
        if (py_streq(name, "gcd") || py_streq(name, "factorial") ||
            py_streq(name, "isqrt")) {
            if (!py_check_argc(name, argc, py_streq(name, "gcd") ? 2 : 1,
                               py_streq(name, "gcd") ? 2 : 1, line)) {
                return py_none();
            }
            if (py_streq(name, "gcd")) {
                py_i64 a = args[0].i < 0 ? -args[0].i : args[0].i;
                py_i64 b = args[1].i < 0 ? -args[1].i : args[1].i;
                while (b != 0) {
                    py_i64 r = a % b;
                    a = b;
                    b = r;
                }
                return py_int(a);
            }
            if (py_streq(name, "factorial")) {
                if (args[0].i < 0) {
                    py_set_error("ValueError", "factorial() not defined for negative values", line);
                    return py_none();
                }
                py_i64 result = 1;
                for (py_i64 i = 2; i <= args[0].i; ++i) {
                    result = (py_i64)((py_u64)result * (py_u64)i);
                }
                return py_int(result);
            }
            py_i64 n = args[0].i;
            if (n < 0) {
                py_set_error("ValueError", "isqrt() argument must be nonnegative", line);
                return py_none();
            }
            py_i64 r = (py_i64)py_math_sqrt((double)n);
            while ((r + 1) * (r + 1) <= n) ++r;
            while (r * r > n) --r;
            return py_int(r);
        }
        if (py_streq(name, "prod")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            PyValue result = py_int(1);
            for (int i = 0; i < items.o->count; ++i) {
                result = py_binary("*", result, items.o->items[i], line);
                if (py_error) return py_none();
            }
            return result;
        }
        if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
        if (!py_is_number(args[0]) || (argc > 1 && !py_is_number(args[1]))) {
            py_set_error("TypeError", "math function requires a number", line);
            return py_none();
        }
        double x = py_as_double(args[0]);
        double y = argc > 1 ? py_as_double(args[1]) : 0;
        const double pi = 3.141592653589793;
        if (py_streq(name, "sqrt")) {
            if (x < 0) {
                py_set_error("ValueError", "math domain error", line);
                return py_none();
            }
            return py_float(py_math_sqrt(x));
        }
        if (py_streq(name, "floor")) return py_int((py_i64)py_math_floor(x));
        if (py_streq(name, "ceil")) return py_int((py_i64)py_math_ceil(x));
        if (py_streq(name, "trunc")) return py_int((py_i64)x);
        if (py_streq(name, "fabs")) return py_float(py_fabs(x));
        if (py_streq(name, "sin")) return py_float(py_math_sin(x));
        if (py_streq(name, "cos")) return py_float(py_math_cos(x));
        if (py_streq(name, "tan")) {
            double c = py_math_cos(x);
            return py_float(c == 0 ? 1.0 / 0.0 : py_math_sin(x) / c);
        }
        if (py_streq(name, "asin")) {
            if (x < -1 || x > 1) {
                py_set_error("ValueError", "math domain error", line);
                return py_none();
            }
            return py_float(py_math_atan(x / py_math_sqrt(1 - x * x)));
        }
        if (py_streq(name, "acos")) {
            if (x < -1 || x > 1) {
                py_set_error("ValueError", "math domain error", line);
                return py_none();
            }
            return py_float(pi / 2 - py_math_atan(x / py_math_sqrt(1 - x * x)));
        }
        if (py_streq(name, "atan")) return py_float(py_math_atan(x));
        if (py_streq(name, "atan2")) {
            if (y > 0) return py_float(py_math_atan(x / y));
            if (y < 0) return py_float(py_math_atan(x / y) + (x >= 0 ? pi : -pi));
            return py_float(x > 0 ? pi / 2 : x < 0 ? -pi / 2 : 0);
        }
        if (py_streq(name, "exp")) return py_float(py_math_exp(x));
        if (py_streq(name, "log")) {
            if (x <= 0) {
                py_set_error("ValueError", "math domain error", line);
                return py_none();
            }
            double result = py_math_log(x);
            if (argc > 1) result /= py_math_log(y);
            return py_float(result);
        }
        if (py_streq(name, "log2")) return py_float(py_math_log(x) / 0.6931471805599453);
        if (py_streq(name, "log10")) return py_float(py_math_log(x) / 2.302585092994046);
        if (py_streq(name, "pow")) return py_float(py_math_pow(x, y));
        if (py_streq(name, "hypot")) return py_float(py_math_sqrt(x * x + y * y));
        if (py_streq(name, "radians")) return py_float(x * pi / 180.0);
        if (py_streq(name, "degrees")) return py_float(x * 180.0 / pi);
        if (py_streq(name, "isfinite")) {
            return py_bool(x == x && x < 1.0 / 0.0 && x > -1.0 / 0.0);
        }
        if (py_streq(name, "isinf")) return py_bool(x >= 1.0 / 0.0 || x <= -1.0 / 0.0);
        if (py_streq(name, "isnan")) return py_bool(x != x);
        if (py_streq(name, "fmod")) {
            if (y == 0) {
                py_set_error("ValueError", "math domain error", line);
                return py_none();
            }
            double q = x / y;
            py_i64 truncated = (py_i64)q;
            return py_float(x - (double)truncated * y);
        }
        if (py_streq(name, "copysign")) {
            double magnitude = py_fabs(x);
            return py_float(y < 0 ? -magnitude : magnitude);
        }
        py_set_error("AttributeError", "unknown math function", line);
        return py_none();
    }
    if (py_streq(mod, "time")) {
        if (py_streq(name, "sleep")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (py_platform != PY_NONE && py_platform->sleep_ms != PY_NONE &&
                py_is_number(args[0])) {
                py_platform->sleep_ms(py_platform->ctx,
                                      (int)(py_as_double(args[0]) * 1000.0));
            }
            return py_none();
        }
        if (py_streq(name, "localtime") || py_streq(name, "gmtime") ||
            py_streq(name, "strftime")) {
            // The RTC fields are the only wall clock; gmtime and
            // localtime therefore return the same broken-down time.
            int fields[6] = {1970, 1, 1, 0, 0, 0};
            if (py_platform == PY_NONE ||
                py_platform->wall_clock == PY_NONE ||
                py_platform->wall_clock(py_platform->ctx, fields) != 0) {
                py_set_error("OSError", "wall clock is not available", line);
                return py_none();
            }
            if (py_streq(name, "strftime")) {
                if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
                if (args[0].type != PY_T_STR) {
                    py_set_error("TypeError", "strftime format must be a string",
                                 line);
                    return py_none();
                }
                if (argc >= 2 && args[1].type == PY_T_TUPLE &&
                    args[1].o->count >= 6) {
                    for (int i = 0; i < 6; ++i) {
                        fields[i] = (int)args[1].o->items[i].i;
                    }
                }
                char* out = (char*)py_alloc(256);
                int pos = 0;
                const char* fmt = args[0].o->text;
                for (int i = 0; fmt[i] != '\0' && pos < 240; ++i) {
                    if (fmt[i] != '%' || fmt[i + 1] == '\0') {
                        out[pos++] = fmt[i];
                        continue;
                    }
                    char code = fmt[++i];
                    int value = -1;
                    int width = 2;
                    if (code == 'Y') { value = fields[0]; width = 4; }
                    else if (code == 'y') value = fields[0] % 100;
                    else if (code == 'm') value = fields[1];
                    else if (code == 'd') value = fields[2];
                    else if (code == 'H') value = fields[3];
                    else if (code == 'M') value = fields[4];
                    else if (code == 'S') value = fields[5];
                    else if (code == '%') { out[pos++] = '%'; continue; }
                    if (value < 0) {
                        out[pos++] = '%';
                        out[pos++] = code;
                        continue;
                    }
                    char digits[16];
                    py_format_int(value, digits, (int)sizeof(digits));
                    int len = py_str_len(digits);
                    for (int k = len; k < width; ++k) out[pos++] = '0';
                    for (int k = 0; k < len; ++k) out[pos++] = digits[k];
                }
                out[pos] = '\0';
                return py_strn(out, pos);
            }
            PyValue out = py_new_seq(PY_T_TUPLE, 9);
            for (int i = 0; i < 6; ++i) py_seq_push(out, py_int(fields[i]));
            py_seq_push(out, py_int(0)); // tm_wday: not tracked
            py_seq_push(out, py_int(1)); // tm_yday: not tracked
            py_seq_push(out, py_int(0)); // tm_isdst
            return out;
        }
        double now = 0;
        if (py_platform != PY_NONE && py_platform->now_seconds != PY_NONE) {
            now = py_platform->now_seconds(py_platform->ctx);
        }
        return py_float(now);
    }
    if (py_streq(mod, "random")) {
        if (py_streq(name, "seed")) {
            if (argc > 0 && py_is_number(args[0])) {
                py_rng_state = (py_u64)args[0].i * 0x9e3779b97f4a7c15ULL + 1;
            }
            return py_none();
        }
        if (py_streq(name, "random")) {
            return py_float((double)(py_rng_next() >> 11) / 9007199254740992.0);
        }
        if (py_streq(name, "randint") || py_streq(name, "randrange")) {
            if (!py_check_argc(name, argc, 1, 3, line)) return py_none();
            py_i64 lo = 0;
            py_i64 hi = 0;
            py_i64 step = 1;
            if (py_streq(name, "randint")) {
                if (argc != 2) {
                    py_set_error("TypeError", "randint() takes 2 arguments", line);
                    return py_none();
                }
                lo = args[0].i;
                hi = args[1].i + 1;
            } else if (argc == 1) {
                hi = args[0].i;
            } else {
                lo = args[0].i;
                hi = args[1].i;
                if (argc > 2) step = args[2].i;
            }
            if (hi <= lo || step <= 0) {
                py_set_error("ValueError", "empty range for randrange()", line);
                return py_none();
            }
            py_i64 span = (hi - lo + step - 1) / step;
            return py_int(lo + (py_i64)(py_rng_next() % (py_u64)span) * step);
        }
        if (py_streq(name, "choice")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            if (items.o->count == 0) {
                py_set_error("IndexError", "Cannot choose from an empty sequence", line);
                return py_none();
            }
            return items.o->items[py_rng_next() % (py_u64)items.o->count];
        }
        if (py_streq(name, "shuffle")) {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type != PY_T_LIST) {
                py_set_error("TypeError", "shuffle() requires a list", line);
                return py_none();
            }
            for (int i = args[0].o->count - 1; i > 0; --i) {
                int j = (int)(py_rng_next() % (py_u64)(i + 1));
                PyValue tmp = args[0].o->items[i];
                args[0].o->items[i] = args[0].o->items[j];
                args[0].o->items[j] = tmp;
            }
            return py_none();
        }
        if (py_streq(name, "uniform")) {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            double a = py_as_double(args[0]);
            double b = py_as_double(args[1]);
            double r = (double)(py_rng_next() >> 11) / 9007199254740992.0;
            return py_float(a + (b - a) * r);
        }
    }
    if (py_streq(mod, "os")) {
        if (py_streq(name, "getcwd")) {
            const char* cwd = py_platform != PY_NONE && py_platform->cwd != PY_NONE
                                  ? py_platform->cwd : "/";
            return py_str(cwd);
        }
        if (py_streq(name, "listdir")) {
            const char* path = ".";
            if (argc > 0 && args[0].type == PY_T_STR) path = args[0].o->text;
            if (py_platform == PY_NONE || py_platform->list_dir == PY_NONE) {
                py_set_error("OSError", "listdir is not available", line);
                return py_none();
            }
            char* buffer = (char*)py_alloc(8192);
            int result = py_platform->list_dir(py_platform->ctx, path, buffer, 8192);
            if (result < 0) {
                py_set_error("FileNotFoundError", "No such file or directory", line);
                return py_none();
            }
            PyValue out = py_new_seq(PY_T_LIST, 16);
            int pos = 0;
            while (buffer[pos] != '\0') {
                int len = py_str_len(buffer + pos);
                py_seq_push(out, py_strn(buffer + pos, len));
                pos += len + 1;
            }
            return out;
        }
        if (py_streq(name, "remove") || py_streq(name, "unlink") ||
            py_streq(name, "mkdir") || py_streq(name, "rename")) {
            int is_rename = py_streq(name, "rename");
            if (!py_check_argc(name, argc, is_rename ? 2 : 1,
                               is_rename ? 2 : 1, line)) {
                return py_none();
            }
            if (args[0].type != PY_T_STR ||
                (is_rename && args[1].type != PY_T_STR)) {
                py_set_error("TypeError", "path must be a string", line);
                return py_none();
            }
            int result = -1;
            if (py_platform != PY_NONE) {
                if (is_rename && py_platform->file_rename != PY_NONE) {
                    result = py_platform->file_rename(
                        py_platform->ctx, args[0].o->text, args[1].o->text);
                } else if (py_streq(name, "mkdir") &&
                           py_platform->file_mkdir != PY_NONE) {
                    result = py_platform->file_mkdir(py_platform->ctx,
                                                     args[0].o->text);
                } else if (!is_rename && !py_streq(name, "mkdir") &&
                           py_platform->file_remove != PY_NONE) {
                    result = py_platform->file_remove(py_platform->ctx,
                                                      args[0].o->text);
                }
            }
            if (result != 0) {
                py_set_error("OSError", "filesystem operation failed", line);
                return py_none();
            }
            return py_none();
        }
    }
    if (py_streq(mod, "os.path")) {
        if (py_streq(name, "join")) {
            char* out = (char*)py_alloc(1024);
            int pos = 0;
            out[0] = '\0';
            for (int i = 0; i < argc; ++i) {
                if (args[i].type != PY_T_STR) {
                    py_set_error("TypeError", "path components must be strings", line);
                    return py_none();
                }
                if (args[i].o->length > 0 && args[i].o->text[0] == '/') pos = 0;
                if (pos > 0 && out[pos - 1] != '/') out[pos++] = '/';
                for (int k = 0; k < args[i].o->length && pos < 1020; ++k) {
                    out[pos++] = args[i].o->text[k];
                }
                out[pos] = '\0';
            }
            return py_strn(out, pos);
        }
        if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
        if (args[0].type != PY_T_STR) {
            py_set_error("TypeError", "path must be a string", line);
            return py_none();
        }
        const char* path = args[0].o->text;
        int length = args[0].o->length;
        if (py_streq(name, "basename")) {
            int start = 0;
            for (int i = 0; i < length; ++i) {
                if (path[i] == '/' && i + 1 < length) start = i + 1;
            }
            return py_strn(path + start, length - start);
        }
        if (py_streq(name, "dirname")) {
            int last = -1;
            for (int i = 0; i < length; ++i) {
                if (path[i] == '/') last = i;
            }
            if (last < 0) return py_str("");
            if (last == 0) return py_str("/");
            return py_strn(path, last);
        }
        if (py_streq(name, "splitext")) {
            int dot = -1;
            for (int i = length - 1; i >= 0; --i) {
                if (path[i] == '/') break;
                if (path[i] == '.') { dot = i; break; }
            }
            PyValue out = py_new_seq(PY_T_TUPLE, 2);
            if (dot <= 0) {
                py_seq_push(out, args[0]);
                py_seq_push(out, py_str(""));
            } else {
                py_seq_push(out, py_strn(path, dot));
                py_seq_push(out, py_strn(path + dot, length - dot));
            }
            return out;
        }
        if (py_streq(name, "exists") || py_streq(name, "isfile") ||
            py_streq(name, "isdir")) {
            int type = 0;
            if (py_platform != PY_NONE && py_platform->file_type != PY_NONE) {
                type = py_platform->file_type(py_platform->ctx, path);
            } else if (py_platform != PY_NONE &&
                       py_platform->file_open != PY_NONE) {
                int handle = py_platform->file_open(py_platform->ctx, path, 0);
                if (handle >= 0) {
                    type = 1;
                    if (py_platform->file_close != PY_NONE) {
                        py_platform->file_close(py_platform->ctx, handle);
                    }
                }
            }
            if (py_streq(name, "exists")) return py_bool(type != 0);
            if (py_streq(name, "isdir")) return py_bool(type == 2);
            return py_bool(type == 1);
        }
    }
    py_set_error("AttributeError", "unknown module function", line);
    return py_none();
}
