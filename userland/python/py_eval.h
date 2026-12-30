// Tree-walking evaluator: environments, operators, calls, statements.
#pragma once

struct PyEnv {
    struct PyEnv* parent;
    struct PyName* names;
    PyValue* values;
    int count;
    int capacity;
    int is_function;
    int is_class; // class body scope: invisible to nested functions
    // Zero-argument super() context of the enclosing method call.
    PyValue* super_self;
    struct PyObj* super_cls;
    // The module namespace `global` writes to. For user code this
    // is the session global env; the PyQt shim runs in its own
    // module env so its globals do not leak into user code.
    struct PyEnv* global_env;
    struct PyName* global_names;
    int global_count;
    struct PyName* nonlocal_names;
    int nonlocal_count;
};

static struct PyEnv* py_global_env;
static struct PyEnv* py_current_env;
static PyValue py_argv_value;
static int py_flow; // 0 normal, 1 break, 2 continue, 3 return
static PyValue py_return_value;
static int py_interrupt_counter;

static PyValue py_eval(struct PyNode* node, struct PyEnv* env);
static void py_exec_stmt(struct PyNode* node, struct PyEnv* env);
static PyValue py_call_value(PyValue func, PyValue* args, int argc,
                             struct PyName* kw_names, PyValue* kw_values,
                             int kw_count, int line);
static PyValue py_call_builtin(int id, PyValue* bound_self, const char* name,
                               PyValue* args, int argc, struct PyName* kw_names,
                               PyValue* kw_values, int kw_count, int line);
static int py_lookup_builtin(const char* name, int length, PyValue* out);
static int py_get_attr(PyValue value, const char* name, int length, int line,
                       PyValue* out);
static PyValue py_make_module(const char* name, int length, int line);
static PyValue py_iterate(PyValue value, int line);
static PyValue py_binary(const char* op, PyValue a, PyValue b, int line);
static int py_tk_star_import(struct PyEnv* env, int line);
static int py_shim_star_import(const char* module, struct PyEnv* env,
                               int line);
static int py_qt_star_import(const char* module, struct PyEnv* env,
                             int line);
static void py_tk_set_option(PyValue widget, PyValue key, PyValue value,
                             int line);
static PyValue py_tk_get_option(PyValue widget, PyValue key, int line);
// Classes (py_class.h, included after py_builtins.h).
static int py_class_get_attr(PyValue value, const char* name, int length,
                             int line, PyValue* out);
static int py_descriptor_get_attr(PyValue value, const char* name, int length,
                                  int line, PyValue* out);
static void py_set_attr(PyValue value, const char* name, int length,
                        PyValue assigned, int line);
static void py_del_attr(PyValue value, const char* name, int length, int line);
static void py_exec_classdef(struct PyNode* node, struct PyEnv* env);
static PyValue py_instantiate(PyValue cls, PyValue* args, int argc,
                              struct PyName* kw_names, PyValue* kw_values,
                              int kw_count, int line);
static PyValue py_call_instance(PyValue instance, PyValue* args, int argc,
                                struct PyName* kw_names, PyValue* kw_values,
                                int kw_count, int line);
static int py_instance_binary(const char* op, PyValue a, PyValue b, int line,
                              PyValue* out);
static int py_instance_compare(const char* op, PyValue a, PyValue b, int line,
                               int* result);
static int py_instance_contains(PyValue container, PyValue item, int line,
                                int* result);
static int py_instance_getitem(PyValue object, PyValue index, int line,
                               PyValue* out);
static int py_instance_setitem(PyValue object, PyValue index, PyValue value,
                               int line);
static int py_instance_iterate(PyValue value, int line, PyValue* out);
static int py_call_dunder(PyValue instance, const char* name, PyValue* args,
                          int argc, int line, PyValue* out);
static int py_class_mro_contains(struct PyObj* cls, struct PyObj* target);
static void py_class_reset(void);

static struct PyEnv* py_env_new(struct PyEnv* parent, int is_function) {
    struct PyEnv* env = (struct PyEnv*)py_alloc((int)sizeof(struct PyEnv));
    env->parent = parent;
    env->global_env = parent != PY_NONE && parent->global_env != PY_NONE
                          ? parent->global_env
                          : env;
    env->is_function = is_function;
    env->capacity = 16;
    env->names = (struct PyName*)py_alloc((int)sizeof(struct PyName) * 16);
    env->values = (PyValue*)py_alloc((int)sizeof(PyValue) * 16);
    return env;
}

static int py_env_find_local(struct PyEnv* env, const char* name, int length) {
    for (int i = 0; i < env->count; ++i) {
        if (env->names[i].length == length) {
            int equal = 1;
            for (int k = 0; k < length; ++k) {
                if (env->names[i].text[k] != name[k]) equal = 0;
            }
            if (equal) return i;
        }
    }
    return -1;
}

static void py_env_set_local(struct PyEnv* env, const char* name, int length,
                             PyValue value) {
    int index = py_env_find_local(env, name, length);
    if (index >= 0) {
        env->values[index] = value;
        return;
    }
    if (env->count >= env->capacity) {
        int cap = env->capacity * 2;
        struct PyName* names = (struct PyName*)py_alloc((int)sizeof(struct PyName) * cap);
        PyValue* values = (PyValue*)py_alloc((int)sizeof(PyValue) * cap);
        for (int i = 0; i < env->count; ++i) {
            names[i] = env->names[i];
            values[i] = env->values[i];
        }
        env->names = names;
        env->values = values;
        env->capacity = cap;
    }
    env->names[env->count].text = name;
    env->names[env->count].length = length;
    env->values[env->count] = value;
    env->count++;
}

static int py_name_in_list(struct PyName* list, int count, const char* name, int length) {
    for (int i = 0; i < count; ++i) {
        if (list[i].length == length) {
            int equal = 1;
            for (int k = 0; k < length; ++k) {
                if (list[i].text[k] != name[k]) equal = 0;
            }
            if (equal) return 1;
        }
    }
    return 0;
}

static int py_env_lookup(struct PyEnv* env, const char* name, int length, PyValue* out) {
    for (struct PyEnv* e = env; e != PY_NONE; e = e->parent) {
        // A class body scope is visible to the class body itself but
        // is not an enclosing scope for methods defined in it.
        if (e->is_class && e != env) continue;
        int index = py_env_find_local(e, name, length);
        if (index >= 0) {
            *out = e->values[index];
            return 1;
        }
    }
    return py_lookup_builtin(name, length, out);
}

static void py_env_assign(struct PyEnv* env, const char* name, int length, PyValue value) {
    if (py_name_in_list(env->global_names, env->global_count, name, length)) {
        py_env_set_local(env->global_env != PY_NONE ? env->global_env
                                                    : py_global_env,
                         name, length, value);
        return;
    }
    if (py_name_in_list(env->nonlocal_names, env->nonlocal_count, name, length)) {
        for (struct PyEnv* e = env->parent; e != PY_NONE && e != env->global_env;
             e = e->parent) {
            if (py_env_find_local(e, name, length) >= 0) {
                py_env_set_local(e, name, length, value);
                return;
            }
        }
        if (env->parent != PY_NONE) {
            py_env_set_local(env->parent, name, length, value);
            return;
        }
    }
    py_env_set_local(env, name, length, value);
}

static void py_check_interrupt(int line) {
    if (py_error) return;
    if (++py_interrupt_counter < 4096) return;
    py_interrupt_counter = 0;
    if (py_platform != PY_NONE && py_platform->poll_interrupt != PY_NONE &&
        py_platform->poll_interrupt(py_platform->ctx)) {
        py_set_error("KeyboardInterrupt", "", line);
    }
}

// ---- math helpers (no libm in freestanding userland) ----
static double py_math_sqrt(double x) {
    if (x < 0) return 0.0 / 0.0;
    if (x == 0) return 0;
    double guess = x > 1 ? x / 2 : 1.0;
    for (int i = 0; i < 80; ++i) {
        double next = (guess + x / guess) / 2;
        if (py_fabs(next - guess) < 1e-15 * guess) {
            guess = next;
            break;
        }
        guess = next;
    }
    return guess;
}
static double py_math_floor(double x) {
    py_i64 i = (py_i64)x;
    if ((double)i > x) i -= 1;
    if (x < -9.0e18 || x > 9.0e18) return x;
    return (double)i;
}
static double py_math_ceil(double x) {
    double f = py_math_floor(x);
    return f == x ? x : f + 1;
}
static double py_math_exp(double x) {
    if (x > 709) return 1.0 / 0.0;
    if (x < -745) return 0;
    int k = (int)py_math_floor(x / 0.6931471805599453);
    double r = x - k * 0.6931471805599453;
    double sum = 1;
    double term = 1;
    for (int i = 1; i < 24; ++i) {
        term *= r / i;
        sum += term;
    }
    double scale = 1;
    int steps = k < 0 ? -k : k;
    for (int i = 0; i < steps; ++i) scale *= 2.0;
    return k < 0 ? sum / scale : sum * scale;
}
static double py_math_log(double x) {
    if (x <= 0) return 0.0 / 0.0;
    int exponent = 0;
    while (x >= 2.0) { x /= 2.0; ++exponent; }
    while (x < 1.0) { x *= 2.0; --exponent; }
    // log(x) via atanh series on (x-1)/(x+1)
    double y = (x - 1) / (x + 1);
    double y2 = y * y;
    double sum = 0;
    double term = y;
    for (int i = 1; i < 40; i += 2) {
        sum += term / i;
        term *= y2;
    }
    return exponent * 0.6931471805599453 + 2 * sum;
}
static double py_math_pow(double base, double exponent) {
    if (exponent == 0) return 1;
    if (base == 0) return exponent > 0 ? 0 : 1.0 / 0.0;
    // Integral exponents keep exactness and negative bases working.
    if (exponent == py_math_floor(exponent) && py_fabs(exponent) < 10000) {
        int n = (int)exponent;
        double result = 1;
        double factor = base;
        int steps = n < 0 ? -n : n;
        while (steps > 0) {
            if (steps & 1) result *= factor;
            factor *= factor;
            steps >>= 1;
        }
        return n < 0 ? 1.0 / result : result;
    }
    if (base < 0) return 0.0 / 0.0;
    return py_math_exp(exponent * py_math_log(base));
}
static double py_math_sin(double x) {
    const double pi = 3.141592653589793;
    while (x > pi) x -= 2 * pi;
    while (x < -pi) x += 2 * pi;
    double sum = x;
    double term = x;
    for (int i = 1; i < 12; ++i) {
        term *= -x * x / ((2 * i) * (2 * i + 1));
        sum += term;
    }
    return sum;
}
static double py_math_cos(double x) {
    const double pi = 3.141592653589793;
    while (x > pi) x -= 2 * pi;
    while (x < -pi) x += 2 * pi;
    double sum = 1;
    double term = 1;
    for (int i = 1; i < 12; ++i) {
        term *= -x * x / ((2 * i - 1) * (2 * i));
        sum += term;
    }
    return sum;
}
static double py_math_atan(double x) {
    const double pi = 3.141592653589793;
    int sign = 1;
    if (x < 0) { sign = -1; x = -x; }
    int invert = 0;
    if (x > 1) { invert = 1; x = 1.0 / x; }
    // Halve the angle twice for series convergence.
    int halvings = 0;
    while (x > 0.25) {
        x = x / (1.0 + py_math_sqrt(1.0 + x * x));
        ++halvings;
    }
    double sum = 0;
    double term = x;
    double x2 = x * x;
    for (int i = 0; i < 16; ++i) {
        double add = term / (2 * i + 1);
        sum += (i % 2 == 0) ? add : -add;
        term *= x2;
    }
    for (int i = 0; i < halvings; ++i) sum *= 2;
    if (invert) sum = pi / 2 - sum;
    return sign * sum;
}

// ---- operators ----
static PyValue py_type_error_op(const char* op, PyValue a, PyValue b, int line) {
    char buffer[160];
    int pos = 0;
    const char* prefix = "unsupported operand type(s) for ";
    for (int i = 0; prefix[i] != '\0'; ++i) buffer[pos++] = prefix[i];
    for (int i = 0; op[i] != '\0' && pos < 90; ++i) buffer[pos++] = op[i];
    const char* middle = ": '";
    for (int i = 0; middle[i] != '\0'; ++i) buffer[pos++] = middle[i];
    const char* an = py_value_type_name(a);
    for (int i = 0; an[i] != '\0' && pos < 120; ++i) buffer[pos++] = an[i];
    const char* and_text = "' and '";
    for (int i = 0; and_text[i] != '\0'; ++i) buffer[pos++] = and_text[i];
    const char* bn = py_value_type_name(b);
    for (int i = 0; bn[i] != '\0' && pos < 150; ++i) buffer[pos++] = bn[i];
    buffer[pos++] = '\'';
    buffer[pos] = '\0';
    py_set_error("TypeError", buffer, line);
    return py_none();
}

static PyValue py_str_concat(PyValue a, PyValue b) {
    int length = a.o->length + b.o->length;
    char* text = (char*)py_alloc(length + 1);
    for (int i = 0; i < a.o->length; ++i) text[i] = a.o->text[i];
    for (int i = 0; i < b.o->length; ++i) text[a.o->length + i] = b.o->text[i];
    text[length] = '\0';
    struct PyObj* o = py_new_obj(PY_T_STR);
    o->text = text;
    o->length = length;
    PyValue v;
    v.type = PY_T_STR; v.i = 0; v.f = 0; v.o = o;
    return v;
}

static PyValue py_str_repeat(PyValue s, py_i64 count) {
    if (count <= 0) return py_str("");
    if (count > 100000 || s.o->length * count > 400000) {
        py_set_error("MemoryError", "repeated string is too large", 0);
        return py_none();
    }
    int length = (int)(s.o->length * count);
    char* text = (char*)py_alloc(length + 1);
    for (py_i64 r = 0; r < count; ++r) {
        for (int i = 0; i < s.o->length; ++i) {
            text[r * s.o->length + i] = s.o->text[i];
        }
    }
    text[length] = '\0';
    struct PyObj* o = py_new_obj(PY_T_STR);
    o->text = text;
    o->length = length;
    PyValue v;
    v.type = PY_T_STR; v.i = 0; v.f = 0; v.o = o;
    return v;
}

// printf-style % formatting for str % values (subset: %d %i %s %r %f
// %x %o %% with optional width/precision like %5.2f, %-10s, %05d).
static PyValue py_str_percent_format(PyValue format, PyValue values, int line) {
    PyValue args = values;
    int arg_count = 1;
    if (values.type == PY_T_TUPLE) {
        arg_count = values.o->count;
    }
    int arg_index = 0;
    char* out = (char*)py_alloc(8192);
    int pos = 0;
    const char* text = format.o->text;
    int length = format.o->length;
    for (int i = 0; i < length; ++i) {
        if (text[i] != '%') {
            if (pos < 8190) out[pos++] = text[i];
            continue;
        }
        ++i;
        if (i < length && text[i] == '%') {
            if (pos < 8190) out[pos++] = '%';
            continue;
        }
        int left = 0;
        int zero = 0;
        while (i < length && (text[i] == '-' || text[i] == '0' || text[i] == '+')) {
            if (text[i] == '-') left = 1;
            if (text[i] == '0') zero = 1;
            ++i;
        }
        int width = 0;
        while (i < length && py_is_digit(text[i])) {
            width = width * 10 + (text[i] - '0');
            ++i;
        }
        int precision = -1;
        if (i < length && text[i] == '.') {
            ++i;
            precision = 0;
            while (i < length && py_is_digit(text[i])) {
                precision = precision * 10 + (text[i] - '0');
                ++i;
            }
        }
        if (i >= length) {
            py_set_error("ValueError", "incomplete format", line);
            return py_none();
        }
        char spec = text[i];
        if (arg_index >= arg_count) {
            py_set_error("TypeError", "not enough arguments for format string", line);
            return py_none();
        }
        PyValue value = values.type == PY_T_TUPLE ? args.o->items[arg_index++] : values;
        if (values.type != PY_T_TUPLE) arg_index++;
        static char piece[1024];
        int piece_len = 0;
        piece[0] = '\0';
        if (spec == 'd' || spec == 'i') {
            if (!py_is_number(value)) return py_type_error_op("%", format, value, line);
            piece_len = py_format_int(value.type == PY_T_FLOAT ? (py_i64)value.f : value.i,
                                      piece, (int)sizeof(piece));
        } else if (spec == 'x' || spec == 'X' || spec == 'o') {
            if (!py_is_number(value)) return py_type_error_op("%", format, value, line);
            py_u64 magnitude = (py_u64)(value.type == PY_T_FLOAT ? (py_i64)value.f : value.i);
            int base = spec == 'o' ? 8 : 16;
            char digits[24];
            int count = 0;
            if (magnitude == 0) digits[count++] = '0';
            while (magnitude > 0) {
                int d = (int)(magnitude % (py_u64)base);
                digits[count++] = (char)(d < 10 ? '0' + d
                                                 : (spec == 'X' ? 'A' : 'a') + d - 10);
                magnitude /= (py_u64)base;
            }
            while (count > 0 && piece_len < 1000) piece[piece_len++] = digits[--count];
            piece[piece_len] = '\0';
        } else if (spec == 'f' || spec == 'F') {
            if (!py_is_number(value)) return py_type_error_op("%", format, value, line);
            piece_len = py_format_float_fixed(py_as_double(value),
                                              precision >= 0 ? precision : 6,
                                              piece, (int)sizeof(piece));
        } else if (spec == 'e' || spec == 'g') {
            if (!py_is_number(value)) return py_type_error_op("%", format, value, line);
            piece_len = py_format_float(py_as_double(value), piece, (int)sizeof(piece));
        } else if (spec == 's' || spec == 'r') {
            PyValue s = spec == 's' ? py_to_str(value) : py_to_repr(value);
            int n = s.o->length < 1000 ? s.o->length : 1000;
            if (precision >= 0 && n > precision) n = precision;
            for (int k = 0; k < n; ++k) piece[piece_len++] = s.o->text[k];
            piece[piece_len] = '\0';
        } else if (spec == 'c') {
            piece[0] = value.type == PY_T_STR && value.o->length > 0
                           ? value.o->text[0]
                           : (char)value.i;
            piece[1] = '\0';
            piece_len = 1;
        } else {
            py_set_error("ValueError", "unsupported format character", line);
            return py_none();
        }
        int pad = width - piece_len;
        if (pad > 0 && !left) {
            char fill = zero && spec != 's' ? '0' : ' ';
            int start = 0;
            if (fill == '0' && piece_len > 0 && piece[0] == '-') {
                if (pos < 8190) out[pos++] = '-';
                start = 1;
                --pad;
            }
            for (int k = 0; k < pad && pos < 8190; ++k) out[pos++] = fill;
            for (int k = start; k < piece_len && pos < 8190; ++k) out[pos++] = piece[k];
        } else {
            for (int k = 0; k < piece_len && pos < 8190; ++k) out[pos++] = piece[k];
            for (int k = 0; k < pad && pos < 8190; ++k) out[pos++] = ' ';
        }
    }
    out[pos] = '\0';
    return py_strn(out, pos);
}

static PyValue py_binary(const char* op, PyValue a, PyValue b, int line) {
    if (a.type == PY_T_INSTANCE || b.type == PY_T_INSTANCE) {
        PyValue out;
        if (py_instance_binary(op, a, b, line, &out)) return out;
        if (py_error) return py_none();
    }
    if (py_streq(op, "+")) {
        if (a.type == PY_T_STR && b.type == PY_T_STR) return py_str_concat(a, b);
        if ((a.type == PY_T_LIST || a.type == PY_T_TUPLE) && a.type == b.type) {
            PyValue out = py_new_seq(a.type, a.o->count + b.o->count);
            for (int i = 0; i < a.o->count; ++i) py_seq_push(out, a.o->items[i]);
            for (int i = 0; i < b.o->count; ++i) py_seq_push(out, b.o->items[i]);
            return out;
        }
    }
    if (py_streq(op, "*")) {
        if (a.type == PY_T_STR && (b.type == PY_T_INT || b.type == PY_T_BOOL)) {
            return py_str_repeat(a, b.i);
        }
        if (b.type == PY_T_STR && (a.type == PY_T_INT || a.type == PY_T_BOOL)) {
            return py_str_repeat(b, a.i);
        }
        if ((a.type == PY_T_LIST || a.type == PY_T_TUPLE) &&
            (b.type == PY_T_INT || b.type == PY_T_BOOL)) {
            PyValue out = py_new_seq(a.type, 4);
            for (py_i64 r = 0; r < b.i && r < 10000; ++r) {
                for (int i = 0; i < a.o->count; ++i) py_seq_push(out, a.o->items[i]);
            }
            return out;
        }
        if ((b.type == PY_T_LIST || b.type == PY_T_TUPLE) &&
            (a.type == PY_T_INT || a.type == PY_T_BOOL)) {
            return py_binary(op, b, a, line);
        }
    }
    if (py_streq(op, "%") && a.type == PY_T_STR) {
        return py_str_percent_format(a, b, line);
    }
    if (a.type == PY_T_SET && b.type == PY_T_SET &&
        (py_streq(op, "|") || py_streq(op, "&") || py_streq(op, "-") ||
         py_streq(op, "^"))) {
        PyValue out = py_new_seq(PY_T_SET, 4);
        for (int i = 0; i < a.o->count; ++i) {
            int in_b = 0;
            for (int j = 0; j < b.o->count; ++j) {
                if (py_values_equal(a.o->items[i], b.o->items[j], 0)) in_b = 1;
            }
            int keep = py_streq(op, "|") ? 1
                       : py_streq(op, "&") ? in_b
                       : py_streq(op, "-") ? !in_b
                                           : !in_b;
            if (keep) py_seq_push(out, a.o->items[i]);
        }
        if (py_streq(op, "|") || py_streq(op, "^")) {
            for (int j = 0; j < b.o->count; ++j) {
                int in_a = 0;
                for (int i = 0; i < a.o->count; ++i) {
                    if (py_values_equal(b.o->items[j], a.o->items[i], 0)) in_a = 1;
                }
                if (!in_a) py_seq_push(out, b.o->items[j]);
            }
        }
        return out;
    }
    if (py_streq(op, "|") && a.type == PY_T_DICT && b.type == PY_T_DICT) {
        PyValue out = py_new_dict();
        for (int i = 0; i < a.o->count; ++i) {
            py_dict_set(out, a.o->items[i], a.o->dict_vals[i]);
        }
        for (int i = 0; i < b.o->count; ++i) {
            py_dict_set(out, b.o->items[i], b.o->dict_vals[i]);
        }
        return out;
    }
    if (!py_is_number(a) || !py_is_number(b)) {
        return py_type_error_op(op, a, b, line);
    }
    int float_result = a.type == PY_T_FLOAT || b.type == PY_T_FLOAT ||
                       py_streq(op, "/");
    if (py_streq(op, "**")) {
        if (!float_result && b.i >= 0 && b.i < 63) {
            py_i64 result = 1;
            py_i64 factor = a.i;
            py_i64 steps = b.i;
            while (steps > 0) {
                if (steps & 1) result = (py_i64)((py_u64)result * (py_u64)factor);
                factor = (py_i64)((py_u64)factor * (py_u64)factor);
                steps >>= 1;
            }
            return py_int(result);
        }
        double result = py_math_pow(py_as_double(a), py_as_double(b));
        if (result != result) {
            py_set_error("ValueError", "negative number cannot be raised to a fractional power", line);
            return py_none();
        }
        return py_float(result);
    }
    if (float_result) {
        double x = py_as_double(a);
        double y = py_as_double(b);
        if (py_streq(op, "+")) return py_float(x + y);
        if (py_streq(op, "-")) return py_float(x - y);
        if (py_streq(op, "*")) return py_float(x * y);
        if (py_streq(op, "/")) {
            if (y == 0) {
                py_set_error("ZeroDivisionError", "float division by zero", line);
                return py_none();
            }
            return py_float(x / y);
        }
        if (py_streq(op, "//")) {
            if (y == 0) {
                py_set_error("ZeroDivisionError", "float floor division by zero", line);
                return py_none();
            }
            return py_float(py_math_floor(x / y));
        }
        if (py_streq(op, "%")) {
            if (y == 0) {
                py_set_error("ZeroDivisionError", "float modulo", line);
                return py_none();
            }
            double r = x - py_math_floor(x / y) * y;
            return py_float(r);
        }
        return py_type_error_op(op, a, b, line);
    }
    py_i64 x = a.i;
    py_i64 y = b.i;
    if (py_streq(op, "+")) return py_int((py_i64)((py_u64)x + (py_u64)y));
    if (py_streq(op, "-")) return py_int((py_i64)((py_u64)x - (py_u64)y));
    if (py_streq(op, "*")) return py_int((py_i64)((py_u64)x * (py_u64)y));
    if (py_streq(op, "//")) {
        if (y == 0) {
            py_set_error("ZeroDivisionError", "integer division or modulo by zero", line);
            return py_none();
        }
        py_i64 q = x / y;
        if ((x % y != 0) && ((x < 0) != (y < 0))) --q;
        return py_int(q);
    }
    if (py_streq(op, "%")) {
        if (y == 0) {
            py_set_error("ZeroDivisionError", "integer division or modulo by zero", line);
            return py_none();
        }
        py_i64 r = x % y;
        if (r != 0 && ((r < 0) != (y < 0))) r += y;
        return py_int(r);
    }
    if (py_streq(op, "<<")) return py_int(y < 0 || y >= 64 ? 0 : (py_i64)((py_u64)x << y));
    if (py_streq(op, ">>")) return py_int(y < 0 || y >= 64 ? (x < 0 ? -1 : 0) : x >> y);
    if (py_streq(op, "&")) return py_int(x & y);
    if (py_streq(op, "|")) return py_int(x | y);
    if (py_streq(op, "^")) return py_int(x ^ y);
    return py_type_error_op(op, a, b, line);
}

static int py_contains(PyValue container, PyValue item, int line) {
    if (container.type == PY_T_INSTANCE) {
        int result = 0;
        if (py_instance_contains(container, item, line, &result)) return result;
        if (py_error) return 0;
    }
    if (container.type == PY_T_STR) {
        if (item.type != PY_T_STR) {
            py_set_error("TypeError", "'in <string>' requires string left operand", line);
            return 0;
        }
        if (item.o->length == 0) return 1;
        for (int i = 0; i + item.o->length <= container.o->length; ++i) {
            int equal = 1;
            for (int k = 0; k < item.o->length; ++k) {
                if (container.o->text[i + k] != item.o->text[k]) equal = 0;
            }
            if (equal) return 1;
        }
        return 0;
    }
    if (container.type == PY_T_DICT) {
        return py_dict_find(container, item) >= 0;
    }
    if (container.type == PY_T_RANGE) {
        if (!py_is_number(item)) return 0;
        py_i64 v = item.type == PY_T_FLOAT ? (py_i64)item.f : item.i;
        py_i64 start = container.o->range_start;
        py_i64 stop = container.o->range_stop;
        py_i64 step = container.o->range_step;
        if (step > 0 && (v < start || v >= stop)) return 0;
        if (step < 0 && (v > start || v <= stop)) return 0;
        return (v - start) % step == 0;
    }
    PyValue items = py_iterate(container, line);
    if (py_error) return 0;
    for (int i = 0; i < items.o->count; ++i) {
        if (py_values_equal(items.o->items[i], item, 0)) return 1;
    }
    return 0;
}

static PyValue py_index_value(PyValue object, PyValue index, int line) {
    if (object.type == PY_T_INSTANCE) {
        PyValue out;
        if (py_instance_getitem(object, index, line, &out)) return out;
        if (py_error) return py_none();
        // Widget subclass instances support option access: app['text'].
        PyValue widget = py_resolve_widget(object);
        if (widget.type == PY_T_WIDGET) {
            return py_tk_get_option(widget, index, line);
        }
    }
    if (object.type == PY_T_WIDGET) {
        return py_tk_get_option(object, index, line);
    }
    if (object.type == PY_T_DICT) {
        int found = py_dict_find(object, index);
        if (found < 0) {
            PyValue key_repr = py_to_repr(index);
            py_name_error("KeyError", "", key_repr.o->text, key_repr.o->length, "", line);
            return py_none();
        }
        return object.o->dict_vals[found];
    }
    if (object.type == PY_T_STR || object.type == PY_T_LIST ||
        object.type == PY_T_TUPLE || object.type == PY_T_RANGE) {
        if (index.type != PY_T_INT && index.type != PY_T_BOOL) {
            py_set_error("TypeError", "indices must be integers", line);
            return py_none();
        }
        py_i64 length;
        if (object.type == PY_T_STR) length = object.o->length;
        else if (object.type == PY_T_RANGE) {
            py_i64 start = object.o->range_start;
            py_i64 stop = object.o->range_stop;
            py_i64 step = object.o->range_step;
            if (step > 0) length = stop > start ? (stop - start + step - 1) / step : 0;
            else length = start > stop ? (start - stop - step - 1) / (-step) : 0;
        } else length = object.o->count;
        py_i64 i = index.i;
        if (i < 0) i += length;
        if (i < 0 || i >= length) {
            py_set_error("IndexError",
                         object.type == PY_T_STR ? "string index out of range"
                                                 : "index out of range",
                         line);
            return py_none();
        }
        if (object.type == PY_T_STR) return py_strn(object.o->text + i, 1);
        if (object.type == PY_T_RANGE) {
            return py_int(object.o->range_start + i * object.o->range_step);
        }
        return object.o->items[i];
    }
    py_set_error("TypeError", "object is not subscriptable", line);
    return py_none();
}

static PyValue py_slice_value(PyValue object, PyValue lo, PyValue hi, PyValue step_v,
                              int has_lo, int has_hi, int has_step, int line) {
    py_i64 length;
    if (object.type == PY_T_STR) length = object.o->length;
    else if (object.type == PY_T_LIST || object.type == PY_T_TUPLE) length = object.o->count;
    else {
        py_set_error("TypeError", "object is not subscriptable", line);
        return py_none();
    }
    py_i64 step = has_step && step_v.type != PY_T_NONE ? step_v.i : 1;
    if (step == 0) {
        py_set_error("ValueError", "slice step cannot be zero", line);
        return py_none();
    }
    py_i64 start;
    py_i64 stop;
    if (step > 0) {
        start = has_lo && lo.type != PY_T_NONE ? lo.i : 0;
        stop = has_hi && hi.type != PY_T_NONE ? hi.i : length;
        if (start < 0) start += length;
        if (stop < 0) stop += length;
        if (start < 0) start = 0;
        if (stop > length) stop = length;
    } else {
        start = has_lo && lo.type != PY_T_NONE ? lo.i : length - 1;
        stop = has_hi && hi.type != PY_T_NONE ? hi.i : -length - 1;
        if (start < 0) start += length;
        if (stop < 0 && has_hi && hi.type != PY_T_NONE) stop += length;
        if (start >= length) start = length - 1;
        if (stop < -1) stop = -1;
    }
    if (object.type == PY_T_STR) {
        char* text = (char*)py_alloc((int)length + 1);
        int n = 0;
        if (step > 0) {
            for (py_i64 i = start; i < stop; i += step) text[n++] = object.o->text[i];
        } else {
            for (py_i64 i = start; i > stop; i += step) {
                if (i >= 0 && i < length) text[n++] = object.o->text[i];
            }
        }
        text[n] = '\0';
        return py_strn(text, n);
    }
    PyValue out = py_new_seq(object.type, 4);
    if (step > 0) {
        for (py_i64 i = start; i < stop; i += step) py_seq_push(out, object.o->items[i]);
    } else {
        for (py_i64 i = start; i > stop; i += step) {
            if (i >= 0 && i < length) py_seq_push(out, object.o->items[i]);
        }
    }
    return out;
}

// Materialize an iterable as a list (lists are returned as-is so that
// appending during iteration behaves like Python).
static PyValue py_iterate(PyValue value, int line) {
    switch (value.type) {
        case PY_T_LIST:
            return value;
        case PY_T_TUPLE:
        case PY_T_SET: {
            PyValue out = py_new_seq(PY_T_LIST, value.o->count);
            for (int i = 0; i < value.o->count; ++i) py_seq_push(out, value.o->items[i]);
            return out;
        }
        case PY_T_DICT: {
            PyValue out = py_new_seq(PY_T_LIST, value.o->count);
            for (int i = 0; i < value.o->count; ++i) py_seq_push(out, value.o->items[i]);
            return out;
        }
        case PY_T_STR: {
            PyValue out = py_new_seq(PY_T_LIST, value.o->length);
            for (int i = 0; i < value.o->length; ++i) {
                py_seq_push(out, py_strn(value.o->text + i, 1));
            }
            return out;
        }
        case PY_T_RANGE: {
            PyValue out = py_new_seq(PY_T_LIST, 16);
            py_i64 step = value.o->range_step;
            int guard = 0;
            for (py_i64 i = value.o->range_start;
                 step > 0 ? i < value.o->range_stop : i > value.o->range_stop;
                 i += step) {
                py_seq_push(out, py_int(i));
                if (++guard > 1000000) {
                    py_set_error("MemoryError", "range is too large to materialize", line);
                    return py_none();
                }
            }
            return out;
        }
        case PY_T_FILE: {
            // Read remaining lines.
            PyValue out = py_new_seq(PY_T_LIST, 16);
            if (value.o->file_closed || py_platform == PY_NONE ||
                py_platform->file_read == PY_NONE) {
                return out;
            }
            char* buffer = (char*)py_alloc(65536);
            int total = 0;
            while (total < 65535) {
                int n = py_platform->file_read(py_platform->ctx, value.o->file_handle,
                                               buffer + total, 65535 - total);
                if (n <= 0) break;
                total += n;
            }
            int start = 0;
            for (int i = 0; i < total; ++i) {
                if (buffer[i] == '\n') {
                    py_seq_push(out, py_strn(buffer + start, i - start + 1));
                    start = i + 1;
                }
            }
            if (start < total) py_seq_push(out, py_strn(buffer + start, total - start));
            return out;
        }
        case PY_T_ITERATOR: {
            PyValue items = *value.o->aux_value;
            PyValue out = py_new_seq(PY_T_LIST, 8);
            for (int i = value.o->length; i < items.o->count; ++i) {
                py_seq_push(out, items.o->items[i]);
            }
            value.o->length = items.o->count;
            return out;
        }
        case PY_T_INSTANCE: {
            PyValue out;
            if (py_instance_iterate(value, line, &out)) return out;
            if (py_error) return py_none();
            py_set_error("TypeError", "object is not iterable", line);
            return py_none();
        }
        default:
            py_set_error("TypeError", "object is not iterable", line);
            return py_none();
    }
}

static void py_assign_target(struct PyNode* target, PyValue value, struct PyEnv* env);

static void py_assign_target(struct PyNode* target, PyValue value, struct PyEnv* env) {
    if (py_error) return;
    if (target->kind == PY_NODE_NAME) {
        py_env_assign(env, target->names[0].text, target->names[0].length, value);
        return;
    }
    if (target->kind == PY_NODE_TUPLE || target->kind == PY_NODE_LIST) {
        PyValue items = py_iterate(value, target->line);
        if (py_error) return;
        // Starred target: a, *rest = ...
        int star_index = -1;
        for (int i = 0; i < target->child_count; ++i) {
            if (target->children[i]->kind == PY_NODE_UNARY &&
                py_streq(target->children[i]->op, "*")) {
                star_index = i;
            }
        }
        if (star_index < 0) {
            if (items.o->count != target->child_count) {
                py_set_error("ValueError",
                             items.o->count > target->child_count
                                 ? "too many values to unpack"
                                 : "not enough values to unpack",
                             target->line);
                return;
            }
            for (int i = 0; i < target->child_count; ++i) {
                py_assign_target(target->children[i], items.o->items[i], env);
                if (py_error) return;
            }
            return;
        }
        int tail = target->child_count - star_index - 1;
        if (items.o->count < target->child_count - 1) {
            py_set_error("ValueError", "not enough values to unpack", target->line);
            return;
        }
        for (int i = 0; i < star_index; ++i) {
            py_assign_target(target->children[i], items.o->items[i], env);
        }
        PyValue rest = py_new_seq(PY_T_LIST, 4);
        for (int i = star_index; i < items.o->count - tail; ++i) {
            py_seq_push(rest, items.o->items[i]);
        }
        py_assign_target(target->children[star_index]->children[0], rest, env);
        for (int i = 0; i < tail; ++i) {
            py_assign_target(target->children[star_index + 1 + i],
                             items.o->items[items.o->count - tail + i], env);
        }
        return;
    }
    if (target->kind == PY_NODE_UNARY && py_streq(target->op, "*")) {
        py_assign_target(target->children[0], value, env);
        return;
    }
    if (target->kind == PY_NODE_ATTR) {
        PyValue object = py_eval(target->children[0], env);
        if (py_error) return;
        py_set_attr(object, target->names[0].text, target->names[0].length,
                    value, target->line);
        return;
    }
    if (target->kind == PY_NODE_INDEX) {
        PyValue object = py_eval(target->children[0], env);
        if (py_error) return;
        PyValue index = py_eval(target->children[1], env);
        if (py_error) return;
        if (object.type == PY_T_INSTANCE) {
            if (py_instance_setitem(object, index, value, target->line)) return;
            if (py_error) return;
            PyValue widget = py_resolve_widget(object);
            if (widget.type == PY_T_WIDGET) {
                py_tk_set_option(widget, index, value, target->line);
                return;
            }
            py_set_error("TypeError", "object does not support item assignment",
                         target->line);
            return;
        }
        if (object.type == PY_T_DICT) {
            py_dict_set(object, index, value);
            return;
        }
        if (object.type == PY_T_WIDGET) {
            py_tk_set_option(object, index, value, target->line);
            return;
        }
        if (object.type == PY_T_LIST) {
            if (index.type != PY_T_INT && index.type != PY_T_BOOL) {
                py_set_error("TypeError", "list indices must be integers", target->line);
                return;
            }
            py_i64 i = index.i;
            if (i < 0) i += object.o->count;
            if (i < 0 || i >= object.o->count) {
                py_set_error("IndexError", "list assignment index out of range",
                             target->line);
                return;
            }
            object.o->items[i] = value;
            return;
        }
        py_set_error("TypeError", "object does not support item assignment", target->line);
        return;
    }
    if (target->kind == PY_NODE_SLICE) {
        PyValue object = py_eval(target->children[0], env);
        if (py_error) return;
        if (object.type != PY_T_LIST) {
            py_set_error("TypeError", "object does not support item assignment",
                         target->line);
            return;
        }
        PyValue lo = target->children[1] != PY_NONE
                         ? py_eval(target->children[1], env) : py_none();
        PyValue hi = target->children[2] != PY_NONE
                         ? py_eval(target->children[2], env) : py_none();
        if (py_error) return;
        py_i64 start = lo.type == PY_T_NONE ? 0 : lo.i;
        py_i64 stop = hi.type == PY_T_NONE ? object.o->count : hi.i;
        if (start < 0) start += object.o->count;
        if (stop < 0) stop += object.o->count;
        if (start < 0) start = 0;
        if (stop > object.o->count) stop = object.o->count;
        if (stop < start) stop = start;
        PyValue items = py_iterate(value, target->line);
        if (py_error) return;
        PyValue out = py_new_seq(PY_T_LIST, object.o->count + items.o->count);
        for (py_i64 i = 0; i < start; ++i) py_seq_push(out, object.o->items[i]);
        for (int i = 0; i < items.o->count; ++i) py_seq_push(out, items.o->items[i]);
        for (py_i64 i = stop; i < object.o->count; ++i) py_seq_push(out, object.o->items[i]);
        object.o->items = out.o->items;
        object.o->count = out.o->count;
        object.o->capacity = out.o->capacity;
        return;
    }
    py_set_error("SyntaxError", "cannot assign to this target", target->line);
}

static PyValue py_read_target(struct PyNode* target, struct PyEnv* env) {
    if (target->kind == PY_NODE_NAME) {
        PyValue value;
        if (!py_env_lookup(env, target->names[0].text, target->names[0].length, &value)) {
            py_name_error("NameError", "name '", target->names[0].text,
                          target->names[0].length, "' is not defined", target->line);
            return py_none();
        }
        return value;
    }
    return py_eval(target, env);
}

// ---- function calls ----
static PyValue py_call_user_function(PyValue func, PyValue* args, int argc,
                                     struct PyName* kw_names, PyValue* kw_values,
                                     int kw_count, int line) {
    struct PyNode* node = func.o->func_node;
    int is_lambda = node->kind == PY_NODE_LAMBDA;
    int param_offset = is_lambda ? 0 : 1; // def: names[0] is the name
    int param_count = node->name_count - param_offset;
    struct PyEnv* env = py_env_new(func.o->closure, 1);
    // A method call records its defining class and first argument so
    // zero-argument super() and __class__ work inside the body.
    if (func.o->cls != PY_NONE && !func.o->is_static && argc >= 1 &&
        ((args[0].type == PY_T_INSTANCE &&
          py_class_mro_contains(args[0].o->cls, func.o->cls)) ||
         (args[0].type == PY_T_CLASS &&
          py_class_mro_contains(args[0].o, func.o->cls)))) {
        env->super_self = (PyValue*)py_alloc((int)sizeof(PyValue));
        *env->super_self = args[0];
        env->super_cls = func.o->cls;
        PyValue cls_value;
        cls_value.type = PY_T_CLASS;
        cls_value.i = 0;
        cls_value.f = 0;
        cls_value.o = func.o->cls;
        py_env_set_local(env, "__class__", 9, cls_value);
    }
    int positional = 0;
    for (int i = 0; i < param_count; ++i) {
        int index = param_offset + i;
        if (index == node->extra || index == node->extra2) continue;
        ++positional;
    }
    if (argc > positional && node->extra < 0) {
        py_set_error("TypeError", "too many positional arguments", line);
        return py_none();
    }
    int arg_index = 0;
    for (int i = 0; i < param_count; ++i) {
        int index = param_offset + i;
        if (index == node->extra) {
            PyValue rest = py_new_seq(PY_T_TUPLE, 4);
            while (arg_index < argc) py_seq_push(rest, args[arg_index++]);
            py_env_set_local(env, node->names[index].text, node->names[index].length, rest);
            continue;
        }
        if (index == node->extra2) {
            PyValue kwargs = py_new_dict();
            for (int k = 0; k < kw_count; ++k) {
                int known = 0;
                for (int j = 0; j < param_count; ++j) {
                    int pj = param_offset + j;
                    if (pj == node->extra || pj == node->extra2) continue;
                    if (node->names[pj].length == kw_names[k].length) {
                        int equal = 1;
                        for (int c = 0; c < kw_names[k].length; ++c) {
                            if (node->names[pj].text[c] != kw_names[k].text[c]) equal = 0;
                        }
                        if (equal) known = 1;
                    }
                }
                if (!known) {
                    py_dict_set(kwargs, py_strn(kw_names[k].text, kw_names[k].length),
                                kw_values[k]);
                }
            }
            py_env_set_local(env, node->names[index].text, node->names[index].length,
                             kwargs);
            continue;
        }
        PyValue value;
        int have = 0;
        if (arg_index < argc) {
            value = args[arg_index++];
            have = 1;
        } else {
            for (int k = 0; k < kw_count; ++k) {
                if (kw_names[k].length == node->names[index].length) {
                    int equal = 1;
                    for (int c = 0; c < kw_names[k].length; ++c) {
                        if (kw_names[k].text[c] != node->names[index].text[c]) equal = 0;
                    }
                    if (equal) {
                        value = kw_values[k];
                        have = 1;
                    }
                }
            }
        }
        if (!have) {
            struct PyNode* deflt = index < node->aux_count ? node->aux[index] : PY_NONE;
            if (deflt == PY_NONE) {
                py_name_error("TypeError", "missing required argument: '",
                              node->names[index].text, node->names[index].length,
                              "'", line);
                return py_none();
            }
            value = py_eval(deflt, func.o->closure);
            if (py_error) return py_none();
        }
        py_env_set_local(env, node->names[index].text, node->names[index].length, value);
    }
    if (node->extra2 < 0) {
        for (int k = 0; k < kw_count; ++k) {
            int known = 0;
            for (int j = 0; j < param_count; ++j) {
                int pj = param_offset + j;
                if (node->names[pj].length == kw_names[k].length) {
                    int equal = 1;
                    for (int c = 0; c < kw_names[k].length; ++c) {
                        if (node->names[pj].text[c] != kw_names[k].text[c]) equal = 0;
                    }
                    if (equal) known = 1;
                }
            }
            if (!known) {
                py_name_error("TypeError", "got an unexpected keyword argument '",
                              kw_names[k].text, kw_names[k].length, "'", line);
                return py_none();
            }
        }
    }

    if (++py_depth > PY_MAX_DEPTH) {
        --py_depth;
        py_set_error("RecursionError", "maximum recursion depth exceeded", line);
        return py_none();
    }
    struct PyEnv* saved_env = py_current_env;
    py_current_env = env;
    PyValue result = py_none();
    if (is_lambda) {
        result = py_eval(node->children[0], env);
    } else {
        int saved_flow = py_flow;
        PyValue saved_return = py_return_value;
        py_flow = 0;
        py_exec_stmt(node->children[0], env);
        if (py_flow == 3) result = py_return_value;
        py_flow = saved_flow;
        py_return_value = saved_return;
    }
    py_current_env = saved_env;
    --py_depth;
    return result;
}

static PyValue py_call_value(PyValue func, PyValue* args, int argc,
                             struct PyName* kw_names, PyValue* kw_values,
                             int kw_count, int line) {
    if (py_error) return py_none();
    py_check_interrupt(line);
    if (func.type == PY_T_CLASS) {
        return py_instantiate(func, args, argc, kw_names, kw_values, kw_count,
                              line);
    }
    if (func.type == PY_T_INSTANCE) {
        return py_call_instance(func, args, argc, kw_names, kw_values, kw_count,
                                line);
    }
    if (func.type == PY_T_FUNC) {
        if (func.o->bound_self != PY_NONE) {
            // Bound method: prepend the receiver.
            PyValue* bound_args =
                (PyValue*)py_alloc((int)sizeof(PyValue) * (argc + 1));
            bound_args[0] = *func.o->bound_self;
            for (int i = 0; i < argc; ++i) bound_args[i + 1] = args[i];
            return py_call_user_function(func, bound_args, argc + 1, kw_names,
                                         kw_values, kw_count, line);
        }
        return py_call_user_function(func, args, argc, kw_names, kw_values, kw_count,
                                     line);
    }
    if (func.type == PY_T_BUILTIN) {
        return py_call_builtin(func.o->builtin_id, func.o->bound_self, func.o->text,
                               args, argc, kw_names, kw_values, kw_count, line);
    }
    char buffer[96];
    int pos = 0;
    const char* name = py_value_type_name(func);
    buffer[pos++] = '\'';
    for (int i = 0; name[i] != '\0' && pos < 80; ++i) buffer[pos++] = name[i];
    const char* suffix = "' object is not callable";
    for (int i = 0; suffix[i] != '\0' && pos < 94; ++i) buffer[pos++] = suffix[i];
    buffer[pos] = '\0';
    py_set_error("TypeError", buffer, line);
    return py_none();
}

// ---- expression evaluation ----
static PyValue py_eval(struct PyNode* node, struct PyEnv* env) {
    if (node == PY_NONE || py_error) return py_none();
    switch (node->kind) {
        case PY_NODE_LIT:
            return node->literal;
        case PY_NODE_NAME: {
            PyValue value;
            if (!py_env_lookup(env, node->names[0].text, node->names[0].length, &value)) {
                py_name_error("NameError", "name '", node->names[0].text,
                              node->names[0].length, "' is not defined", node->line);
                return py_none();
            }
            return value;
        }
        case PY_NODE_WALRUS: {
            PyValue value = py_eval(node->children[0], env);
            if (!py_error) {
                py_env_assign(env, node->names[0].text, node->names[0].length, value);
            }
            return value;
        }
        case PY_NODE_LIST:
        case PY_NODE_TUPLE:
        case PY_NODE_SET: {
            int type = node->kind == PY_NODE_LIST ? PY_T_LIST
                       : node->kind == PY_NODE_TUPLE ? PY_T_TUPLE : PY_T_SET;
            PyValue out = py_new_seq(type, node->child_count);
            for (int i = 0; i < node->child_count; ++i) {
                struct PyNode* child = node->children[i];
                if (child->kind == PY_NODE_UNARY && py_streq(child->op, "*")) {
                    PyValue items = py_iterate(py_eval(child->children[0], env),
                                               node->line);
                    if (py_error) return py_none();
                    for (int k = 0; k < items.o->count; ++k) {
                        if (type == PY_T_SET) {
                            int exists = 0;
                            for (int j = 0; j < out.o->count; ++j) {
                                if (py_values_equal(out.o->items[j], items.o->items[k], 0)) {
                                    exists = 1;
                                }
                            }
                            if (!exists) py_seq_push(out, items.o->items[k]);
                        } else {
                            py_seq_push(out, items.o->items[k]);
                        }
                    }
                    continue;
                }
                PyValue item = py_eval(child, env);
                if (py_error) return py_none();
                if (type == PY_T_SET) {
                    int exists = 0;
                    for (int j = 0; j < out.o->count; ++j) {
                        if (py_values_equal(out.o->items[j], item, 0)) exists = 1;
                    }
                    if (!exists) py_seq_push(out, item);
                } else {
                    py_seq_push(out, item);
                }
            }
            return out;
        }
        case PY_NODE_DICT: {
            PyValue out = py_new_dict();
            for (int i = 0; i + 1 < node->child_count; i += 2) {
                if (node->children[i] == PY_NONE) {
                    PyValue other = py_eval(node->children[i + 1], env);
                    if (py_error) return py_none();
                    if (other.type != PY_T_DICT) {
                        py_set_error("TypeError", "argument is not a mapping", node->line);
                        return py_none();
                    }
                    for (int k = 0; k < other.o->count; ++k) {
                        py_dict_set(out, other.o->items[k], other.o->dict_vals[k]);
                    }
                    continue;
                }
                PyValue key = py_eval(node->children[i], env);
                if (py_error) return py_none();
                PyValue value = py_eval(node->children[i + 1], env);
                if (py_error) return py_none();
                py_dict_set(out, key, value);
            }
            return out;
        }
        case PY_NODE_BINOP: {
            PyValue a = py_eval(node->children[0], env);
            if (py_error) return py_none();
            PyValue b = py_eval(node->children[1], env);
            if (py_error) return py_none();
            return py_binary(node->op, a, b, node->line);
        }
        case PY_NODE_BOOLOP: {
            PyValue result = py_none();
            for (int i = 0; i < node->child_count; ++i) {
                result = py_eval(node->children[i], env);
                if (py_error) return py_none();
                if (py_streq(node->op, "and") && !py_truthy(result)) return result;
                if (py_streq(node->op, "or") && py_truthy(result)) return result;
            }
            return result;
        }
        case PY_NODE_UNARY: {
            PyValue value = py_eval(node->children[0], env);
            if (py_error) return py_none();
            if (py_streq(node->op, "not")) return py_bool(!py_truthy(value));
            if (value.type == PY_T_INSTANCE &&
                (py_streq(node->op, "-") || py_streq(node->op, "+") ||
                 py_streq(node->op, "~"))) {
                PyValue out;
                const char* unary_op = py_streq(node->op, "-") ? "unary-"
                                       : py_streq(node->op, "+") ? "unary+"
                                                                 : "unary~";
                if (py_instance_binary(unary_op, value, py_none(), node->line,
                                       &out)) {
                    return out;
                }
                if (py_error) return py_none();
            }
            if (py_streq(node->op, "-")) {
                if (value.type == PY_T_FLOAT) return py_float(-value.f);
                if (py_is_number(value)) return py_int((py_i64)(0 - (py_u64)value.i));
            }
            if (py_streq(node->op, "+")) {
                if (py_is_number(value)) {
                    return value.type == PY_T_FLOAT ? value : py_int(value.i);
                }
            }
            if (py_streq(node->op, "~")) {
                if (py_is_number(value)) return py_int(~value.i);
            }
            py_set_error("TypeError", "bad operand type for unary operator", node->line);
            return py_none();
        }
        case PY_NODE_COMPARE: {
            PyValue left = py_eval(node->children[0], env);
            if (py_error) return py_none();
            for (int i = 0; i < node->op_count; ++i) {
                PyValue right = py_eval(node->children[i + 1], env);
                if (py_error) return py_none();
                const char* op = node->op_list[i];
                int result;
                if (py_streq(op, "==")) result = py_values_equal(left, right, 0);
                else if (py_streq(op, "!=")) result = !py_values_equal(left, right, 0);
                else if (py_streq(op, "in")) result = py_contains(right, left, node->line);
                else if (py_streq(op, "not in")) {
                    result = !py_contains(right, left, node->line);
                } else if (py_streq(op, "is") || py_streq(op, "is not")) {
                    int same;
                    if (left.type != right.type) same = 0;
                    else if (left.o != PY_NONE || right.o != PY_NONE) same = left.o == right.o;
                    else if (left.type == PY_T_FLOAT) same = left.f == right.f;
                    else same = left.i == right.i;
                    result = py_streq(op, "is") ? same : !same;
                } else if ((left.type == PY_T_INSTANCE ||
                            right.type == PY_T_INSTANCE) &&
                           py_instance_compare(op, left, right, node->line,
                                               &result)) {
                    // result set by the dunder method
                } else {
                    int cmp = py_values_compare(left, right);
                    if (cmp == 2) {
                        py_type_error_op(op, left, right, node->line);
                        return py_none();
                    }
                    if (py_streq(op, "<")) result = cmp < 0;
                    else if (py_streq(op, "<=")) result = cmp <= 0;
                    else if (py_streq(op, ">")) result = cmp > 0;
                    else result = cmp >= 0;
                }
                if (py_error) return py_none();
                if (!result) return py_bool(0);
                left = right;
            }
            return py_bool(1);
        }
        case PY_NODE_IFEXP: {
            PyValue cond = py_eval(node->children[1], env);
            if (py_error) return py_none();
            return py_eval(node->children[py_truthy(cond) ? 0 : 2], env);
        }
        case PY_NODE_INDEX: {
            PyValue object = py_eval(node->children[0], env);
            if (py_error) return py_none();
            PyValue index = py_eval(node->children[1], env);
            if (py_error) return py_none();
            return py_index_value(object, index, node->line);
        }
        case PY_NODE_SLICE: {
            PyValue object = py_eval(node->children[0], env);
            if (py_error) return py_none();
            PyValue lo = py_none();
            PyValue hi = py_none();
            PyValue step = py_none();
            if (node->children[1] != PY_NONE) lo = py_eval(node->children[1], env);
            if (node->children[2] != PY_NONE) hi = py_eval(node->children[2], env);
            if (node->children[3] != PY_NONE) step = py_eval(node->children[3], env);
            if (py_error) return py_none();
            return py_slice_value(object, lo, hi, step,
                                  node->children[1] != PY_NONE,
                                  node->children[2] != PY_NONE,
                                  node->children[3] != PY_NONE, node->line);
        }
        case PY_NODE_ATTR: {
            PyValue object = py_eval(node->children[0], env);
            if (py_error) return py_none();
            PyValue out;
            if (!py_get_attr(object, node->names[0].text, node->names[0].length,
                             node->line, &out)) {
                return py_none();
            }
            return out;
        }
        case PY_NODE_CALL: {
            // Argument arrays live in depth-indexed static pools: the
            // user stack is only a few pages, so they cannot be locals.
            static PyValue args_pool[48][48];
            static struct PyName kw_names_pool[48][16];
            static PyValue kw_values_pool[48][16];
            static int call_slot;
            if (call_slot >= 48) {
                py_set_error("RecursionError", "call nesting too deep", node->line);
                return py_none();
            }
            int slot = call_slot++;
            PyValue* args = args_pool[slot];
            struct PyName* kw_names = kw_names_pool[slot];
            PyValue* kw_values = kw_values_pool[slot];
            PyValue func = py_eval(node->children[0], env);
            if (py_error) { call_slot--; return py_none(); }
            int argc = 0;
            int kw_count = 0;
            for (int i = 1; i < node->child_count; ++i) {
                struct PyNode* child = node->children[i];
                struct PyName name = node->names[i - 1];
                if (child->kind == PY_NODE_UNARY && py_streq(child->op, "*")) {
                    PyValue items = py_iterate(py_eval(child->children[0], env),
                                               node->line);
                    if (py_error) { call_slot--; return py_none(); }
                    for (int k = 0; k < items.o->count && argc < 48; ++k) {
                        args[argc++] = items.o->items[k];
                    }
                    continue;
                }
                if (child->kind == PY_NODE_UNARY && py_streq(child->op, "**")) {
                    PyValue dict = py_eval(child->children[0], env);
                    if (py_error) { call_slot--; return py_none(); }
                    if (dict.type != PY_T_DICT) {
                        py_set_error("TypeError", "argument after ** must be a mapping",
                                     node->line);
                        call_slot--;
                        return py_none();
                    }
                    for (int k = 0; k < dict.o->count && kw_count < 16; ++k) {
                        if (dict.o->items[k].type != PY_T_STR) {
                            py_set_error("TypeError", "keywords must be strings",
                                         node->line);
                            call_slot--;
                            return py_none();
                        }
                        kw_names[kw_count].text = dict.o->items[k].o->text;
                        kw_names[kw_count].length = dict.o->items[k].o->length;
                        kw_values[kw_count] = dict.o->dict_vals[k];
                        ++kw_count;
                    }
                    continue;
                }
                PyValue value = py_eval(child, env);
                if (py_error) { call_slot--; return py_none(); }
                if (name.length > 0) {
                    if (kw_count < 16) {
                        kw_names[kw_count] = name;
                        kw_values[kw_count++] = value;
                    }
                } else if (argc < 48) {
                    args[argc++] = value;
                }
            }
            PyValue call_result = py_call_value(func, args, argc, kw_names,
                                                kw_values, kw_count, node->line);
            call_slot--;
            return call_result;
        }
        case PY_NODE_COMP:
        case PY_NODE_DICTCOMP: {
            int is_dict = node->kind == PY_NODE_DICTCOMP;
            int iter_index = is_dict ? 2 : 1;
            PyValue items = py_iterate(py_eval(node->children[iter_index], env),
                                       node->line);
            if (py_error) return py_none();
            struct PyEnv* comp_env = py_env_new(env, 0);
            PyValue out = is_dict ? py_new_dict()
                                  : py_new_seq(node->extra == 1 ? PY_T_SET : PY_T_LIST, 8);
            // Snapshot: iterating a list we also append to is not this list.
            int count = items.o->count;
            for (int i = 0; i < count; ++i) {
                py_check_interrupt(node->line);
                if (py_error) return py_none();
                py_assign_target(node->aux[0], items.o->items[i], comp_env);
                if (py_error) return py_none();
                int keep = 1;
                for (int c = iter_index + 1; c < node->child_count; ++c) {
                    PyValue cond = py_eval(node->children[c], comp_env);
                    if (py_error) return py_none();
                    if (!py_truthy(cond)) keep = 0;
                }
                if (!keep) continue;
                if (is_dict) {
                    PyValue key = py_eval(node->children[0], comp_env);
                    if (py_error) return py_none();
                    PyValue value = py_eval(node->children[1], comp_env);
                    if (py_error) return py_none();
                    py_dict_set(out, key, value);
                } else {
                    PyValue item = py_eval(node->children[0], comp_env);
                    if (py_error) return py_none();
                    if (out.type == PY_T_SET) {
                        int exists = 0;
                        for (int j = 0; j < out.o->count; ++j) {
                            if (py_values_equal(out.o->items[j], item, 0)) exists = 1;
                        }
                        if (!exists) py_seq_push(out, item);
                    } else {
                        py_seq_push(out, item);
                    }
                }
            }
            return out;
        }
        case PY_NODE_LAMBDA: {
            struct PyObj* o = py_new_obj(PY_T_FUNC);
            o->func_node = node;
            o->closure = env;
            o->text = py_strndup("<lambda>", 8);
            PyValue v;
            v.type = PY_T_FUNC; v.i = 0; v.f = 0; v.o = o;
            return v;
        }
        case PY_NODE_FORMAT: {
            PyValue value = py_eval(node->children[0], env);
            if (py_error) return py_none();
            if (node->name_count > 0 && node->extra == 1) {
                // !r / !s conversion (spec text holds the letter)
                if (node->names[0].length > 0 && node->names[0].text[0] == 'r') {
                    return py_to_repr(value);
                }
                return py_to_str(value);
            }
            if (node->name_count > 0 && node->names[0].length > 0) {
                // Minimal format spec: [.Nf], [width], [0width], [>width]
                const char* spec = node->names[0].text;
                int spec_len = node->names[0].length;
                int decimals = -1;
                int width = 0;
                int zero = 0;
                int right = 0;
                int i = 0;
                if (i < spec_len && (spec[i] == '>' || spec[i] == '<' || spec[i] == '^')) {
                    right = spec[i] == '>';
                    ++i;
                }
                if (i < spec_len && spec[i] == '0') { zero = 1; ++i; }
                while (i < spec_len && py_is_digit(spec[i])) {
                    width = width * 10 + (spec[i] - '0');
                    ++i;
                }
                if (i < spec_len && spec[i] == '.') {
                    ++i;
                    decimals = 0;
                    while (i < spec_len && py_is_digit(spec[i])) {
                        decimals = decimals * 10 + (spec[i] - '0');
                        ++i;
                    }
                }
                char buffer[128];
                int len;
                if (i < spec_len && (spec[i] == 'f' || spec[i] == 'F') &&
                    py_is_number(value)) {
                    len = py_format_float_fixed(py_as_double(value),
                                                decimals >= 0 ? decimals : 6,
                                                buffer, (int)sizeof(buffer));
                } else if (i < spec_len && spec[i] == '%' && py_is_number(value)) {
                    len = py_format_float_fixed(py_as_double(value) * 100.0,
                                                decimals >= 0 ? decimals : 6,
                                                buffer, (int)sizeof(buffer));
                    if (len < 126) {
                        buffer[len++] = '%';
                        buffer[len] = '\0';
                    }
                } else if (i < spec_len && (spec[i] == 'd' || spec[i] == 'x' ||
                                            spec[i] == 'o' || spec[i] == 'b') &&
                           py_is_number(value)) {
                    if (spec[i] == 'd') {
                        len = py_format_int(value.i, buffer, (int)sizeof(buffer));
                    } else {
                        int base = spec[i] == 'x' ? 16 : spec[i] == 'o' ? 8 : 2;
                        py_u64 magnitude = (py_u64)value.i;
                        char digits[68];
                        int count = 0;
                        if (magnitude == 0) digits[count++] = '0';
                        while (magnitude > 0) {
                            int d = (int)(magnitude % (py_u64)base);
                            digits[count++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
                            magnitude /= (py_u64)base;
                        }
                        len = 0;
                        while (count > 0) buffer[len++] = digits[--count];
                        buffer[len] = '\0';
                    }
                } else {
                    PyValue s = py_to_str(value);
                    int n = s.o->length < 127 ? s.o->length : 127;
                    if (decimals >= 0 && n > decimals) n = decimals;
                    for (int k = 0; k < n; ++k) buffer[k] = s.o->text[k];
                    buffer[n] = '\0';
                    len = n;
                }
                if (width > len) {
                    char* padded = (char*)py_alloc(width + 1);
                    int pad = width - len;
                    int pos = 0;
                    if (right || zero) {
                        char fill = zero ? '0' : ' ';
                        int start = 0;
                        if (zero && len > 0 && buffer[0] == '-') {
                            padded[pos++] = '-';
                            start = 1;
                            --pad;
                        }
                        for (int k = 0; k < pad; ++k) padded[pos++] = fill;
                        for (int k = start; k < len; ++k) padded[pos++] = buffer[k];
                    } else {
                        for (int k = 0; k < len; ++k) padded[pos++] = buffer[k];
                        for (int k = 0; k < pad; ++k) padded[pos++] = ' ';
                    }
                    padded[pos] = '\0';
                    return py_strn(padded, pos);
                }
                return py_strn(buffer, len);
            }
            return py_to_str(value);
        }
        default:
            py_set_error("SyntaxError", "unsupported expression", node->line);
            return py_none();
    }
}

// ---- statement execution ----
static void py_exec_block(struct PyNode* block, struct PyEnv* env) {
    for (int i = 0; i < block->child_count; ++i) {
        if (py_error || py_flow != 0) return;
        py_exec_stmt(block->children[i], env);
    }
}

static void py_exec_stmt(struct PyNode* node, struct PyEnv* env) {
    if (node == PY_NONE || py_error || py_flow != 0) return;
    py_check_interrupt(node->line);
    if (py_error) return;
    switch (node->kind) {
        case PY_NODE_BLOCK:
            py_exec_block(node, env);
            return;
        case PY_NODE_EXPR:
            py_eval(node->children[0], env);
            return;
        case PY_NODE_PASS:
            return;
        case PY_NODE_BREAK:
            py_flow = 1;
            return;
        case PY_NODE_CONTINUE:
            py_flow = 2;
            return;
        case PY_NODE_RETURN:
            py_return_value = node->child_count > 0
                                  ? py_eval(node->children[0], env)
                                  : py_none();
            if (!py_error) py_flow = 3;
            return;
        case PY_NODE_ASSIGN: {
            PyValue value = py_eval(node->children[node->child_count - 1], env);
            if (py_error) return;
            for (int i = 0; i + 1 < node->child_count; ++i) {
                py_assign_target(node->children[i], value, env);
                if (py_error) return;
            }
            return;
        }
        case PY_NODE_AUGASSIGN: {
            PyValue current = py_read_target(node->children[0], env);
            if (py_error) return;
            PyValue operand = py_eval(node->children[1], env);
            if (py_error) return;
            PyValue result;
            if (py_streq(node->op, "+") && current.type == PY_T_LIST &&
                (operand.type == PY_T_LIST || operand.type == PY_T_TUPLE ||
                 operand.type == PY_T_RANGE || operand.type == PY_T_STR)) {
                PyValue items = py_iterate(operand, node->line);
                if (py_error) return;
                int count = items.o->count;
                for (int i = 0; i < count; ++i) py_seq_push(current, items.o->items[i]);
                result = current;
            } else {
                result = py_binary(node->op, current, operand, node->line);
            }
            if (py_error) return;
            py_assign_target(node->children[0], result, env);
            return;
        }
        case PY_NODE_IF: {
            PyValue cond = py_eval(node->children[0], env);
            if (py_error) return;
            if (py_truthy(cond)) {
                py_exec_stmt(node->children[1], env);
            } else if (node->child_count > 2) {
                py_exec_stmt(node->children[2], env);
            }
            return;
        }
        case PY_NODE_WHILE: {
            int broke = 0;
            while (1) {
                py_check_interrupt(node->line);
                if (py_error) return;
                PyValue cond = py_eval(node->children[0], env);
                if (py_error) return;
                if (!py_truthy(cond)) break;
                py_exec_stmt(node->children[1], env);
                if (py_error) return;
                if (py_flow == 1) {
                    py_flow = 0;
                    broke = 1;
                    break;
                }
                if (py_flow == 2) py_flow = 0;
                if (py_flow == 3) return;
            }
            if (!broke && node->child_count > 2) {
                py_exec_stmt(node->children[2], env);
            }
            return;
        }
        case PY_NODE_FOR: {
            PyValue items = py_iterate(py_eval(node->children[0], env), node->line);
            if (py_error) return;
            int broke = 0;
            // Live count: appending to the iterated list extends the loop.
            for (int i = 0; i < items.o->count; ++i) {
                py_check_interrupt(node->line);
                if (py_error) return;
                py_assign_target(node->aux[0], items.o->items[i], env);
                if (py_error) return;
                py_exec_stmt(node->children[1], env);
                if (py_error) return;
                if (py_flow == 1) {
                    py_flow = 0;
                    broke = 1;
                    break;
                }
                if (py_flow == 2) py_flow = 0;
                if (py_flow == 3) return;
            }
            if (!broke && node->child_count > 2) {
                py_exec_stmt(node->children[2], env);
            }
            return;
        }
        case PY_NODE_CLASSDEF:
            py_exec_classdef(node, env);
            return;
        case PY_NODE_FUNCDEF: {
            struct PyObj* o = py_new_obj(PY_T_FUNC);
            o->func_node = node;
            o->closure = env;
            o->text = py_strndup(node->names[0].text, node->names[0].length);
            PyValue func;
            func.type = PY_T_FUNC; func.i = 0; func.f = 0; func.o = o;
            // Decorators are children[1..], applied bottom-up.
            for (int i = node->child_count - 1; i >= 1; --i) {
                PyValue decorator = py_eval(node->children[i], env);
                if (py_error) return;
                func = py_call_value(decorator, &func, 1, PY_NONE, PY_NONE, 0,
                                     node->line);
                if (py_error) return;
            }
            py_env_assign(env, node->names[0].text, node->names[0].length, func);
            return;
        }
        case PY_NODE_IMPORT: {
            if (node->extra == 1) {
                // from module import a, b as c
                PyValue module = py_make_module(node->names[0].text,
                                                node->names[0].length, node->line);
                if (py_error) return;
                for (int i = 1; i + 1 < node->name_count; i += 2) {
                    if (node->names[i].length == 1 && node->names[i].text[0] == '*') {
                        if (py_slice_eq(node->names[0].text,
                                        node->names[0].length, "tkinter") &&
                            py_tk_star_import(env, node->line)) {
                            continue;
                        }
                        {
                            char module_name[32];
                            int n = node->names[0].length < 31
                                        ? node->names[0].length : 31;
                            for (int k = 0; k < n; ++k) {
                                module_name[k] = node->names[0].text[k];
                            }
                            module_name[n] = '\0';
                            if (py_qt_star_import(module_name, env,
                                                  node->line) ||
                                py_shim_star_import(module_name, env,
                                                    node->line)) {
                                continue;
                            }
                        }
                        py_set_error("ImportError",
                                     "star imports are not supported for this module",
                                     node->line);
                        return;
                    }
                    PyValue value;
                    if (!py_get_attr(module, node->names[i].text,
                                     node->names[i].length, node->line, &value)) {
                        return;
                    }
                    py_env_assign(env, node->names[i + 1].text,
                                  node->names[i + 1].length, value);
                }
            } else {
                for (int i = 0; i + 1 < node->name_count; i += 2) {
                    // `import a.b.c` binds the top package `a`;
                    // `import a.b.c as x` binds the submodule.
                    int module_length = node->names[i].length;
                    if (node->names[i + 1].length < module_length &&
                        node->names[i].text[node->names[i + 1].length] == '.') {
                        module_length = node->names[i + 1].length;
                    }
                    PyValue module = py_make_module(node->names[i].text,
                                                    module_length, node->line);
                    if (py_error) return;
                    py_env_assign(env, node->names[i + 1].text,
                                  node->names[i + 1].length, module);
                }
            }
            return;
        }
        case PY_NODE_GLOBAL: {
            struct PyName** list = node->extra == 1 ? &env->nonlocal_names
                                                    : &env->global_names;
            int* count = node->extra == 1 ? &env->nonlocal_count : &env->global_count;
            struct PyName* names =
                (struct PyName*)py_alloc((int)sizeof(struct PyName) *
                                         (*count + node->name_count));
            for (int i = 0; i < *count; ++i) names[i] = (*list)[i];
            for (int i = 0; i < node->name_count; ++i) {
                names[*count + i] = node->names[i];
            }
            *list = names;
            *count += node->name_count;
            return;
        }
        case PY_NODE_DEL: {
            struct PyNode* target = node->children[0];
            if (target->kind == PY_NODE_TUPLE) {
                for (int i = 0; i < target->child_count; ++i) {
                    struct PyNode* wrapper = py_node_new(PY_NODE_DEL, node->line);
                    py_node_add(wrapper, target->children[i]);
                    py_exec_stmt(wrapper, env);
                    if (py_error) return;
                }
                return;
            }
            if (target->kind == PY_NODE_NAME) {
                for (struct PyEnv* e = env; e != PY_NONE; e = e->parent) {
                    int index = py_env_find_local(e, target->names[0].text,
                                                  target->names[0].length);
                    if (index >= 0) {
                        for (int i = index; i + 1 < e->count; ++i) {
                            e->names[i] = e->names[i + 1];
                            e->values[i] = e->values[i + 1];
                        }
                        e->count--;
                        return;
                    }
                }
                py_name_error("NameError", "name '", target->names[0].text,
                              target->names[0].length, "' is not defined", node->line);
                return;
            }
            if (target->kind == PY_NODE_ATTR) {
                PyValue object = py_eval(target->children[0], env);
                if (py_error) return;
                py_del_attr(object, target->names[0].text,
                            target->names[0].length, node->line);
                return;
            }
            if (target->kind == PY_NODE_INDEX) {
                PyValue object = py_eval(target->children[0], env);
                if (py_error) return;
                PyValue index = py_eval(target->children[1], env);
                if (py_error) return;
                if (object.type == PY_T_DICT) {
                    int found = py_dict_find(object, index);
                    if (found < 0) {
                        py_set_error("KeyError", "key not found", node->line);
                        return;
                    }
                    for (int i = found; i + 1 < object.o->count; ++i) {
                        object.o->items[i] = object.o->items[i + 1];
                        object.o->dict_vals[i] = object.o->dict_vals[i + 1];
                    }
                    object.o->count--;
                    return;
                }
                if (object.type == PY_T_LIST && py_is_number(index)) {
                    py_i64 i = index.i;
                    if (i < 0) i += object.o->count;
                    if (i < 0 || i >= object.o->count) {
                        py_set_error("IndexError", "list assignment index out of range",
                                     node->line);
                        return;
                    }
                    for (py_i64 k = i; k + 1 < object.o->count; ++k) {
                        object.o->items[k] = object.o->items[k + 1];
                    }
                    object.o->count--;
                    return;
                }
                py_set_error("TypeError", "object does not support item deletion",
                             node->line);
                return;
            }
            py_set_error("SyntaxError", "cannot delete this target", node->line);
            return;
        }
        case PY_NODE_TRY: {
            py_exec_stmt(node->children[0], env);
            if (!py_error && py_flow == 0 && node->aux_count > 0 &&
                node->aux[0] != PY_NONE) {
                py_exec_stmt(node->aux[0], env); // else clause
            }
            if (py_error && node->child_count > 1 && node->children[1] != PY_NONE) {
                int matches = 1;
                if (node->name_count > 0 && node->names[0].length > 0) {
                    matches = py_slice_eq(node->names[0].text, node->names[0].length,
                                          py_error_kind) ||
                              py_slice_eq(node->names[0].text, node->names[0].length,
                                          "Exception") ||
                              py_slice_eq(node->names[0].text, node->names[0].length,
                                          "BaseException") ||
                              // Exception hierarchy for the common
                              // built-in families, as in CPython.
                              (py_slice_eq(node->names[0].text,
                                           node->names[0].length, "OSError") &&
                               (py_streq(py_error_kind, "FileNotFoundError") ||
                                py_streq(py_error_kind, "PermissionError") ||
                                py_streq(py_error_kind, "IsADirectoryError") ||
                                py_streq(py_error_kind, "NotADirectoryError") ||
                                py_streq(py_error_kind, "FileExistsError"))) ||
                              (py_slice_eq(node->names[0].text,
                                           node->names[0].length, "LookupError") &&
                               (py_streq(py_error_kind, "KeyError") ||
                                py_streq(py_error_kind, "IndexError"))) ||
                              (py_slice_eq(node->names[0].text,
                                           node->names[0].length,
                                           "ArithmeticError") &&
                               (py_streq(py_error_kind, "ZeroDivisionError") ||
                                py_streq(py_error_kind, "OverflowError")));
                    if (py_streq(py_error_kind, "SystemExit") ||
                        py_streq(py_error_kind, "KeyboardInterrupt")) {
                        matches = py_slice_eq(node->names[0].text,
                                              node->names[0].length, py_error_kind);
                    }
                }
                if (matches) {
                    char kind[32];
                    char msg[192];
                    py_copy(kind, py_error_kind, (int)sizeof(kind));
                    py_copy(msg, py_error_msg, (int)sizeof(msg));
                    py_clear_error();
                    if (node->name_count > 1) {
                        // Bind a string "Kind: message" (no exception objects).
                        char combined[224];
                        int pos = 0;
                        for (int i = 0; kind[i] != '\0' && pos < 200; ++i) {
                            combined[pos++] = kind[i];
                        }
                        if (msg[0] != '\0') {
                            combined[pos++] = ':';
                            combined[pos++] = ' ';
                            for (int i = 0; msg[i] != '\0' && pos < 220; ++i) {
                                combined[pos++] = msg[i];
                            }
                        }
                        combined[pos] = '\0';
                        py_env_assign(env, node->names[1].text,
                                      node->names[1].length, py_str(combined));
                    }
                    py_exec_stmt(node->children[1], env);
                }
            }
            if (node->child_count > 2 && node->children[2] != PY_NONE) {
                int had_error = py_error;
                char kind[32];
                char msg[192];
                int error_line = py_error_line;
                py_copy(kind, py_error_kind, (int)sizeof(kind));
                py_copy(msg, py_error_msg, (int)sizeof(msg));
                int saved_flow = py_flow;
                py_clear_error();
                py_flow = 0;
                py_exec_stmt(node->children[2], env);
                if (!py_error && py_flow == 0) {
                    py_flow = saved_flow;
                    if (had_error) {
                        py_set_error(kind, msg, error_line);
                    }
                }
            }
            return;
        }
        case PY_NODE_WITH: {
            PyValue value = py_eval(node->children[0], env);
            if (py_error) return;
            PyValue entered = value;
            int is_context = 0;
            if (value.type == PY_T_INSTANCE) {
                is_context = py_call_dunder(value, "__enter__", PY_NONE, 0,
                                            node->line, &entered);
                if (py_error) return;
            }
            if (node->name_count > 0) {
                py_env_assign(env, node->names[0].text, node->names[0].length,
                              entered);
            }
            py_exec_stmt(node->children[1], env);
            if (is_context) {
                int had_error = py_error;
                char kind[32];
                char msg[192];
                int error_line = py_error_line;
                py_copy(kind, py_error_kind, (int)sizeof(kind));
                py_copy(msg, py_error_msg, (int)sizeof(msg));
                py_clear_error();
                PyValue none_args[3] = {py_none(), py_none(), py_none()};
                PyValue exit_result;
                py_call_dunder(value, "__exit__", none_args, 3, node->line,
                               &exit_result);
                if (!py_error && had_error && !py_truthy(exit_result)) {
                    py_set_error(kind, msg, error_line);
                }
            }
            if (value.type == PY_T_FILE && !value.o->file_closed &&
                py_platform != PY_NONE && py_platform->file_close != PY_NONE) {
                py_platform->file_close(py_platform->ctx, value.o->file_handle);
                value.o->file_closed = 1;
            }
            return;
        }
        case PY_NODE_ASSERT: {
            PyValue cond = py_eval(node->children[0], env);
            if (py_error) return;
            if (!py_truthy(cond)) {
                if (node->child_count > 1) {
                    PyValue msg = py_eval(node->children[1], env);
                    PyValue text = py_to_str(msg);
                    py_set_error("AssertionError", text.o->text, node->line);
                } else {
                    py_set_error("AssertionError", "", node->line);
                }
            }
            return;
        }
        case PY_NODE_RAISE: {
            if (node->child_count == 0) {
                py_set_error("RuntimeError", "no active exception to re-raise",
                             node->line);
                return;
            }
            struct PyNode* expr = node->children[0];
            if (expr->kind == PY_NODE_CALL && expr->children[0]->kind == PY_NODE_NAME) {
                struct PyName name = expr->children[0]->names[0];
                char kind[32];
                int n = name.length < 31 ? name.length : 31;
                for (int i = 0; i < n; ++i) kind[i] = name.text[i];
                kind[n] = '\0';
                char msg[192];
                msg[0] = '\0';
                if (expr->child_count > 1) {
                    PyValue value = py_eval(expr->children[1], env);
                    if (py_error) return;
                    PyValue text = py_to_str(value);
                    py_copy(msg, text.o->text, (int)sizeof(msg));
                }
                py_set_error(kind, msg, node->line);
                return;
            }
            if (expr->kind == PY_NODE_NAME) {
                char kind[32];
                int n = expr->names[0].length < 31 ? expr->names[0].length : 31;
                for (int i = 0; i < n; ++i) kind[i] = expr->names[0].text[i];
                kind[n] = '\0';
                py_set_error(kind, "", node->line);
                return;
            }
            PyValue value = py_eval(expr, env);
            if (py_error) return;
            PyValue text = py_to_str(value);
            py_set_error("Exception", text.o->text, node->line);
            return;
        }
        default:
            py_set_error("SyntaxError", "unsupported statement", node->line);
            return;
    }
}
