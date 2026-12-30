// Standard-library and extra GUI library shims for the SagamiOS
// Python subset. Original Python-level implementations
// (stdlib_shim.py / gui_shim.py, embedded by
// tools/regen_shim_sources.py) executed lazily on first import into
// their own namespace. Each shim publishes a dict of modules:
// _MODULES (json, re, collections, ...) and _GUI_MODULES (pygame,
// customtkinter, wx, PySimpleGUI, dearpygui, kivy). Module values
// are dicts or namespace objects; attribute lookup reads through
// them, and a dict value whose key is a submodule name resolves to
// that submodule. See README.md for the supported range.
#pragma once

#include "py_stdlib_source.h"
#include "py_gui_source.h"

static struct PyEnv* py_stdlib_env;
static struct PyEnv* py_gui_env;

static void py_shims_reset(void) {
    py_stdlib_env = PY_NONE;
    py_gui_env = PY_NONE;
}

static const char* const py_stdlib_modules[] = {
    "json", "re", "collections", "itertools", "functools", "datetime",
    "pathlib", "csv", "urllib", "urllib.parse", "urllib.request",
    "urllib.error", "textwrap", "statistics", "heapq", "bisect",
    "base64", "binascii", "hashlib", "copy", "operator", "io",
    "enum", "dataclasses", "typing",
};

static const char* const py_gui_modules[] = {
    "pygame", "pygame.display", "pygame.event", "pygame.draw",
    "pygame.font", "pygame.time", "pygame.key", "pygame.mouse",
    "pygame.locals", "customtkinter", "wx", "PySimpleGUI",
    "dearpygui", "dearpygui.dearpygui", "kivy", "kivy.app",
    "kivy.uix.widget", "kivy.uix.label", "kivy.uix.button",
    "kivy.uix.textinput", "kivy.uix.boxlayout", "kivy.clock",
    "kivy.core.window",
};

static int py_shim_name_in(const char* const* table, int count,
                           const char* name) {
    for (int i = 0; i < count; ++i) {
        if (py_streq(name, table[i])) return 1;
    }
    return 0;
}

static int py_shim_is_module(const char* name) {
    return py_shim_name_in(
               py_stdlib_modules,
               (int)(sizeof(py_stdlib_modules) /
                     sizeof(py_stdlib_modules[0])),
               name) ||
           py_shim_name_in(py_gui_modules,
                           (int)(sizeof(py_gui_modules) /
                                 sizeof(py_gui_modules[0])),
                           name);
}

static int py_shim_ensure_loaded(int gui) {
    struct PyEnv** slot = gui ? &py_gui_env : &py_stdlib_env;
    if (*slot != PY_NONE) return 1;
    struct PyEnv* env = py_env_new(py_global_env, 0);
    env->global_env = env; // shim globals stay in the shim namespace
    struct PyNode* module = py_parse_module(
        gui ? py_gui_shim_source : py_stdlib_shim_source);
    if (module == PY_NONE) return 0;
    py_exec_stmt(module, env);
    if (py_error) return 0;
    *slot = env;
    return 1;
}

// Look up `name` inside a shim module value (dict or namespace).
static int py_shim_lookup_in(PyValue container, const char* name,
                             int length, PyValue* out) {
    if (container.type == PY_T_DICT && container.o != PY_NONE) {
        for (int i = 0; i < container.o->count; ++i) {
            PyValue key = container.o->items[i];
            if (key.type == PY_T_STR && key.o->length == length &&
                py_slice_eq(name, length, key.o->text)) {
                *out = container.o->dict_vals[i];
                return 1;
            }
        }
        return 0;
    }
    if (container.type == PY_T_INSTANCE ||
        container.type == PY_T_CLASS) {
        return py_class_get_attr(container, name, length, 0, out);
    }
    return 0;
}

static PyValue py_shim_module_constant(const char* module,
                                       const char* name, int length,
                                       int* found) {
    *found = 0;
    int gui = py_shim_name_in(
        py_gui_modules,
        (int)(sizeof(py_gui_modules) / sizeof(py_gui_modules[0])),
        module);
    if (!gui &&
        !py_shim_name_in(
            py_stdlib_modules,
            (int)(sizeof(py_stdlib_modules) /
                  sizeof(py_stdlib_modules[0])),
            module)) {
        return py_none();
    }
    if (!py_shim_ensure_loaded(gui)) {
        *found = 1;
        return py_none();
    }
    struct PyEnv* env = gui ? py_gui_env : py_stdlib_env;
    PyValue modules;
    const char* table_name = gui ? "_GUI_MODULES" : "_MODULES";
    if (!py_env_lookup(env, table_name, py_str_len(table_name),
                       &modules)) {
        return py_none();
    }
    PyValue container;
    if (!py_shim_lookup_in(modules, module, py_str_len(module),
                           &container)) {
        return py_none();
    }
    // Submodule access: urllib.parse, pygame.display, kivy.app...
    // Checked before the container dict, whose submodule entries
    // are plain dicts that would not resolve further attributes.
    char full[48];
    int pos = 0;
    for (int i = 0; module[i] != '\0' && pos < 46; ++i) {
        full[pos++] = module[i];
    }
    full[pos++] = '.';
    for (int i = 0; i < length && pos < 47; ++i) full[pos++] = name[i];
    full[pos] = '\0';
    if (py_shim_is_module(full)) {
        *found = 1;
        return py_make_module(full, pos, 0);
    }
    PyValue value;
    if (py_shim_lookup_in(container, name, length, &value)) {
        *found = 1;
        return value;
    }
    py_clear_error();
    return py_none();
}

static int py_shim_star_import(const char* module, struct PyEnv* env,
                               int line) {
    if (!py_shim_is_module(module)) return 0;
    int gui = py_shim_name_in(
        py_gui_modules,
        (int)(sizeof(py_gui_modules) / sizeof(py_gui_modules[0])),
        module);
    if (!py_shim_ensure_loaded(gui)) return 0;
    struct PyEnv* shim_env = gui ? py_gui_env : py_stdlib_env;
    PyValue modules;
    const char* table_name = gui ? "_GUI_MODULES" : "_MODULES";
    if (!py_env_lookup(shim_env, table_name, py_str_len(table_name),
                       &modules)) {
        return 0;
    }
    PyValue container;
    if (!py_shim_lookup_in(modules, module, py_str_len(module),
                           &container)) {
        return 0;
    }
    if (container.type != PY_T_DICT || container.o == PY_NONE) {
        return 0;
    }
    (void)line;
    for (int i = 0; i < container.o->count; ++i) {
        PyValue key = container.o->items[i];
        if (key.type == PY_T_STR && key.o->length > 0 &&
            key.o->text[0] != '_') {
            py_env_assign(env, key.o->text, key.o->length,
                          container.o->dict_vals[i]);
        }
    }
    return 1;
}
