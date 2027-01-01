#pragma once
// Win32 runtime: user32/gdi32/shell APIs a shell program needs
// beyond win32_api.h / win32_gdi.h / win32_shell.h. Included after
// win32_explorer_kernel.h. Same rule as there: real behaviour
// within the model, or the Windows error code, never a fake
// success. Resource loading (.rsrc) is parsed in
// win32_notepad.h; LoadString below forwards to it, and a missing
// resource fails with ERROR_RESOURCE_* instead of inventing data.
static int w32_load_string_w(w32_u32 id, unsigned short* buffer,
                             int capacity);
// Class arguments may be atoms (MAKEINTATOM) instead of names.
static const char* w32_class_arg_a(const char* name, char* buf, int cap) {
    if ((unsigned long)name >= 0x10000) return name;
    const char* resolved = w32_class_name_of_atom((unsigned long)name);
    w32_copy_str(buf, cap, resolved ? resolved : "");
    return buf;
}
static const char* w32_class_arg_w(const unsigned short* name, char* buf,
                                   int cap) {
    if ((unsigned long)name < 0x10000) {
        const char* resolved = w32_class_name_of_atom((unsigned long)name);
        w32_copy_str(buf, cap, resolved ? resolved : "");
    } else {
        w32_explorer_narrow(buf, cap, name);
    }
    return buf;
}

// ---- window lookup / enumeration ------------------------------------
static W32_API void* w32_FindWindowW(const unsigned short* class_name,
                                     const unsigned short* title) {
    char narrow_class[64], narrow_title[128];
    w32_class_arg_w(class_name, narrow_class, sizeof(narrow_class));
    w32_explorer_narrow(narrow_title, sizeof(narrow_title), title);
    return w32_FindWindowA(class_name ? narrow_class : (const char*)0,
                           title ? narrow_title : (const char*)0);
}
static W32_API void* w32_FindWindowExA(void* parent, void* child_after,
                                       const char* class_name,
                                       const char* title) {
    char class_buf[64];
    if (class_name) class_name = w32_class_arg_a(class_name, class_buf,
                                                 sizeof(class_buf));
    int parent_index = parent ? w32_index_of(parent) : -1;
    if (parent && parent_index < 0) return (void*)0;
    int after = child_after ? w32_index_of(child_after) : -1;
    int past = after < 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (!w32_windows[i].used) continue;
        if (w32_windows[i].parent != parent_index) continue;
        if (!past) {
            if (i == after) past = 1;
            continue;
        }
        if (class_name &&
            !w32_streq_ci(w32_windows[i].class_name, class_name))
            continue;
        if (title && !w32_streq_ci(w32_windows[i].title, title))
            continue;
        return w32_hwnd_of(i);
    }
    w32_last_error = 2;
    return (void*)0;
}
static W32_API void* w32_FindWindowExW(void* parent, void* child_after,
                                       const unsigned short* class_name,
                                       const unsigned short* title) {
    char narrow_class[64], narrow_title[128];
    w32_class_arg_w(class_name, narrow_class, sizeof(narrow_class));
    w32_explorer_narrow(narrow_title, sizeof(narrow_title), title);
    return w32_FindWindowExA(parent, child_after,
                             class_name ? narrow_class : (const char*)0,
                             title ? narrow_title : (const char*)0);
}
typedef int (*W32EnumProc)(void*, w32_i64) __attribute__((ms_abi));
static W32_API int w32_EnumWindows(W32EnumProc proc, w32_i64 param) {
    if (!proc) {
        w32_last_error = 87;
        return 0;
    }
    // Snapshot first: the callback may create/destroy windows.
    int snapshot[W32_MAX_WINDOWS];
    int count = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        if (w32_windows[i].used && w32_windows[i].parent < 0)
            snapshot[count++] = i;
    for (int i = 0; i < count; ++i) {
        if (!w32_windows[snapshot[i]].used) continue;
        if (!proc(w32_hwnd_of(snapshot[i]), param)) return 0;
    }
    return 1;
}
static W32_API int w32_EnumChildWindows(void* parent, W32EnumProc proc,
                                        w32_i64 param) {
    int parent_index = w32_index_of(parent);
    if (parent_index < 0 || !proc) {
        w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
        return 0;
    }
    int snapshot[W32_MAX_WINDOWS];
    int count = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        if (w32_windows[i].used && w32_windows[i].parent == parent_index)
            snapshot[count++] = i;
    for (int i = 0; i < count; ++i) {
        if (!w32_windows[snapshot[i]].used) continue;
        if (!proc(w32_hwnd_of(snapshot[i]), param)) return 0;
        // Grandchildren are enumerated too, like Windows.
        if (!w32_EnumChildWindows(w32_hwnd_of(snapshot[i]), proc, param))
            return 0;
    }
    return 1;
}
static W32_API w32_u32 w32_GetWindowThreadProcessId(void* hwnd,
                                                    w32_u32* process_id) {
    if (!w32_win(w32_index_of(hwnd))) {
        w32_last_error = 1400;
        return 0;
    }
    if (process_id) *process_id = w32_GetCurrentProcessId();
    return w32_GetCurrentThreadId();
}
static W32_API void* w32_GetAncestor(void* hwnd, w32_u32 flags) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return (void*)0;
    if (flags == 1) { // GA_PARENT
        int parent = w32_windows[index].parent;
        return parent >= 0 ? w32_hwnd_of(parent) : (void*)0;
    }
    if (flags == 2 || flags == 3) { // GA_ROOT / GA_ROOTOWNER
        int root = w32_top_ancestor(index);
        if (flags == 3) {
            while (root >= 0 && w32_windows[root].owner >= 0)
                root = w32_windows[root].owner;
        }
        return root >= 0 ? w32_hwnd_of(root) : (void*)0;
    }
    w32_last_error = 87;
    return (void*)0;
}
static W32_API void* w32_SetParent(void* child, void* new_parent) {
    print("win32 trace: SetParent child=");
    w32_trace_hex32((w32_u32)(unsigned long)child);
    print(" parent=");
    w32_trace_hex32((w32_u32)(unsigned long)new_parent);
    print("\n");
    int index = w32_index_of(child);
    struct W32Window* win = w32_win(index);
    if (!win) {
        w32_last_error = 1400;
        return (void*)0;
    }
    int parent_index = new_parent ? w32_index_of(new_parent) : -1;
    if (new_parent && parent_index < 0) {
        w32_last_error = 1400;
        return (void*)0;
    }
    // Refuse cycles: the new parent must not be a descendant.
    for (int p = parent_index; p >= 0; p = w32_windows[p].parent) {
        if (p == index) {
            w32_last_error = 87;
            return (void*)0;
        }
    }
    void* old = win->parent >= 0 ? w32_hwnd_of(win->parent) : (void*)0;
    win->parent = parent_index;
    w32_invalidate_all_tops();
    w32_present_full();
    return old;
}
static W32_API int w32_UnregisterClassW(const unsigned short* name,
                                        void* instance) {
    char narrow[64];
    return w32_UnregisterClassA(
        w32_class_arg_w(name, narrow, sizeof(narrow)), instance);
}
static W32_API int w32_GetClassInfoExA(void* instance, const char* name,
                                       struct W32WndClassExA* info) {
    (void)instance;
    char name_buf[64];
    if (name) name = w32_class_arg_a(name, name_buf, sizeof(name_buf));
    struct W32Class* cls = name ? w32_find_class(name) : (struct W32Class*)0;
    if (!cls || !info) {
        w32_last_error = 1411; // ERROR_CLASS_DOES_NOT_EXIST
        return 0;
    }
    w32_explorer_zero(info, (int)sizeof(*info));
    info->size = sizeof(*info);
    info->style = cls->style;
    info->proc = cls->proc;
    info->cls_extra = cls->cls_extra;
    info->wnd_extra = cls->wnd_extra;
    info->icon = cls->icon;
    info->cursor = cls->cursor;
    info->bg_brush = cls->bg_brush;
    info->class_name = cls->name;
    return 1;
}
static W32_API int w32_GetClassInfoExW(void* instance,
                                       const unsigned short* name,
                                       void* info) {
    char narrow[64];
    w32_class_arg_w(name, narrow, sizeof(narrow));
    // WNDCLASSEXW layout matches the A form except the strings;
    // class_name is replaced with a wide copy the caller can read
    // until the next call (documented runtime limit).
    static unsigned short wide_name[64];
    struct W32WndClassExA* ex = (struct W32WndClassExA*)info;
    if (!w32_GetClassInfoExA(instance, narrow, ex)) return 0;
    for (int i = 0; narrow[i] && i < 63; ++i)
        wide_name[i] = (unsigned char)narrow[i];
    wide_name[w32_strlen(narrow) < 63 ? w32_strlen(narrow) : 63] = 0;
    ex->class_name = (const char*)wide_name;
    return 1;
}
static W32_API w32_i64 w32_GetClassLongPtrA(void* hwnd, int index) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    struct W32Class* cls = w32_find_class(win->class_name);
    if (!cls) return 0;
    if (index >= 0) {
        if (index + 8 > 64 || index + 8 > cls->cls_extra) {
            w32_last_error = 87;
            return 0;
        }
        w32_i64 value = 0;
        for (int i = 0; i < 8; ++i)
            value |= (w32_i64)cls->extra[index + i] << (i * 8);
        return value;
    }
    switch (index) {
    case -20: return cls->cls_extra;                         // GCL_CBCLSEXTRA
    case -18: return cls->wnd_extra;                         // GCL_CBWNDEXTRA
    case -26: return (w32_i64)cls->style;                    // GCL_STYLE
    case -24: return (w32_i64)(unsigned long)cls->proc;      // GCLP_WNDPROC
    case -14: return (w32_i64)(unsigned long)cls->icon;      // GCLP_HICON
    case -12: return (w32_i64)(unsigned long)cls->cursor;    // GCLP_HCURSOR
    case -10: return (w32_i64)cls->bg_brush;                 // GCLP_HBRBACKGROUND
    default: return 0;
    }
}
static W32_API w32_i64 w32_SetClassLongPtrA(void* hwnd, int index,
                                            w32_i64 value) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    struct W32Class* cls = w32_find_class(win->class_name);
    if (!cls) return 0;
    w32_i64 old = w32_GetClassLongPtrA(hwnd, index);
    if (index >= 0) {
        if (index + 8 > 64 || index + 8 > cls->cls_extra) {
            w32_last_error = 87;
            return 0;
        }
        for (int i = 0; i < 8; ++i)
            cls->extra[index + i] =
                (unsigned char)((value >> (i * 8)) & 0xFF);
        return old;
    }
    switch (index) {
    case -26: cls->style = (w32_u32)value; break;
    case -24: cls->proc = (void*)(unsigned long)value; break;
    case -14: cls->icon = (void*)(unsigned long)value; break;
    case -12: cls->cursor = (void*)(unsigned long)value; break;
    case -10: cls->bg_brush = (w32_u64)value; break;
    default: break;
    }
    return old;
}
static W32_API w32_i64 w32_CallWindowProcA(void* proc, void* hwnd,
                                           w32_u32 message, w32_u64 wparam,
                                           w32_i64 lparam) {
    if (!proc) {
        w32_last_error = 87;
        return 0;
    }
    typedef w32_i64 (*WndProc)(void*, w32_u32, w32_u64, w32_i64)
        __attribute__((ms_abi));
    return ((WndProc)proc)(hwnd, message, wparam, lparam);
}
static W32_API w32_i64 w32_CallWindowProcW(void* proc, void* hwnd,
                                           w32_u32 message, w32_u64 wparam,
                                           w32_i64 lparam) {
    return w32_CallWindowProcA(proc, hwnd, message, wparam, lparam);
}

// ---- registered messages / clipboard formats -------------------------
#define W32_MAX_REGISTERED 64
static char w32_registered_names[W32_MAX_REGISTERED][64];
static int w32_registered_count;
static w32_u32 w32_register_message(const char* name) {
    if (!name || !name[0]) {
        w32_last_error = 87;
        return 0;
    }
    for (int i = 0; i < w32_registered_count; ++i)
        if (w32_streq_ci(w32_registered_names[i], name))
            return (w32_u32)(0xC000 + i);
    if (w32_registered_count >= W32_MAX_REGISTERED) {
        w32_last_error = 8;
        return 0;
    }
    int index = w32_registered_count++;
    w32_copy_str(w32_registered_names[index], 64, name);
    print("win32 trace: RegisterWindowMessage ");
    print(name);
    print(" id="); w32_trace_hex32((w32_u32)(0xC000 + index));
    print("\n");
    return (w32_u32)(0xC000 + index);
}
static W32_API w32_u32 w32_RegisterWindowMessageA(const char* name) {
    return w32_register_message(name);
}
static W32_API w32_u32 w32_RegisterWindowMessageW(
    const unsigned short* name) {
    char narrow[64];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    return w32_register_message(narrow);
}
static W32_API w32_u32 w32_RegisterClipboardFormatA(const char* name) {
    // Same atom space as RegisterWindowMessage, like Windows.
    return w32_register_message(name);
}
static W32_API w32_u32 w32_RegisterClipboardFormatW(
    const unsigned short* name) {
    char narrow[64];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    return w32_register_message(narrow);
}
static W32_API int w32_IsClipboardFormatAvailable(w32_u32 format) {
    if (!w32_clipboard_has_text) return 0;
    return format == 1 || format == 7 || format == 13;
}
static W32_API int w32_CountClipboardFormats(void) {
    return w32_clipboard_has_text ? 2 : 0; // CF_TEXT + CF_UNICODETEXT
}

// ---- message helpers --------------------------------------------------
static W32_API w32_u32 w32_GetMessagePos(void) {
    return (w32_u32)((w32_mouse_y << 16) | (w32_mouse_x & 0xFFFF));
}
static W32_API long w32_GetMessageTime(void) {
    return (long)w32_now_ms();
}
static W32_API int w32_PostThreadMessageA(w32_u32 thread_id,
                                          w32_u32 message, w32_u64 wparam,
                                          w32_i64 lparam) {
    if (thread_id != w32_GetCurrentThreadId()) {
        w32_last_error = 1444; // ERROR_INVALID_THREAD_ID
        return 0;
    }
    { static int n; if (n++ < 60) {
        print("win32 trace: PostThreadMessage msg=");
        w32_trace_hex32(message);
        print(" wparam="); w32_trace_hex32((w32_u32)wparam);
        print("\n"); } }
    // Thread messages have no window; deliver to the active
    // top-level so GetMessage sees them in order.
    w32_post(w32_top_index, message, wparam, lparam);
    return 1;
}
static W32_API int w32_PostThreadMessageW(w32_u32 thread_id,
                                          w32_u32 message, w32_u64 wparam,
                                          w32_i64 lparam) {
    return w32_PostThreadMessageA(thread_id, message, wparam, lparam);
}
static W32_API int w32_SendNotifyMessageA(void* hwnd, w32_u32 message,
                                          w32_u64 wparam, w32_i64 lparam) {
    // Same thread: Windows delivers synchronously here too.
    return w32_SendMessageA(hwnd, message, wparam, lparam) != 0 ||
           w32_win(w32_index_of(hwnd)) != (struct W32Window*)0;
}
static W32_API int w32_SendNotifyMessageW(void* hwnd, w32_u32 message,
                                          w32_u64 wparam, w32_i64 lparam) {
    return w32_SendNotifyMessageA(hwnd, message, wparam, lparam);
}
static void w32_tp_timers_pump(void); // win32_notepad.h
static void w32_deferred_pump(void);  // win32_explorer_kernel2.h
static W32_API w32_u32 w32_MsgWaitForMultipleObjects(
    w32_u32 count, void** handles, int wait_all, w32_u32 timeout,
    w32_u32 wake_mask) {
    { static int n; if (n++ < 40) {
        print("win32 trace: MsgWait count=");
        print_uint(count); print(" ms=");
        print_uint(timeout); print("\n"); } }
    long deadline = timeout == 0xFFFFFFFFu
                        ? -1
                        : w32_now_ms() + (long)timeout;
    for (;;) {
        // Deferred initialisation (threadpool timers, timer-queue
        // timers, APCs) must fire while the shell waits here, or
        // work scheduled for "later" never runs: the message loop
        // is exactly where a shell spends its life.
        w32_tp_timers_pump();
        w32_deferred_pump();
        // Input first, like QS_* wakeups.
        w32_poll_input();
        if (w32_queue_head != w32_queue_tail)
            return count; // WAIT_OBJECT_0 + count: input available
        // QS_PAINT (0x0020) / QS_ALLINPUT wake on a pending paint
        // region. WM_PAINT is synthesised by the composite here,
        // so run it and report input available; without this a
        // shell whose main loop waits in MsgWait never receives
        // its first WM_PAINT after ShowWindow.
        if (wake_mask & 0x0020u) {
            int needs_paint = 0;
            for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
                struct W32Window* win = w32_win(i);
                if (w32_window_shown(win) && win->needs_paint)
                    needs_paint = 1;
            }
            if (needs_paint && w32_frame_open && !w32_compositing) {
                w32_composite(1);
                return count;
            }
        }
        int signalled = 0;
        int first = -1;
        for (w32_u32 i = 0; i < count; ++i) {
            struct W32SyncObject* object = w32_sync_of(handles[i]);
            if (!object) {
                w32_last_error = 6;
                return 0xFFFFFFFFu; // WAIT_FAILED
            }
            int ready = w32_sync_is_signaled(object);
            if (ready) {
                ++signalled;
                if (first < 0) first = (int)i;
            }
        }
        if (count > 0 &&
            (wait_all ? signalled == (int)count : signalled > 0)) {
            // Consume like WaitForMultipleObjects would.
            for (w32_u32 i = 0; i < count; ++i) {
                if (!wait_all && (int)i != first) continue;
                w32_sync_consume(w32_sync_of(handles[i]));
            }
            return wait_all ? 0 : (w32_u32)first;
        }
        if (deadline >= 0 && w32_now_ms() >= deadline)
            return 258; // WAIT_TIMEOUT
        sagami_sleep(2);
        sagami_yield();
    }
}
static W32_API int w32_AttachThreadInput(w32_u32 from, w32_u32 to,
                                         int attach) {
    (void)attach;
    // One thread: attaching it to itself is a no-op success.
    if (from == w32_GetCurrentThreadId() &&
        to == w32_GetCurrentThreadId())
        return 1;
    w32_last_error = 1444;
    return 0;
}
static W32_API int w32_GetKeyboardState(unsigned char* state) {
    if (!state) return 0;
    for (int i = 0; i < 256; ++i) state[i] = 0;
    if (w32_mouse_buttons & 1) state[0x01] = 0x80; // VK_LBUTTON
    if (w32_mouse_buttons & 2) state[0x02] = 0x80; // VK_RBUTTON
    return 1;
}
static W32_API int w32_MapWindowPoints(void* from, void* to,
                                       struct W32Point* points,
                                       w32_u32 count) {
    if (!points) return 0;
    int from_index = from ? w32_index_of(from) : -1;
    int to_index = to ? w32_index_of(to) : -1;
    int fx = 0, fy = 0, tx = 0, ty = 0;
    struct W32Window* fw = w32_win(from_index);
    struct W32Window* tw = w32_win(to_index);
    if (fw && fw->parent < 0) {
        fx = fw->x + W32_BORDER;
        fy = fw->y + W32_CAPTION + w32_menu_bar_height(fw);
    } else if (fw) {
        fx = fw->x;
        fy = fw->y;
    }
    if (tw && tw->parent < 0) {
        tx = tw->x + W32_BORDER;
        ty = tw->y + W32_CAPTION + w32_menu_bar_height(tw);
    } else if (tw) {
        tx = tw->x;
        ty = tw->y;
    }
    for (w32_u32 i = 0; i < count; ++i) {
        points[i].x += fx - tx;
        points[i].y += fy - ty;
    }
    return (int)(((fy - ty) << 16) | ((fx - tx) & 0xFFFF));
}
static W32_API int w32_SetCursorPos(int x, int y) {
    w32_mouse_x = x;
    w32_mouse_y = y;
    return 1;
}

// ---- scroll bars -------------------------------------------------------
struct W32ScrollInfo {
    w32_u32 size;
    w32_u32 mask;
    int min;
    int max;
    w32_u32 page;
    int pos;
    int track_pos;
};
static W32_API int w32_SetScrollInfo(void* hwnd, int bar,
                                     const struct W32ScrollInfo* info,
                                     int redraw) {
    (void)bar; // SB_HORZ/SB_VERT/SB_CTL share the window's fields
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !info) return 0;
    if (info->mask & 0x0001) { // SIF_RANGE
        win->scroll_min = info->min;
        win->scroll_max = info->max;
    }
    if (info->mask & 0x0002) win->scroll_page = (int)info->page;
    if (info->mask & 0x0004) win->scroll_pos = info->pos;
    int limit = win->scroll_max -
                (win->scroll_page > 0 ? win->scroll_page - 1 : 0);
    if (limit < win->scroll_min) limit = win->scroll_min;
    if (win->scroll_pos > limit) win->scroll_pos = limit;
    if (win->scroll_pos < win->scroll_min)
        win->scroll_pos = win->scroll_min;
    if (redraw) {
        w32_invalidate(w32_index_of(hwnd));
        w32_present_full();
    }
    return win->scroll_pos;
}
static W32_API int w32_GetScrollInfo(void* hwnd, int bar,
                                     struct W32ScrollInfo* info) {
    (void)bar;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !info) return 0;
    info->min = win->scroll_min;
    info->max = win->scroll_max;
    info->page = (w32_u32)win->scroll_page;
    info->pos = win->scroll_pos;
    info->track_pos = win->scroll_pos;
    return 1;
}
static W32_API int w32_SetScrollPos(void* hwnd, int bar, int pos,
                                    int redraw) {
    struct W32ScrollInfo info;
    w32_explorer_zero(&info, (int)sizeof(info));
    info.size = sizeof(info);
    info.mask = 0x0004;
    info.pos = pos;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    int old = win ? win->scroll_pos : 0;
    w32_SetScrollInfo(hwnd, bar, &info, redraw);
    return old;
}
static W32_API int w32_GetScrollPos(void* hwnd, int bar) {
    (void)bar;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win ? win->scroll_pos : 0;
}
static W32_API int w32_SetScrollRange(void* hwnd, int bar, int min_pos,
                                      int max_pos, int redraw) {
    struct W32ScrollInfo info;
    w32_explorer_zero(&info, (int)sizeof(info));
    info.size = sizeof(info);
    info.mask = 0x0001;
    info.min = min_pos;
    info.max = max_pos;
    return w32_SetScrollInfo(hwnd, bar, &info, redraw) >= 0;
}
static W32_API int w32_GetScrollRange(void* hwnd, int bar, int* min_pos,
                                      int* max_pos) {
    (void)bar;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    if (min_pos) *min_pos = win->scroll_min;
    if (max_pos) *max_pos = win->scroll_max;
    return 1;
}
static W32_API int w32_RedrawWindow(void* hwnd, const struct W32Rect* rect,
                                    void* region, w32_u32 flags) {
    (void)rect;
    (void)region;
    int index = w32_index_of(hwnd);
    if (hwnd && !w32_win(index)) return 0;
    if (flags & 0x0001) { // RDW_INVALIDATE
        if (hwnd) w32_invalidate(index);
        else w32_invalidate_all_tops();
        if (hwnd && (flags & 0x0080)) { // RDW_ALLCHILDREN
            for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
                struct W32Window* win = w32_win(i);
                if (win && w32_top_ancestor(i) ==
                               w32_top_ancestor(index))
                    win->needs_paint = 1;
            }
        }
    }
    // RDW_UPDATENOW must deliver WM_PAINT now, including a
    // window's first paint; composite(0) would skip that.
    if (flags & 0x0100) w32_composite(1);
    return 1;
}
static W32_API int w32_ScrollWindowEx(void* hwnd, int dx, int dy,
                                      const struct W32Rect* scroll,
                                      const struct W32Rect* clip,
                                      void* update_region,
                                      struct W32Rect* update_rect,
                                      w32_u32 flags) {
    (void)dx;
    (void)dy;
    (void)scroll;
    (void)clip;
    (void)update_region;
    (void)flags;
    // Pixel shifting inside the composited frame is not done;
    // invalidating the window repaints the same final image.
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return 0;
    w32_invalidate(index);
    if (update_rect) w32_GetClientRect(hwnd, update_rect);
    return 1; // SIMPLEREGION
}

static W32_API int w32_ScrollWindow(void* hwnd, int dx, int dy,
                                    const struct W32Rect* scroll,
                                    const struct W32Rect* clip) {
    return w32_ScrollWindowEx(hwnd, dx, dy, scroll, clip, (void*)0,
                              (struct W32Rect*)0, 0);
}
// Z-order neighbours. Sibling lists are sorted back-to-front, so
// the top window is the last shown entry and GW_HWNDNEXT walks
// toward the back, as in Windows.
static W32_API void* w32_GetTopWindow(void* hwnd) {
    int parent = -1;
    if (hwnd) {
        parent = w32_index_of(hwnd);
        if (!w32_win(parent)) return (void*)0;
    }
    int list[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(parent, list);
    for (int i = count - 1; i >= 0; --i) {
        struct W32Window* win = w32_win(list[i]);
        // w32_window_shown is top-level-only; GetTopWindow also
        // answers for a parent's children.
        if (win && win->visible && !win->minimized)
            return w32_hwnd_of(list[i]);
    }
    return (void*)0;
}
static W32_API void* w32_GetWindow(void* hwnd, w32_u32 command);
static W32_API void* w32_GetNextWindow(void* hwnd, w32_u32 command) {
    // GetNextWindow takes GW_HWNDNEXT/GW_HWNDPREV only.
    if (command != 2 && command != 3) {
        w32_last_error = 87;
        return (void*)0;
    }
    return w32_GetWindow(hwnd, command);
}
// CharUpper/CharLower take either a string pointer or a single
// character in the low word (high word zero).
static W32_API char* w32_CharUpperA(char* text) {
    unsigned long v = (unsigned long)text;
    if (v < 0x10000ul) {
        if (v >= 'a' && v <= 'z') v -= 32;
        return (char*)v;
    }
    for (int i = 0; text[i]; ++i)
        if (text[i] >= 'a' && text[i] <= 'z') text[i] -= 32;
    return text;
}
static W32_API char* w32_CharLowerA(char* text) {
    unsigned long v = (unsigned long)text;
    if (v < 0x10000ul) {
        if (v >= 'A' && v <= 'Z') v += 32;
        return (char*)v;
    }
    for (int i = 0; text[i]; ++i)
        if (text[i] >= 'A' && text[i] <= 'Z') text[i] += 32;
    return text;
}
static W32_API int w32_SetDlgItemInt(void* parent, int id,
                                     w32_u32 value, int is_signed) {
    void* item = w32_GetDlgItem(parent, id);
    if (!item) return 0;
    char buf[16];
    int pos = 0;
    unsigned int v = value;
    if (is_signed && (int)value < 0) {
        buf[pos++] = '-';
        v = (unsigned int)(-(int)value);
    }
    char digits[12];
    int n = 0;
    if (v == 0) digits[n++] = '0';
    while (v) {
        digits[n++] = (char)('0' + v % 10);
        v /= 10;
    }
    while (n) buf[pos++] = digits[--n];
    buf[pos] = '\0';
    return w32_SetWindowTextA(item, buf);
}
static W32_API w32_u32 w32_GetDlgItemInt(void* parent, int id,
                                         int* translated,
                                         int is_signed) {
    if (translated) *translated = 0;
    void* item = w32_GetDlgItem(parent, id);
    if (!item) return 0;
    char buf[64];
    if (!w32_GetWindowTextA(item, buf, (int)sizeof(buf))) return 0;
    int i = 0;
    while (buf[i] == ' ' || buf[i] == '\t') ++i;
    int negative = 0;
    if (is_signed && (buf[i] == '-' || buf[i] == '+')) {
        negative = buf[i] == '-';
        ++i;
    }
    if (buf[i] < '0' || buf[i] > '9') return 0;
    unsigned int v = 0;
    while (buf[i] >= '0' && buf[i] <= '9') {
        v = v * 10 + (unsigned int)(buf[i] - '0');
        ++i;
    }
    if (translated) *translated = 1;
    return negative ? (w32_u32)(-(int)v) : v;
}

// ---- resources (honest absence) ---------------------------------------
static W32_API int w32_LoadStringA(void* instance, w32_u32 id,
                                   char* buffer, int size) {
    (void)instance;
    unsigned short wide[512];
    int length = w32_load_string_w(id, wide, 512);
    if (length == 0) {
        if (buffer && size > 0) buffer[0] = '\0';
        w32_last_error = 1814; // ERROR_RESOURCE_NAME_NOT_FOUND
        return 0;
    }
    w32_copy_wstr(buffer, size, wide);
    return buffer ? w32_strlen(buffer) : 0;
}
static W32_API int w32_LoadStringW(void* instance, w32_u32 id,
                                   unsigned short* buffer, int size) {
    (void)instance;
    int length = w32_load_string_w(id, buffer, size);
    if (length == 0) {
        if (buffer && size > 0) buffer[0] = 0;
        w32_last_error = 1814;
    }
    return length;
}
static W32_API void* w32_LoadBitmapW(void* instance,
                                     const unsigned short* name) {
    (void)instance;
    (void)name;
    w32_last_error = 1814;
    return (void*)0;
}
static W32_API void* w32_LoadCursorW(void* instance,
                                     const unsigned short* name) {
    // Predefined cursors are MAKEINTRESOURCE values; named ones
    // would come from .rsrc, which is not parsed yet.
    if ((unsigned long)name < 0x10000)
        return w32_LoadCursorA(instance, (const char*)name);
    w32_last_error = 1814;
    return (void*)0;
}
static W32_API void* w32_LoadIconW(void* instance,
                                   const unsigned short* name) {
    if ((unsigned long)name < 0x10000)
        return w32_LoadIconA(instance, (const char*)name);
    w32_last_error = 1814;
    return (void*)0;
}

// ---- GDI additions ------------------------------------------------------
static W32_API void* w32_CreateDIBSection(
    void* hdc, const struct W32BitmapInfoHeader* info, w32_u32 usage,
    void** bits, void* section, w32_u32 offset) {
    (void)hdc;
    (void)usage;
    (void)section;
    (void)offset;
    if (!info || info->width <= 0 || info->height == 0) {
        w32_last_error = 87;
        return (void*)0;
    }
    int height = info->height < 0 ? -info->height : info->height;
    void* bitmap = w32_CreateBitmap(info->width, height, 1, 32,
                                    (const void*)0);
    if (!bitmap) return (void*)0;
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    // Positive height is a bottom-up DIB: the caller's first row
    // is the bottom row. Mark it so UpdateLayeredWindow flips;
    // GDI drawing into the bitmap stays top-down internally.
    w32_gdi[index].x = info->height > 0 ? 1 : 0;
    if (bits) *bits = w32_gdi[index].pixels;
    { static int n; if (n++ < 40) {
        print("win32 trace: CreateDIBSection ");
        print_uint((unsigned int)info->width);
        print("x"); print_uint((unsigned int)height);
        print(" bpp="); print_uint(info->bit_count);
        print(" index="); print_uint((unsigned int)index);
        print("\n"); } }
    return bitmap;
}
static W32_API int w32_GetDIBits(void* hdc, void* bitmap, w32_u32 start,
                                 w32_u32 lines, void* bits,
                                 struct W32BitmapInfoHeader* info,
                                 w32_u32 usage) {
    (void)hdc;
    (void)usage;
    W32_PAINT_TRACE("GetDIBits", (int)start, (int)lines, 0, 0, 0);
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    if (index < 0 || !info) return 0;
    struct W32GdiObject* bmp = &w32_gdi[index];
    if (!bits) {
        w32_explorer_zero(info, (int)sizeof(*info));
        info->size = sizeof(*info);
        info->width = bmp->width;
        info->height = bmp->height;
        info->planes = 1;
        info->bit_count = 32;
        info->size_image = (w32_u32)(bmp->width * bmp->height * 4);
        return bmp->height;
    }
    // Bottom-up 32bpp copy of the requested scan lines.
    w32_u32 copied = 0;
    for (w32_u32 i = 0; i < lines; ++i) {
        int row = bmp->height - 1 - (int)(start + i);
        if (row < 0 || row >= bmp->height) break;
        w32_u32* dst = (w32_u32*)bits + i * bmp->width;
        for (int x = 0; x < bmp->width; ++x)
            dst[x] = bmp->pixels[row * bmp->width + x];
        ++copied;
    }
    return (int)copied;
}
static W32_API int w32_SetDIBits(void* hdc, void* bitmap, w32_u32 start,
                                 w32_u32 lines, const void* bits,
                                 const struct W32BitmapInfoHeader* info,
                                 w32_u32 usage) {
    (void)hdc;
    (void)usage;
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    if (index < 0 || !bits || !info) return 0;
    struct W32GdiObject* bmp = &w32_gdi[index];
    w32_u32 copied = 0;
    for (w32_u32 i = 0; i < lines; ++i) {
        int row = bmp->height - 1 - (int)(start + i);
        if (row < 0 || row >= bmp->height) break;
        const w32_u32* src = (const w32_u32*)bits + i * bmp->width;
        for (int x = 0; x < bmp->width; ++x)
            bmp->pixels[row * bmp->width + x] = src[x];
        ++copied;
    }
    return (int)copied;
}
static W32_API int w32_InvertRect(void* hdc, const struct W32Rect* rect) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return 0;
    struct W32Canvas canvas;
    if (!w32_dc_canvas(dc, &canvas)) return 0;
    for (int y = rect->top; y < rect->bottom; ++y) {
        for (int x = rect->left; x < rect->right; ++x) {
            int px = canvas.origin_x + x;
            int py = canvas.origin_y + y;
            if (px < canvas.clip_x0 || py < canvas.clip_y0 ||
                px >= canvas.clip_x1 || py >= canvas.clip_y1 ||
                px < 0 || py < 0 || px >= canvas.width ||
                py >= canvas.height)
                continue;
            w32_u32* pixel = &canvas.pixels[py * canvas.stride + px];
            *pixel = (*pixel & 0xFF000000u) | (~*pixel & 0x00FFFFFFu);
        }
    }
    return 1;
}
static W32_API int w32_DrawFocusRect(void* hdc,
                                     const struct W32Rect* rect) {
    if (!rect) return 0;
    // Dotted XOR border, approximated by inverting the edge pixels
    // on a checker pattern (the Windows focus-rectangle look).
    struct W32Rect edge = *rect;
    edge.bottom = rect->top + 1;
    w32_InvertRect(hdc, &edge);
    edge = *rect;
    edge.top = rect->bottom - 1;
    w32_InvertRect(hdc, &edge);
    edge = *rect;
    edge.right = rect->left + 1;
    w32_InvertRect(hdc, &edge);
    edge = *rect;
    edge.left = rect->right - 1;
    w32_InvertRect(hdc, &edge);
    return 1;
}
static W32_API void* w32_CreatePatternBrush(void* bitmap) {
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    if (index < 0) return (void*)0;
    int brush = w32_gdi_new(W32_GDI_BRUSH);
    if (brush < 0) return (void*)0;
    // Pattern tiling is approximated by the bitmap's average
    // colour corner pixel; documented in the compatibility doc.
    w32_gdi[brush].color =
        w32_gdi[index].pixels ? w32_colorref(w32_gdi[index].pixels[0])
                              : 0;
    w32_gdi[brush].style = 3; // BS_PATTERN
    return w32_gdi_handle(W32_GDI_BRUSH, brush);
}
static int w32_dc_rop2[W32_MAX_DC];
static W32_API int w32_SetROP2(void* hdc, int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || mode < 1 || mode > 16) return 0;
    int old = w32_dc_rop2[dc - w32_dcs];
    w32_dc_rop2[dc - w32_dcs] = mode;
    return old ? old : 13; // R2_COPYPEN default
}
static W32_API int w32_GetROP2(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int mode = w32_dc_rop2[dc - w32_dcs];
    return mode ? mode : 13;
}
static W32_API int w32_IntersectClipRect(void* hdc, int left, int top,
                                         int right, int bottom) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (left > dc->clip_x0) dc->clip_x0 = left;
    if (top > dc->clip_y0) dc->clip_y0 = top;
    if (right < dc->clip_x1) dc->clip_x1 = right;
    if (bottom < dc->clip_y1) dc->clip_y1 = bottom;
    if (dc->clip_x1 <= dc->clip_x0 || dc->clip_y1 <= dc->clip_y0)
        return 0; // NULLREGION
    return 1;     // SIMPLEREGION
}
static W32_API int w32_ExcludeClipRect(void* hdc, int left, int top,
                                       int right, int bottom) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    // A rectangular clip cannot represent a hole; shrink to the
    // largest remaining side, which matches when the excluded
    // rect touches an edge (the common shell case).
    if (left <= dc->clip_x0 && right > dc->clip_x0 &&
        right < dc->clip_x1)
        dc->clip_x0 = right;
    else if (right >= dc->clip_x1 && left < dc->clip_x1 &&
             left > dc->clip_x0)
        dc->clip_x1 = left;
    else if (top <= dc->clip_y0 && bottom > dc->clip_y0 &&
             bottom < dc->clip_y1)
        dc->clip_y0 = bottom;
    else if (bottom >= dc->clip_y1 && top < dc->clip_y1 &&
             top > dc->clip_y0)
        dc->clip_y1 = top;
    return 1;
}
static W32_API int w32_GetClipRgn(void* hdc, void* region) {
    struct W32DC* dc = w32_dc_of(hdc);
    int index = w32_gdi_index(region, W32_GDI_REGION);
    if (!dc || index < 0) return -1;
    if (dc->clip_x0 <= -10000) return 0; // no clip region set
    w32_gdi[index].x = dc->clip_x0;
    w32_gdi[index].y = dc->clip_y0;
    w32_gdi[index].width = dc->clip_x1 - dc->clip_x0;
    w32_gdi[index].height = dc->clip_y1 - dc->clip_y0;
    w32_gdi[index].shape = 0;
    return 1;
}
static W32_API void* w32_CreateEllipticRgn(int left, int top, int right,
                                           int bottom) {
    void* region = w32_CreateRectRgn(left, top, right, bottom);
    int index = w32_gdi_index(region, W32_GDI_REGION);
    if (index >= 0) w32_gdi[index].shape = 1;
    return region;
}
static W32_API int w32_PtInRegion(void* region, int x, int y) {
    int index = w32_gdi_index(region, W32_GDI_REGION);
    if (index < 0) return 0;
    struct W32GdiObject* rgn = &w32_gdi[index];
    if (x < rgn->x || y < rgn->y || x >= rgn->x + rgn->width ||
        y >= rgn->y + rgn->height)
        return 0;
    if (rgn->shape == 1 && rgn->width > 0 && rgn->height > 0) {
        // Ellipse equation in fixed point.
        long dx = (2L * (x - rgn->x) - rgn->width) * rgn->height;
        long dy = (2L * (y - rgn->y) - rgn->height) * rgn->width;
        long limit = (long)rgn->width * rgn->height;
        return dx * dx + dy * dy <= limit * limit;
    }
    return 1;
}
static W32_API int w32_GetRgnBox(void* region, struct W32Rect* rect) {
    int index = w32_gdi_index(region, W32_GDI_REGION);
    if (index < 0 || !rect) return 0;
    rect->left = w32_gdi[index].x;
    rect->top = w32_gdi[index].y;
    rect->right = w32_gdi[index].x + w32_gdi[index].width;
    rect->bottom = w32_gdi[index].y + w32_gdi[index].height;
    return 1;
}
static W32_API int w32_CombineRgn(void* dst, void* src1, void* src2,
                                  int mode) {
    int d = w32_gdi_index(dst, W32_GDI_REGION);
    int a = w32_gdi_index(src1, W32_GDI_REGION);
    int b = w32_gdi_index(src2, W32_GDI_REGION);
    if (d < 0 || a < 0 || (mode != 5 && b < 0)) return 0;
    struct W32GdiObject* out = &w32_gdi[d];
    struct W32GdiObject* ra = &w32_gdi[a];
    if (mode == 5) { // RGN_COPY
        *out = *ra;
        out->used = 1;
        out->kind = W32_GDI_REGION;
        return 1;
    }
    struct W32GdiObject* rb = &w32_gdi[b];
    int left, top, right, bottom;
    if (mode == 1) { // RGN_AND: intersection bounding box
        left = ra->x > rb->x ? ra->x : rb->x;
        top = ra->y > rb->y ? ra->y : rb->y;
        right = ra->x + ra->width < rb->x + rb->width
                    ? ra->x + ra->width
                    : rb->x + rb->width;
        bottom = ra->y + ra->height < rb->y + rb->height
                     ? ra->y + ra->height
                     : rb->y + rb->height;
        if (right <= left || bottom <= top) {
            out->x = out->y = out->width = out->height = 0;
            return 0; // NULLREGION
        }
    } else { // RGN_OR / XOR / DIFF: bounding box approximation
        left = ra->x < rb->x ? ra->x : rb->x;
        top = ra->y < rb->y ? ra->y : rb->y;
        right = ra->x + ra->width > rb->x + rb->width
                    ? ra->x + ra->width
                    : rb->x + rb->width;
        bottom = ra->y + ra->height > rb->y + rb->height
                     ? ra->y + ra->height
                     : rb->y + rb->height;
    }
    out->x = left;
    out->y = top;
    out->width = right - left;
    out->height = bottom - top;
    out->shape = 0;
    return 1;
}
static W32_API int w32_GetObjectW(void* obj, int size, void* buffer) {
    unsigned long v = (unsigned long)obj;
    int kind = (int)(v >> 16);
    int index = (int)(v & 0xFFFF) - 1;
    if (kind == W32_GDI_FONT && index >= 0 && index < W32_MAX_GDI &&
        w32_gdi[index].used) {
        if (!buffer) return 92; // sizeof(LOGFONTW)
        if (size < 28) return 0;
        unsigned char* out = (unsigned char*)buffer;
        for (int i = 0; i < size && i < 92; ++i) out[i] = 0;
        int* fields = (int*)buffer;
        int fh = w32_gdi[index].height;
        fields[0] = fh > 0 ? -fh : -15;
        fields[4] = w32_gdi[index].style > 0
                        ? w32_gdi[index].style : 400;
        out[20] = (unsigned char)w32_gdi[index].italic;
        out[21] = (unsigned char)w32_gdi[index].underline;
        out[22] = (unsigned char)w32_gdi[index].strikeout;
        out[23] = 1;
        out[26] = 2;
        if (size >= 92) {
            w32_copy_to_wstr((unsigned short*)(out + 28), 32,
                             "Segoe UI");
            return 92;
        }
        return size;
    }
    return w32_GetObjectA(obj, size, buffer);
}

// ---- shell / ole / shlwapi / advapi additions -------------------------
static W32_API void* w32_SHAlloc(unsigned long size) {
    return w32_CoTaskMemAlloc(size);
}
static W32_API void w32_SHFree(void* ptr) { w32_CoTaskMemFree(ptr); }
static W32_API int w32_SHGetMalloc(w32_u32 reserved, void** malloc_out) {
    (void)reserved;
    if (!malloc_out) return (int)0x80070057; // E_INVALIDARG
    // IMalloc vtable: QueryInterface, AddRef, Release, Alloc,
    // Realloc, Free, GetSize, DidAlloc, HeapMinimize.
    static void* vtable[9];
    static void* object[1];
    if (!vtable[3]) {
        vtable[3] = (void*)w32_CoTaskMemAlloc;
        vtable[4] = (void*)w32_CoTaskMemRealloc;
        vtable[5] = (void*)w32_CoTaskMemFree;
        object[0] = vtable;
    }
    *malloc_out = object;
    return 0; // S_OK; QI/AddRef slots are NULL (documented limit)
}
static W32_API int w32_SHGetNameFromIDList(const void* pidl, int form,
                                           unsigned short** name) {
    (void)form; // SIGDN_NORMALDISPLAY and friends: path form here
    if (!pidl || !name) return (int)0x80070057;
    char path[320];
    if (!w32_pidl_to_winpath(pidl, path, sizeof(path)))
        return (int)0x80004005; // E_FAIL
    *name = w32_shell_dup_wstr(path);
    return *name ? 0 : (int)0x8007000E; // E_OUTOFMEMORY
}
static W32_API void* w32_ILCloneFull(const void* pidl) {
    return w32_ILClone(pidl);
}
static W32_API int w32_CoLockObjectExternal(void* unknown, int lock,
                                            int last_unlock_releases) {
    (void)unknown;
    (void)lock;
    (void)last_unlock_releases;
    return 0; // S_OK: no external lock table in one process
}
static W32_API int w32_GetUserNameA(char* buffer, w32_u32* size) {
    const char* name = "user";
    int len = w32_strlen(name);
    if (!size) return 0;
    if (!buffer || *size <= (w32_u32)len) {
        *size = (w32_u32)len + 1;
        w32_last_error = 122;
        return 0;
    }
    w32_copy_str(buffer, (int)*size, name);
    *size = (w32_u32)len + 1; // includes NUL, like Windows
    return 1;
}
static W32_API int w32_GetUserNameW(unsigned short* buffer,
                                    w32_u32* size) {
    char narrow[64];
    w32_u32 narrow_size = sizeof(narrow);
    if (!w32_GetUserNameA(narrow, &narrow_size)) {
        if (size) *size = narrow_size;
        return 0;
    }
    if (!size) return 0;
    if (!buffer || *size < narrow_size) {
        *size = narrow_size;
        w32_last_error = 122;
        return 0;
    }
    for (w32_u32 i = 0; i < narrow_size; ++i)
        buffer[i] = (unsigned char)narrow[i];
    *size = narrow_size;
    return 1;
}
// shlwapi string helpers (real, bounded).
static W32_API char* w32_StrCpyA(char* dst, const char* src) {
    if (!dst || !src) return dst;
    int i = 0;
    while (src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
    return dst;
}
static W32_API unsigned short* w32_StrCpyW(unsigned short* dst,
                                           const unsigned short* src) {
    if (!dst || !src) return dst;
    int i = 0;
    while (src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = 0;
    return dst;
}
static W32_API char* w32_StrCatA(char* dst, const char* src) {
    if (!dst || !src) return dst;
    w32_StrCpyA(dst + w32_strlen(dst), src);
    return dst;
}
static W32_API unsigned short* w32_StrCatW(unsigned short* dst,
                                           const unsigned short* src) {
    if (!dst || !src) return dst;
    w32_StrCpyW(dst + w32_wstrlen(dst), src);
    return dst;
}
static W32_API int w32_StrCmpA(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return (unsigned char)a[i] - (unsigned char)b[i];
}
static W32_API int w32_StrCmpW(const unsigned short* a,
                               const unsigned short* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return (int)a[i] - (int)b[i];
}
static W32_API int w32_StrCmpIA(const char* a, const char* b) {
    int i = 0;
    for (;;) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
        if (ca != cb || !ca) return (unsigned char)ca - (unsigned char)cb;
        ++i;
    }
}
static W32_API int w32_StrCmpIW(const unsigned short* a,
                                const unsigned short* b) {
    int i = 0;
    for (;;) {
        unsigned short ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (unsigned short)(ca - 'A' + 'a');
        if (cb >= 'A' && cb <= 'Z') cb = (unsigned short)(cb - 'A' + 'a');
        if (ca != cb || !ca) return (int)ca - (int)cb;
        ++i;
    }
}
static W32_API char* w32_StrStrA(const char* haystack, const char* needle) {
    if (!haystack || !needle || !needle[0]) return (char*)haystack;
    int nlen = w32_strlen(needle);
    for (int i = 0; haystack[i]; ++i) {
        int j = 0;
        while (j < nlen && haystack[i + j] == needle[j]) ++j;
        if (j == nlen) return (char*)haystack + i;
    }
    return (char*)0;
}
static W32_API unsigned short* w32_StrStrW(const unsigned short* haystack,
                                           const unsigned short* needle) {
    if (!haystack || !needle || !needle[0])
        return (unsigned short*)haystack;
    int nlen = w32_wstrlen(needle);
    for (int i = 0; haystack[i]; ++i) {
        int j = 0;
        while (j < nlen && haystack[i + j] == needle[j]) ++j;
        if (j == nlen) return (unsigned short*)haystack + i;
    }
    return (unsigned short*)0;
}
static W32_API char* w32_StrChrA(const char* text, unsigned short ch) {
    if (!text) return (char*)0;
    for (int i = 0;; ++i) {
        if ((unsigned char)text[i] == (ch & 0xFF)) return (char*)text + i;
        if (!text[i]) return (char*)0;
    }
}
static W32_API unsigned short* w32_StrChrW(const unsigned short* text,
                                           unsigned short ch) {
    if (!text) return (unsigned short*)0;
    for (int i = 0;; ++i) {
        if (text[i] == ch) return (unsigned short*)text + i;
        if (!text[i]) return (unsigned short*)0;
    }
}
static W32_API int w32_StrToIntA(const char* text) {
    if (!text) return 0;
    int i = 0, sign = 1, value = 0;
    while (text[i] == ' ' || text[i] == '\t') ++i;
    if (text[i] == '-') {
        sign = -1;
        ++i;
    } else if (text[i] == '+') {
        ++i;
    }
    while (text[i] >= '0' && text[i] <= '9')
        value = value * 10 + (text[i++] - '0');
    return sign * value;
}
static W32_API int w32_StrToIntW(const unsigned short* text) {
    char narrow[64];
    w32_explorer_narrow(narrow, sizeof(narrow), text);
    return w32_StrToIntA(narrow);
}
static W32_API char* w32_PathAppendA(char* path, const char* more) {
    if (!path || !more) return (char*)0;
    int len = w32_strlen(path);
    if (len > 0 && path[len - 1] != '\\' && path[len - 1] != '/')
        path[len++] = '\\';
    int i = 0;
    while (more[i] == '\\' || more[i] == '/') ++i;
    while (more[i]) path[len++] = more[i++];
    path[len] = '\0';
    return path;
}
static W32_API unsigned short* w32_PathAppendW(unsigned short* path,
                                               const unsigned short* more) {
    char narrow_path[320], narrow_more[256];
    w32_explorer_narrow(narrow_path, sizeof(narrow_path), path);
    w32_explorer_narrow(narrow_more, sizeof(narrow_more), more);
    if (!w32_PathAppendA(narrow_path, narrow_more))
        return (unsigned short*)0;
    for (int i = 0;; ++i) {
        path[i] = (unsigned char)narrow_path[i];
        if (!narrow_path[i]) break;
    }
    return path;
}
static W32_API char* w32_StrFormatByteSizeA(w32_i64 size, char* buffer,
                                            w32_u32 buffer_size) {
    if (!buffer || buffer_size == 0) return (char*)0;
    static const char* units[] = {"bytes", "KB", "MB", "GB", "TB"};
    int unit = 0;
    w32_i64 value = size;
    while (value >= 1024 && unit < 4) {
        value = (value + 512) / 1024;
        ++unit;
    }
    // "<value> <unit>" built by hand.
    char tmp[48];
    int pos = 0;
    char digits[24];
    int dn = 0;
    w32_i64 v = value;
    if (v == 0) digits[dn++] = '0';
    while (v > 0) {
        digits[dn++] = (char)('0' + (int)(v % 10));
        v /= 10;
    }
    while (dn > 0) tmp[pos++] = digits[--dn];
    tmp[pos++] = ' ';
    for (int i = 0; units[unit][i]; ++i) tmp[pos++] = units[unit][i];
    tmp[pos] = '\0';
    w32_copy_str(buffer, (int)buffer_size, tmp);
    return buffer;
}
static W32_API unsigned short* w32_StrFormatByteSizeW(
    w32_i64 size, unsigned short* buffer, w32_u32 buffer_size) {
    char narrow[64];
    if (!w32_StrFormatByteSizeA(size, narrow, sizeof(narrow)))
        return (unsigned short*)0;
    if (!buffer || buffer_size == 0) return (unsigned short*)0;
    int len = w32_strlen(narrow);
    int copy = len < (int)buffer_size - 1 ? len : (int)buffer_size - 1;
    for (int i = 0; i < copy; ++i) buffer[i] = (unsigned char)narrow[i];
    buffer[copy] = 0;
    return buffer;
}

// ---- comctl32 image lists ----------------------------------------------
#define W32_MAX_IMAGE_LISTS 8
#define W32_MAX_IMAGES 64
struct W32ImageList {
    int used;
    int width, height;
    int count;
    w32_u32 flags;
    w32_u32 bk_color; // COLORREF, CLR_NONE = transparent
    void* images[W32_MAX_IMAGES];
    void* masks[W32_MAX_IMAGES];
};
static struct W32ImageList w32_image_lists[W32_MAX_IMAGE_LISTS];
static struct W32ImageList* w32_image_list_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if (v < 0x5300 || v >= 0x5300 + W32_MAX_IMAGE_LISTS)
        return (struct W32ImageList*)0;
    struct W32ImageList* list = &w32_image_lists[v - 0x5300];
    return list->used ? list : (struct W32ImageList*)0;
}
static int w32_image_list_draw_scaled(void* handle, int index,
                                      struct W32Canvas* canvas, int x,
                                      int y, int w, int h) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list || !canvas || index < 0 || index >= list->count ||
        w <= 0 || h <= 0)
        return 0;
    int bmp = w32_gdi_index(list->images[index], W32_GDI_BITMAP);
    if (bmp < 0 || !w32_gdi[bmp].pixels) return 0;
    struct W32GdiObject* image = &w32_gdi[bmp];
    int mask_bmp = list->masks[index]
        ? w32_gdi_index(list->masks[index], W32_GDI_BITMAP) : -1;
    struct W32GdiObject* mask =
        mask_bmp >= 0 ? &w32_gdi[mask_bmp] : (struct W32GdiObject*)0;
    // Source cell: a strip bitmap holds count cells side by side
    // (ImageList_Add of one wide bitmap is how toolbars load a
    // whole strip); a single-image bitmap is used whole.
    int cell_w = list->width;
    int cell_h = list->height;
    int cell_x = 0;
    if (image->width >= cell_w * (index + 1) &&
        image->width > cell_w && list->count > 1)
        cell_x = index * cell_w;
    else if (image->width < cell_w)
        cell_w = image->width;
    if (image->height < cell_h) cell_h = image->height;
    if (cell_w <= 0 || cell_h <= 0) return 0;
    for (int row = 0; row < h; ++row) {
        int sy = row * cell_h / h;
        for (int col = 0; col < w; ++col) {
            int sx = col * cell_w / w;
            w32_u32 pixel = image->pixels[sy * image->width +
                                          cell_x + sx];
            // GDI bitmap storage is frame pixels (AARRGGBB).
            // A zero alpha with non-zero colour is a legacy
            // 24bpp-style bitmap: treat as opaque. A fully zero
            // pixel is transparent.
            if ((pixel >> 24) == 0) {
                if (!(pixel & 0x00FFFFFFu)) continue;
                pixel |= 0xFF000000u;
            }
            if (mask && mask->pixels && sx < mask->width &&
                sy < mask->height) {
                w32_u32 m = mask->pixels[sy * mask->width + sx];
                // Mask convention: white = transparent.
                if ((m & 0x00FFFFFFu) == 0x00FFFFFFu) continue;
            }
            w32_canvas_put(canvas, x + col, y + row, pixel);
        }
    }
    return 1;
}
static W32_API void* w32_ImageList_Create(int width, int height,
                                          w32_u32 flags, int initial,
                                          int grow) {
    (void)initial;
    (void)grow;
    if (width <= 0 || height <= 0) return (void*)0;
    w32_toolbar_icon_hook = w32_image_list_draw_scaled;
    for (int i = 0; i < W32_MAX_IMAGE_LISTS; ++i) {
        if (w32_image_lists[i].used) continue;
        struct W32ImageList* list = &w32_image_lists[i];
        list->used = 1;
        list->width = width;
        list->height = height;
        list->count = 0;
        list->flags = flags;
        list->bk_color = 0xFFFFFFFFu; // CLR_NONE
        for (int j = 0; j < W32_MAX_IMAGES; ++j) {
            list->images[j] = (void*)0;
            list->masks[j] = (void*)0;
        }
        return (void*)(unsigned long)(0x5300 + i);
    }
    return (void*)0;
}
static W32_API int w32_ImageList_Add(void* handle, void* bitmap,
                                     void* mask) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list || w32_gdi_index(bitmap, W32_GDI_BITMAP) < 0) return -1;
    if (list->count >= W32_MAX_IMAGES) return -1;
    list->images[list->count] = bitmap;
    list->masks[list->count] =
        w32_gdi_index(mask, W32_GDI_BITMAP) >= 0 ? mask : (void*)0;
    return list->count++;
}
static W32_API int w32_ImageList_GetImageCount(void* handle) {
    struct W32ImageList* list = w32_image_list_of(handle);
    return list ? list->count : 0;
}
static W32_API int w32_ImageList_Remove(void* handle, int index) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list) return 0;
    if (index < 0) {
        list->count = 0;
        return 1;
    }
    if (index >= list->count) return 0;
    for (int i = index + 1; i < list->count; ++i) {
        list->images[i - 1] = list->images[i];
        list->masks[i - 1] = list->masks[i];
    }
    --list->count;
    return 1;
}
static W32_API int w32_ImageList_Destroy(void* handle) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list) return 0;
    list->used = 0;
    list->count = 0;
    return 1;
}
static W32_API int w32_ImageList_Draw(void* handle, int index, void* hdc,
                                      int x, int y, w32_u32 style) {
    (void)style;
    struct W32ImageList* list = w32_image_list_of(handle);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!list || !dc) return 0;
    struct W32Canvas canvas;
    if (!w32_dc_canvas(dc, &canvas)) return 0;
    return w32_image_list_draw_scaled(handle, index, &canvas, x, y,
                                      list->width, list->height);
}
static W32_API int w32_ImageList_DrawEx(void* handle, int index,
                                        void* hdc, int x, int y, int dx,
                                        int dy, w32_u32 bk, w32_u32 fg,
                                        w32_u32 style) {
    (void)bk; (void)fg; (void)style;
    struct W32ImageList* list = w32_image_list_of(handle);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!list || !dc) return 0;
    struct W32Canvas canvas;
    if (!w32_dc_canvas(dc, &canvas)) return 0;
    return w32_image_list_draw_scaled(
        handle, index, &canvas, x, y, dx > 0 ? dx : list->width,
        dy > 0 ? dy : list->height);
}
static W32_API int w32_ImageList_GetIconSize(void* handle, int* cx,
                                             int* cy) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list) return 0;
    if (cx) *cx = list->width;
    if (cy) *cy = list->height;
    return 1;
}
static W32_API int w32_ImageList_SetIconSize(void* handle, int cx,
                                             int cy) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list || cx <= 0 || cy <= 0) return 0;
    list->width = cx;
    list->height = cy;
    list->count = 0; // Windows removes all images on resize
    return 1;
}
static W32_API w32_u32 w32_ImageList_SetBkColor(void* handle,
                                                w32_u32 color) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list) return 0xFFFFFFFFu;
    w32_u32 old = list->bk_color;
    list->bk_color = color;
    return old;
}
static W32_API w32_u32 w32_ImageList_GetBkColor(void* handle) {
    struct W32ImageList* list = w32_image_list_of(handle);
    return list ? list->bk_color : 0xFFFFFFFFu;
}
static W32_API int w32_ImageList_Replace(void* handle, int index,
                                         void* bitmap, void* mask) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list || index < 0 || index >= list->count ||
        w32_gdi_index(bitmap, W32_GDI_BITMAP) < 0)
        return 0;
    list->images[index] = bitmap;
    list->masks[index] =
        w32_gdi_index(mask, W32_GDI_BITMAP) >= 0 ? mask : (void*)0;
    return 1;
}
static W32_API int w32_ImageList_SetImageCount(void* handle,
                                               w32_u32 count) {
    struct W32ImageList* list = w32_image_list_of(handle);
    if (!list || count > W32_MAX_IMAGES) return 0;
    if ((int)count < list->count) list->count = (int)count;
    return 1;
}

// ---- hooks / deferred positioning / message extras -------------------
// Hooks are registered and can be removed; the input path does not
// dispatch WH_* callbacks yet, so CallNextHookEx reports the
// message unhandled (0) rather than pretending a hook ran. That is
// a documented partial implementation.
struct W32Hook {
    int used;
    int type;
    void* proc;
    void* module;
    w32_u32 thread_id;
};
static struct W32Hook w32_hooks[16] __attribute__((used));
static w32_i64 w32_message_extra_info __attribute__((used));
static W32_API void* w32_SetWindowsHookExW(int type, void* proc,
                                           void* module,
                                           w32_u32 thread_id) {
    if (!proc) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return (void*)0;
    }
    for (int i = 0; i < 16; ++i) {
        if (w32_hooks[i].used) continue;
        w32_hooks[i].used = 1;
        w32_hooks[i].type = type;
        w32_hooks[i].proc = proc;
        w32_hooks[i].module = module;
        w32_hooks[i].thread_id = thread_id;
        return (void*)(unsigned long)(0x484F4F4Bu + (unsigned long)i);
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return (void*)0;
}
static W32_API void* w32_SetWindowsHookExA(int type, void* proc,
                                           void* module,
                                           w32_u32 thread_id) {
    return w32_SetWindowsHookExW(type, proc, module, thread_id);
}
static W32_API int w32_UnhookWindowsHookEx(void* hook) {
    unsigned long value = (unsigned long)hook;
    if (value < 0x484F4F4Bu || value >= 0x484F4F4Bu + 16) {
        w32_last_error = 1404; // ERROR_INVALID_HOOK_HANDLE
        return 0;
    }
    int i = (int)(value - 0x484F4F4Bu);
    if (!w32_hooks[i].used) {
        w32_last_error = 1404;
        return 0;
    }
    w32_hooks[i].used = 0;
    return 1;
}
static W32_API w32_i64 w32_CallNextHookEx(void* hook, int code,
                                          w32_u64 wparam,
                                          w32_i64 lparam) {
    (void)hook; (void)code; (void)wparam; (void)lparam;
    return 0; // no further hook in the chain ran
}
static W32_API w32_i64 w32_SetMessageExtraInfo(w32_i64 info) {
    w32_i64 previous = w32_message_extra_info;
    w32_message_extra_info = info;
    return previous;
}
static W32_API w32_i64 w32_GetMessageExtraInfo(void) {
    return w32_message_extra_info;
}
static W32_API int w32_InSendMessage(void) {
    return 0; // single thread: never inside a sent message here
}
// Deferred window positioning: Begin/Defer collect, End applies
// through the real SetWindowPos path. The batch holds 128
// entries: a taskbar-wide relayout defers more than the old
// 16, and the 17th call returning NULL silently discarded
// the whole batch (hdwp chain), leaving children at size 0.
struct W32DeferPos {
    int used;
    int count;
    struct {
        void* hwnd;
        void* after;
        int x, y, w, h;
        w32_u32 flags;
    } items[128];
};
static struct W32DeferPos w32_defer_positions[8] __attribute__((used));
static W32_API void* w32_BeginDeferWindowPos(int count) {
    if (count < 0) {
        w32_last_error = 87;
        return (void*)0;
    }
    for (int i = 0; i < 8; ++i) {
        if (w32_defer_positions[i].used) continue;
        w32_defer_positions[i].used = 1;
        w32_defer_positions[i].count = 0;
        return (void*)(unsigned long)(0x4445504Fu + (unsigned long)i);
    }
    w32_last_error = 8;
    return (void*)0;
}
W32_SHELL_HELPER struct W32DeferPos* w32_defer_of(void* handle) {
    unsigned long value = (unsigned long)handle;
    if (value < 0x4445504Fu || value >= 0x4445504Fu + 8)
        return (struct W32DeferPos*)0;
    struct W32DeferPos* defer = &w32_defer_positions[value - 0x4445504Fu];
    return defer->used ? defer : (struct W32DeferPos*)0;
}
static W32_API void* w32_DeferWindowPos(void* handle, void* hwnd,
                                        void* after, int x, int y,
                                        int w, int h, w32_u32 flags) {
    struct W32DeferPos* defer = w32_defer_of(handle);
    if (!defer || !w32_win(w32_index_of(hwnd)) ||
        defer->count >= 128) {
        w32_last_error = 87;
        return (void*)0;
    }
    int i = defer->count++;
    defer->items[i].hwnd = hwnd;
    defer->items[i].after = after;
    defer->items[i].x = x;
    defer->items[i].y = y;
    defer->items[i].w = w;
    defer->items[i].h = h;
    defer->items[i].flags = flags;
    return handle;
}
static W32_API int w32_EndDeferWindowPos(void* handle) {
    struct W32DeferPos* defer = w32_defer_of(handle);
    if (!defer) {
        w32_last_error = 87;
        return 0;
    }
    int ok = 1;
    for (int i = 0; i < defer->count; ++i) {
        if (!w32_SetWindowPos(defer->items[i].hwnd,
                              defer->items[i].after,
                              defer->items[i].x, defer->items[i].y,
                              defer->items[i].w, defer->items[i].h,
                              defer->items[i].flags))
            ok = 0;
    }
    defer->used = 0;
    defer->count = 0;
    return ok;
}
// GetUpdateRect(hwnd, rect, erase): the whole client area when a
// paint is pending, empty (FALSE) otherwise.
static W32_API int w32_GetUpdateRect(void* hwnd, void* rect,
                                     int erase) {
    (void)erase;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) {
        w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
        return 0;
    }
    if (rect) {
        int* r = (int*)rect;
        r[0] = 0; r[1] = 0;
        r[2] = win->needs_paint ? win->w : 0;
        r[3] = win->needs_paint ? win->h : 0;
    }
    return win->needs_paint != 0;
}
// GetWindowRgnBox(hwnd, rect): no window regions are set in this
// runtime, so the box is the window rect and the result is
// SIMPLEREGION (2) only when a region exists; NULLREGION (1) with
// an empty rect otherwise -- matching a regionless window.
static W32_API int w32_GetWindowRgnBox(void* hwnd, void* rect) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) {
        w32_last_error = 1400;
        return 0; // ERROR
    }
    if (rect) {
        int* r = (int*)rect;
        r[0] = 0; r[1] = 0; r[2] = 0; r[3] = 0;
    }
    return 1; // NULLREGION
}
static W32_API int w32_GetClassInfoW(void* instance,
                                     const unsigned short* name,
                                     void* info) {
    // WNDCLASSW and WNDCLASSEXW share the leading layout this
    // runtime fills; forward to the Ex implementation.
    return w32_GetClassInfoExW(instance, name, info);
}
static W32_API int w32_EnumThreadWindows(w32_u32 thread_id, void* proc,
                                         w32_i64 lparam) {
    (void)thread_id; // one thread owns every window here
    if (!proc) {
        w32_last_error = 87;
        return 0;
    }
    typedef int (*EnumProc)(void*, w32_i64) __attribute__((ms_abi));
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (!w32_windows[i].used || w32_windows[i].parent >= 0)
            continue;
        if (!((EnumProc)proc)(w32_hwnd_of(i), lparam)) break;
    }
    return 1;
}
// SendMessageTimeoutW: delivery is synchronous in this runtime, so
// the timeout never expires; the result is written when asked.
static W32_API w32_i64 w32_SendMessageTimeoutW(
    void* hwnd, w32_u32 message, w32_u64 wparam, w32_i64 lparam,
    w32_u32 flags, w32_u32 timeout, w32_u64* result) {
    (void)flags; (void)timeout;
    if (!w32_win(w32_index_of(hwnd))) {
        w32_last_error = 1400;
        return 0;
    }
    w32_i64 value = w32_SendMessageA(hwnd, message, wparam, lparam);
    if (result) *result = (w32_u64)value;
    return 1;
}
static W32_API int w32_SendMessageCallbackW(void* hwnd, w32_u32 message,
                                            w32_u64 wparam,
                                            w32_i64 lparam, void* callback,
                                            w32_u64 data) {
    if (!w32_win(w32_index_of(hwnd))) {
        w32_last_error = 1400;
        return 0;
    }
    w32_i64 value = w32_SendMessageA(hwnd, message, wparam, lparam);
    if (callback) {
        typedef void (*SendAsyncProc)(void*, w32_u32, w32_u64,
                                      w32_i64)
            __attribute__((ms_abi));
        ((SendAsyncProc)callback)(hwnd, message, data, value);
    }
    return 1;
}
// SetCoalescableTimer is SetTimer with coalescing tolerance; the
// timer model here already coalesces to the message pump.
static W32_API w32_u64 w32_SetCoalescableTimer(void* hwnd, w32_u64 id,
                                               w32_u32 interval,
                                               void* proc,
                                               w32_u32 tolerance) {
    (void)tolerance;
    return w32_SetTimer(hwnd, id, interval, proc);
}
// GDI extras with real state.
static W32_API int w32_GdiFlush(void) {
    w32_present_full();
    return 1;
}
static W32_API w32_u32 w32_GetBkColor(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu; // CLR_INVALID
    return dc->bk_color;
}
W32_SHELL_HELPER int w32_dc_slot(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return -1;
    return (int)(dc - w32_dcs);
}
// Viewport/window orgs live on the DC (win32_gdi.h) and shift
// drawing through w32_dc_effective_origin.
static W32_API int w32_SetViewportOrgEx(void* hdc, int x, int y,
                                        void* previous) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = dc->viewport_org_x;
        p[1] = dc->viewport_org_y;
    }
    dc->viewport_org_x = x;
    dc->viewport_org_y = y;
    return 1;
}
static W32_API int w32_GetViewportOrgEx(void* hdc, void* point) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !point) return 0;
    int* p = (int*)point;
    p[0] = dc->viewport_org_x;
    p[1] = dc->viewport_org_y;
    return 1;
}
static W32_API int w32_OffsetViewportOrgEx(void* hdc, int dx, int dy,
                                           void* previous) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    return w32_SetViewportOrgEx(hdc, dc->viewport_org_x + dx,
                                dc->viewport_org_y + dy, previous);
}
static W32_API int w32_OffsetWindowOrgEx(void* hdc, int dx, int dy,
                                         void* previous) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = dc->window_org_x;
        p[1] = dc->window_org_y;
    }
    dc->window_org_x += dx;
    dc->window_org_y += dy;
    return 1;
}

static void w32_explorer_user_reset(void) {
    w32_registered_count = 0;
    for (int i = 0; i < W32_MAX_DC; ++i) w32_dc_rop2[i] = 0;
    for (int i = 0; i < W32_MAX_IMAGE_LISTS; ++i) {
        w32_image_lists[i].used = 0;
        w32_image_lists[i].count = 0;
    }
    for (int i = 0; i < 16; ++i) w32_hooks[i].used = 0;
    for (int i = 0; i < 4; ++i) w32_defer_positions[i].used = 0;
    w32_message_extra_info = 0;
}

// USER32 #2005: NtUserSetChildWindowNoActivate(hwnd). Marks the
// child window so clicking it does not activate its parent --
// the tray buttons rely on this. Modelled as WS_EX_NOACTIVATE
// on the window, which the activation path honours.
static W32_API int w32_NtUserSetChildWindowNoActivate(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    win->ex_style |= 0x08000000u; // WS_EX_NOACTIVATE
    print("win32 trace: NtUserSetChildWindowNoActivate class=");
    print(win->class_name);
    print("\n");
    return 1;
}
