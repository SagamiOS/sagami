// Dispatch for built-in functions (print, len, int, open, ...).
#pragma once

static PyValue py_convert_int(PyValue value, int base, int line) {
    if (value.type == PY_T_INSTANCE) {
        PyValue result;
        if (py_call_dunder(value, "__int__", PY_NONE, 0, line, &result) ||
            py_call_dunder(value, "__index__", PY_NONE, 0, line, &result)) {
            if (py_error) return py_none();
            if (py_is_number(result)) return py_int(result.i);
        }
    }
    if (value.type == PY_T_INT || value.type == PY_T_BOOL) return py_int(value.i);
    if (value.type == PY_T_FLOAT) return py_int((py_i64)value.f);
    if (value.type == PY_T_STR) {
        py_i64 result;
        if (!py_parse_int_string(value.o->text, value.o->length, base, &result)) {
            char buffer[160];
            int pos = 0;
            const char* prefix = "invalid literal for int(): '";
            for (int i = 0; prefix[i] != '\0'; ++i) buffer[pos++] = prefix[i];
            for (int i = 0; i < value.o->length && pos < 150; ++i) {
                buffer[pos++] = value.o->text[i];
            }
            buffer[pos++] = '\'';
            buffer[pos] = '\0';
            py_set_error("ValueError", buffer, line);
            return py_none();
        }
        return py_int(result);
    }
    py_set_error("TypeError", "int() argument must be a number or string", line);
    return py_none();
}

static PyValue py_call_builtin(int id, PyValue* bound_self, const char* name,
                               PyValue* args, int argc, struct PyName* kw_names,
                               PyValue* kw_values, int kw_count, int line) {
    if (id == PY_B_METHOD) {
        if (bound_self == PY_NONE) {
            py_set_error("TypeError", "unbound method", line);
            return py_none();
        }
        return py_call_method(*bound_self, name, args, argc, kw_names, kw_values,
                              kw_count, line);
    }
    if (id == PY_B_MODULE_FUNC) {
        if (bound_self == PY_NONE) {
            py_set_error("TypeError", "unbound module function", line);
            return py_none();
        }
        // Widget subclass instances passed to tkinter constructors
        // (as a parent, a variable, ...) resolve to their widget.
        if (bound_self->type == PY_T_MODULE &&
            bound_self->o->text != PY_NONE &&
            py_slice_eq(bound_self->o->text, 7, "tkinter")) {
            for (int i = 0; i < argc; ++i) {
                args[i] = py_resolve_widget(args[i]);
            }
            for (int i = 0; i < kw_count; ++i) {
                kw_values[i] = py_resolve_widget(kw_values[i]);
            }
        }
        return py_call_module_function(*bound_self, name, args, argc, kw_names,
                                       kw_values, kw_count, line);
    }
    if (id >= PY_B_SUPER) {
        return py_call_class_builtin(id, bound_self, name, args, argc,
                                     kw_names, kw_values, kw_count, line);
    }
    if (id == PY_B_EXCEPTION) {
        // Exception("message") evaluates to the message string; `raise`
        // recognises the exception name from the syntax tree.
        if (argc > 0) return py_to_str(args[0]);
        return py_str("");
    }

    switch (id) {
        case PY_B_PRINT: {
            PyValue sep = py_str(" ");
            PyValue end = py_str("\n");
            py_kw_find(kw_names, kw_values, kw_count, "sep", &sep);
            py_kw_find(kw_names, kw_values, kw_count, "end", &end);
            if (sep.type == PY_T_NONE) sep = py_str(" ");
            if (end.type == PY_T_NONE) end = py_str("\n");
            for (int i = 0; i < argc; ++i) {
                if (i > 0 && sep.type == PY_T_STR) {
                    py_write(sep.o->text, sep.o->length);
                }
                PyValue text = py_to_str(args[i]);
                py_write(text.o->text, text.o->length);
            }
            if (end.type == PY_T_STR) py_write(end.o->text, end.o->length);
            return py_none();
        }
        case PY_B_INPUT: {
            if (argc > 0) {
                PyValue prompt = py_to_str(args[0]);
                py_write(prompt.o->text, prompt.o->length);
            }
            if (py_platform == PY_NONE || py_platform->read_line == PY_NONE) {
                py_set_error("EOFError", "input is not available", line);
                return py_none();
            }
            char* buffer = (char*)py_alloc(1024);
            int length = py_platform->read_line(py_platform->ctx, buffer, 1024);
            if (length < 0) {
                py_set_error("EOFError", "EOF when reading a line", line);
                return py_none();
            }
            return py_strn(buffer, length);
        }
        case PY_B_LEN: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue v = args[0];
            if (v.type == PY_T_STR) return py_int(v.o->length);
            if (v.type == PY_T_LIST || v.type == PY_T_TUPLE ||
                v.type == PY_T_SET || v.type == PY_T_DICT) {
                return py_int(v.o->count);
            }
            if (v.type == PY_T_INSTANCE) {
                py_i64 length = 0;
                if (py_instance_len(v, line, &length)) {
                    return py_error ? py_none() : py_int(length);
                }
            }
            if (v.type == PY_T_RANGE) {
                py_i64 start = v.o->range_start;
                py_i64 stop = v.o->range_stop;
                py_i64 step = v.o->range_step;
                if (step > 0) {
                    return py_int(stop > start ? (stop - start + step - 1) / step : 0);
                }
                return py_int(start > stop ? (start - stop - step - 1) / (-step) : 0);
            }
            py_set_error("TypeError", "object has no len()", line);
            return py_none();
        }
        case PY_B_RANGE: {
            if (!py_check_argc(name, argc, 1, 3, line)) return py_none();
            for (int i = 0; i < argc; ++i) {
                if (!py_is_number(args[i])) {
                    py_set_error("TypeError", "range() arguments must be integers",
                                 line);
                    return py_none();
                }
            }
            struct PyObj* o = py_new_obj(PY_T_RANGE);
            o->range_start = argc > 1 ? args[0].i : 0;
            o->range_stop = argc > 1 ? args[1].i : args[0].i;
            o->range_step = argc > 2 ? args[2].i : 1;
            if (o->range_step == 0) {
                py_set_error("ValueError", "range() arg 3 must not be zero", line);
                return py_none();
            }
            PyValue v;
            v.type = PY_T_RANGE; v.i = 0; v.f = 0; v.o = o;
            return v;
        }
        case PY_B_ENUMERATE: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            py_i64 start = 0;
            if (argc > 1 && py_is_number(args[1])) start = args[1].i;
            PyValue kw;
            if (py_kw_find(kw_names, kw_values, kw_count, "start", &kw) &&
                py_is_number(kw)) {
                start = kw.i;
            }
            PyValue out = py_new_seq(PY_T_LIST, items.o->count);
            for (int i = 0; i < items.o->count; ++i) {
                PyValue pair = py_new_seq(PY_T_TUPLE, 2);
                py_seq_push(pair, py_int(start + i));
                py_seq_push(pair, items.o->items[i]);
                py_seq_push(out, pair);
            }
            return out;
        }
        case PY_B_ZIP: {
            if (argc == 0) return py_new_seq(PY_T_LIST, 0);
            PyValue* lists = (PyValue*)py_alloc(sizeof(PyValue) * 16);
            int count = argc < 16 ? argc : 16;
            int shortest = -1;
            for (int i = 0; i < count; ++i) {
                lists[i] = py_iterate(args[i], line);
                if (py_error) return py_none();
                if (shortest < 0 || lists[i].o->count < shortest) {
                    shortest = lists[i].o->count;
                }
            }
            PyValue out = py_new_seq(PY_T_LIST, shortest);
            for (int i = 0; i < shortest; ++i) {
                PyValue tuple = py_new_seq(PY_T_TUPLE, count);
                for (int k = 0; k < count; ++k) {
                    py_seq_push(tuple, lists[k].o->items[i]);
                }
                py_seq_push(out, tuple);
            }
            return out;
        }
        case PY_B_MAP:
        case PY_B_FILTER: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            PyValue items = py_iterate(args[1], line);
            if (py_error) return py_none();
            PyValue out = py_new_seq(PY_T_LIST, items.o->count);
            int count = items.o->count;
            for (int i = 0; i < count; ++i) {
                if (id == PY_B_MAP) {
                    PyValue mapped = py_call_value(args[0], &items.o->items[i], 1,
                                                   PY_NONE, PY_NONE, 0, line);
                    if (py_error) return py_none();
                    py_seq_push(out, mapped);
                } else {
                    int keep;
                    if (args[0].type == PY_T_NONE) {
                        keep = py_truthy(items.o->items[i]);
                    } else {
                        PyValue verdict = py_call_value(args[0], &items.o->items[i],
                                                        1, PY_NONE, PY_NONE, 0, line);
                        if (py_error) return py_none();
                        keep = py_truthy(verdict);
                    }
                    if (keep) py_seq_push(out, items.o->items[i]);
                }
            }
            return out;
        }
        case PY_B_SORTED: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            PyValue out = py_new_seq(PY_T_LIST, items.o->count);
            for (int i = 0; i < items.o->count; ++i) {
                py_seq_push(out, items.o->items[i]);
            }
            PyValue key = py_none();
            PyValue reverse = py_none();
            py_kw_find(kw_names, kw_values, kw_count, "key", &key);
            py_kw_find(kw_names, kw_values, kw_count, "reverse", &reverse);
            py_sort_list(out, key, py_truthy(reverse), line);
            if (py_error) return py_none();
            return out;
        }
        case PY_B_REVERSED: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_STR) {
                char* out = (char*)py_alloc(args[0].o->length + 1);
                for (int i = 0; i < args[0].o->length; ++i) {
                    out[i] = args[0].o->text[args[0].o->length - 1 - i];
                }
                out[args[0].o->length] = '\0';
                return py_strn(out, args[0].o->length);
            }
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            PyValue out = py_new_seq(PY_T_LIST, items.o->count);
            for (int i = items.o->count - 1; i >= 0; --i) {
                py_seq_push(out, items.o->items[i]);
            }
            return out;
        }
        case PY_B_SUM: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            PyValue result = argc > 1 ? args[1] : py_int(0);
            for (int i = 0; i < items.o->count; ++i) {
                result = py_binary("+", result, items.o->items[i], line);
                if (py_error) return py_none();
            }
            return result;
        }
        case PY_B_MIN:
        case PY_B_MAX: {
            if (argc == 0) {
                py_set_error("TypeError", "expected at least 1 argument", line);
                return py_none();
            }
            PyValue items;
            if (argc == 1) {
                items = py_iterate(args[0], line);
                if (py_error) return py_none();
            } else {
                items = py_new_seq(PY_T_LIST, argc);
                for (int i = 0; i < argc; ++i) py_seq_push(items, args[i]);
            }
            if (items.o->count == 0) {
                py_set_error("ValueError", "min()/max() arg is an empty sequence",
                             line);
                return py_none();
            }
            PyValue key = py_none();
            py_kw_find(kw_names, kw_values, kw_count, "key", &key);
            PyValue best = items.o->items[0];
            PyValue best_key = key.type == PY_T_NONE
                                   ? best
                                   : py_call_value(key, &best, 1, PY_NONE, PY_NONE,
                                                   0, line);
            if (py_error) return py_none();
            for (int i = 1; i < items.o->count; ++i) {
                PyValue item = items.o->items[i];
                PyValue item_key = key.type == PY_T_NONE
                                       ? item
                                       : py_call_value(key, &item, 1, PY_NONE,
                                                       PY_NONE, 0, line);
                if (py_error) return py_none();
                int cmp = py_values_compare(item_key, best_key);
                if (cmp == 2) {
                    py_type_error_op("<", item_key, best_key, line);
                    return py_none();
                }
                if ((id == PY_B_MIN && cmp < 0) || (id == PY_B_MAX && cmp > 0)) {
                    best = item;
                    best_key = item_key;
                }
            }
            return best;
        }
        case PY_B_ABS: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_FLOAT) return py_float(py_fabs(args[0].f));
            if (py_is_number(args[0])) {
                return py_int(args[0].i < 0 ? -args[0].i : args[0].i);
            }
            py_set_error("TypeError", "bad operand type for abs()", line);
            return py_none();
        }
        case PY_B_ROUND: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            if (!py_is_number(args[0])) {
                py_set_error("TypeError", "round() argument must be a number", line);
                return py_none();
            }
            double x = py_as_double(args[0]);
            if (argc == 1) {
                // Banker's rounding like Python.
                double floor_value = py_math_floor(x);
                double frac = x - floor_value;
                py_i64 result;
                if (frac > 0.5) result = (py_i64)floor_value + 1;
                else if (frac < 0.5) result = (py_i64)floor_value;
                else result = ((py_i64)floor_value % 2 == 0)
                                  ? (py_i64)floor_value
                                  : (py_i64)floor_value + 1;
                return py_int(result);
            }
            int digits = py_is_number(args[1]) ? (int)args[1].i : 0;
            double scale = py_math_pow(10.0, (double)digits);
            double scaled = x * scale;
            double floor_value = py_math_floor(scaled);
            double frac = scaled - floor_value;
            double rounded = frac > 0.5 ? floor_value + 1
                             : frac < 0.5 ? floor_value
                                          : ((py_i64)floor_value % 2 == 0
                                                 ? floor_value
                                                 : floor_value + 1);
            return py_float(rounded / scale);
        }
        case PY_B_POW: {
            if (!py_check_argc(name, argc, 2, 3, line)) return py_none();
            if (argc == 3) {
                if (!py_is_number(args[0]) || !py_is_number(args[1]) ||
                    !py_is_number(args[2]) || args[2].i == 0) {
                    py_set_error("ValueError", "pow() 3rd argument cannot be 0", line);
                    return py_none();
                }
                py_i64 result = 1 % args[2].i;
                py_i64 base = ((args[0].i % args[2].i) + args[2].i) % args[2].i;
                py_i64 exponent = args[1].i;
                while (exponent > 0) {
                    if (exponent & 1) result = (result * base) % args[2].i;
                    base = (base * base) % args[2].i;
                    exponent >>= 1;
                }
                return py_int(result);
            }
            return py_binary("**", args[0], args[1], line);
        }
        case PY_B_DIVMOD: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            PyValue out = py_new_seq(PY_T_TUPLE, 2);
            py_seq_push(out, py_binary("//", args[0], args[1], line));
            if (py_error) return py_none();
            py_seq_push(out, py_binary("%", args[0], args[1], line));
            if (py_error) return py_none();
            return out;
        }
        case PY_B_INT: {
            if (argc == 0) return py_int(0);
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            int base = argc > 1 && py_is_number(args[1]) ? (int)args[1].i : 0;
            if (argc == 1 && args[0].type == PY_T_STR) base = 10;
            return py_convert_int(args[0], base, line);
        }
        case PY_B_FLOAT: {
            if (argc == 0) return py_float(0);
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_INSTANCE) {
                PyValue result;
                if (py_call_dunder(args[0], "__float__", PY_NONE, 0, line,
                                   &result) ||
                    py_call_dunder(args[0], "__int__", PY_NONE, 0, line,
                                   &result)) {
                    if (py_error) return py_none();
                    if (py_is_number(result)) {
                        return py_float(py_as_double(result));
                    }
                }
            }
            if (py_is_number(args[0])) return py_float(py_as_double(args[0]));
            if (args[0].type == PY_T_STR) {
                double result;
                if (!py_parse_float_string(args[0].o->text, args[0].o->length,
                                           &result)) {
                    py_set_error("ValueError", "could not convert string to float",
                                 line);
                    return py_none();
                }
                return py_float(result);
            }
            py_set_error("TypeError", "float() argument must be a number or string",
                         line);
            return py_none();
        }
        case PY_B_STR: {
            if (argc == 0) return py_str("");
            return py_to_str(args[0]);
        }
        case PY_B_BOOL: {
            if (argc == 0) return py_bool(0);
            return py_bool(py_truthy(args[0]));
        }
        case PY_B_LIST:
        case PY_B_TUPLE:
        case PY_B_SET: {
            int type = id == PY_B_LIST ? PY_T_LIST
                       : id == PY_B_TUPLE ? PY_T_TUPLE : PY_T_SET;
            if (argc == 0) return py_new_seq(type, 0);
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            PyValue out = py_new_seq(type, items.o->count);
            for (int i = 0; i < items.o->count; ++i) {
                if (type == PY_T_SET) {
                    int exists = 0;
                    for (int j = 0; j < out.o->count; ++j) {
                        if (py_values_equal(out.o->items[j], items.o->items[i], 0)) {
                            exists = 1;
                        }
                    }
                    if (!exists) py_seq_push(out, items.o->items[i]);
                } else {
                    py_seq_push(out, items.o->items[i]);
                }
            }
            return out;
        }
        case PY_B_DICT: {
            PyValue out = py_new_dict();
            if (argc > 0) {
                if (args[0].type == PY_T_DICT) {
                    for (int i = 0; i < args[0].o->count; ++i) {
                        py_dict_set(out, args[0].o->items[i],
                                    args[0].o->dict_vals[i]);
                    }
                } else {
                    PyValue items = py_iterate(args[0], line);
                    if (py_error) return py_none();
                    for (int i = 0; i < items.o->count; ++i) {
                        PyValue pair = py_iterate(items.o->items[i], line);
                        if (py_error) return py_none();
                        if (pair.o->count != 2) {
                            py_set_error("ValueError",
                                         "dictionary update sequence element has wrong length",
                                         line);
                            return py_none();
                        }
                        py_dict_set(out, pair.o->items[0], pair.o->items[1]);
                    }
                }
            }
            for (int i = 0; i < kw_count; ++i) {
                py_dict_set(out, py_strn(kw_names[i].text, kw_names[i].length),
                            kw_values[i]);
            }
            return out;
        }
        case PY_B_ITER: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_ITERATOR) return args[0];
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            // Snapshot the items; appending to the source list during
            // iteration is not reflected (subset simplification).
            PyValue snapshot = py_new_seq(PY_T_LIST, items.o->count);
            for (int i = 0; i < items.o->count; ++i) {
                py_seq_push(snapshot, items.o->items[i]);
            }
            struct PyObj* o = py_new_obj(PY_T_ITERATOR);
            o->aux_value = (PyValue*)py_alloc((int)sizeof(PyValue));
            *o->aux_value = snapshot;
            o->length = 0;
            return py_obj_value(PY_T_ITERATOR, o);
        }
        case PY_B_NEXT: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            PyValue iterator = args[0];
            if (iterator.type != PY_T_ITERATOR) {
                PyValue result;
                if (iterator.type == PY_T_INSTANCE &&
                    py_call_dunder(iterator, "__next__", PY_NONE, 0, line,
                                   &result)) {
                    if (py_error && argc > 1 &&
                        py_streq(py_error_kind, "StopIteration")) {
                        py_clear_error();
                        return args[1];
                    }
                    return py_error ? py_none() : result;
                }
                py_set_error("TypeError", "object is not an iterator", line);
                return py_none();
            }
            PyValue items = *iterator.o->aux_value;
            if (iterator.o->length >= items.o->count) {
                if (argc > 1) return args[1];
                py_set_error("StopIteration", "", line);
                return py_none();
            }
            return items.o->items[iterator.o->length++];
        }
        case PY_B_TYPE: {
            if (argc == 3) return py_type_create(args, argc, line);
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_INSTANCE) {
                return py_obj_value(PY_T_CLASS, args[0].o->cls);
            }
            if (args[0].type == PY_T_CLASS) {
                PyValue type_object = py_make_builtin(PY_B_TYPE, "type", 4,
                                                      PY_NONE);
                type_object.o->file_writable = 1;
                return type_object;
            }
            return py_make_type_object(py_type_name(args[0].type));
        }
        case PY_B_ISINSTANCE: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            PyValue types = args[1].type == PY_T_TUPLE ? args[1]
                                                       : py_new_seq(PY_T_TUPLE, 1);
            if (args[1].type != PY_T_TUPLE) py_seq_push(types, args[1]);
            const char* actual = py_type_name(args[0].type);
            for (int i = 0; i < types.o->count; ++i) {
                PyValue t = types.o->items[i];
                int class_result = 0;
                if (py_isinstance_class(args[0], t, &class_result)) {
                    if (class_result) return py_bool(1);
                    continue;
                }
                if (args[0].type == PY_T_WIDGET &&
                    t.type == PY_T_BUILTIN &&
                    t.o->builtin_id == PY_B_MODULE_FUNC &&
                    t.o->text != PY_NONE) {
                    // Plain widgets report their constructor name.
                    const char* widget_name = PY_NONE;
                    switch (args[0].o->gui_kind) {
                        case PY_TK_ROOT: widget_name = "Tk"; break;
                        case PY_TK_FRAME: widget_name = "Frame"; break;
                        case PY_TK_LABEL: widget_name = "Label"; break;
                        case PY_TK_BUTTON: widget_name = "Button"; break;
                        case PY_TK_ENTRY: widget_name = "Entry"; break;
                        case PY_TK_TEXT: widget_name = "Text"; break;
                        case PY_TK_CHECK: widget_name = "Checkbutton"; break;
                        case PY_TK_RADIO: widget_name = "Radiobutton"; break;
                        case PY_TK_SCALE: widget_name = "Scale"; break;
                        case PY_TK_LISTBOX: widget_name = "Listbox"; break;
                        case PY_TK_CANVAS: widget_name = "Canvas"; break;
                        default: break;
                    }
                    if (widget_name != PY_NONE &&
                        py_streq(t.o->text, widget_name)) {
                        return py_bool(1);
                    }
                    continue;
                }
                if (t.type == PY_T_BUILTIN && t.o->text != PY_NONE) {
                    if (py_streq(t.o->text, actual)) return py_bool(1);
                    if (py_streq(t.o->text, "int") &&
                        args[0].type == PY_T_BOOL) {
                        return py_bool(1);
                    }
                    if (py_streq(t.o->text, "Exception")) return py_bool(0);
                }
            }
            return py_bool(0);
        }
        case PY_B_REPR: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            return py_to_repr(args[0]);
        }
        case PY_B_CHR: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (!py_is_number(args[0]) || args[0].i < 0 || args[0].i > 127) {
                py_set_error("ValueError",
                             "chr() arg not in range (ASCII subset)", line);
                return py_none();
            }
            char c = (char)args[0].i;
            return py_strn(&c, 1);
        }
        case PY_B_ORD: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type != PY_T_STR || args[0].o->length != 1) {
                py_set_error("TypeError", "ord() expected a character", line);
                return py_none();
            }
            return py_int((unsigned char)args[0].o->text[0]);
        }
        case PY_B_HEX:
        case PY_B_OCT:
        case PY_B_BIN: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (!py_is_number(args[0])) {
                py_set_error("TypeError", "argument must be an integer", line);
                return py_none();
            }
            int base = id == PY_B_HEX ? 16 : id == PY_B_OCT ? 8 : 2;
            const char* prefix = id == PY_B_HEX ? "0x" : id == PY_B_OCT ? "0o" : "0b";
            py_i64 value = args[0].i;
            char buffer[80];
            int pos = 0;
            if (value < 0) {
                buffer[pos++] = '-';
                value = -value;
            }
            buffer[pos++] = prefix[0];
            buffer[pos++] = prefix[1];
            char digits[68];
            int count = 0;
            py_u64 magnitude = (py_u64)value;
            if (magnitude == 0) digits[count++] = '0';
            while (magnitude > 0) {
                int d = (int)(magnitude % (py_u64)base);
                digits[count++] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
                magnitude /= (py_u64)base;
            }
            while (count > 0) buffer[pos++] = digits[--count];
            buffer[pos] = '\0';
            return py_strn(buffer, pos);
        }
        case PY_B_ID: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].o != PY_NONE) {
                return py_int((py_i64)(py_u64)(unsigned long long)args[0].o);
            }
            return py_int(args[0].i + 0x1000);
        }
        case PY_B_HASH: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue v = args[0];
            if (v.type == PY_T_STR) {
                py_u64 hash = 1469598103934665603ULL;
                for (int i = 0; i < v.o->length; ++i) {
                    hash ^= (unsigned char)v.o->text[i];
                    hash *= 1099511628211ULL;
                }
                return py_int((py_i64)(hash & 0x3fffffffffffffffULL));
            }
            if (py_is_number(v)) return py_int(v.type == PY_T_FLOAT ? (py_i64)v.f : v.i);
            if (v.type == PY_T_NONE) return py_int(0);
            if (v.type == PY_T_INSTANCE || v.type == PY_T_CLASS ||
                v.type == PY_T_WIDGET || v.type == PY_T_FUNC ||
                v.type == PY_T_TUPLE) {
                PyValue result;
                if (v.type == PY_T_INSTANCE &&
                    py_call_dunder(v, "__hash__", PY_NONE, 0, line, &result)) {
                    if (py_error) return py_none();
                    if (py_is_number(result)) return py_int(result.i);
                }
                return py_int((py_i64)((py_u64)(unsigned long long)v.o >> 4) &
                              0x3fffffffffffffffLL);
            }
            py_set_error("TypeError", "unhashable type", line);
            return py_none();
        }
        case PY_B_CALLABLE: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_INSTANCE) {
                PyValue found;
                return py_bool(py_mro_find(args[0].o->cls, 0, "__call__", 8,
                                           &found));
            }
            return py_bool(args[0].type == PY_T_FUNC ||
                           args[0].type == PY_T_BUILTIN ||
                           args[0].type == PY_T_CLASS);
        }
        case PY_B_HASATTR:
        case PY_B_GETATTR: {
            if (!py_check_argc(name, argc, 2, 3, line)) return py_none();
            if (args[1].type != PY_T_STR) {
                py_set_error("TypeError", "attribute name must be a string", line);
                return py_none();
            }
            PyValue out;
            int saved_error = py_error;
            if (py_get_attr(args[0], args[1].o->text, args[1].o->length, line,
                            &out)) {
                return id == PY_B_HASATTR ? py_bool(1) : out;
            }
            py_clear_error();
            py_error = saved_error;
            if (id == PY_B_HASATTR) return py_bool(0);
            if (argc > 2) return args[2];
            py_name_error("AttributeError", "object has no attribute '",
                          args[1].o->text, args[1].o->length, "'", line);
            return py_none();
        }
        case PY_B_OPEN: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            if (args[0].type != PY_T_STR) {
                py_set_error("TypeError", "open() path must be a string", line);
                return py_none();
            }
            const char* mode = "r";
            if (argc > 1 && args[1].type == PY_T_STR) mode = args[1].o->text;
            PyValue kw;
            if (py_kw_find(kw_names, kw_values, kw_count, "mode", &kw) &&
                kw.type == PY_T_STR) {
                mode = kw.o->text;
            }
            int platform_mode = 0;
            int writable = 0;
            for (int i = 0; mode[i] != '\0'; ++i) {
                if (mode[i] == 'w') { platform_mode = 1; writable = 1; }
                if (mode[i] == 'a') { platform_mode = 2; writable = 1; }
                if (mode[i] == '+') writable = 1;
            }
            if (py_platform == PY_NONE || py_platform->file_open == PY_NONE) {
                py_set_error("OSError", "file access is not available", line);
                return py_none();
            }
            int handle = py_platform->file_open(py_platform->ctx, args[0].o->text,
                                                platform_mode);
            if (handle < 0) {
                char buffer[160];
                int pos = 0;
                const char* prefix = "[Errno 2] No such file or directory: '";
                for (int i = 0; prefix[i] != '\0'; ++i) buffer[pos++] = prefix[i];
                for (int i = 0; i < args[0].o->length && pos < 155; ++i) {
                    buffer[pos++] = args[0].o->text[i];
                }
                buffer[pos++] = '\'';
                buffer[pos] = '\0';
                py_set_error(writable ? "OSError" : "FileNotFoundError", buffer, line);
                return py_none();
            }
            struct PyObj* o = py_new_obj(PY_T_FILE);
            o->text = py_strndup(args[0].o->text, args[0].o->length);
            o->length = args[0].o->length;
            o->file_handle = handle;
            o->file_writable = writable;
            PyValue v;
            v.type = PY_T_FILE; v.i = 0; v.f = 0; v.o = o;
            return v;
        }
        case PY_B_EXIT: {
            if (argc > 0 && args[0].type != PY_T_NONE && !py_is_number(args[0])) {
                PyValue text = py_to_str(args[0]);
                py_set_error("SystemExit", text.o->text, line);
            } else {
                py_set_error("SystemExit", "", line);
            }
            return py_none();
        }
        case PY_B_HELP: {
            py_puts("SagamiOS Python subset. Built-ins: print input len range "
                    "enumerate zip map filter sorted reversed sum min max abs "
                    "round pow divmod int float str bool list tuple set dict "
                    "type isinstance repr chr ord hex oct bin id hash callable "
                    "hasattr getattr open exit help dir globals locals eval "
                    "exec format any all super object staticmethod classmethod "
                    "property setattr delattr vars issubclass\n"
                    "Modules: math sys os time random string tkinter\n"
                    "See userland/python/README.md for the supported range.\n");
            return py_none();
        }
        case PY_B_DIR: {
            PyValue out = py_new_seq(PY_T_LIST, 16);
            if (argc == 0) {
                struct PyEnv* env = py_current_env != PY_NONE ? py_current_env
                                                              : py_global_env;
                for (struct PyEnv* e = env; e != PY_NONE; e = e->parent) {
                    for (int i = 0; i < e->count; ++i) {
                        py_seq_push(out, py_strn(e->names[i].text, e->names[i].length));
                    }
                }
            } else if (py_class_dir(args[0], &out)) {
                // instance / class / super attribute names
            } else if (args[0].type == PY_T_MODULE) {
                // Constants and functions are discoverable through help text;
                // return the well-known names per module.
                static const char* const math_names[] = {
                    "pi", "e", "tau", "sqrt", "floor", "ceil", "sin", "cos",
                    "tan", "exp", "log", "pow", "gcd", "factorial"
                };
                if (py_streq(args[0].o->text, "math")) {
                    for (int i = 0; i < 14; ++i) py_seq_push(out, py_str(math_names[i]));
                }
            }
            py_sort_list(out, py_none(), 0, line);
            return out;
        }
        case PY_B_GLOBALS:
        case PY_B_LOCALS: {
            PyValue out = py_new_dict();
            struct PyEnv* env = id == PY_B_GLOBALS || py_current_env == PY_NONE
                                    ? py_global_env
                                    : py_current_env;
            for (int i = 0; i < env->count; ++i) {
                py_dict_set(out, py_strn(env->names[i].text, env->names[i].length),
                            env->values[i]);
            }
            return out;
        }
        case PY_B_EVAL:
        case PY_B_EXEC: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type != PY_T_STR) {
                py_set_error("TypeError", "argument must be a string", line);
                return py_none();
            }
            struct PyEnv* env = py_current_env != PY_NONE ? py_current_env
                                                          : py_global_env;
            if (id == PY_B_EVAL) {
                struct PyLexer lx;
                if (!py_lex(args[0].o->text, &lx)) return py_none();
                struct PyParser parser;
                parser.tokens = lx.tokens;
                parser.count = lx.count;
                parser.pos = 0;
                struct PyNode* expr = py_parse_expression(&parser);
                if (expr == PY_NONE) return py_none();
                return py_eval(expr, env);
            }
            struct PyNode* module = py_parse_module(args[0].o->text);
            if (module == PY_NONE) return py_none();
            py_exec_stmt(module, env);
            return py_none();
        }
        case PY_B_FORMAT: {
            if (!py_check_argc(name, argc, 1, 2, line)) return py_none();
            if (argc == 1) return py_to_str(args[0]);
            struct PyNode* node = py_node_new(PY_NODE_FORMAT, line);
            struct PyNode* lit = py_node_new(PY_NODE_LIT, line);
            lit->literal = args[0];
            py_node_add(node, lit);
            PyValue spec = py_to_str(args[1]);
            py_node_add_name(node, spec.o->text, spec.o->length);
            return py_eval(node, py_current_env);
        }
        case PY_B_ANY:
        case PY_B_ALL: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            PyValue items = py_iterate(args[0], line);
            if (py_error) return py_none();
            for (int i = 0; i < items.o->count; ++i) {
                int truthy = py_truthy(items.o->items[i]);
                if (id == PY_B_ANY && truthy) return py_bool(1);
                if (id == PY_B_ALL && !truthy) return py_bool(0);
            }
            return py_bool(id == PY_B_ALL);
        }
        case PY_B_IMPORT: {
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type != PY_T_STR) {
                py_set_error("TypeError", "module name must be a string", line);
                return py_none();
            }
            return py_make_module(args[0].o->text, args[0].o->length, line);
        }
        default:
            py_set_error("TypeError", "unknown built-in function", line);
            return py_none();
    }
}
