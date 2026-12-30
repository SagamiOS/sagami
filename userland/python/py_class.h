// Classes: class statements, instances, method binding, super(),
// descriptors (staticmethod/classmethod/property) and delegation
// from widget subclass instances to their real tkinter widget.
//
// A class namespace and an instance __dict__ live in the dict storage
// of their PyObj (string keys in items, values in dict_vals). The
// method resolution order is a C3 linearization of the bases; builtin
// bases (object, int, Exception, tk.Tk, ...) appear in the MRO as
// the builtin values themselves. When a class derives from a tkinter
// constructor such as tk.Tk, super().__init__(*args, **kwargs) calls
// that constructor and stores the resulting widget on the instance;
// attribute access that the class does not define then delegates to
// the widget, so title()/pack()/mainloop()/destroy() and friends
// work on the subclass instance directly.
#pragma once

static struct PyObj* py_object_cls_cache;
static int py_iterate_depth;
static int py_getattribute_guard;

static void py_class_reset(void) {
    py_object_cls_cache = PY_NONE;
    py_iterate_depth = 0;
    py_getattribute_guard = 0;
}

static PyValue py_obj_value(int type, struct PyObj* obj) {
    PyValue v;
    v.type = type;
    v.i = 0;
    v.f = 0;
    v.o = obj;
    return v;
}

static void py_namespace_init(struct PyObj* obj) {
    obj->items = (PyValue*)py_alloc((int)sizeof(PyValue) * 16);
    obj->dict_vals = (PyValue*)py_alloc((int)sizeof(PyValue) * 16);
    obj->capacity = 16;
    obj->count = 0;
}

static int py_namespace_find(struct PyObj* obj, const char* name, int length,
                             PyValue* out) {
    if (obj == PY_NONE) return 0;
    for (int i = 0; i < obj->count; ++i) {
        PyValue key = obj->items[i];
        if (key.type == PY_T_STR && key.o->length == length) {
            int equal = 1;
            for (int k = 0; k < length; ++k) {
                if (key.o->text[k] != name[k]) equal = 0;
            }
            if (equal) {
                if (out != PY_NONE) *out = obj->dict_vals[i];
                return 1;
            }
        }
    }
    return 0;
}

static void py_namespace_set(struct PyObj* obj, const char* name, int length,
                             PyValue value) {
    for (int i = 0; i < obj->count; ++i) {
        PyValue key = obj->items[i];
        if (key.type == PY_T_STR && key.o->length == length) {
            int equal = 1;
            for (int k = 0; k < length; ++k) {
                if (key.o->text[k] != name[k]) equal = 0;
            }
            if (equal) {
                obj->dict_vals[i] = value;
                return;
            }
        }
    }
    py_seq_reserve(obj, obj->count + 1);
    obj->items[obj->count] = py_strn(name, length);
    obj->dict_vals[obj->count] = value;
    obj->count++;
}

static int py_namespace_delete(struct PyObj* obj, const char* name, int length) {
    for (int i = 0; i < obj->count; ++i) {
        PyValue key = obj->items[i];
        if (key.type == PY_T_STR && key.o->length == length) {
            int equal = 1;
            for (int k = 0; k < length; ++k) {
                if (key.o->text[k] != name[k]) equal = 0;
            }
            if (equal) {
                for (int j = i; j + 1 < obj->count; ++j) {
                    obj->items[j] = obj->items[j + 1];
                    obj->dict_vals[j] = obj->dict_vals[j + 1];
                }
                obj->count--;
                return 1;
            }
        }
    }
    return 0;
}

static PyValue py_namespace_dict_copy(struct PyObj* obj) {
    PyValue out = py_new_dict();
    for (int i = 0; i < obj->count; ++i) {
        py_dict_set(out, obj->items[i], obj->dict_vals[i]);
    }
    return out;
}

// Identity of MRO entries: classes by object, builtin bases (object,
// int, tk.Tk, ...) by kind and name, since each lookup of a builtin
// creates a fresh value.
static int py_mro_entry_equal(PyValue a, PyValue b) {
    if (a.type != b.type) return 0;
    if (a.o == b.o) return 1;
    if (a.type != PY_T_BUILTIN || a.o == PY_NONE || b.o == PY_NONE) return 0;
    if (a.o->builtin_id != b.o->builtin_id) return 0;
    if (a.o->text == PY_NONE || b.o->text == PY_NONE) return 0;
    if (!py_streq(a.o->text, b.o->text)) return 0;
    if (a.o->builtin_id == PY_B_MODULE_FUNC) {
        PyValue* ma = a.o->bound_self;
        PyValue* mb = b.o->bound_self;
        if (ma == PY_NONE || mb == PY_NONE) return ma == mb;
        if (ma->type != PY_T_MODULE || mb->type != PY_T_MODULE) return 0;
        return py_streq(ma->o->text, mb->o->text);
    }
    return 1;
}

static int py_is_object_builtin(PyValue v) {
    return v.type == PY_T_BUILTIN && v.o != PY_NONE &&
           v.o->builtin_id == PY_B_OBJECT;
}

static PyValue py_object_builtin_value(void) {
    PyValue out;
    py_lookup_builtin("object", 6, &out);
    return out;
}

static int py_class_mro_contains(struct PyObj* cls, struct PyObj* target) {
    if (cls == PY_NONE || target == PY_NONE) return 0;
    if (cls == target) return 1;
    for (int i = 0; i < cls->cls_mro_count; ++i) {
        PyValue entry = cls->cls_mro[i];
        if (entry.type == PY_T_CLASS && entry.o == target) return 1;
    }
    return 0;
}

static int py_mro_index_of(struct PyObj* cls, struct PyObj* target) {
    if (cls == PY_NONE) return -1;
    for (int i = 0; i < cls->cls_mro_count; ++i) {
        PyValue entry = cls->cls_mro[i];
        if (entry.type == PY_T_CLASS && entry.o == target) return i;
    }
    return cls == target ? 0 : -1;
}

// Find a name in the class namespaces of an MRO, from `start`.
static int py_mro_find(struct PyObj* cls, int start, const char* name,
                       int length, PyValue* out) {
    if (cls == PY_NONE) return 0;
    for (int i = start; i < cls->cls_mro_count; ++i) {
        PyValue entry = cls->cls_mro[i];
        if (entry.type == PY_T_CLASS &&
            py_namespace_find(entry.o, name, length, out)) {
            return 1;
        }
    }
    return 0;
}

static PyValue py_bind_function(PyValue func, PyValue self) {
    struct PyObj* copy = py_new_obj(PY_T_FUNC);
    *copy = *func.o;
    copy->bound_self = (PyValue*)py_alloc((int)sizeof(PyValue));
    *copy->bound_self = self;
    return py_obj_value(PY_T_FUNC, copy);
}

static int py_is_descriptor(PyValue v, int id) {
    return v.type == PY_T_BUILTIN && v.o != PY_NONE &&
           v.o->builtin_id == id;
}

// Turn a class attribute into the value seen through an instance (or
// through the class when has_self is 0): functions bind, staticmethod
// unwraps, classmethod binds to the class, property calls its getter.
static PyValue py_descriptor_unwrap(PyValue value, PyValue self, int has_self,
                                    PyValue cls_value, int line) {
    if (value.type == PY_T_FUNC) {
        return has_self ? py_bind_function(value, self) : value;
    }
    if (py_is_descriptor(value, PY_B_STATICMETHOD)) {
        return value.o->bound_self != PY_NONE ? *value.o->bound_self
                                              : py_none();
    }
    if (py_is_descriptor(value, PY_B_CLASSMETHOD)) {
        PyValue inner = value.o->bound_self != PY_NONE
                            ? *value.o->bound_self : py_none();
        if (inner.type == PY_T_FUNC) {
            return py_bind_function(inner, cls_value);
        }
        return inner;
    }
    if (value.type == PY_T_INSTANCE && value.o->cls != PY_NONE) {
        // Python-defined descriptor (e.g. pyqtSignal): call its
        // __get__(instance, owner) as CPython does.
        PyValue getter;
        if (py_mro_find(value.o->cls, 0, "__get__", 7, &getter) &&
            getter.type == PY_T_FUNC) {
            PyValue bound = py_bind_function(getter, value);
            PyValue args[2];
            args[0] = has_self ? self : py_none();
            args[1] = cls_value;
            return py_call_value(bound, args, 2, PY_NONE, PY_NONE, 0,
                                 line);
        }
    }
    if (py_is_descriptor(value, PY_B_PROPERTY)) {
        if (!has_self) return value;
        PyValue getter = value.o->bound_self != PY_NONE
                             ? *value.o->bound_self : py_none();
        if (getter.type == PY_T_NONE) {
            py_set_error("AttributeError", "unreadable attribute", line);
            return py_none();
        }
        return py_call_value(getter, &self, 1, PY_NONE, PY_NONE, 0, line);
    }
    return value;
}

static void py_attr_error(PyValue value, const char* name, int length,
                          int line) {
    char buffer[160];
    int pos = 0;
    buffer[pos++] = '\'';
    const char* type_name = py_value_type_name(value);
    for (int i = 0; type_name[i] != '\0' && pos < 70; ++i) {
        buffer[pos++] = type_name[i];
    }
    const char* middle = "' object has no attribute '";
    for (int i = 0; middle[i] != '\0' && pos < 120; ++i) {
        buffer[pos++] = middle[i];
    }
    for (int i = 0; i < length && pos < 155; ++i) buffer[pos++] = name[i];
    buffer[pos++] = '\'';
    buffer[pos] = '\0';
    py_set_error("AttributeError", buffer, line);
}

// First builtin base at or after `start` in the MRO (object counts
// only when nothing else is found). Returns 1 when one exists.
static int py_mro_builtin_base(struct PyObj* cls, int start, PyValue* out) {
    PyValue object_base = py_none();
    int have_object = 0;
    if (cls == PY_NONE) return 0;
    for (int i = start; i < cls->cls_mro_count; ++i) {
        PyValue entry = cls->cls_mro[i];
        if (entry.type != PY_T_BUILTIN) continue;
        if (py_is_object_builtin(entry)) {
            object_base = entry;
            have_object = 1;
            continue;
        }
        *out = entry;
        return 1;
    }
    if (have_object) {
        *out = object_base;
        return 1;
    }
    return 0;
}

static int py_is_widget_method_name(const char* name, int length) {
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
        if (py_slice_eq(name, length, methods[i])) return 1;
    }
    return 0;
}

static PyValue py_make_widget_unbound(PyValue base, const char* name,
                                      int length) {
    PyValue out = py_make_builtin(PY_B_WIDGET_UNBOUND, name, length, PY_NONE);
    out.o->aux_value = (PyValue*)py_alloc((int)sizeof(PyValue));
    *out.o->aux_value = base;
    return out;
}

static int py_class_get_attr(PyValue value, const char* name, int length,
                             int line, PyValue* out) {
    if (value.type == PY_T_CLASS) {
        struct PyObj* cls = value.o;
        if (py_slice_eq(name, length, "__name__") ||
            py_slice_eq(name, length, "__qualname__")) {
            *out = py_str(cls->text != PY_NONE ? cls->text : "");
            return 1;
        }
        if (py_slice_eq(name, length, "__bases__")) {
            PyValue tuple = py_new_seq(PY_T_TUPLE, cls->cls_base_count);
            for (int i = 0; i < cls->cls_base_count; ++i) {
                py_seq_push(tuple, cls->cls_bases[i]);
            }
            *out = tuple;
            return 1;
        }
        if (py_slice_eq(name, length, "__mro__")) {
            PyValue tuple = py_new_seq(PY_T_TUPLE, cls->cls_mro_count);
            for (int i = 0; i < cls->cls_mro_count; ++i) {
                py_seq_push(tuple, cls->cls_mro[i]);
            }
            *out = tuple;
            return 1;
        }
        if (py_slice_eq(name, length, "__dict__")) {
            *out = py_namespace_dict_copy(cls);
            return 1;
        }
        PyValue found;
        if (py_mro_find(cls, 0, name, length, &found)) {
            *out = py_descriptor_unwrap(found, py_none(), 0, value, line);
            return !py_error;
        }
        if (py_slice_eq(name, length, "__module__")) {
            *out = py_str("__main__");
            return 1;
        }
        if (py_slice_eq(name, length, "__init__")) {
            *out = py_make_builtin(PY_B_WIDGET_INIT, name, length, &value);
            return 1;
        }
        if (py_slice_eq(name, length, "__new__")) {
            *out = py_make_builtin(PY_B_OBJECT_NEW, name, length, &value);
            return 1;
        }
        PyValue base;
        if (py_mro_builtin_base(cls, 1, &base) &&
            base.type == PY_T_BUILTIN &&
            base.o->builtin_id == PY_B_MODULE_FUNC &&
            py_is_widget_method_name(name, length)) {
            *out = py_make_widget_unbound(base, name, length);
            return 1;
        }
        py_attr_error(value, name, length, line);
        return 0;
    }

    if (value.type == PY_T_INSTANCE) {
        struct PyObj* cls = value.o->cls;
        if (!py_getattribute_guard &&
            !py_slice_eq(name, length, "__getattribute__")) {
            PyValue hook;
            if (py_mro_find(cls, 0, "__getattribute__", 16, &hook)) {
                PyValue bound = py_descriptor_unwrap(
                    hook, value, 1, py_obj_value(PY_T_CLASS, cls), line);
                if (py_error) return 0;
                PyValue name_value = py_strn(name, length);
                *out = py_call_value(bound, &name_value, 1, PY_NONE,
                                     PY_NONE, 0, line);
                return !py_error;
            }
        }
        if (py_slice_eq(name, length, "__class__")) {
            *out = py_obj_value(PY_T_CLASS, cls);
            return 1;
        }
        if (py_slice_eq(name, length, "__dict__")) {
            *out = py_namespace_dict_copy(value.o);
            return 1;
        }
        PyValue found;
        int in_class = py_mro_find(cls, 0, name, length, &found);
        // A property is a data descriptor: it wins over the instance
        // dict. Everything else in the class is shadowed by it.
        if (in_class && py_is_descriptor(found, PY_B_PROPERTY)) {
            *out = py_descriptor_unwrap(found, value, 1,
                                        py_obj_value(PY_T_CLASS, cls), line);
            return !py_error;
        }
        if (py_namespace_find(value.o, name, length, out)) return 1;
        if (in_class) {
            *out = py_descriptor_unwrap(found, value, 1,
                                        py_obj_value(PY_T_CLASS, cls), line);
            return !py_error;
        }
        if (py_slice_eq(name, length, "__init__")) {
            *out = py_make_builtin(PY_B_WIDGET_INIT, name, length, &value);
            return 1;
        }
        // Delegate to the real widget of a widget subclass instance.
        PyValue widget = py_resolve_widget(value);
        if (widget.type == PY_T_WIDGET) {
            if (py_tk_get_attr(widget, name, length, line, out)) return 1;
            py_clear_error();
        }
        if (!py_slice_eq(name, length, "__getattr__")) {
            PyValue getattr;
            if (py_mro_find(cls, 0, "__getattr__", 11, &getattr)) {
                PyValue bound = py_descriptor_unwrap(
                    getattr, value, 1, py_obj_value(PY_T_CLASS, cls), line);
                if (py_error) return 0;
                PyValue name_value = py_strn(name, length);
                *out = py_call_value(bound, &name_value, 1, PY_NONE, PY_NONE,
                                     0, line);
                return !py_error;
            }
        }
        py_attr_error(value, name, length, line);
        return 0;
    }

    // super proxy: search the MRO after the start class.
    PyValue bound = value.o->bound_self != PY_NONE ? *value.o->bound_self
                                                   : py_none();
    struct PyObj* mro_cls = PY_NONE;
    if (bound.type == PY_T_INSTANCE) mro_cls = bound.o->cls;
    else if (bound.type == PY_T_CLASS) mro_cls = bound.o;
    else mro_cls = value.o->cls;
    int index = py_mro_index_of(mro_cls, value.o->cls);
    int start = index >= 0 ? index + 1 : 1;
    PyValue found;
    if (py_mro_find(mro_cls, start, name, length, &found)) {
        int has_self = bound.type == PY_T_INSTANCE ||
                       bound.type == PY_T_CLASS;
        PyValue cls_value = bound.type == PY_T_INSTANCE
                                ? py_obj_value(PY_T_CLASS, bound.o->cls)
                                : bound;
        *out = py_descriptor_unwrap(found, bound, has_self, cls_value, line);
        return !py_error;
    }
    if (py_slice_eq(name, length, "__init__")) {
        *out = py_make_builtin(PY_B_WIDGET_INIT, name, length, &value);
        return 1;
    }
    if (py_slice_eq(name, length, "__new__")) {
        *out = py_make_builtin(PY_B_OBJECT_NEW, name, length, &value);
        return 1;
    }
    PyValue base;
    if (py_mro_builtin_base(mro_cls, start, &base) &&
        base.type == PY_T_BUILTIN &&
        base.o->builtin_id == PY_B_MODULE_FUNC) {
        PyValue widget = py_resolve_widget(bound);
        if (widget.type == PY_T_WIDGET) {
            if (py_tk_get_attr(widget, name, length, line, out)) return 1;
            py_clear_error();
        } else if (bound.type == PY_T_CLASS &&
                   py_is_widget_method_name(name, length)) {
            *out = py_make_widget_unbound(base, name, length);
            return 1;
        }
    }
    py_attr_error(value, name, length, line);
    return 0;
}

static int py_descriptor_get_attr(PyValue value, const char* name, int length,
                                  int line, PyValue* out) {
    if (py_is_descriptor(value, PY_B_PROPERTY)) {
        if (py_slice_eq(name, length, "setter") ||
            py_slice_eq(name, length, "getter") ||
            py_slice_eq(name, length, "deleter")) {
            *out = py_make_builtin(PY_B_PROPERTY_ACCESSOR, name, length,
                                   &value);
            return 1;
        }
        if (py_slice_eq(name, length, "fget")) {
            *out = value.o->bound_self != PY_NONE ? *value.o->bound_self
                                                  : py_none();
            return 1;
        }
        if (py_slice_eq(name, length, "fset")) {
            *out = value.o->aux_value != PY_NONE ? *value.o->aux_value
                                                 : py_none();
            return 1;
        }
        if (py_slice_eq(name, length, "fdel")) {
            *out = value.o->aux_value2 != PY_NONE ? *value.o->aux_value2
                                                  : py_none();
            return 1;
        }
    }
    if (py_slice_eq(name, length, "__func__")) {
        *out = value.o->bound_self != PY_NONE ? *value.o->bound_self
                                              : py_none();
        return 1;
    }
    py_attr_error(value, name, length, line);
    return 0;
}

static void py_note_defining_class(PyValue value, struct PyObj* cls) {
    if (value.type == PY_T_FUNC) {
        if (value.o->cls == PY_NONE) value.o->cls = cls;
        return;
    }
    if (py_is_descriptor(value, PY_B_STATICMETHOD) ||
        py_is_descriptor(value, PY_B_CLASSMETHOD)) {
        if (value.o->bound_self != PY_NONE) {
            py_note_defining_class(*value.o->bound_self, cls);
        }
        return;
    }
    if (py_is_descriptor(value, PY_B_PROPERTY)) {
        if (value.o->cls == PY_NONE) value.o->cls = cls;
        if (value.o->bound_self != PY_NONE) {
            py_note_defining_class(*value.o->bound_self, cls);
        }
        if (value.o->aux_value != PY_NONE) {
            py_note_defining_class(*value.o->aux_value, cls);
        }
        if (value.o->aux_value2 != PY_NONE) {
            py_note_defining_class(*value.o->aux_value2, cls);
        }
    }
}

static void py_set_attr_internal(PyValue value, const char* name, int length,
                                 PyValue assigned, int line) {
    if (value.type == PY_T_INSTANCE) {
        PyValue found;
        if (py_mro_find(value.o->cls, 0, name, length, &found) &&
            py_is_descriptor(found, PY_B_PROPERTY)) {
            PyValue setter = found.o->aux_value != PY_NONE
                                 ? *found.o->aux_value : py_none();
            if (setter.type == PY_T_NONE) {
                py_set_error("AttributeError",
                             "property has no setter", line);
                return;
            }
            PyValue args[2] = {value, assigned};
            py_call_value(setter, args, 2, PY_NONE, PY_NONE, 0, line);
            return;
        }
        py_namespace_set(value.o, name, length, assigned);
        return;
    }
    if (value.type == PY_T_CLASS) {
        py_note_defining_class(assigned, value.o);
        py_namespace_set(value.o, name, length, assigned);
        return;
    }
    if (value.type == PY_T_SUPER && value.o->bound_self != PY_NONE) {
        py_set_attr_internal(*value.o->bound_self, name, length, assigned,
                             line);
        return;
    }
    char buffer[128];
    int pos = 0;
    const char* prefix = "cannot set attribute on '";
    for (int i = 0; prefix[i] != '\0'; ++i) buffer[pos++] = prefix[i];
    const char* type_name = py_value_type_name(value);
    for (int i = 0; type_name[i] != '\0' && pos < 100; ++i) {
        buffer[pos++] = type_name[i];
    }
    buffer[pos++] = '\'';
    buffer[pos] = '\0';
    py_set_error("AttributeError", buffer, line);
}

static void py_set_attr(PyValue value, const char* name, int length,
                        PyValue assigned, int line) {
    if (value.type == PY_T_INSTANCE &&
        !py_slice_eq(name, length, "__setattr__")) {
        PyValue hook;
        if (py_mro_find(value.o->cls, 0, "__setattr__", 11, &hook)) {
            PyValue bound = py_descriptor_unwrap(
                hook, value, 1, py_obj_value(PY_T_CLASS, value.o->cls),
                line);
            if (py_error) return;
            PyValue args[2] = {py_strn(name, length), assigned};
            py_call_value(bound, args, 2, PY_NONE, PY_NONE, 0, line);
            return;
        }
    }
    py_set_attr_internal(value, name, length, assigned, line);
}

static void py_del_attr(PyValue value, const char* name, int length, int line) {
    if (value.type == PY_T_INSTANCE &&
        !py_slice_eq(name, length, "__delattr__")) {
        PyValue hook;
        if (py_mro_find(value.o->cls, 0, "__delattr__", 11, &hook)) {
            PyValue bound = py_descriptor_unwrap(
                hook, value, 1, py_obj_value(PY_T_CLASS, value.o->cls),
                line);
            if (py_error) return;
            PyValue name_value = py_strn(name, length);
            py_call_value(bound, &name_value, 1, PY_NONE, PY_NONE, 0, line);
            return;
        }
    }
    if (value.type == PY_T_INSTANCE) {
        PyValue found;
        if (py_mro_find(value.o->cls, 0, name, length, &found) &&
            py_is_descriptor(found, PY_B_PROPERTY)) {
            PyValue deleter = found.o->aux_value2 != PY_NONE
                                  ? *found.o->aux_value2 : py_none();
            if (deleter.type == PY_T_NONE) {
                py_set_error("AttributeError",
                             "property has no deleter", line);
                return;
            }
            py_call_value(deleter, &value, 1, PY_NONE, PY_NONE, 0, line);
            return;
        }
        if (py_namespace_delete(value.o, name, length)) return;
        py_attr_error(value, name, length, line);
        return;
    }
    if (value.type == PY_T_CLASS) {
        if (py_namespace_delete(value.o, name, length)) return;
        py_attr_error(value, name, length, line);
        return;
    }
    py_attr_error(value, name, length, line);
}

// ---- class creation (C3 linearization) ----
static PyValue py_make_class(const char* name, int name_length,
                             PyValue* bases, int base_count,
                             struct PyEnv* namespace_env,
                             PyValue namespace_dict, int has_dict,
                             int line) {
    for (int i = 0; i < base_count; ++i) {
        PyValue base = bases[i];
        int ok = base.type == PY_T_CLASS ||
                 (base.type == PY_T_BUILTIN && base.o != PY_NONE &&
                  (base.o->builtin_id == PY_B_MODULE_FUNC ||
                   base.o->builtin_id == PY_B_OBJECT ||
                   base.o->builtin_id == PY_B_EXCEPTION ||
                   base.o->file_writable));
        if (!ok) {
            py_set_error("TypeError", "bases must be classes", line);
            return py_none();
        }
        for (int j = i + 1; j < base_count; ++j) {
            if (py_mro_entry_equal(bases[i], bases[j])) {
                py_set_error("TypeError", "duplicate base class", line);
                return py_none();
            }
        }
    }

    struct PyObj* cls = py_new_obj(PY_T_CLASS);
    cls->text = py_strndup(name, name_length);
    cls->length = name_length;
    py_namespace_init(cls);
    cls->cls_bases = (PyValue*)py_alloc(
        (int)sizeof(PyValue) * (base_count > 0 ? base_count : 1));
    cls->cls_base_count = base_count;
    for (int i = 0; i < base_count; ++i) cls->cls_bases[i] = bases[i];

    // Build the merge sequences: each base's MRO, then the bases.
    int seq_count = base_count + 1;
    int total = base_count + 2;
    for (int i = 0; i < base_count; ++i) {
        total += bases[i].type == PY_T_CLASS ? bases[i].o->cls_mro_count : 2;
    }
    PyValue* seqs = (PyValue*)py_alloc((int)sizeof(PyValue) * total);
    int* seq_offsets = (int*)py_alloc((int)sizeof(int) * seq_count);
    int* seq_lengths = (int*)py_alloc((int)sizeof(int) * seq_count);
    int* seq_pos = (int*)py_alloc((int)sizeof(int) * seq_count);
    int offset = 0;
    for (int i = 0; i < base_count; ++i) {
        seq_offsets[i] = offset;
        if (bases[i].type == PY_T_CLASS) {
            seq_lengths[i] = bases[i].o->cls_mro_count;
            for (int k = 0; k < seq_lengths[i]; ++k) {
                seqs[offset++] = bases[i].o->cls_mro[k];
            }
        } else if (py_is_object_builtin(bases[i])) {
            seq_lengths[i] = 1;
            seqs[offset++] = bases[i];
        } else {
            seq_lengths[i] = 2;
            seqs[offset++] = bases[i];
            seqs[offset++] = py_object_builtin_value();
        }
    }
    seq_offsets[base_count] = offset;
    seq_lengths[base_count] = base_count;
    for (int i = 0; i < base_count; ++i) seqs[offset++] = bases[i];

    PyValue* mro = (PyValue*)py_alloc((int)sizeof(PyValue) * (total + 1));
    int mro_count = 0;
    mro[mro_count++] = py_obj_value(PY_T_CLASS, cls);
    while (1) {
        int remaining = 0;
        for (int i = 0; i < seq_count; ++i) {
            if (seq_pos[i] < seq_lengths[i]) remaining = 1;
        }
        if (!remaining) break;
        int picked = -1;
        for (int i = 0; i < seq_count && picked < 0; ++i) {
            if (seq_pos[i] >= seq_lengths[i]) continue;
            PyValue head = seqs[seq_offsets[i] + seq_pos[i]];
            int in_tail = 0;
            for (int j = 0; j < seq_count; ++j) {
                for (int k = seq_pos[j] + 1; k < seq_lengths[j]; ++k) {
                    if (py_mro_entry_equal(
                            head, seqs[seq_offsets[j] + k])) {
                        in_tail = 1;
                    }
                }
            }
            if (!in_tail) picked = i;
        }
        if (picked < 0) {
            py_set_error("TypeError",
                         "cannot create a consistent method resolution order",
                         line);
            return py_none();
        }
        PyValue head = seqs[seq_offsets[picked] + seq_pos[picked]];
        int already = 0;
        for (int i = 0; i < mro_count; ++i) {
            if (py_mro_entry_equal(mro[i], head)) already = 1;
        }
        if (!already) mro[mro_count++] = head;
        for (int i = 0; i < seq_count; ++i) {
            if (seq_pos[i] < seq_lengths[i] &&
                py_mro_entry_equal(seqs[seq_offsets[i] + seq_pos[i]], head)) {
                seq_pos[i]++;
            }
        }
    }
    if (base_count == 0) {
        mro[mro_count++] = py_object_builtin_value();
    }
    cls->cls_mro = mro;
    cls->cls_mro_count = mro_count;

    if (namespace_env != PY_NONE) {
        for (int i = 0; i < namespace_env->count; ++i) {
            py_note_defining_class(namespace_env->values[i], cls);
            py_namespace_set(cls, namespace_env->names[i].text,
                             namespace_env->names[i].length,
                             namespace_env->values[i]);
        }
    } else if (has_dict && namespace_dict.type == PY_T_DICT) {
        for (int i = 0; i < namespace_dict.o->count; ++i) {
            PyValue key = namespace_dict.o->items[i];
            if (key.type != PY_T_STR) continue;
            py_note_defining_class(namespace_dict.o->dict_vals[i], cls);
            py_namespace_set(cls, key.o->text, key.o->length,
                             namespace_dict.o->dict_vals[i]);
        }
    }
    PyValue ignored;
    if (!py_namespace_find(cls, "__module__", 10, &ignored)) {
        py_namespace_set(cls, "__module__", 10, py_str("__main__"));
    }
    if (!py_namespace_find(cls, "__qualname__", 12, &ignored)) {
        py_namespace_set(cls, "__qualname__", 12,
                         py_strn(name, name_length));
    }
    return py_obj_value(PY_T_CLASS, cls);
}

static void py_exec_classdef(struct PyNode* node, struct PyEnv* env) {
    PyValue bases[32];
    int base_count = 0;
    for (int i = 0; i < node->aux_count; ++i) {
        struct PyNode* base_node = node->aux[i];
        if (base_node->kind == PY_NODE_UNARY &&
            py_streq(base_node->op, "*")) {
            PyValue items = py_iterate(py_eval(base_node->children[0], env),
                                       node->line);
            if (py_error) return;
            for (int k = 0; k < items.o->count; ++k) {
                if (base_count >= 32) {
                    py_set_error("TypeError", "too many base classes",
                                 node->line);
                    return;
                }
                bases[base_count++] = items.o->items[k];
            }
            continue;
        }
        PyValue base = py_eval(base_node, env);
        if (py_error) return;
        if (base_count >= 32) {
            py_set_error("TypeError", "too many base classes", node->line);
            return;
        }
        bases[base_count++] = base;
    }

    struct PyEnv* class_env = py_env_new(env, 0);
    class_env->is_class = 1;
    struct PyEnv* saved_env = py_current_env;
    py_current_env = class_env;
    py_exec_stmt(node->children[0], class_env);
    py_current_env = saved_env;
    if (py_error) return;
    if (py_flow != 0) {
        py_flow = 0;
        py_set_error("SyntaxError",
                     "'return', 'break' and 'continue' are not allowed "
                     "in a class body",
                     node->line);
        return;
    }

    PyValue cls = py_make_class(node->names[0].text, node->names[0].length,
                                bases, base_count, class_env, py_none(), 0,
                                node->line);
    if (py_error) return;
    // A leading string literal in the body is the docstring.
    struct PyNode* body = node->children[0];
    if (body->child_count > 0 && body->children[0]->kind == PY_NODE_EXPR &&
        body->children[0]->child_count > 0 &&
        body->children[0]->children[0]->kind == PY_NODE_LIT &&
        body->children[0]->children[0]->literal.type == PY_T_STR) {
        PyValue ignored;
        if (!py_namespace_find(cls.o, "__doc__", 7, &ignored)) {
            py_namespace_set(cls.o, "__doc__", 7,
                             body->children[0]->children[0]->literal);
        }
    }
    // Decorators are children[1..], applied bottom-up.
    for (int i = node->child_count - 1; i >= 1; --i) {
        PyValue decorator = py_eval(node->children[i], env);
        if (py_error) return;
        cls = py_call_value(decorator, &cls, 1, PY_NONE, PY_NONE, 0,
                            node->line);
        if (py_error) return;
    }
    py_env_assign(env, node->names[0].text, node->names[0].length, cls);
}

// ---- instantiation ----
static PyValue py_new_instance(struct PyObj* cls) {
    struct PyObj* obj = py_new_obj(PY_T_INSTANCE);
    obj->cls = cls;
    py_namespace_init(obj);
    return py_obj_value(PY_T_INSTANCE, obj);
}

static PyValue py_instantiate(PyValue cls, PyValue* args, int argc,
                              struct PyName* kw_names, PyValue* kw_values,
                              int kw_count, int line) {
    PyValue instance = py_new_instance(cls.o);

    PyValue new_method;
    if (py_mro_find(cls.o, 0, "__new__", 7, &new_method)) {
        PyValue result;
        if (py_is_descriptor(new_method, PY_B_STATICMETHOD)) {
            PyValue inner = *new_method.o->bound_self;
            PyValue* all_args =
                (PyValue*)py_alloc((int)sizeof(PyValue) * (argc + 1));
            all_args[0] = cls;
            for (int i = 0; i < argc; ++i) all_args[i + 1] = args[i];
            result = py_call_value(inner, all_args, argc + 1, kw_names,
                                   kw_values, kw_count, line);
        } else {
            PyValue bound = py_descriptor_unwrap(new_method, cls, 1, cls,
                                                 line);
            if (py_error) return py_none();
            result = py_call_value(bound, args, argc, kw_names, kw_values,
                                   kw_count, line);
        }
        if (py_error) return py_none();
        if (result.type != PY_T_INSTANCE) return result;
        if (!py_class_mro_contains(result.o->cls, cls.o)) return result;
        instance = result;
    }

    PyValue init;
    if (py_mro_find(cls.o, 0, "__init__", 8, &init)) {
        PyValue bound = py_descriptor_unwrap(init, instance, 1, cls, line);
        if (py_error) return py_none();
        PyValue result = py_call_value(bound, args, argc, kw_names,
                                       kw_values, kw_count, line);
        if (py_error) return py_none();
        if (result.type != PY_T_NONE) {
            py_set_error("TypeError",
                         "__init__() should return None", line);
            return py_none();
        }
        return instance;
    }

    PyValue base;
    if (py_mro_builtin_base(cls.o, 1, &base) &&
        !py_is_object_builtin(base)) {
        if (base.type == PY_T_BUILTIN &&
            base.o->builtin_id == PY_B_MODULE_FUNC) {
            // Widget subclass without its own __init__: constructing
            // it constructs the widget.
            PyValue widget = py_call_value(base, args, argc, kw_names,
                                           kw_values, kw_count, line);
            if (py_error) return py_none();
            if (widget.type == PY_T_WIDGET) {
                instance.o->widget =
                    (PyValue*)py_alloc((int)sizeof(PyValue));
                *instance.o->widget = widget;
            }
            return instance;
        }
        // Exception / int / str style bases accept the arguments.
        if (argc > 0) {
            PyValue tuple = py_new_seq(PY_T_TUPLE, argc);
            for (int i = 0; i < argc; ++i) py_seq_push(tuple, args[i]);
            py_namespace_set(instance.o, "args", 4, tuple);
        }
        return instance;
    }
    if (argc > 0 || kw_count > 0) {
        char buffer[128];
        int pos = 0;
        const char* class_name = cls.o->text != PY_NONE ? cls.o->text : "?";
        for (int i = 0; class_name[i] != '\0' && pos < 80; ++i) {
            buffer[pos++] = class_name[i];
        }
        const char* suffix = "() takes no arguments";
        for (int i = 0; suffix[i] != '\0' && pos < 126; ++i) {
            buffer[pos++] = suffix[i];
        }
        buffer[pos] = '\0';
        py_set_error("TypeError", buffer, line);
        return py_none();
    }
    return instance;
}

// Call a dunder method if the class defines one. Returns 1 when it
// was found (py_error may then be set), 0 when it is not defined.
static int py_call_dunder(PyValue instance, const char* name, PyValue* args,
                          int argc, int line, PyValue* out) {
    if (instance.type != PY_T_INSTANCE) return 0;
    PyValue found;
    if (!py_mro_find(instance.o->cls, 0, name, py_str_len(name), &found)) {
        return 0;
    }
    PyValue bound = py_descriptor_unwrap(
        found, instance, 1, py_obj_value(PY_T_CLASS, instance.o->cls), line);
    if (py_error) {
        *out = py_none();
        return 1;
    }
    *out = py_call_value(bound, args, argc, PY_NONE, PY_NONE, 0, line);
    return 1;
}

static PyValue py_call_instance(PyValue instance, PyValue* args, int argc,
                                struct PyName* kw_names, PyValue* kw_values,
                                int kw_count, int line) {
    PyValue found;
    if (py_mro_find(instance.o->cls, 0, "__call__", 8, &found)) {
        PyValue bound = py_descriptor_unwrap(
            found, instance, 1, py_obj_value(PY_T_CLASS, instance.o->cls),
            line);
        if (py_error) return py_none();
        return py_call_value(bound, args, argc, kw_names, kw_values,
                             kw_count, line);
    }
    char buffer[128];
    int pos = 0;
    buffer[pos++] = '\'';
    const char* type_name = py_value_type_name(instance);
    for (int i = 0; type_name[i] != '\0' && pos < 90; ++i) {
        buffer[pos++] = type_name[i];
    }
    const char* suffix = "' object is not callable";
    for (int i = 0; suffix[i] != '\0' && pos < 126; ++i) {
        buffer[pos++] = suffix[i];
    }
    buffer[pos] = '\0';
    py_set_error("TypeError", buffer, line);
    return py_none();
}

// ---- dunder hooks used by py_value.h / py_eval.h / py_call.h ----
static int py_instance_len(PyValue instance, int line, py_i64* out) {
    PyValue result;
    if (!py_call_dunder(instance, "__len__", PY_NONE, 0, line, &result)) {
        return 0;
    }
    if (py_error) return 1;
    if (result.type != PY_T_INT && result.type != PY_T_BOOL) {
        py_set_error("TypeError", "__len__() should return an int", line);
        return 1;
    }
    if (result.i < 0) {
        py_set_error("ValueError", "__len__() should return >= 0", line);
        return 1;
    }
    *out = result.i;
    return 1;
}

static int py_instance_truthy(PyValue v, int* handled) {
    PyValue result;
    if (py_call_dunder(v, "__bool__", PY_NONE, 0, 0, &result)) {
        *handled = 1;
        if (py_error) return 0;
        if (result.type == PY_T_BOOL || result.type == PY_T_INT) {
            return result.i != 0;
        }
        return py_truthy(result);
    }
    py_i64 length = 0;
    if (py_instance_len(v, 0, &length)) {
        *handled = 1;
        return !py_error && length != 0;
    }
    *handled = 0;
    return 1;
}

static int py_instance_to_str(PyValue v, int is_repr, PyValue* out) {
    PyValue result;
    int found = 0;
    if (!is_repr) {
        found = py_call_dunder(v, "__str__", PY_NONE, 0, 0, &result);
    }
    if (!found) {
        found = py_call_dunder(v, "__repr__", PY_NONE, 0, 0, &result);
    }
    if (!found) return 0;
    if (py_error) {
        *out = py_str("");
        return 1;
    }
    if (result.type != PY_T_STR) {
        py_set_error("TypeError",
                     is_repr ? "__repr__ returned non-string"
                             : "__str__ returned non-string",
                     0);
        *out = py_str("");
        return 1;
    }
    *out = result;
    return 1;
}

static int py_is_notimplemented(PyValue v) {
    return v.type == PY_T_BUILTIN && v.o != PY_NONE &&
           v.o->builtin_id == PY_B_NOTIMPLEMENTED;
}

static int py_instance_equal(PyValue a, PyValue b, int* handled) {
    PyValue result;
    if (a.type == PY_T_INSTANCE &&
        py_call_dunder(a, "__eq__", &b, 1, 0, &result)) {
        if (py_error) {
            *handled = 1;
            return 0;
        }
        if (!py_is_notimplemented(result)) {
            *handled = 1;
            return py_truthy(result);
        }
    }
    if (b.type == PY_T_INSTANCE &&
        py_call_dunder(b, "__eq__", &a, 1, 0, &result)) {
        if (py_error) {
            *handled = 1;
            return 0;
        }
        if (!py_is_notimplemented(result)) {
            *handled = 1;
            return py_truthy(result);
        }
    }
    *handled = 0;
    return 0;
}

static int py_instance_binary(const char* op, PyValue a, PyValue b, int line,
                              PyValue* out) {
    static const struct {
        const char* op;
        const char* name;
        const char* reflected;
    } table[] = {
        {"+", "__add__", "__radd__"}, {"-", "__sub__", "__rsub__"},
        {"*", "__mul__", "__rmul__"}, {"/", "__truediv__", "__rtruediv__"},
        {"//", "__floordiv__", "__rfloordiv__"},
        {"%", "__mod__", "__rmod__"}, {"**", "__pow__", "__rpow__"},
        {"<<", "__lshift__", "__rlshift__"},
        {">>", "__rshift__", "__rrshift__"},
        {"&", "__and__", "__rand__"}, {"|", "__or__", "__ror__"},
        {"^", "__xor__", "__rxor__"}, {"@", "__matmul__", "__rmatmul__"},
        {"unary-", "__neg__", PY_NONE}, {"unary+", "__pos__", PY_NONE},
        {"unary~", "__invert__", PY_NONE},
    };
    const char* name = PY_NONE;
    const char* reflected = PY_NONE;
    for (int i = 0; i < (int)(sizeof(table) / sizeof(table[0])); ++i) {
        if (py_streq(op, table[i].op)) {
            name = table[i].name;
            reflected = table[i].reflected;
        }
    }
    if (name == PY_NONE) return 0;
    PyValue result;
    if (a.type == PY_T_INSTANCE &&
        py_call_dunder(a, name, reflected != PY_NONE ? &b : PY_NONE,
                       reflected != PY_NONE ? 1 : 0, line, &result)) {
        if (py_error) {
            *out = py_none();
            return 1;
        }
        if (!py_is_notimplemented(result)) {
            *out = result;
            return 1;
        }
    }
    if (reflected != PY_NONE && b.type == PY_T_INSTANCE &&
        py_call_dunder(b, reflected, &a, 1, line, &result)) {
        if (py_error) {
            *out = py_none();
            return 1;
        }
        if (!py_is_notimplemented(result)) {
            *out = result;
            return 1;
        }
    }
    return 0;
}

static int py_instance_compare(const char* op, PyValue a, PyValue b, int line,
                               int* result) {
    const char* name = PY_NONE;
    const char* reflected = PY_NONE;
    if (py_streq(op, "<")) { name = "__lt__"; reflected = "__gt__"; }
    else if (py_streq(op, "<=")) { name = "__le__"; reflected = "__ge__"; }
    else if (py_streq(op, ">")) { name = "__gt__"; reflected = "__lt__"; }
    else if (py_streq(op, ">=")) { name = "__ge__"; reflected = "__le__"; }
    else return 0;
    *result = 0;
    PyValue value;
    if (a.type == PY_T_INSTANCE &&
        py_call_dunder(a, name, &b, 1, line, &value)) {
        if (py_error) return 1;
        if (!py_is_notimplemented(value)) {
            *result = py_truthy(value);
            return 1;
        }
    }
    if (b.type == PY_T_INSTANCE &&
        py_call_dunder(b, reflected, &a, 1, line, &value)) {
        if (py_error) return 1;
        if (!py_is_notimplemented(value)) {
            *result = py_truthy(value);
            return 1;
        }
    }
    return 0;
}

static int py_instance_contains(PyValue container, PyValue item, int line,
                                int* result) {
    PyValue value;
    if (py_call_dunder(container, "__contains__", &item, 1, line, &value)) {
        *result = !py_error && py_truthy(value);
        return 1;
    }
    PyValue items;
    if (py_instance_iterate(container, line, &items)) {
        if (py_error) {
            *result = 0;
            return 1;
        }
        *result = 0;
        for (int i = 0; i < items.o->count; ++i) {
            if (py_values_equal(items.o->items[i], item, 0)) *result = 1;
        }
        return 1;
    }
    return 0;
}

static int py_instance_getitem(PyValue object, PyValue index, int line,
                               PyValue* out) {
    return py_call_dunder(object, "__getitem__", &index, 1, line, out);
}

static int py_instance_setitem(PyValue object, PyValue index, PyValue value,
                               int line) {
    PyValue args[2] = {index, value};
    PyValue ignored;
    return py_call_dunder(object, "__setitem__", args, 2, line, &ignored);
}

static int py_instance_iterate(PyValue value, int line, PyValue* out) {
    if (py_iterate_depth > 32) {
        py_set_error("RecursionError", "iteration nested too deeply", line);
        *out = py_none();
        return 1;
    }
    PyValue iterator;
    if (py_call_dunder(value, "__iter__", PY_NONE, 0, line, &iterator)) {
        if (py_error) {
            *out = py_none();
            return 1;
        }
        if (iterator.type == PY_T_INSTANCE) {
            PyValue next_method;
            if (py_mro_find(iterator.o->cls, 0, "__next__", 8,
                            &next_method)) {
                PyValue items = py_new_seq(PY_T_LIST, 16);
                for (int guard = 0; guard < 1000000; ++guard) {
                    PyValue item;
                    py_call_dunder(iterator, "__next__", PY_NONE, 0, line,
                                   &item);
                    if (py_error) {
                        if (py_streq(py_error_kind, "StopIteration")) {
                            py_clear_error();
                            break;
                        }
                        *out = py_none();
                        return 1;
                    }
                    py_seq_push(items, item);
                }
                *out = items;
                return 1;
            }
            if (iterator.o == value.o) {
                py_set_error("TypeError",
                             "__iter__ returned a non-iterator", line);
                *out = py_none();
                return 1;
            }
        }
        py_iterate_depth++;
        *out = py_iterate(iterator, line);
        py_iterate_depth--;
        return 1;
    }
    // Old sequence protocol: __getitem__ with 0, 1, 2, ...
    PyValue found;
    if (py_mro_find(value.o->cls, 0, "__getitem__", 11, &found)) {
        PyValue items = py_new_seq(PY_T_LIST, 16);
        for (py_i64 i = 0; i < 1000000; ++i) {
            PyValue item;
            PyValue index = py_int(i);
            py_call_dunder(value, "__getitem__", &index, 1, line, &item);
            if (py_error) {
                if (py_streq(py_error_kind, "IndexError") ||
                    py_streq(py_error_kind, "StopIteration")) {
                    py_clear_error();
                    break;
                }
                *out = py_none();
                return 1;
            }
            py_seq_push(items, item);
        }
        *out = items;
        return 1;
    }
    return 0;
}

// ---- isinstance / issubclass / dir / vars helpers for py_call.h ----
// Returns 1 when this helper decides the answer.
static int py_isinstance_class(PyValue value, PyValue target, int* result) {
    if (py_is_object_builtin(target)) {
        *result = 1;
        return 1;
    }
    if (value.type == PY_T_INSTANCE) {
        *result = 0;
        if (target.type != PY_T_CLASS && target.type != PY_T_BUILTIN) {
            return 1;
        }
        for (int i = 0; i < value.o->cls->cls_mro_count; ++i) {
            if (py_mro_entry_equal(value.o->cls->cls_mro[i], target)) {
                *result = 1;
            }
        }
        return 1;
    }
    if (value.type == PY_T_CLASS) {
        *result = target.type == PY_T_BUILTIN && target.o != PY_NONE &&
                  target.o->builtin_id == PY_B_TYPE;
        return target.type == PY_T_CLASS || *result;
    }
    if (target.type == PY_T_CLASS) {
        *result = 0;
        return 1;
    }
    return 0;
}

static int py_issubclass_value(PyValue a, PyValue b, int line, int* result) {
    if (py_is_object_builtin(b) &&
        (a.type == PY_T_CLASS || a.type == PY_T_BUILTIN)) {
        *result = 1;
        return 1;
    }
    if (a.type == PY_T_CLASS) {
        *result = 0;
        for (int i = 0; i < a.o->cls_mro_count; ++i) {
            if (py_mro_entry_equal(a.o->cls_mro[i], b)) *result = 1;
        }
        return 1;
    }
    if (a.type == PY_T_BUILTIN && a.o != PY_NONE && a.o->file_writable) {
        *result = py_mro_entry_equal(a, b) ||
                  (py_streq(a.o->text, "bool") && b.type == PY_T_BUILTIN &&
                   b.o != PY_NONE && py_streq(b.o->text, "int"));
        return 1;
    }
    py_set_error("TypeError", "issubclass() arg 1 must be a class", line);
    *result = 0;
    return 1;
}

static int py_class_dir(PyValue value, PyValue* out) {
    PyValue names = py_new_seq(PY_T_LIST, 16);
    struct PyObj* cls = PY_NONE;
    int start = 0;
    if (value.type == PY_T_INSTANCE) {
        cls = value.o->cls;
        for (int i = 0; i < value.o->count; ++i) {
            py_seq_push(names, value.o->items[i]);
        }
    } else if (value.type == PY_T_CLASS) {
        cls = value.o;
    } else if (value.type == PY_T_SUPER) {
        PyValue bound = value.o->bound_self != PY_NONE
                            ? *value.o->bound_self : py_none();
        cls = bound.type == PY_T_INSTANCE ? bound.o->cls
              : bound.type == PY_T_CLASS  ? bound.o
                                          : value.o->cls;
        int index = py_mro_index_of(cls, value.o->cls);
        start = index >= 0 ? index + 1 : 1;
    } else {
        return 0;
    }
    if (cls != PY_NONE) {
        for (int i = start; i < cls->cls_mro_count; ++i) {
            PyValue entry = cls->cls_mro[i];
            if (entry.type != PY_T_CLASS) continue;
            for (int k = 0; k < entry.o->count; ++k) {
                PyValue key = entry.o->items[k];
                int seen = 0;
                for (int j = 0; j < names.o->count; ++j) {
                    if (py_values_equal(names.o->items[j], key, 0)) seen = 1;
                }
                if (!seen) py_seq_push(names, key);
            }
        }
    }
    *out = names;
    return 1;
}

// type(name, bases, namespace) dynamic class creation.
static PyValue py_type_create(PyValue* args, int argc, int line) {
    if (argc != 3 || args[0].type != PY_T_STR ||
        args[1].type != PY_T_TUPLE || args[2].type != PY_T_DICT) {
        py_set_error("TypeError",
                     "type() takes 1 or 3 arguments", line);
        return py_none();
    }
    if (args[1].o->count > 32) {
        py_set_error("TypeError", "too many base classes", line);
        return py_none();
    }
    return py_make_class(args[0].o->text, args[0].o->length,
                         args[1].o->items, args[1].o->count, PY_NONE,
                         args[2], 1, line);
}

// ---- builtin dispatch for the class-related builtins ----
// Run a widget constructor for an instance and store the widget.
// A non-widget builtin base (object, Exception, ...) is a no-op.
static PyValue py_widget_init_for(PyValue instance, PyValue base,
                                  PyValue* args, int argc,
                                  struct PyName* kw_names,
                                  PyValue* kw_values, int kw_count,
                                  int line) {
    if (base.type != PY_T_BUILTIN || base.o == PY_NONE ||
        base.o->builtin_id != PY_B_MODULE_FUNC) {
        if (instance.type == PY_T_INSTANCE && argc > 0 &&
            base.type == PY_T_BUILTIN && base.o != PY_NONE &&
            base.o->builtin_id == PY_B_EXCEPTION) {
            PyValue tuple = py_new_seq(PY_T_TUPLE, argc);
            for (int i = 0; i < argc; ++i) py_seq_push(tuple, args[i]);
            py_namespace_set(instance.o, "args", 4, tuple);
        }
        return py_none();
    }
    PyValue widget = py_call_value(base, args, argc, kw_names, kw_values,
                                   kw_count, line);
    if (py_error) return py_none();
    if (widget.type == PY_T_WIDGET && instance.type == PY_T_INSTANCE) {
        if (instance.o->widget == PY_NONE) {
            instance.o->widget = (PyValue*)py_alloc((int)sizeof(PyValue));
        }
        *instance.o->widget = widget;
    }
    return py_none();
}

static PyValue py_call_class_builtin(int id, PyValue* bound_self,
                                     const char* name, PyValue* args,
                                     int argc, struct PyName* kw_names,
                                     PyValue* kw_values, int kw_count,
                                     int line) {
    switch (id) {
        case PY_B_SUPER: {
            if (kw_count > 0) {
                py_set_error("TypeError",
                             "super() takes no keyword arguments", line);
                return py_none();
            }
            struct PyObj* start_cls = PY_NONE;
            PyValue bound = py_none();
            int has_bound = 0;
            if (argc == 0) {
                for (struct PyEnv* e = py_current_env; e != PY_NONE;
                     e = e->parent) {
                    if (e->is_class) break;
                    if (e->super_self != PY_NONE && e->super_cls != PY_NONE) {
                        start_cls = e->super_cls;
                        bound = *e->super_self;
                        has_bound = 1;
                        break;
                    }
                }
                if (!has_bound) {
                    py_set_error("RuntimeError",
                                 "super(): no arguments", line);
                    return py_none();
                }
            } else if (argc == 1 || argc == 2) {
                if (args[0].type != PY_T_CLASS) {
                    py_set_error("TypeError",
                                 "super() argument 1 must be a class",
                                 line);
                    return py_none();
                }
                start_cls = args[0].o;
                if (argc == 2) {
                    bound = args[1];
                    has_bound = 1;
                    int ok = (bound.type == PY_T_INSTANCE &&
                              py_class_mro_contains(bound.o->cls,
                                                    start_cls)) ||
                             (bound.type == PY_T_CLASS &&
                              py_class_mro_contains(bound.o, start_cls));
                    if (!ok) {
                        py_set_error(
                            "TypeError",
                            "super() argument 2 must be an instance or "
                            "subtype of argument 1",
                            line);
                        return py_none();
                    }
                }
            } else {
                py_set_error("TypeError",
                             "super() takes at most 2 arguments", line);
                return py_none();
            }
            struct PyObj* obj = py_new_obj(PY_T_SUPER);
            obj->cls = start_cls;
            if (has_bound) {
                obj->bound_self = (PyValue*)py_alloc((int)sizeof(PyValue));
                *obj->bound_self = bound;
            }
            return py_obj_value(PY_T_SUPER, obj);
        }
        case PY_B_OBJECT: {
            if (argc > 0 || kw_count > 0) {
                py_set_error("TypeError",
                             "object() takes no arguments", line);
                return py_none();
            }
            if (py_object_cls_cache == PY_NONE) {
                PyValue cls = py_make_class("object", 6, PY_NONE, 0,
                                            PY_NONE, py_none(), 0, line);
                if (py_error) return py_none();
                py_object_cls_cache = cls.o;
            }
            return py_new_instance(py_object_cls_cache);
        }
        case PY_B_STATICMETHOD:
        case PY_B_CLASSMETHOD: {
            if (bound_self != PY_NONE) {
                // Calling an existing wrapper object.
                if (id == PY_B_STATICMETHOD) {
                    return py_call_value(*bound_self, args, argc, kw_names,
                                         kw_values, kw_count, line);
                }
                py_set_error("TypeError",
                             "'classmethod' object is not callable", line);
                return py_none();
            }
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_FUNC) {
                args[0].o->is_static = id == PY_B_STATICMETHOD;
            }
            return py_make_builtin(id, name, py_str_len(name), &args[0]);
        }
        case PY_B_PROPERTY: {
            if (bound_self != PY_NONE) {
                py_set_error("TypeError",
                             "'property' object is not callable", line);
                return py_none();
            }
            PyValue fget = argc > 0 ? args[0] : py_none();
            PyValue fset = argc > 1 ? args[1] : py_none();
            PyValue fdel = argc > 2 ? args[2] : py_none();
            py_kw_find(kw_names, kw_values, kw_count, "fget", &fget);
            py_kw_find(kw_names, kw_values, kw_count, "fset", &fset);
            py_kw_find(kw_names, kw_values, kw_count, "fdel", &fdel);
            PyValue out = py_make_builtin(id, name, py_str_len(name), &fget);
            out.o->aux_value = (PyValue*)py_alloc((int)sizeof(PyValue));
            *out.o->aux_value = fset;
            out.o->aux_value2 = (PyValue*)py_alloc((int)sizeof(PyValue));
            *out.o->aux_value2 = fdel;
            return out;
        }
        case PY_B_PROPERTY_ACCESSOR: {
            if (bound_self == PY_NONE ||
                !py_check_argc(name, argc, 1, 1, line)) {
                return py_none();
            }
            PyValue original = *bound_self;
            PyValue fget = original.o->bound_self != PY_NONE
                               ? *original.o->bound_self : py_none();
            PyValue out = py_make_builtin(PY_B_PROPERTY, "property", 8,
                                          &fget);
            out.o->aux_value = (PyValue*)py_alloc((int)sizeof(PyValue));
            *out.o->aux_value = original.o->aux_value != PY_NONE
                                    ? *original.o->aux_value : py_none();
            out.o->aux_value2 = (PyValue*)py_alloc((int)sizeof(PyValue));
            *out.o->aux_value2 = original.o->aux_value2 != PY_NONE
                                     ? *original.o->aux_value2 : py_none();
            if (py_streq(name, "setter")) *out.o->aux_value = args[0];
            else if (py_streq(name, "deleter")) *out.o->aux_value2 = args[0];
            else if (py_streq(name, "getter")) {
                *out.o->bound_self = args[0];
            }
            if (args[0].type == PY_T_FUNC && original.o->cls != PY_NONE) {
                py_note_defining_class(args[0], original.o->cls);
            }
            return out;
        }
        case PY_B_WIDGET_INIT: {
            if (bound_self == PY_NONE) {
                py_set_error("TypeError", "unbound __init__", line);
                return py_none();
            }
            PyValue bound = *bound_self;
            if (bound.type == PY_T_SUPER) {
                PyValue instance = bound.o->bound_self != PY_NONE
                                       ? *bound.o->bound_self : py_none();
                if (instance.type != PY_T_INSTANCE) {
                    py_set_error("TypeError",
                                 "super().__init__() needs an instance",
                                 line);
                    return py_none();
                }
                int index = py_mro_index_of(instance.o->cls, bound.o->cls);
                PyValue base;
                if (!py_mro_builtin_base(instance.o->cls,
                                         index >= 0 ? index + 1 : 1,
                                         &base)) {
                    return py_none();
                }
                return py_widget_init_for(instance, base, args, argc,
                                          kw_names, kw_values, kw_count,
                                          line);
            }
            if (bound.type == PY_T_INSTANCE) {
                PyValue base;
                if (!py_mro_builtin_base(bound.o->cls, 1, &base)) {
                    return py_none();
                }
                return py_widget_init_for(bound, base, args, argc, kw_names,
                                          kw_values, kw_count, line);
            }
            // Bound to a class or to a tkinter constructor: the first
            // argument is the instance, the rest go to the widget.
            if (argc < 1 || args[0].type != PY_T_INSTANCE) {
                py_set_error("TypeError",
                             "__init__() needs an instance argument", line);
                return py_none();
            }
            PyValue instance = args[0];
            PyValue base = bound;
            if (bound.type == PY_T_CLASS) {
                if (!py_mro_builtin_base(bound.o, 1, &base)) {
                    return py_none();
                }
            }
            return py_widget_init_for(instance, base, args + 1, argc - 1,
                                      kw_names, kw_values, kw_count, line);
        }
        case PY_B_WIDGET_UNBOUND: {
            if (argc < 1) {
                py_set_error("TypeError",
                             "unbound widget method needs an instance",
                             line);
                return py_none();
            }
            PyValue widget = py_resolve_widget(args[0]);
            if (widget.type != PY_T_WIDGET) {
                py_set_error("RuntimeError",
                             "widget is not created yet "
                             "(call super().__init__() first)",
                             line);
                return py_none();
            }
            PyValue method;
            if (!py_tk_get_attr(widget, name, py_str_len(name), line,
                                &method)) {
                return py_none();
            }
            return py_call_value(method, args + 1, argc - 1, kw_names,
                                 kw_values, kw_count, line);
        }
        case PY_B_SETATTR: {
            if (!py_check_argc(name, argc, 3, 3, line)) return py_none();
            if (args[1].type != PY_T_STR) {
                py_set_error("TypeError",
                             "attribute name must be a string", line);
                return py_none();
            }
            py_set_attr(args[0], args[1].o->text, args[1].o->length,
                        args[2], line);
            return py_none();
        }
        case PY_B_DELATTR: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            if (args[1].type != PY_T_STR) {
                py_set_error("TypeError",
                             "attribute name must be a string", line);
                return py_none();
            }
            py_del_attr(args[0], args[1].o->text, args[1].o->length, line);
            return py_none();
        }
        case PY_B_VARS: {
            if (argc == 0) {
                PyValue out = py_new_dict();
                struct PyEnv* env = py_current_env != PY_NONE
                                        ? py_current_env : py_global_env;
                for (int i = 0; i < env->count; ++i) {
                    py_dict_set(out,
                                py_strn(env->names[i].text,
                                        env->names[i].length),
                                env->values[i]);
                }
                return out;
            }
            if (!py_check_argc(name, argc, 1, 1, line)) return py_none();
            if (args[0].type == PY_T_INSTANCE ||
                args[0].type == PY_T_CLASS) {
                return py_namespace_dict_copy(args[0].o);
            }
            py_set_error("TypeError",
                         "vars() argument must have __dict__", line);
            return py_none();
        }
        case PY_B_ISSUBCLASS: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            if (args[1].type == PY_T_TUPLE) {
                for (int i = 0; i < args[1].o->count; ++i) {
                    int result = 0;
                    py_issubclass_value(args[0], args[1].o->items[i], line,
                                        &result);
                    if (py_error) return py_none();
                    if (result) return py_bool(1);
                }
                return py_bool(0);
            }
            int result = 0;
            py_issubclass_value(args[0], args[1], line, &result);
            if (py_error) return py_none();
            return py_bool(result);
        }
        case PY_B_OBJECT_NEW: {
            PyValue cls = py_none();
            if (argc >= 1 && args[0].type == PY_T_CLASS) {
                cls = args[0];
            } else if (bound_self != PY_NONE &&
                       bound_self->type == PY_T_CLASS) {
                cls = *bound_self;
            } else if (bound_self != PY_NONE &&
                       bound_self->type == PY_T_SUPER &&
                       bound_self->o->bound_self != PY_NONE &&
                       bound_self->o->bound_self->type == PY_T_CLASS) {
                cls = *bound_self->o->bound_self;
            }
            if (cls.type != PY_T_CLASS) {
                py_set_error("TypeError",
                             "__new__() needs a class argument", line);
                return py_none();
            }
            return py_new_instance(cls.o);
        }
        case PY_B_OBJECT_SETATTR: {
            if (!py_check_argc(name, argc, 3, 3, line)) return py_none();
            if (args[1].type != PY_T_STR) {
                py_set_error("TypeError",
                             "attribute name must be a string", line);
                return py_none();
            }
            py_set_attr_internal(args[0], args[1].o->text,
                                 args[1].o->length, args[2], line);
            return py_none();
        }
        case PY_B_OBJECT_GETATTR: {
            if (!py_check_argc(name, argc, 2, 2, line)) return py_none();
            if (args[1].type != PY_T_STR) {
                py_set_error("TypeError",
                             "attribute name must be a string", line);
                return py_none();
            }
            py_getattribute_guard++;
            PyValue out;
            int ok = py_class_get_attr(args[0], args[1].o->text,
                                       args[1].o->length, line, &out);
            py_getattribute_guard--;
            return ok ? out : py_none();
        }
        case PY_B_NOTIMPLEMENTED:
            py_set_error("TypeError",
                         "'NotImplementedType' object is not callable",
                         line);
            return py_none();
        default:
            py_set_error("TypeError", "unknown class built-in", line);
            return py_none();
    }
}
