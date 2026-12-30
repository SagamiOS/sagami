// tkinter event dispatch and main loop.
#pragma once

static struct PyObj* py_tk_hit(struct PyObj* obj, int x, int y) {
    if (!(obj->gui_state & PY_TK_MAPPED) ||
        (obj->gui_state & PY_TK_DESTROYED)) {
        return PY_NONE;
    }
    if (x < obj->gui_x || y < obj->gui_y || x >= obj->gui_x + obj->gui_w ||
        y >= obj->gui_y + obj->gui_h) {
        return PY_NONE;
    }
    // Later children are on top.
    struct PyObj* found = obj;
    for (struct PyObj* child = obj->gui_first_child; child != PY_NONE;
         child = child->gui_next) {
        struct PyObj* hit = py_tk_hit(child, x, y);
        if (hit != PY_NONE) found = hit;
    }
    return found;
}

static int py_tk_fire_binding(struct PyObj* obj, const char* sequence,
                              PyValue event, int line) {
    for (struct PyObj* target = obj; target != PY_NONE;
         target = target->gui_parent) {
        if (target->gui_bindings == PY_NONE) continue;
        int index = py_dict_find(*target->gui_bindings, py_str(sequence));
        if (index >= 0) {
            py_tk_invoke(target->gui_bindings->o->dict_vals[index], &event, 1,
                         line);
            return 1;
        }
        if (target == py_tk_root) break;
    }
    return 0;
}

static void py_tk_activate(struct PyObj* obj, int line) {
    if (obj == PY_NONE || py_tk_disabled(obj)) return;
    if (obj->gui_kind == PY_TK_CHECK) {
        int checked = !py_tk_var_checked(obj);
        if (checked) obj->gui_state |= PY_TK_CHECKED;
        else obj->gui_state &= ~PY_TK_CHECKED;
        if (obj->gui_variable != PY_NONE &&
            obj->gui_variable->type == PY_T_WIDGET) {
            PyValue on = py_tk_opt_get(obj, "onvalue");
            PyValue off = py_tk_opt_get(obj, "offvalue");
            PyValue value = checked
                                ? (on.type != PY_T_NONE ? on : py_int(1))
                                : (off.type != PY_T_NONE ? off : py_int(0));
            PyValue text = py_to_str(value);
            py_tk_set_var_text(obj->gui_variable->o, text.o->text,
                               text.o->length, line);
        }
    } else if (obj->gui_kind == PY_TK_RADIO) {
        obj->gui_state |= PY_TK_CHECKED;
        if (obj->gui_variable != PY_NONE &&
            obj->gui_variable->type == PY_T_WIDGET) {
            PyValue value = py_tk_opt_get(obj, "value");
            PyValue text = py_to_str(value);
            py_tk_set_var_text(obj->gui_variable->o, text.o->text,
                               text.o->length, line);
        }
    }
    py_tk_dirty = 1;
    if (obj->gui_command != PY_NONE) {
        py_tk_invoke(*obj->gui_command, PY_NONE, 0, line);
    }
}

static void py_tk_scale_from_pointer(struct PyObj* obj, int x, int y,
                                     int line) {
    double from = 0;
    double to = 100;
    PyValue v = py_tk_opt_get(obj, "from_");
    if (py_is_number(v)) from = v.type == PY_T_FLOAT ? v.f : (double)v.i;
    v = py_tk_opt_get(obj, "to");
    if (py_is_number(v)) to = v.type == PY_T_FLOAT ? v.f : (double)v.i;
    double ratio;
    if (py_streq(py_tk_opt_str(obj, "orient", "horizontal"), "vertical")) {
        ratio = obj->gui_h > 16
                    ? (double)(y - obj->gui_y - 8) / (obj->gui_h - 16) : 0;
    } else {
        ratio = obj->gui_w > 16
                    ? (double)(x - obj->gui_x - 8) / (obj->gui_w - 16) : 0;
    }
    if (ratio < 0) ratio = 0;
    if (ratio > 1) ratio = 1;
    double value = from + ratio * (to - from);
    double resolution = 1;
    v = py_tk_opt_get(obj, "resolution");
    if (py_is_number(v)) {
        resolution = v.type == PY_T_FLOAT ? v.f : (double)v.i;
    }
    if (resolution > 0) {
        value = (double)(py_i64)(value / resolution + 0.5) * resolution;
    }
    obj->range_start = (py_i64)value;
    char buffer[32];
    py_tk_format_double(value, buffer, (int)sizeof(buffer));
    if (obj->gui_variable != PY_NONE &&
        obj->gui_variable->type == PY_T_WIDGET) {
        py_tk_set_var_text(obj->gui_variable->o, buffer, py_str_len(buffer),
                           line);
    }
    py_tk_dirty = 1;
    if (obj->gui_command != PY_NONE) {
        PyValue arg = py_str(buffer);
        py_tk_invoke(*obj->gui_command, &arg, 1, line);
    }
}

static int py_tk_focusable(struct PyObj* obj) {
    return obj->gui_kind == PY_TK_ENTRY || obj->gui_kind == PY_TK_TEXT ||
           obj->gui_kind == PY_TK_LISTBOX || obj->gui_kind == PY_TK_BUTTON ||
           obj->gui_kind == PY_TK_CHECK || obj->gui_kind == PY_TK_RADIO ||
           obj->gui_kind == PY_TK_SCALE || obj->gui_kind == PY_TK_CANVAS;
}

static void py_tk_pointer_event(struct PyGuiEvent* event, int line) {
    int x = event->x;
    int y = event->y;
    int buttons = event->buttons;
    int pressed = (buttons & 1) && !(py_tk_pointer_buttons & 1);
    int released = !(buttons & 1) && (py_tk_pointer_buttons & 1);
    int right_pressed = (buttons & 2) && !(py_tk_pointer_buttons & 2);
    py_tk_pointer_x = x;
    py_tk_pointer_y = y;
    py_tk_pointer_buttons = buttons;

    if (py_tk_dialog_kind != 0) {
        if (pressed) {
            int w = 360;
            int h = 150;
            int dx = (py_tk_frame_w - w) / 2;
            int dy = (py_tk_frame_h - h) / 2;
            int button_y = dy + h - 44;
            if (y >= button_y && y < button_y + 30) {
                if (py_tk_dialog_kind == 2 &&
                    x >= dx + w - 196 && x < dx + w - 112) {
                    py_tk_dialog_result = 1;
                    py_tk_dialog_kind = 0;
                } else if (x >= dx + w - 100 && x < dx + w - 16) {
                    py_tk_dialog_result = py_tk_dialog_kind == 2 ? 0 : 1;
                    py_tk_dialog_kind = 0;
                }
                py_tk_dirty = 1;
            }
        }
        return;
    }
    if (py_tk_root == PY_NONE) return;
    struct PyObj* hit = py_tk_hit(py_tk_root, x, y);
    if (hit == PY_NONE) hit = py_tk_root;

    if (py_tk_hover != hit) {
        if (py_tk_hover != PY_NONE) {
            py_tk_hover->gui_state &= ~PY_TK_HOVER;
            PyValue ev = py_tk_make_event(py_tk_hover, x - py_tk_hover->gui_x,
                                          y - py_tk_hover->gui_y, "", 0, 0);
            py_tk_fire_binding(py_tk_hover, "<Leave>", ev, line);
        }
        py_tk_hover = hit;
        hit->gui_state |= PY_TK_HOVER;
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 0);
        py_tk_fire_binding(hit, "<Enter>", ev, line);
        py_tk_dirty = 1;
    }

    if (pressed) {
        if (py_tk_focusable(hit)) py_tk_set_focus(hit);
        py_tk_pressed_widget = hit;
        if (hit->gui_kind == PY_TK_BUTTON || hit->gui_kind == PY_TK_CHECK ||
            hit->gui_kind == PY_TK_RADIO) {
            hit->gui_state |= PY_TK_PRESSED;
        }
        if (hit->gui_kind == PY_TK_CHECK || hit->gui_kind == PY_TK_RADIO) {
            py_tk_activate(hit, line);
        } else if (hit->gui_kind == PY_TK_SCALE && !py_tk_disabled(hit)) {
            py_tk_scale_from_pointer(hit, x, y, line);
        } else if (hit->gui_kind == PY_TK_LISTBOX && !py_tk_disabled(hit)) {
            int index = (y - hit->gui_y - 5) / SAGAMI_FONT_HEIGHT;
            PyValue rows = *hit->gui_items;
            int visible = (hit->gui_h - 10) / SAGAMI_FONT_HEIGHT;
            int start = 0;
            if (hit->gui_cursor >= visible) {
                start = hit->gui_cursor - visible + 1;
            }
            index += start;
            if (index >= 0 && index < rows.o->count) {
                hit->gui_cursor = index;
                py_tk_dirty = 1;
                PyValue ev = py_tk_make_event(hit, x - hit->gui_x,
                                              y - hit->gui_y, "", 0, 1);
                py_tk_fire_binding(hit, "<<ListboxSelect>>", ev, line);
            }
        } else if (hit->gui_kind == PY_TK_ENTRY) {
            int at = (x - hit->gui_x - 7) / SAGAMI_FONT_ADVANCE;
            if (at < 0) at = 0;
            if (at > hit->length) at = hit->length;
            hit->gui_cursor = at;
            py_tk_dirty = 1;
        }
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 1);
        py_tk_fire_binding(hit, "<Button-1>", ev, line);
        py_tk_dirty = 1;
    }
    if (right_pressed) {
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 3);
        py_tk_fire_binding(hit, "<Button-3>", ev, line);
    }
    if (buttons & 1) {
        if (py_tk_pressed_widget != PY_NONE &&
            py_tk_pressed_widget->gui_kind == PY_TK_SCALE &&
            !py_tk_disabled(py_tk_pressed_widget)) {
            py_tk_scale_from_pointer(py_tk_pressed_widget, x, y, line);
        }
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 1);
        py_tk_fire_binding(hit, "<B1-Motion>", ev, line);
    } else if (!pressed && !released) {
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 0);
        py_tk_fire_binding(hit, "<Motion>", ev, line);
    }
    if (released) {
        struct PyObj* target = py_tk_pressed_widget;
        if (target != PY_NONE) {
            target->gui_state &= ~PY_TK_PRESSED;
            if (target->gui_kind == PY_TK_BUTTON && target == hit) {
                py_tk_activate(target, line);
            }
        }
        py_tk_pressed_widget = PY_NONE;
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 1);
        py_tk_fire_binding(hit, "<ButtonRelease-1>", ev, line);
        py_tk_dirty = 1;
    }
}

static void py_tk_key_event(struct PyGuiEvent* event, int line) {
    int code = event->code;
    if (code == 1) { // Ctrl-Q quits the GUI program.
        if (py_tk_root != PY_NONE) py_tk_destroy_widget(py_tk_root, line);
        return;
    }
    if (py_tk_dialog_kind != 0) {
        if (code == 7 || code == 10) {
            py_tk_dialog_result = py_tk_dialog_kind == 2 ? 0 : 1;
            py_tk_dialog_kind = 0;
            py_tk_dirty = 1;
        }
        return;
    }
    struct PyObj* target = py_tk_focus != PY_NONE ? py_tk_focus : py_tk_root;
    if (target == PY_NONE) return;
    char ch = py_tk_key_char(code);
    char name_buffer[4];
    const char* keysym = py_tk_key_name(code, name_buffer);
    PyValue ev = py_tk_make_event(target, 0, 0, keysym, ch, 0);
    char sequence[32];
    int pos = 0;
    sequence[pos++] = '<';
    for (int i = 0; keysym[i] != '\0' && pos < 28; ++i) {
        sequence[pos++] = keysym[i];
    }
    sequence[pos++] = '>';
    sequence[pos] = '\0';
    int handled = py_tk_fire_binding(target, sequence, ev, line);
    if (!handled) handled = py_tk_fire_binding(target, "<KeyPress>", ev, line);
    if (!handled) handled = py_tk_fire_binding(target, "<Key>", ev, line);
    if (py_error) return;

    if (target->gui_kind == PY_TK_ENTRY && !py_tk_disabled(target)) {
        if (code == 9) { // Backspace
            if (target->gui_cursor > 0) {
                int at = target->gui_cursor - 1;
                char* buffer = (char*)py_alloc(target->length + 1);
                int p = 0;
                for (int i = 0; i < target->length; ++i) {
                    if (i != at) buffer[p++] = target->text[i];
                }
                buffer[p] = '\0';
                target->gui_cursor = at;
                py_tk_entry_set_text(target, buffer, target->length - 1);
            }
        } else if (code == 5) { // Left
            if (target->gui_cursor > 0) --target->gui_cursor;
            py_tk_dirty = 1;
        } else if (code == 6) { // Right
            if (target->gui_cursor < target->length) ++target->gui_cursor;
            py_tk_dirty = 1;
        } else if (ch >= ' ' && ch <= '~') {
            int at = target->gui_cursor;
            char* buffer = (char*)py_alloc(target->length + 2);
            int p = 0;
            for (int i = 0; i < at; ++i) buffer[p++] = target->text[i];
            buffer[p++] = ch;
            for (int i = at; i < target->length; ++i) {
                buffer[p++] = target->text[i];
            }
            buffer[p] = '\0';
            target->gui_cursor = at + 1;
            py_tk_entry_set_text(target, buffer, target->length + 1);
        }
    } else if (target->gui_kind == PY_TK_TEXT && !py_tk_disabled(target)) {
        char insert = code == 7 ? '\n' : ch;
        if (code == 9) {
            if (target->length > 0) {
                py_tk_entry_set_text(target, target->text,
                                     target->length - 1);
            }
        } else if (insert == '\n' || (insert >= ' ' && insert <= '~')) {
            char* buffer = (char*)py_alloc(target->length + 2);
            for (int i = 0; i < target->length; ++i) {
                buffer[i] = target->text[i];
            }
            buffer[target->length] = insert;
            buffer[target->length + 1] = '\0';
            py_tk_entry_set_text(target, buffer, target->length + 1);
        }
    } else if (target->gui_kind == PY_TK_LISTBOX) {
        PyValue rows = *target->gui_items;
        if (code == 4 && target->gui_cursor + 1 < rows.o->count) {
            ++target->gui_cursor;
            py_tk_dirty = 1;
            py_tk_fire_binding(target, "<<ListboxSelect>>", ev, line);
        } else if (code == 3 && target->gui_cursor > 0) {
            --target->gui_cursor;
            py_tk_dirty = 1;
            py_tk_fire_binding(target, "<<ListboxSelect>>", ev, line);
        }
    } else if ((target->gui_kind == PY_TK_BUTTON ||
                target->gui_kind == PY_TK_CHECK ||
                target->gui_kind == PY_TK_RADIO) &&
               (code == 7 || code == 8)) {
        py_tk_activate(target, line);
    }
}

static void py_tk_pump(int line) {
    if (py_tk_root == PY_NONE) return;
    if (!py_tk_ensure_window(line)) return;
    if (py_platform != PY_NONE && py_platform->gui_poll != PY_NONE) {
        struct PyGuiEvent event;
        int guard = 0;
        while (guard++ < 64 &&
               py_platform->gui_poll(py_platform->ctx, &event)) {
            if (event.type == 3) {
                py_tk_pointer_event(&event, line);
            } else if (event.type == 1) {
                py_tk_key_event(&event, line);
            }
            if (py_error || py_tk_root == PY_NONE) return;
        }
    }
    py_tk_run_timers(line);
    if (py_error) return;
    if (py_tk_dirty) py_tk_redraw();
}

static void py_tk_mainloop(int line) {
    if (py_tk_root == PY_NONE) {
        py_set_error("TclError", "no root window", line);
        return;
    }
    if (!py_tk_ensure_window(line)) return;
    py_tk_running = 1;
    py_tk_redraw();
    while (py_tk_running && py_tk_root != PY_NONE && !py_error) {
        py_tk_pump(line);
        if (py_error) break;
        if (py_platform != PY_NONE && py_platform->sleep_ms != PY_NONE) {
            py_platform->sleep_ms(py_platform->ctx, 16);
        }
        py_tk_elapsed_ms += 16;
    }
    py_tk_running = 0;
}

static PyValue py_tk_dialog(const char* name, PyValue* args, int argc,
                            struct PyName* kw_names, PyValue* kw_values,
                            int kw_count, int line) {
    (void)kw_names;
    (void)kw_values;
    (void)kw_count;
    if (py_tk_root == PY_NONE) {
        py_set_error("TclError", "messagebox needs a root window", line);
        return py_none();
    }
    if (!py_tk_ensure_window(line)) return py_none();
    const char* title = argc > 0 && args[0].type == PY_T_STR
                            ? args[0].o->text : "";
    const char* text = argc > 1 && args[1].type == PY_T_STR
                           ? args[1].o->text : title;
    py_copy(py_tk_dialog_title, title, (int)sizeof(py_tk_dialog_title));
    py_copy(py_tk_dialog_text, text, (int)sizeof(py_tk_dialog_text));
    py_tk_dialog_kind = (py_streq(name, "askyesno") ||
                         py_streq(name, "askokcancel")) ? 2 : 1;
    py_tk_dialog_result = 0;
    py_tk_dirty = 1;
    py_tk_redraw();
    while (py_tk_dialog_kind != 0 && py_tk_root != PY_NONE && !py_error) {
        py_tk_pump(line);
        if (py_platform != PY_NONE && py_platform->sleep_ms != PY_NONE) {
            py_platform->sleep_ms(py_platform->ctx, 16);
        }
        py_tk_elapsed_ms += 16;
    }
    py_tk_dirty = 1;
    if (py_tk_root != PY_NONE) py_tk_redraw();
    if (py_tk_dialog_kind == 0 &&
        (py_streq(name, "askyesno") || py_streq(name, "askokcancel"))) {
        return py_bool(py_tk_dialog_result);
    }
    return py_str("ok");
}
