// tkinter event dispatch and main loop.
//
// Pointer input is routed top-down: modal dialog, open menus,
// toplevel windows (front to back, including their titlebar,
// menubar and resize grip), then the root window. A grab restricts
// delivery to the grabbing subtree, as in Tk.
#pragma once

static struct PyObj* py_tk_hit(struct PyObj* obj, int x, int y) {
    if (!(obj->gui_state & PY_TK_MAPPED) ||
        (obj->gui_state & PY_TK_DESTROYED) ||
        (obj->gui_state & PY_TK_WITHDRAWN)) {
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
        if (!py_tk_is_layout_child(child)) continue;
        struct PyObj* hit = py_tk_hit(child, x, y);
        if (hit != PY_NONE) found = hit;
    }
    return found;
}

// Frontmost widget at a point, and its window.
static struct PyObj* py_tk_topmost_at(int x, int y,
                                      struct PyObj** window_out) {
    struct PyObj* windows[PY_TK_MAX_TOPLEVELS];
    int count = py_tk_collect_toplevels(windows);
    for (int i = count - 1; i >= 0; --i) {
        struct PyObj* win = windows[i];
        if (!py_tk_window_visible(win)) continue;
        if (x >= win->gui_x && y >= win->gui_y &&
            x < win->gui_x + win->gui_w && y < win->gui_y + win->gui_h) {
            *window_out = win;
            struct PyObj* hit = py_tk_hit(win, x, y);
            return hit != PY_NONE ? hit : win;
        }
    }
    *window_out = py_tk_root;
    if (py_tk_root == PY_NONE) return PY_NONE;
    struct PyObj* hit = py_tk_hit(py_tk_root, x, y);
    return hit != PY_NONE ? hit : py_tk_root;
}

static int py_tk_grab_allows(struct PyObj* hit) {
    if (py_tk_grab_widget == PY_NONE) return 1;
    if (hit == PY_NONE) return 0;
    if (py_tk_is_descendant(hit, py_tk_grab_widget)) return 1;
    // Menus belonging to the grab window still work.
    struct PyObj* grab_window = py_tk_window_of(py_tk_grab_widget);
    return py_tk_is_window(py_tk_grab_widget) &&
           py_tk_window_of(hit) == grab_window;
}

static int py_tk_fire_binding(struct PyObj* obj, const char* sequence,
                              PyValue event, int line) {
    for (struct PyObj* target = obj; target != PY_NONE;
         target = target->gui_parent) {
        if (target->gui_bindings == PY_NONE) continue;
        int index = py_tk_dict_find_cstr(*target->gui_bindings, sequence);
        if (index >= 0) {
            PyValue handler = target->gui_bindings->o->dict_vals[index];
            if (handler.type == PY_T_FUNC || handler.type == PY_T_BUILTIN) {
                py_tk_invoke(handler, &event, 1, line);
                return 1;
            }
        }
        if (target == py_tk_root) break;
    }
    // bind_all handlers live on the root.
    if (obj != py_tk_root && py_tk_root != PY_NONE &&
        py_tk_root->gui_bindings != PY_NONE) {
        int index =
            py_tk_dict_find_cstr(*py_tk_root->gui_bindings, sequence);
        if (index >= 0) {
            PyValue handler =
                py_tk_root->gui_bindings->o->dict_vals[index];
            if (handler.type == PY_T_FUNC || handler.type == PY_T_BUILTIN) {
                py_tk_invoke(handler, &event, 1, line);
                return 1;
            }
        }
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
           obj->gui_kind == PY_TK_SCALE || obj->gui_kind == PY_TK_CANVAS ||
           obj->gui_kind == PY_TK_SCROLLBAR;
}

// ---- menus ----
// Menubar entry index at a point in a window, or -1. entry_x (when
// given) receives the entry's left edge.
static int py_tk_menubar_entry_at(struct PyObj* window, int x, int y,
                                  int* entry_x) {
    struct PyObj* menu = py_tk_menubar_of(window);
    if (menu == PY_NONE) return -1;
    int bar_y = window->gui_y + py_tk_titlebar_h(window);
    if (y < bar_y || y >= bar_y + PY_TK_MENUBAR_H) return -1;
    int cursor = window->gui_x + 4;
    for (int i = 0; i < py_tk_menu_count(menu); ++i) {
        int entry_w = py_tk_menubar_entry_w(py_tk_menu_item(menu, i));
        if (x >= cursor && x < cursor + entry_w) {
            if (entry_x != PY_NONE) *entry_x = cursor;
            return i;
        }
        cursor += entry_w;
    }
    return -1;
}

static void py_tk_open_dropdown(int level, struct PyObj* menu,
                                struct PyObj* window, int x, int y) {
    if (level < 0 || level >= PY_TK_MAX_OPEN_MENUS || menu == PY_NONE) {
        return;
    }
    int w = 0;
    int h = 0;
    py_tk_menu_size(menu, &w, &h);
    if (py_tk_frame_w > 0 && x + w > py_tk_frame_w) {
        x = py_tk_frame_w - w;
    }
    if (py_tk_frame_h > 0 && y + h > py_tk_frame_h) {
        y = py_tk_frame_h - h;
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    py_tk_open_menus[level].menu = menu;
    py_tk_open_menus[level].window = window;
    py_tk_open_menus[level].x = x;
    py_tk_open_menus[level].y = y;
    py_tk_open_menus[level].w = w;
    py_tk_open_menus[level].h = h;
    py_tk_open_menus[level].highlight = -1;
    py_tk_open_menu_count = level + 1;
    py_tk_dirty = 1;
}

// Open the cascade submenu for an item in an open dropdown.
static void py_tk_open_cascade(int level, int index) {
    if (level < 0 || level >= py_tk_open_menu_count) return;
    struct PyTkOpenMenu* open = &py_tk_open_menus[level];
    if (index < 0 || index >= py_tk_menu_count(open->menu)) return;
    PyValue item = py_tk_menu_item(open->menu, index);
    if (!py_streq(py_tk_menu_item_type(item), "cascade") ||
        item.o->count <= 3 || item.o->items[3].type != PY_T_WIDGET ||
        item.o->items[3].o->gui_kind != PY_TK_MENU) {
        py_tk_close_menus(level + 1);
        return;
    }
    int item_y = open->y + py_tk_menu_item_y(open->menu, index);
    py_tk_open_dropdown(level + 1, item.o->items[3].o, open->window,
                        open->x + open->w - 2, item_y - 2);
}

// Handle a pointer event against menubars/open menus. Returns 1 when
// the event was consumed by menu handling.
static int py_tk_menu_pointer(int x, int y, int pressed, int released,
                              int buttons, int line) {
    struct PyObj* window = PY_NONE;
    struct PyObj* hit = py_tk_topmost_at(x, y, &window);
    (void)hit;
    int entry_x = 0;
    int entry = window != PY_NONE
                    ? py_tk_menubar_entry_at(window, x, y, &entry_x) : -1;

    if (pressed && entry >= 0 && window != PY_NONE) {
        struct PyObj* menu = py_tk_menubar_of(window);
        PyValue item = py_tk_menu_item(menu, entry);
        const char* type = py_tk_menu_item_type(item);
        if (py_tk_open_menu_count > 0 &&
            py_tk_open_menus[0].window == window &&
            py_tk_menu_bar_index == entry) {
            py_tk_close_menus(0);
            return 1;
        }
        py_tk_close_menus(0);
        if (py_streq(type, "cascade") && item.o->count > 3 &&
            item.o->items[3].type == PY_T_WIDGET &&
            item.o->items[3].o->gui_kind == PY_TK_MENU) {
            py_tk_menu_bar_index = entry;
            int bar_y = window->gui_y + py_tk_titlebar_h(window);
            py_tk_open_dropdown(0, item.o->items[3].o, window, entry_x,
                                bar_y + PY_TK_MENUBAR_H);
            py_tk_raise_window(window);
        } else if (!py_streq(type, "separator")) {
            py_tk_menu_invoke_item(menu, entry, line);
        }
        return 1;
    }

    if (py_tk_open_menu_count == 0) return 0;

    // Hovering another menubar entry switches the open menu.
    if (!pressed && !released && entry >= 0 && window != PY_NONE &&
        py_tk_open_menus[0].window == window &&
        py_tk_menu_bar_index >= 0 && entry != py_tk_menu_bar_index) {
        struct PyObj* menu = py_tk_menubar_of(window);
        PyValue item = py_tk_menu_item(menu, entry);
        if (py_streq(py_tk_menu_item_type(item), "cascade") &&
            item.o->count > 3 && item.o->items[3].type == PY_T_WIDGET &&
            item.o->items[3].o->gui_kind == PY_TK_MENU) {
            py_tk_menu_bar_index = entry;
            int bar_y = window->gui_y + py_tk_titlebar_h(window);
            py_tk_open_dropdown(0, item.o->items[3].o, window, entry_x,
                                bar_y + PY_TK_MENUBAR_H);
            return 1;
        }
    }

    // Deepest open dropdown containing the point.
    int level = -1;
    int index = -1;
    for (int i = py_tk_open_menu_count - 1; i >= 0; --i) {
        struct PyTkOpenMenu* open = &py_tk_open_menus[i];
        if (x >= open->x && y >= open->y && x < open->x + open->w &&
            y < open->y + open->h) {
            level = i;
            index = py_tk_menu_item_at(open->menu, y - open->y);
            break;
        }
    }
    if (level >= 0) {
        py_tk_open_menus[level].highlight = index;
        py_tk_dirty = 1;
        if (index >= 0) {
            PyValue item =
                py_tk_menu_item(py_tk_open_menus[level].menu, index);
            if (py_streq(py_tk_menu_item_type(item), "cascade")) {
                if (!(buttons & 1) || pressed) {
                    py_tk_open_cascade(level, index);
                }
            } else if (!pressed && !released) {
                py_tk_close_menus(level + 1);
            }
        }
        if (pressed) {
            py_tk_menu_pressed_level = level;
            py_tk_menu_pressed_index = index;
            return 1;
        }
        if (released) {
            int was_level = py_tk_menu_pressed_level;
            int was_index = py_tk_menu_pressed_index;
            py_tk_menu_pressed_level = -1;
            py_tk_menu_pressed_index = -1;
            if (was_level == level && was_index == index && index >= 0) {
                PyValue item =
                    py_tk_menu_item(py_tk_open_menus[level].menu, index);
                const char* type = py_tk_menu_item_type(item);
                if (!py_streq(type, "cascade") &&
                    !py_streq(type, "separator")) {
                    struct PyObj* menu = py_tk_open_menus[level].menu;
                    py_tk_close_menus(0);
                    py_tk_menu_invoke_item(menu, index, line);
                }
            }
            return 1;
        }
        return 1; // motion over an open menu is consumed
    }

    if (pressed) {
        // Click outside closes the menu and is consumed (menu grab).
        py_tk_close_menus(0);
        return 1;
    }
    if (released && py_tk_menu_pressed_level >= 0) {
        py_tk_close_menus(0);
        return 1;
    }
    return 0;
}

// ---- scrollbar pointer handling ----
static double py_tk_scrollbar_fraction_at(struct PyObj* obj, int x, int y,
                                          int grab_offset) {
    int vertical = !py_streq(py_tk_opt_str(obj, "orient", "vertical"),
                             "horizontal");
    double first = py_tk_opt_double(obj, "_first", 0);
    double last = py_tk_opt_double(obj, "_last", 1);
    double size = last - first;
    int extent = vertical ? obj->gui_h : obj->gui_w;
    int track = extent - 28;
    if (track < 8) track = 8;
    int along = vertical ? y - obj->gui_y : x - obj->gui_x;
    double fraction =
        (double)(along - 14 - grab_offset) / (double)track;
    if (fraction < 0) fraction = 0;
    if (fraction > 1.0 - size) fraction = 1.0 - size;
    if (fraction < 0) fraction = 0;
    return fraction;
}

static void py_tk_scrollbar_press(struct PyObj* obj, int x, int y,
                                  int line) {
    int vertical = !py_streq(py_tk_opt_str(obj, "orient", "vertical"),
                             "horizontal");
    int along = vertical ? y - obj->gui_y : x - obj->gui_x;
    int extent = vertical ? obj->gui_h : obj->gui_w;
    int tx = 0, ty = 0, tw = 0, th = 0;
    py_tk_scrollbar_thumb(obj, &tx, &ty, &tw, &th);
    int thumb_start = vertical ? ty - obj->gui_y : tx - obj->gui_x;
    int thumb_end = thumb_start + (vertical ? th : tw);
    obj->gui_state |= PY_TK_PRESSED;
    if (along < 14) {
        py_tk_scrollbar_command(obj, "scroll", -1, "units", line);
    } else if (along >= extent - 14) {
        py_tk_scrollbar_command(obj, "scroll", 1, "units", line);
    } else if (along >= thumb_start && along < thumb_end) {
        py_tk_drag_widget = obj;
        py_tk_drag_mode = 3;
        py_tk_drag_offset_x = along - thumb_start;
        py_tk_drag_offset_y = along - thumb_start;
    } else if (along < thumb_start) {
        py_tk_scrollbar_command(obj, "scroll", -1, "pages", line);
    } else {
        py_tk_scrollbar_command(obj, "scroll", 1, "pages", line);
    }
    py_tk_dirty = 1;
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

    // Dragging a toplevel / resizing / scrollbar thumb.
    if (py_tk_drag_mode != 0 && py_tk_drag_widget != PY_NONE) {
        struct PyObj* drag = py_tk_drag_widget;
        if (buttons & 1) {
            if (py_tk_drag_mode == 1) {
                int nx = x - py_tk_drag_offset_x;
                int ny = y - py_tk_drag_offset_y;
                if (nx < 0) nx = 0;
                if (ny < 0) ny = 0;
                if (py_tk_frame_w > 0 && nx > py_tk_frame_w - 60) {
                    nx = py_tk_frame_w - 60;
                }
                if (py_tk_frame_h > 0 &&
                    ny > py_tk_frame_h - PY_TK_TITLEBAR_H) {
                    ny = py_tk_frame_h - PY_TK_TITLEBAR_H;
                }
                py_tk_opt_set(drag, "_geo_x", py_int(nx));
                py_tk_opt_set(drag, "_geo_y", py_int(ny));
                py_tk_opt_set(drag, "_geo_from_right", py_int(0));
                py_tk_opt_set(drag, "_geo_from_bottom", py_int(0));
                py_tk_dirty = 1;
            } else if (py_tk_drag_mode == 2) {
                int nw = x - drag->gui_x + py_tk_drag_offset_x;
                int nh = y - drag->gui_y + py_tk_drag_offset_y;
                if (py_tk_opt_int(drag, "_resizable_w", 1)) {
                    if (nw < 120) nw = 120;
                    py_tk_opt_set(drag, "_geo_w", py_int(nw));
                }
                if (py_tk_opt_int(drag, "_resizable_h", 1)) {
                    if (nh < 80) nh = 80;
                    py_tk_opt_set(drag, "_geo_h", py_int(nh));
                }
                py_tk_dirty = 1;
            } else if (py_tk_drag_mode == 3) {
                double fraction = py_tk_scrollbar_fraction_at(
                    drag, x, y, py_tk_drag_offset_x);
                py_tk_scrollbar_command(drag, "moveto", fraction, "",
                                        line);
                py_tk_dirty = 1;
            }
            return;
        }
        if (released) {
            drag->gui_state &= ~PY_TK_PRESSED;
            py_tk_drag_widget = PY_NONE;
            py_tk_drag_mode = 0;
            py_tk_press_consumed = 0;
            py_tk_dirty = 1;
            return;
        }
    }

    if (py_tk_menu_pointer(x, y, pressed, released, buttons, line)) {
        if (pressed) py_tk_press_consumed = 1;
        if (released) py_tk_press_consumed = 0;
        py_tk_dirty = 1;
        return;
    }
    if (py_tk_press_consumed) {
        if (released) py_tk_press_consumed = 0;
        return;
    }

    struct PyObj* window = PY_NONE;
    struct PyObj* hit = py_tk_topmost_at(x, y, &window);
    if (hit == PY_NONE) hit = py_tk_root;
    if (window == PY_NONE) window = py_tk_root;

    if (pressed && !py_tk_grab_allows(hit)) {
        py_tk_press_consumed = 1;
        return;
    }

    if (py_tk_hover != hit) {
        if (py_tk_hover != PY_NONE &&
            !(py_tk_hover->gui_state & PY_TK_DESTROYED)) {
            py_tk_hover->gui_state &= ~PY_TK_HOVER;
            PyValue ev = py_tk_make_event(py_tk_hover,
                                          x - py_tk_hover->gui_x,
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
        // Raise the window that was clicked.
        if (window->gui_kind == PY_TK_TOPLEVEL) {
            py_tk_raise_window(window);
        } else {
            py_tk_active_window = window;
        }
        // Toplevel chrome: close box, titlebar drag, resize grip.
        if (window->gui_kind == PY_TK_TOPLEVEL && hit == window) {
            int title_h = py_tk_titlebar_h(window);
            if (title_h > 0 && y < window->gui_y + title_h) {
                int close_x = window->gui_x + window->gui_w - 26;
                if (x >= close_x && x < close_x + 20 &&
                    y >= window->gui_y + 4 &&
                    y < window->gui_y + title_h - 4) {
                    PyValue handler =
                        py_tk_opt_get(window, "_protocol_WM_DELETE_WINDOW");
                    py_tk_press_consumed = 1;
                    if (handler.type == PY_T_FUNC ||
                        handler.type == PY_T_BUILTIN) {
                        py_tk_invoke(handler, PY_NONE, 0, line);
                    } else {
                        py_tk_destroy_widget(window, line);
                    }
                    py_tk_dirty = 1;
                    return;
                }
                py_tk_drag_widget = window;
                py_tk_drag_mode = 1;
                py_tk_drag_offset_x = x - window->gui_x;
                py_tk_drag_offset_y = y - window->gui_y;
                py_tk_press_consumed = 1;
                return;
            }
            if (x >= window->gui_x + window->gui_w - 14 &&
                y >= window->gui_y + window->gui_h - 14 &&
                (py_tk_opt_int(window, "_resizable_w", 1) ||
                 py_tk_opt_int(window, "_resizable_h", 1))) {
                py_tk_drag_widget = window;
                py_tk_drag_mode = 2;
                py_tk_drag_offset_x =
                    window->gui_x + window->gui_w - x;
                py_tk_drag_offset_y =
                    window->gui_y + window->gui_h - y;
                py_tk_press_consumed = 1;
                return;
            }
        }
        if (py_tk_focusable(hit) && !py_tk_disabled(hit)) {
            py_tk_set_focus(hit);
        }
        py_tk_pressed_widget = hit;
        if ((hit->gui_kind == PY_TK_BUTTON ||
             hit->gui_kind == PY_TK_CHECK ||
             hit->gui_kind == PY_TK_RADIO) &&
            !py_tk_disabled(hit)) {
            hit->gui_state |= PY_TK_PRESSED;
        }
        if (hit->gui_kind == PY_TK_CHECK || hit->gui_kind == PY_TK_RADIO) {
            py_tk_activate(hit, line);
        } else if (hit->gui_kind == PY_TK_SCALE && !py_tk_disabled(hit)) {
            py_tk_scale_from_pointer(hit, x, y, line);
        } else if (hit->gui_kind == PY_TK_SCROLLBAR &&
                   !py_tk_disabled(hit)) {
            py_tk_scrollbar_press(hit, x, y, line);
            if (py_tk_drag_mode == 3) py_tk_press_consumed = 1;
        } else if (hit->gui_kind == PY_TK_LISTBOX && !py_tk_disabled(hit)) {
            int total = 1, visible = 1, start = 0;
            py_tk_view_metrics(hit, 1, &total, &visible, &start);
            int index = start + (y - hit->gui_y - 5) / SAGAMI_FONT_HEIGHT;
            PyValue rows = *hit->gui_items;
            if (index >= 0 && index < rows.o->count) {
                hit->gui_cursor = index;
                py_tk_dirty = 1;
                PyValue ev = py_tk_make_event(hit, x - hit->gui_x,
                                              y - hit->gui_y, "", 0, 1);
                py_tk_fire_binding(hit, "<<ListboxSelect>>", ev, line);
            }
        } else if (hit->gui_kind == PY_TK_ENTRY) {
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(hit, 0, &total, &visible, &offset);
            int at = offset + (x - hit->gui_x - 7) / SAGAMI_FONT_ADVANCE;
            if (at < 0) at = 0;
            if (at > hit->length) at = hit->length;
            hit->gui_cursor = at;
            py_tk_dirty = 1;
        } else if (hit->gui_kind == PY_TK_TEXT) {
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(hit, 1, &total, &visible, &offset);
            int total_x = 1, visible_x = 1, offset_x = 0;
            py_tk_view_metrics(hit, 0, &total_x, &visible_x, &offset_x);
            int target_line =
                offset + (y - hit->gui_y - 6) / SAGAMI_FONT_HEIGHT;
            int target_col =
                offset_x + (x - hit->gui_x - 7) / SAGAMI_FONT_ADVANCE;
            if (target_line < 0) target_line = 0;
            if (target_col < 0) target_col = 0;
            const char* body = hit->text != PY_NONE ? hit->text : "";
            int line_no = 0;
            int i = 0;
            while (i < hit->length && line_no < target_line) {
                if (body[i] == '\n') ++line_no;
                ++i;
            }
            int col = 0;
            while (i < hit->length && col < target_col && body[i] != '\n') {
                ++i;
                ++col;
            }
            hit->gui_cursor = i;
            py_tk_dirty = 1;
        }
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 1);
        py_tk_fire_binding(hit, "<Button-1>", ev, line);
        py_tk_dirty = 1;
    }
    if (right_pressed && py_tk_grab_allows(hit)) {
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 3);
        py_tk_fire_binding(hit, "<Button-3>", ev, line);
    }
    if (buttons & 1) {
        // Button feel: dragging off a pressed button pops it back up,
        // dragging back on sinks it again (release outside cancels).
        if (!pressed && py_tk_pressed_widget != PY_NONE &&
            (py_tk_pressed_widget->gui_kind == PY_TK_BUTTON ||
             py_tk_pressed_widget->gui_kind == PY_TK_CHECK ||
             py_tk_pressed_widget->gui_kind == PY_TK_RADIO) &&
            !py_tk_disabled(py_tk_pressed_widget)) {
            if (hit == py_tk_pressed_widget) {
                py_tk_pressed_widget->gui_state |= PY_TK_PRESSED;
            } else {
                py_tk_pressed_widget->gui_state &= ~PY_TK_PRESSED;
            }
            py_tk_dirty = 1;
        }
        if (!pressed && py_tk_pressed_widget != PY_NONE &&
            py_tk_pressed_widget->gui_kind == PY_TK_SCALE &&
            !py_tk_disabled(py_tk_pressed_widget)) {
            py_tk_scale_from_pointer(py_tk_pressed_widget, x, y, line);
        }
        if (!pressed) {
            PyValue ev = py_tk_make_event(hit, x - hit->gui_x,
                                          y - hit->gui_y, "", 0, 1);
            py_tk_fire_binding(hit, "<B1-Motion>", ev, line);
        }
    } else if (!pressed && !released) {
        PyValue ev = py_tk_make_event(hit, x - hit->gui_x, y - hit->gui_y,
                                      "", 0, 0);
        py_tk_fire_binding(hit, "<Motion>", ev, line);
        py_tk_dirty = 1;
    }
    if (released) {
        struct PyObj* target = py_tk_pressed_widget;
        if (target != PY_NONE) {
            target->gui_state &= ~PY_TK_PRESSED;
            if (target->gui_kind == PY_TK_BUTTON && target == hit &&
                py_tk_grab_allows(hit)) {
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

// Keyboard navigation while a menu is open. Returns 1 when consumed.
static int py_tk_menu_key(int code, int line) {
    if (py_tk_open_menu_count == 0) return 0;
    int level = py_tk_open_menu_count - 1;
    struct PyTkOpenMenu* open = &py_tk_open_menus[level];
    int count = py_tk_menu_count(open->menu);
    if (code == 10) { // Escape
        py_tk_close_menus(level > 0 ? level : 0);
        return 1;
    }
    if (code == 4 || code == 3) { // Down / Up
        int step = code == 4 ? 1 : -1;
        int index = open->highlight;
        for (int tries = 0; tries < count; ++tries) {
            index += step;
            if (index < 0) index = count - 1;
            if (index >= count) index = 0;
            PyValue item = py_tk_menu_item(open->menu, index);
            if (!py_streq(py_tk_menu_item_type(item), "separator")) break;
        }
        open->highlight = index;
        py_tk_dirty = 1;
        return 1;
    }
    if (code == 6) { // Right: open cascade
        if (open->highlight >= 0) py_tk_open_cascade(level,
                                                     open->highlight);
        return 1;
    }
    if (code == 5) { // Left: close submenu
        if (level > 0) py_tk_close_menus(level);
        return 1;
    }
    if (code == 7 || code == 8) { // Return / space
        int index = open->highlight;
        if (index >= 0 && index < count) {
            PyValue item = py_tk_menu_item(open->menu, index);
            const char* type = py_tk_menu_item_type(item);
            if (py_streq(type, "cascade")) {
                py_tk_open_cascade(level, index);
            } else if (!py_streq(type, "separator")) {
                struct PyObj* menu = open->menu;
                py_tk_close_menus(0);
                py_tk_menu_invoke_item(menu, index, line);
            }
        }
        return 1;
    }
    return 0;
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
    if (py_tk_menu_key(code, line)) return;
    struct PyObj* target = py_tk_focus != PY_NONE ? py_tk_focus
                           : py_tk_active_window != PY_NONE
                               ? py_tk_active_window : py_tk_root;
    if (target == PY_NONE) return;
    // Focus inside a withdrawn/destroyed window falls back.
    struct PyObj* target_window = py_tk_window_of(target);
    if (target_window != PY_NONE &&
        !py_tk_window_visible(target_window)) {
        target = py_tk_active_window != PY_NONE &&
                         py_tk_window_visible(py_tk_active_window)
                     ? py_tk_active_window : py_tk_root;
        if (target == PY_NONE) return;
    }
    if (py_tk_grab_widget != PY_NONE && !py_tk_grab_allows(target)) {
        target = py_tk_grab_widget;
    }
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
                py_tk_notify_scroll_both(target, line);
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
            py_tk_notify_scroll_both(target, line);
        }
    } else if (target->gui_kind == PY_TK_TEXT && !py_tk_disabled(target)) {
        char insert = code == 7 ? '\n' : ch;
        if (code == 9) { // Backspace at the cursor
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
                py_tk_notify_scroll_both(target, line);
            }
        } else if (code == 5) {
            if (target->gui_cursor > 0) --target->gui_cursor;
            py_tk_dirty = 1;
        } else if (code == 6) {
            if (target->gui_cursor < target->length) ++target->gui_cursor;
            py_tk_dirty = 1;
        } else if (code == 3 || code == 4) { // Up / Down by line
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(target, 1, &total, &visible, &offset);
            py_tk_set_view_offset(target, 1,
                                  offset + (code == 4 ? 1 : -1), line);
        } else if (insert == '\n' || (insert >= ' ' && insert <= '~')) {
            int at = target->gui_cursor;
            if (at < 0) at = 0;
            if (at > target->length) at = target->length;
            char* buffer = (char*)py_alloc(target->length + 2);
            int p = 0;
            for (int i = 0; i < at; ++i) buffer[p++] = target->text[i];
            buffer[p++] = insert;
            for (int i = at; i < target->length; ++i) {
                buffer[p++] = target->text[i];
            }
            buffer[p] = '\0';
            target->gui_cursor = at + 1;
            py_tk_entry_set_text(target, buffer, target->length + 1);
            py_tk_notify_scroll_both(target, line);
        }
    } else if (target->gui_kind == PY_TK_LISTBOX) {
        PyValue rows = *target->gui_items;
        if (code == 4 && target->gui_cursor + 1 < rows.o->count) {
            ++target->gui_cursor;
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(target, 1, &total, &visible, &offset);
            if (target->gui_cursor >= offset + visible) {
                py_tk_set_view_offset(
                    target, 1, target->gui_cursor - visible + 1, line);
            }
            py_tk_dirty = 1;
            py_tk_fire_binding(target, "<<ListboxSelect>>", ev, line);
        } else if (code == 3 && target->gui_cursor > 0) {
            --target->gui_cursor;
            int total = 1, visible = 1, offset = 0;
            py_tk_view_metrics(target, 1, &total, &visible, &offset);
            if (target->gui_cursor < offset) {
                py_tk_set_view_offset(target, 1, target->gui_cursor, line);
            }
            py_tk_dirty = 1;
            py_tk_fire_binding(target, "<<ListboxSelect>>", ev, line);
        }
    } else if (target->gui_kind == PY_TK_SCROLLBAR &&
               !py_tk_disabled(target)) {
        int vertical = !py_streq(py_tk_opt_str(target, "orient", "vertical"),
                                 "horizontal");
        if ((vertical && code == 4) || (!vertical && code == 6)) {
            py_tk_scrollbar_command(target, "scroll", 1, "units", line);
        } else if ((vertical && code == 3) || (!vertical && code == 5)) {
            py_tk_scrollbar_command(target, "scroll", -1, "units", line);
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
    // Advance the timer clock by real elapsed time so timers fire
    // in any pumping loop (mainloop, modal dialogs, update()).
    if (py_platform != PY_NONE && py_platform->now_seconds != PY_NONE) {
        double now = py_platform->now_seconds(py_platform->ctx);
        if (py_tk_last_now_seconds >= 0 && now > py_tk_last_now_seconds) {
            py_tk_elapsed_ms +=
                (int)((now - py_tk_last_now_seconds) * 1000.0);
        }
        py_tk_last_now_seconds = now;
    }
    if (py_tk_root->gui_state & PY_TK_WITHDRAWN) {
        // Root hidden: timers still run, no window to pump.
        py_tk_run_timers(line);
        return;
    }
    if (!py_tk_ensure_window(line)) return;
    // Layout before dispatching input so hit-testing uses current
    // geometry even when update() is called before mainloop().
    if (py_tk_dirty) py_tk_redraw();
    if (py_error || py_tk_root == PY_NONE) return;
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
    py_tk_close_menus(0);
    py_tk_dirty = 1;
    py_tk_redraw();
    while (py_tk_dialog_kind != 0 && py_tk_root != PY_NONE && !py_error) {
        py_tk_pump(line);
        if (py_platform != PY_NONE && py_platform->sleep_ms != PY_NONE) {
            py_platform->sleep_ms(py_platform->ctx, 16);
        }
    }
    py_tk_dirty = 1;
    if (py_tk_root != PY_NONE) py_tk_redraw();
    if (py_tk_dialog_kind == 0 &&
        (py_streq(name, "askyesno") || py_streq(name, "askokcancel"))) {
        return py_bool(py_tk_dialog_result);
    }
    return py_str("ok");
}
