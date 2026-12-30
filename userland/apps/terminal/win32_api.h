#pragma once
// Win32 runtime: user32 window/message layer and kernel32 basics.
//
// Window procedures are called with the Microsoft x64 ABI. Messages
// the runtime synthesises: WM_CREATE, WM_SIZE, WM_SHOWWINDOW,
// WM_PAINT, WM_COMMAND (controls), WM_LBUTTONDOWN/UP, WM_MOUSEMOVE,
// WM_KEYDOWN/WM_CHAR/WM_KEYUP, WM_TIMER, WM_CLOSE, WM_DESTROY,
// WM_SETFOCUS/WM_KILLFOCUS, WM_CTLCOLOR* is not sent (controls use
// the system colours), WM_ERASEBKGND is answered by the background
// fill in BeginPaint.

typedef w32_i64 (*W32WndProc)(void*, w32_u32, w32_u64, w32_i64)
    __attribute__((ms_abi));

#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_MOVE 0x0003
#define WM_SIZE 0x0005
#define WM_ACTIVATE 0x0006
#define WM_SETFOCUS 0x0007
#define WM_KILLFOCUS 0x0008
#define WM_ENABLE 0x000A
#define WM_SETTEXT 0x000C
#define WM_GETTEXT 0x000D
#define WM_GETTEXTLENGTH 0x000E
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_QUIT 0x0012
#define WM_ERASEBKGND 0x0014
#define WM_SHOWWINDOW 0x0018
#define WM_SETCURSOR 0x0020
#define WM_MOUSEACTIVATE 0x0021
#define WM_GETMINMAXINFO 0x0024
#define WM_SETFONT 0x0030
#define WM_GETFONT 0x0031
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_SYSKEYDOWN 0x0104
#define WM_INITDIALOG 0x0110
#define WM_COMMAND 0x0111
#define WM_SYSCOMMAND 0x0112
#define WM_TIMER 0x0113
#define WM_HSCROLL 0x0114
#define WM_VSCROLL 0x0115
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONDOWN 0x0201
#define WM_LBUTTONUP 0x0202
#define WM_LBUTTONDBLCLK 0x0203
#define WM_RBUTTONDOWN 0x0204
#define WM_RBUTTONUP 0x0205
#define WM_MOUSEWHEEL 0x020A
#define WM_PARENTNOTIFY 0x0210
#define WM_CAPTURECHANGED 0x0215
#define WM_NCHITTEST 0x0084
#define WM_NCLBUTTONDOWN 0x00A1
#define WM_USER 0x0400

#define WS_POPUP 0x80000000u
#define WS_CHILD 0x40000000u
#define WS_VISIBLE 0x10000000u
#define WS_DISABLED 0x08000000u
#define WS_CLIPSIBLINGS 0x04000000u
#define WS_CLIPCHILDREN 0x02000000u
#define WS_CAPTION 0x00C00000u
#define WS_BORDER 0x00800000u
#define WS_DLGFRAME 0x00400000u
#define WS_VSCROLL 0x00200000u
#define WS_HSCROLL 0x00100000u
#define WS_SYSMENU 0x00080000u
#define WS_THICKFRAME 0x00040000u
#define WS_MINIMIZEBOX 0x00020000u
#define WS_MAXIMIZEBOX 0x00010000u
#define WS_TABSTOP 0x00010000u
#define WS_GROUP 0x00020000u

struct W32Timer {
    int used;
    int window_index;
    w32_u64 id;
    w32_u32 interval_ms;
    long next_ms;
    void* proc;
};
#define W32_MAX_TIMERS 16
static struct W32Timer w32_timers[W32_MAX_TIMERS];
static int w32_capture_index = -1;
static long w32_start_ms;

static long w32_now_ms(void) { return sagami_clock_ms(); }

static void w32_post(int hwnd_index, w32_u32 message, w32_u64 wparam,
                     w32_i64 lparam) {
    int next = (w32_queue_tail + 1) % W32_MSG_CAP;
    if (next == w32_queue_head) return; // full: drop, like a busy queue
    struct W32Msg* m = &w32_queue[w32_queue_tail];
    m->hwnd_index = hwnd_index;
    m->message = message;
    m->wparam = wparam;
    m->lparam = lparam;
    m->time = (w32_u32)w32_now_ms();
    m->pt_x = w32_mouse_x;
    m->pt_y = w32_mouse_y;
    w32_queue_tail = next;
}
static int w32_queue_pop(struct W32Msg* out) {
    if (w32_queue_head == w32_queue_tail) return 0;
    *out = w32_queue[w32_queue_head];
    w32_queue_head = (w32_queue_head + 1) % W32_MSG_CAP;
    return 1;
}

static w32_i64 w32_send(int index, w32_u32 message, w32_u64 wparam,
                        w32_i64 lparam);
static void w32_invalidate(int index) {
    struct W32Window* win = w32_win(index);
    if (win) win->needs_paint = 1;
}
static void w32_invalidate_top(void) {
    if (w32_top_index >= 0) w32_invalidate(w32_top_index);
}

// Control kind from a predefined class name.
static int w32_control_kind_of(const char* class_name) {
    if (w32_streq_ci(class_name, "BUTTON")) return W32_CTRL_BUTTON;
    if (w32_streq_ci(class_name, "STATIC")) return W32_CTRL_STATIC;
    if (w32_streq_ci(class_name, "EDIT")) return W32_CTRL_EDIT;
    if (w32_streq_ci(class_name, "LISTBOX")) return W32_CTRL_LISTBOX;
    if (w32_streq_ci(class_name, "COMBOBOX")) return W32_CTRL_COMBOBOX;
    if (w32_streq_ci(class_name, "SCROLLBAR")) return W32_CTRL_SCROLLBAR;
    return W32_CTRL_NONE;
}
static struct W32Class* w32_find_class(const char* name) {
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (w32_classes[i].used && w32_streq_ci(w32_classes[i].name, name))
            return &w32_classes[i];
    }
    return (struct W32Class*)0;
}

static void w32_open_frame(struct W32Window* top) {
    int fw = top->w;
    int fh = top->h;
    if (fw < 240) fw = 240;
    if (fh < 160) fh = 160;
    if (fw > W32_FRAME_MAX_W) fw = W32_FRAME_MAX_W;
    if (fh > W32_FRAME_MAX_H) fh = W32_FRAME_MAX_H;
    top->w = fw;
    top->h = fh;
    if (w32_frame_open && (int)w32_frame.width == fw &&
        (int)w32_frame.height == fh) {
        return;
    }
    if (w32_frame_open) {
        sagami_window_close(&w32_frame);
        w32_frame_open = 0;
    }
    if (sagami_window_open(&w32_frame, (unsigned int)fw, (unsigned int)fh,
                           top->title) == 0) {
        w32_frame_open = 1;
        sagami_window_set_raw_chrome(&w32_frame, 1);
        sagami_window_set_title(&w32_frame, top->title);
    }
}

// ---- class registration / window creation --------------------------

struct W32WndClassA {
    w32_u32 style;
    void* proc;
    int cls_extra;
    int wnd_extra;
    void* instance;
    void* icon;
    void* cursor;
    w32_u64 bg_brush;
    const char* menu_name;
    const char* class_name;
};
struct W32WndClassExA {
    w32_u32 size;
    w32_u32 style;
    void* proc;
    int cls_extra;
    int wnd_extra;
    void* instance;
    void* icon;
    void* cursor;
    w32_u64 bg_brush;
    const char* menu_name;
    const char* class_name;
    void* icon_small;
};

static unsigned short w32_register_class(const char* name, void* proc,
                                         w32_u32 style, w32_u64 bg_brush,
                                         void* icon, void* cursor) {
    if (!name || !name[0]) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    if (w32_find_class(name)) {
        w32_last_error = 1410; // ERROR_CLASS_ALREADY_EXISTS
        return 0;
    }
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (!w32_classes[i].used) {
            w32_classes[i].used = 1;
            w32_copy_str(w32_classes[i].name, sizeof(w32_classes[i].name),
                         name);
            w32_classes[i].proc = proc;
            w32_classes[i].style = style;
            w32_classes[i].bg_brush = bg_brush;
            w32_classes[i].icon = icon;
            w32_classes[i].cursor = cursor;
            return (unsigned short)(0xC000 + i);
        }
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return 0;
}
static W32_API unsigned short w32_RegisterClassA(
    const struct W32WndClassA* wc) {
    if (!wc) return 0;
    return w32_register_class(wc->class_name, wc->proc, wc->style,
                              wc->bg_brush, wc->icon, wc->cursor);
}
static W32_API unsigned short w32_RegisterClassExA(
    const struct W32WndClassExA* wc) {
    if (!wc) return 0;
    return w32_register_class(wc->class_name, wc->proc, wc->style,
                              wc->bg_brush, wc->icon, wc->cursor);
}
static W32_API unsigned short w32_RegisterClassW(const void* wc) {
    // WNDCLASSW has the same layout; only the strings are UTF-16.
    const struct W32WndClassA* a = (const struct W32WndClassA*)wc;
    if (!a) return 0;
    char name[64];
    w32_copy_wstr(name, sizeof(name), (const unsigned short*)a->class_name);
    return w32_register_class(name, a->proc, a->style, a->bg_brush, a->icon,
                              a->cursor);
}
static W32_API unsigned short w32_RegisterClassExW(const void* wc) {
    const struct W32WndClassExA* a = (const struct W32WndClassExA*)wc;
    if (!a) return 0;
    char name[64];
    w32_copy_wstr(name, sizeof(name), (const unsigned short*)a->class_name);
    return w32_register_class(name, a->proc, a->style, a->bg_brush, a->icon,
                              a->cursor);
}
static W32_API int w32_UnregisterClassA(const char* name, void* instance) {
    (void)instance;
    struct W32Class* cls = w32_find_class(name);
    if (!cls) return 0;
    cls->used = 0;
    return 1;
}

static int w32_create_window(w32_u32 ex_style, const char* class_name,
                             const char* title, w32_u32 style, int x, int y,
                             int w, int h, int parent_index, w32_i64 id,
                             void* instance, void* param) {
    (void)instance;
    if (!class_name) return -1;
    int kind = w32_control_kind_of(class_name);
    struct W32Class* cls = w32_find_class(class_name);
    if (kind == W32_CTRL_NONE && !cls) {
        w32_last_error = 1407; // ERROR_CANNOT_FIND_WND_CLASS
        return -1;
    }
    int index = -1;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (!w32_windows[i].used) {
            index = i;
            break;
        }
    }
    if (index < 0) return -1;
    struct W32Window* win = &w32_windows[index];
    for (unsigned int i = 0; i < sizeof(*win); ++i)
        ((unsigned char*)win)[i] = 0;
    win->used = 1;
    win->parent = parent_index;
    w32_copy_str(win->class_name, sizeof(win->class_name), class_name);
    w32_copy_str(win->title, sizeof(win->title), title ? title : "");
    w32_copy_str(win->text, sizeof(win->text), title ? title : "");
    win->style = style;
    win->ex_style = ex_style;
    win->control_kind = kind;
    win->id = id;
    win->enabled = (style & WS_DISABLED) == 0;
    win->visible = (style & WS_VISIBLE) != 0;
    win->list_sel = -1;
    win->scroll_max = 100;
    win->wndproc = cls ? cls->proc : (void*)0;
    int is_child = parent_index >= 0 || (style & WS_CHILD) != 0;
    if (is_child) {
        win->x = x;
        win->y = y;
        win->w = w;
        win->h = h;
    } else {
        win->x = x == (int)0x80000000 ? 80 : x;
        win->y = y == (int)0x80000000 ? 60 : y;
        win->w = w == (int)0x80000000 ? 640 : w;
        win->h = h == (int)0x80000000 ? 480 : h;
        if (w32_top_index < 0) w32_top_index = index;
    }
    // CREATESTRUCT for WM_CREATE (only lpCreateParams is commonly
    // read; the rest is filled best-effort).
    struct {
        void* create_params;
        void* instance;
        void* menu;
        void* parent;
        int cy, cx, y, x;
        long style;
        const char* name;
        const char* class_name;
        w32_u32 ex_style;
    } cs;
    cs.create_params = param;
    cs.instance = instance;
    cs.menu = (void*)(unsigned long)id;
    cs.parent = parent_index >= 0 ? w32_hwnd_of(parent_index) : (void*)0;
    cs.cy = win->h;
    cs.cx = win->w;
    cs.y = win->y;
    cs.x = win->x;
    cs.style = (long)style;
    cs.name = win->title;
    cs.class_name = win->class_name;
    cs.ex_style = ex_style;
    w32_i64 result = w32_send(index, WM_CREATE, 0, (w32_i64)(unsigned long)&cs);
    if (result == -1) {
        win->used = 0;
        if (w32_top_index == index) w32_top_index = -1;
        return -1;
    }
    if (!is_child) {
        int cw, ch;
        w32_client_size(win, &cw, &ch);
        w32_send(index, WM_SIZE, 0, (w32_i64)((ch << 16) | (cw & 0xFFFF)));
    }
    if (win->visible && !is_child) {
        w32_open_frame(win);
        w32_present_full();
    } else if (win->visible) {
        w32_invalidate_top();
    }
    return index;
}

static W32_API void* w32_CreateWindowExA(w32_u32 ex_style,
                                         const char* class_name,
                                         const char* title, w32_u32 style,
                                         int x, int y, int w, int h,
                                         void* parent, void* menu,
                                         void* instance, void* param) {
    int parent_index = w32_index_of(parent);
    int index = w32_create_window(ex_style, class_name, title, style, x, y,
                                  w, h, parent_index,
                                  (w32_i64)(unsigned long)menu, instance,
                                  param);
    return index < 0 ? (void*)0 : w32_hwnd_of(index);
}
static W32_API void* w32_CreateWindowExW(w32_u32 ex_style,
                                         const unsigned short* class_name,
                                         const unsigned short* title,
                                         w32_u32 style, int x, int y, int w,
                                         int h, void* parent, void* menu,
                                         void* instance, void* param) {
    char cls[64], ttl[128];
    // Class atoms arrive as small integers in the pointer.
    if ((unsigned long)class_name < 0x10000) {
        w32_copy_str(cls, sizeof(cls), "Window");
    } else {
        w32_copy_wstr(cls, sizeof(cls), class_name);
    }
    w32_copy_wstr(ttl, sizeof(ttl), title);
    return w32_CreateWindowExA(ex_style, cls, ttl, style, x, y, w, h, parent,
                               menu, instance, param);
}
static W32_API int w32_DestroyWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    w32_send(index, WM_DESTROY, 0, 0);
    // Destroy children first (they get no WM_DESTROY in this runtime
    // beyond the parent's, matching the common case).
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used && w32_windows[i].parent == index)
            w32_windows[i].used = 0;
    }
    win->used = 0;
    if (index == w32_top_index) {
        w32_top_index = -1;
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            if (w32_windows[i].used && w32_windows[i].parent < 0) {
                w32_top_index = i;
                break;
            }
        }
    }
    if (w32_top_index < 0 && w32_frame_open) {
        sagami_window_close(&w32_frame);
        w32_frame_open = 0;
    } else {
        w32_invalidate_top();
    }
    return 1;
}
static W32_API int w32_ShowWindow(void* hwnd, int cmd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    int was_visible = win->visible;
    // SW_HIDE=0, everything else shows (minimize/maximize are not
    // modelled; the window stays at its size).
    win->visible = cmd != 0;
    w32_send(index, WM_SHOWWINDOW, win->visible ? 1 : 0, 0);
    if (win->visible && win->parent < 0) {
        if (w32_top_index < 0) w32_top_index = index;
        w32_open_frame(win);
        win->needs_paint = 1;
        w32_present_full();
    } else {
        w32_invalidate_top();
    }
    return was_visible;
}
static W32_API int w32_UpdateWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (win->needs_paint) {
        win->needs_paint = 0;
        w32_send(index, WM_PAINT, 0, 0);
    }
    return 1;
}
static W32_API int w32_InvalidateRect(void* hwnd, const void* rect,
                                      int erase) {
    (void)rect; (void)erase;
    int index = w32_index_of(hwnd);
    if (index < 0) index = w32_top_index;
    w32_invalidate(index);
    return 1;
}
static W32_API int w32_ValidateRect(void* hwnd, const void* rect) {
    (void)rect;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (win) win->needs_paint = 0;
    return 1;
}
static W32_API int w32_SetWindowTextA(void* hwnd, const char* text) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    w32_copy_str(win->title, sizeof(win->title), text ? text : "");
    w32_copy_str(win->text, sizeof(win->text), text ? text : "");
    if (win->parent < 0 && w32_frame_open)
        sagami_window_set_title(&w32_frame, win->title);
    w32_invalidate_top();
    return 1;
}
static W32_API int w32_SetWindowTextW(void* hwnd,
                                      const unsigned short* text) {
    char buf[256];
    w32_copy_wstr(buf, sizeof(buf), text);
    return w32_SetWindowTextA(hwnd, buf);
}
static W32_API int w32_GetWindowTextA(void* hwnd, char* buffer, int cap) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !buffer || cap <= 0) return 0;
    const char* src = win->control_kind == W32_CTRL_EDIT ||
                              win->control_kind == W32_CTRL_COMBOBOX
                          ? win->text
                          : win->title;
    w32_copy_str(buffer, cap, src);
    return w32_strlen(buffer);
}
static W32_API int w32_GetWindowTextW(void* hwnd, unsigned short* buffer,
                                      int cap) {
    char buf[512];
    int n = w32_GetWindowTextA(hwnd, buf, sizeof(buf));
    if (!buffer || cap <= 0) return 0;
    int i = 0;
    while (i + 1 < cap && buf[i]) {
        buffer[i] = (unsigned char)buf[i];
        ++i;
    }
    buffer[i] = 0;
    return n < cap ? n : cap - 1;
}
static W32_API int w32_GetWindowTextLengthA(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    return w32_strlen(win->title);
}
struct W32Rect { int left, top, right, bottom; };
static W32_API int w32_GetWindowRect(void* hwnd, struct W32Rect* rect) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !rect) return 0;
    if (win->parent < 0) {
        rect->left = win->x;
        rect->top = win->y;
        rect->right = win->x + win->w;
        rect->bottom = win->y + win->h;
    } else {
        int ox, oy;
        w32_client_origin(&ox, &oy);
        rect->left = ox + win->x;
        rect->top = oy + win->y;
        rect->right = rect->left + win->w;
        rect->bottom = rect->top + win->h;
    }
    return 1;
}
static W32_API int w32_GetClientRect(void* hwnd, struct W32Rect* rect) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !rect) return 0;
    rect->left = 0;
    rect->top = 0;
    if (win->parent < 0) {
        int cw, ch;
        w32_client_size(win, &cw, &ch);
        rect->right = cw;
        rect->bottom = ch;
    } else {
        rect->right = win->w;
        rect->bottom = win->h;
    }
    return 1;
}
static W32_API int w32_MoveWindow(void* hwnd, int x, int y, int w, int h,
                                  int repaint) {
    (void)repaint;
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    win->x = x;
    win->y = y;
    win->w = w;
    win->h = h;
    if (win->parent < 0) {
        w32_open_frame(win);
        int cw, ch;
        w32_client_size(win, &cw, &ch);
        w32_send(index, WM_SIZE, 0, (w32_i64)((ch << 16) | (cw & 0xFFFF)));
        win->needs_paint = 1;
    }
    w32_invalidate_top();
    return 1;
}
static W32_API int w32_SetWindowPos(void* hwnd, void* after, int x, int y,
                                    int w, int h, w32_u32 flags) {
    (void)after;
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    if (!(flags & 0x0002)) { // SWP_NOMOVE
        win->x = x;
        win->y = y;
    }
    if (!(flags & 0x0001)) { // SWP_NOSIZE
        win->w = w;
        win->h = h;
        if (win->parent < 0) w32_open_frame(win);
    }
    if (flags & 0x0040) win->visible = 1; // SWP_SHOWWINDOW
    if (flags & 0x0080) win->visible = 0; // SWP_HIDEWINDOW
    w32_invalidate_top();
    return 1;
}
static W32_API int w32_EnableWindow(void* hwnd, int enable) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    int was = win->enabled;
    win->enabled = enable != 0;
    w32_invalidate_top();
    return !was;
}
static W32_API int w32_IsWindowEnabled(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win && win->enabled;
}
static W32_API int w32_IsWindowVisible(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win && win->visible;
}
static W32_API int w32_IsWindow(void* hwnd) {
    return w32_win(w32_index_of(hwnd)) != (struct W32Window*)0;
}
static W32_API void* w32_GetParent(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || win->parent < 0) return (void*)0;
    return w32_hwnd_of(win->parent);
}
static W32_API void* w32_GetDlgItem(void* parent, int id) {
    int parent_index = w32_index_of(parent);
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used && w32_windows[i].parent == parent_index &&
            w32_windows[i].id == id) {
            return w32_hwnd_of(i);
        }
    }
    return (void*)0;
}
static W32_API int w32_SetDlgItemTextA(void* parent, int id,
                                       const char* text) {
    void* item = w32_GetDlgItem(parent, id);
    return item ? w32_SetWindowTextA(item, text) : 0;
}
static W32_API int w32_GetDlgItemTextA(void* parent, int id, char* buffer,
                                       int cap) {
    void* item = w32_GetDlgItem(parent, id);
    return item ? w32_GetWindowTextA(item, buffer, cap) : 0;
}
static W32_API int w32_CheckDlgButton(void* parent, int id, int check) {
    struct W32Window* win =
        w32_win(w32_index_of(w32_GetDlgItem(parent, id)));
    if (!win) return 0;
    win->checked = check != 0;
    w32_invalidate_top();
    return 1;
}
static W32_API int w32_IsDlgButtonChecked(void* parent, int id) {
    struct W32Window* win =
        w32_win(w32_index_of(w32_GetDlgItem(parent, id)));
    return win && win->checked ? 1 : 0;
}
static W32_API void* w32_SetFocus(void* hwnd) {
    int index = w32_index_of(hwnd);
    int old = w32_focus_index;
    if (old >= 0 && old != index) w32_send(old, WM_KILLFOCUS, 0, 0);
    w32_focus_index = index;
    if (index >= 0) w32_send(index, WM_SETFOCUS, 0, 0);
    w32_invalidate_top();
    return old >= 0 ? w32_hwnd_of(old) : (void*)0;
}
static W32_API void* w32_GetFocus(void) {
    return w32_focus_index >= 0 ? w32_hwnd_of(w32_focus_index) : (void*)0;
}
static W32_API void* w32_SetCapture(void* hwnd) {
    int old = w32_capture_index;
    w32_capture_index = w32_index_of(hwnd);
    return old >= 0 ? w32_hwnd_of(old) : (void*)0;
}
static W32_API int w32_ReleaseCapture(void) {
    w32_capture_index = -1;
    return 1;
}
static W32_API void* w32_GetCapture(void) {
    return w32_capture_index >= 0 ? w32_hwnd_of(w32_capture_index)
                                  : (void*)0;
}
static W32_API int w32_GetClassNameA(void* hwnd, char* buffer, int cap) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !buffer) return 0;
    w32_copy_str(buffer, cap, win->class_name);
    return w32_strlen(buffer);
}
static W32_API void* w32_FindWindowA(const char* class_name,
                                     const char* title) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (!w32_windows[i].used) continue;
        if (class_name &&
            !w32_streq_ci(w32_windows[i].class_name, class_name)) {
            continue;
        }
        if (title && !w32_streq_ci(w32_windows[i].title, title)) continue;
        return w32_hwnd_of(i);
    }
    return (void*)0;
}
static W32_API w32_i64 w32_GetWindowLongPtrA(void* hwnd, int index) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    switch (index) {
    case -21: return win->user_data;              // GWLP_USERDATA
    case -4: return (w32_i64)(unsigned long)win->wndproc; // GWLP_WNDPROC
    case -16: return (w32_i64)win->style;         // GWL_STYLE
    case -20: return (w32_i64)win->ex_style;      // GWL_EXSTYLE
    case -12: return win->id;                     // GWLP_ID
    case -8: return (w32_i64)(unsigned long)win->menu; // GWLP_HMENU
    default: return 0;
    }
}
static W32_API w32_i64 w32_SetWindowLongPtrA(void* hwnd, int index,
                                             w32_i64 value) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    w32_i64 old = w32_GetWindowLongPtrA(hwnd, index);
    switch (index) {
    case -21: win->user_data = value; break;
    case -4: win->wndproc = (void*)(unsigned long)value; break;
    case -16: win->style = (w32_u32)value; break;
    case -20: win->ex_style = (w32_u32)value; break;
    case -12: win->id = value; break;
    default: break;
    }
    return old;
}
static W32_API int w32_GetSystemMetrics(int index) {
    switch (index) {
    case 0: return 1024;  // SM_CXSCREEN
    case 1: return 768;   // SM_CYSCREEN
    case 4: return W32_CAPTION; // SM_CYCAPTION
    case 5: case 6: return 1;   // SM_CXBORDER/YBORDER
    case 7: case 8: return W32_BORDER; // SM_CXDLGFRAME
    case 11: return 32;   // SM_CXICON
    case 12: return 32;   // SM_CYICON
    case 13: return 32;   // SM_CXCURSOR
    case 14: return 32;   // SM_CYCURSOR
    case 15: return 0;    // SM_CYMENU
    case 16: return 1024; // SM_CXFULLSCREEN
    case 17: return 740;  // SM_CYFULLSCREEN
    case 21: return 17;   // SM_CXVSCROLL
    case 2: return 17;    // SM_CYHSCROLL
    case 30: return 42;   // SM_CXSIZE
    case 31: return 24;   // SM_CYSIZE
    case 32: case 33: return W32_BORDER; // SM_CXFRAME/YFRAME
    case 43: return 0;    // SM_CMOUSEBUTTONS handled below
    case 67: return 0;    // SM_CLEANBOOT
    case 73: return 0;    // SM_MOUSEPRESENT handled below
    default: return 0;
    }
}

// ---- paint / DC ------------------------------------------------------

struct W32PaintStruct {
    void* hdc;
    int erase;
    struct W32Rect paint;
    int restore;
    int inc_update;
    unsigned char reserved[32];
};
static W32_API void* w32_BeginPaint(void* hwnd,
                                    struct W32PaintStruct* ps) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win || !ps) return (void*)0;
    win->needs_paint = 0;
    if (index == w32_top_index) w32_render_background();
    struct W32DC* dc = w32_dc_new(index);
    if (!dc) return (void*)0;
    ps->hdc = w32_dc_handle(dc);
    ps->erase = 0;
    int cw, ch;
    if (win->parent < 0) {
        w32_client_size(win, &cw, &ch);
    } else {
        cw = win->w;
        ch = win->h;
        int ox, oy;
        w32_client_origin(&ox, &oy);
        dc->origin_x = ox + win->x;
        dc->origin_y = oy + win->y;
    }
    ps->paint.left = 0;
    ps->paint.top = 0;
    ps->paint.right = cw;
    ps->paint.bottom = ch;
    return ps->hdc;
}
static W32_API int w32_EndPaint(void* hwnd,
                                const struct W32PaintStruct* ps) {
    (void)hwnd;
    if (ps && ps->hdc) {
        struct W32DC* dc = w32_dc_of(ps->hdc);
        if (dc) dc->used = 0;
    }
    w32_render_controls_and_present();
    return 1;
}
static W32_API void* w32_GetDC(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (index < 0) index = w32_top_index;
    struct W32DC* dc = w32_dc_new(index);
    if (!dc) return (void*)0;
    struct W32Window* win = w32_win(index);
    if (win && win->parent >= 0) {
        int ox, oy;
        w32_client_origin(&ox, &oy);
        dc->origin_x = ox + win->x;
        dc->origin_y = oy + win->y;
    }
    return w32_dc_handle(dc);
}
static W32_API int w32_ReleaseDC(void* hwnd, void* hdc) {
    (void)hwnd;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    dc->used = 0;
    // Drawing through GetDC should become visible.
    w32_render_controls_and_present();
    return 1;
}
static W32_API void* w32_GetWindowDC(void* hwnd) {
    // Window DC origin is the frame corner (includes the caption).
    void* hdc = w32_GetDC(hwnd);
    struct W32DC* dc = w32_dc_of(hdc);
    if (dc) {
        dc->origin_x = 0;
        dc->origin_y = 0;
    }
    return hdc;
}

// DrawText with DT_* flags (word wrap, alignment, single line).
static W32_API int w32_DrawTextA(void* hdc, const char* text, int length,
                                 struct W32Rect* rect, w32_u32 format) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !text || !rect) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    if (length < 0) length = w32_strlen(text);
    int fh = w32_dc_font_height(dc);
    int line_h = fh + 2;
    int width = rect->right - rect->left;
    int y = rect->top;
    int i = 0;
    int lines = 0;
    while (i < length) {
        // Find one line: explicit newline or word wrap.
        int line_len = 0;
        int last_space = -1;
        while (i + line_len < length && text[i + line_len] != '\n') {
            if (text[i + line_len] == ' ') last_space = line_len;
            ++line_len;
            if ((format & 0x10) && // DT_WORDBREAK
                w32_text_width_scaled(text + i, line_len, fh) > width &&
                last_space > 0) {
                line_len = last_space;
                break;
            }
        }
        int tw = w32_text_width_scaled(text + i, line_len, fh);
        int tx = rect->left;
        if (format & 0x1) tx = rect->left + (width - tw) / 2; // DT_CENTER
        if (format & 0x2) tx = rect->right - tw;              // DT_RIGHT
        if (!(format & 0x400)) { // not DT_CALCRECT
            if (dc->bk_mode == 2)
                w32_fill_rect(&c, tx, y, tw, fh,
                              w32_colorref(dc->bk_color));
            w32_draw_text(&c, tx, y, text + i, line_len,
                          w32_colorref(dc->text_color), fh);
        }
        ++lines;
        y += line_h;
        i += line_len;
        if (i < length && text[i] == '\n') ++i;
        else if (i < length && text[i] == ' ') ++i;
        if (format & 0x20) break; // DT_SINGLELINE
    }
    if (format & 0x400) rect->bottom = rect->top + lines * line_h;
    return lines * line_h;
}
static W32_API int w32_DrawTextW(void* hdc, const unsigned short* text,
                                 int length, struct W32Rect* rect,
                                 w32_u32 format) {
    char buf[1024];
    if (length < 0) length = w32_wstrlen(text);
    if (length > 1000) length = 1000;
    for (int i = 0; i < length; ++i)
        buf[i] = text[i] < 128 ? (char)text[i] : '?';
    buf[length] = '\0';
    return w32_DrawTextA(hdc, buf, length, rect, format);
}
static W32_API int w32_FillRect(void* hdc, const struct W32Rect* rect,
                                void* brush) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    w32_u32 color;
    unsigned long v = (unsigned long)brush;
    if (v >= 1 && v <= 31) {
        color = w32_colorref(w32_sys_color((int)v - 1));
    } else {
        int index = w32_gdi_index(brush, W32_GDI_BRUSH);
        color = index >= 0 ? w32_colorref(w32_gdi[index].color)
                           : w32_rgb(255, 255, 255);
    }
    w32_fill_rect(&c, rect->left, rect->top, rect->right - rect->left,
                  rect->bottom - rect->top, color);
    return 1;
}
static W32_API int w32_FrameRect(void* hdc, const struct W32Rect* rect,
                                 void* brush) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int index = w32_gdi_index(brush, W32_GDI_BRUSH);
    w32_u32 color = index >= 0 ? w32_colorref(w32_gdi[index].color)
                               : w32_rgb(0, 0, 0);
    w32_frame_rect(&c, rect->left, rect->top, rect->right - rect->left,
                   rect->bottom - rect->top, color);
    return 1;
}
static W32_API w32_u32 w32_GetSysColor(int index) {
    return w32_sys_color(index);
}
static W32_API void* w32_GetSysColorBrush(int index) {
    // System colour brushes are cached per index.
    static int cache[32];
    static int ready;
    if (!ready) {
        for (int i = 0; i < 32; ++i) cache[i] = -1;
        ready = 1;
    }
    if (index < 0 || index >= 32) return (void*)0;
    if (cache[index] < 0) {
        int i = w32_gdi_new(W32_GDI_BRUSH);
        if (i < 0) return (void*)0;
        w32_gdi[i].color = w32_sys_color(index);
        w32_gdi[i].stock = 1;
        cache[index] = i;
    }
    return w32_gdi_handle(W32_GDI_BRUSH, cache[index]);
}
static W32_API void* w32_LoadCursorA(void* instance, const char* name) {
    (void)instance;
    // Resource ids arrive as small integers; any cursor is the arrow
    // in this runtime (the desktop owns the pointer shape).
    return (void*)(unsigned long)(0x10000 +
                                  ((unsigned long)name & 0xFFFF));
}
static W32_API void* w32_LoadIconA(void* instance, const char* name) {
    (void)instance;
    return (void*)(unsigned long)(0x20000 +
                                  ((unsigned long)name & 0xFFFF));
}
static W32_API void* w32_LoadImageA(void* instance, const char* name,
                                    w32_u32 type, int cx, int cy,
                                    w32_u32 flags) {
    (void)instance; (void)cx; (void)cy; (void)flags;
    if (type == 1) return w32_LoadIconA(instance, name);
    if (type == 2) return w32_LoadCursorA(instance, name);
    return (void*)0; // bitmaps from resources are not loaded
}

// ---- default window procedure / control messages ---------------------

static w32_i64 w32_control_message(int index, w32_u32 message,
                                   w32_u64 wparam, w32_i64 lparam) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    // Listbox / combobox messages (LB_* 0x180, CB_* 0x140).
    if (win->control_kind == W32_CTRL_LISTBOX ||
        win->control_kind == W32_CTRL_COMBOBOX) {
        w32_u32 base = win->control_kind == W32_CTRL_LISTBOX ? 0x180 : 0x140;
        if (message == base + 0) { // ADDSTRING
            if (win->list_count >= 24) return -2;
            int slot = win->list_count++;
            w32_copy_str(win->list_items[slot],
                         sizeof(win->list_items[slot]),
                         (const char*)(unsigned long)lparam);
            w32_invalidate_top();
            return slot;
        }
        if (message == base + 1) { // INSERTSTRING
            int at = (int)wparam;
            if (at < 0 || at > win->list_count) at = win->list_count;
            if (win->list_count >= 24) return -2;
            for (int i = win->list_count; i > at; --i)
                w32_copy_str(win->list_items[i],
                             sizeof(win->list_items[i]),
                             win->list_items[i - 1]);
            w32_copy_str(win->list_items[at], sizeof(win->list_items[at]),
                         (const char*)(unsigned long)lparam);
            ++win->list_count;
            w32_invalidate_top();
            return at;
        }
        if (message == base + 2) { // DELETESTRING
            int at = (int)wparam;
            if (at < 0 || at >= win->list_count) return -1;
            for (int i = at; i + 1 < win->list_count; ++i)
                w32_copy_str(win->list_items[i],
                             sizeof(win->list_items[i]),
                             win->list_items[i + 1]);
            --win->list_count;
            w32_invalidate_top();
            return win->list_count;
        }
        if (message == base + 5) { // RESETCONTENT
            win->list_count = 0;
            win->list_sel = -1;
            w32_invalidate_top();
            return 0;
        }
        if (message == base + 6) { // SETCURSEL
            win->list_sel = (int)wparam;
            if (win->list_sel >= win->list_count) win->list_sel = -1;
            w32_invalidate_top();
            return win->list_sel;
        }
        if (message == base + 7) return win->list_sel;   // GETCURSEL
        if (message == base + 8) return win->list_count; // GETCOUNT
        if (message == base + 9) { // GETTEXT
            int at = (int)wparam;
            if (at < 0 || at >= win->list_count) return -1;
            char* out = (char*)(unsigned long)lparam;
            if (out) w32_copy_str(out, 256, win->list_items[at]);
            return w32_strlen(win->list_items[at]);
        }
        if (message == base + 10) { // GETTEXTLEN
            int at = (int)wparam;
            if (at < 0 || at >= win->list_count) return -1;
            return w32_strlen(win->list_items[at]);
        }
    }
    // Edit messages (EM_*).
    if (win->control_kind == W32_CTRL_EDIT) {
        if (message == 0x00B1) return 0; // EM_SETSEL
        if (message == 0x00B0) {         // EM_GETSEL
            if (wparam) *(w32_u32*)(unsigned long)wparam = 0;
            if (lparam)
                *(w32_u32*)(unsigned long)lparam =
                    (w32_u32)w32_strlen(win->text);
            return w32_strlen(win->text);
        }
        if (message == 0x00C5) { // EM_REPLACESEL
            const char* add = (const char*)(unsigned long)lparam;
            int len = w32_strlen(win->text);
            if (add) {
                int i = 0;
                while (len + 1 < (int)sizeof(win->text) && add[i])
                    win->text[len++] = add[i++];
                win->text[len] = '\0';
            }
            w32_invalidate_top();
            return 0;
        }
        if (message == 0x00BA) { // EM_GETLINECOUNT
            int lines = 1;
            for (int i = 0; win->text[i]; ++i)
                if (win->text[i] == '\n') ++lines;
            return lines;
        }
    }
    // Button messages (BM_*).
    if (win->control_kind == W32_CTRL_BUTTON) {
        if (message == 0x00F0) return win->checked ? 1 : 0; // BM_GETCHECK
        if (message == 0x00F1) { // BM_SETCHECK
            win->checked = wparam != 0;
            w32_invalidate_top();
            return 0;
        }
        if (message == 0x00F5) { // BM_CLICK
            if (win->parent >= 0) {
                w32_post(win->parent, WM_COMMAND,
                         (w32_u64)(win->id & 0xFFFF),
                         (w32_i64)(unsigned long)w32_hwnd_of(index));
            }
            return 0;
        }
    }
    // Scrollbar messages (SBM_*).
    if (win->control_kind == W32_CTRL_SCROLLBAR) {
        if (message == 0x00E0) { // SBM_SETPOS
            win->scroll_pos = (int)wparam;
            w32_invalidate_top();
            return win->scroll_pos;
        }
        if (message == 0x00E1) return win->scroll_pos; // SBM_GETPOS
        if (message == 0x00E2) { // SBM_SETRANGE
            win->scroll_min = (int)wparam;
            win->scroll_max = (int)lparam;
            return 0;
        }
        if (message == 0x00E3) { // SBM_GETRANGE
            if (wparam) *(int*)(unsigned long)wparam = win->scroll_min;
            if (lparam) *(int*)(unsigned long)lparam = win->scroll_max;
            return 0;
        }
    }
    return 0;
}

static W32_API w32_i64 w32_DefWindowProcA(void* hwnd, w32_u32 message,
                                          w32_u64 wparam, w32_i64 lparam) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    switch (message) {
    case WM_CLOSE:
        w32_DestroyWindow(hwnd);
        return 0;
    case WM_PAINT: {
        struct W32PaintStruct ps;
        w32_BeginPaint(hwnd, &ps);
        w32_EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETTEXT:
        w32_SetWindowTextA(hwnd, (const char*)(unsigned long)lparam);
        return 1;
    case WM_GETTEXT:
        return w32_GetWindowTextA(hwnd, (char*)(unsigned long)lparam,
                                  (int)wparam);
    case WM_GETTEXTLENGTH:
        return w32_GetWindowTextLengthA(hwnd);
    case WM_NCHITTEST:
        return 1; // HTCLIENT
    default:
        if (win->control_kind != W32_CTRL_NONE)
            return w32_control_message(index, message, wparam, lparam);
        return 0;
    }
}
static W32_API w32_i64 w32_DefWindowProcW(void* hwnd, w32_u32 message,
                                          w32_u64 wparam, w32_i64 lparam) {
    return w32_DefWindowProcA(hwnd, message, wparam, lparam);
}

static w32_i64 w32_send(int index, w32_u32 message, w32_u64 wparam,
                        w32_i64 lparam) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (win->wndproc) {
        W32WndProc proc = (W32WndProc)win->wndproc;
        return proc(w32_hwnd_of(index), message, wparam, lparam);
    }
    return w32_DefWindowProcA(w32_hwnd_of(index), message, wparam, lparam);
}
static W32_API w32_i64 w32_SendMessageA(void* hwnd, w32_u32 message,
                                        w32_u64 wparam, w32_i64 lparam) {
    int index = w32_index_of(hwnd);
    if (index < 0) return 0;
    // Broadcast (HWND_BROADCAST = 0xFFFF) is not modelled.
    return w32_send(index, message, wparam, lparam);
}
static W32_API w32_i64 w32_SendMessageW(void* hwnd, w32_u32 message,
                                        w32_u64 wparam, w32_i64 lparam) {
    return w32_SendMessageA(hwnd, message, wparam, lparam);
}
static W32_API int w32_PostMessageA(void* hwnd, w32_u32 message,
                                    w32_u64 wparam, w32_i64 lparam) {
    int index = w32_index_of(hwnd);
    if (index < 0) index = w32_top_index;
    w32_post(index, message, wparam, lparam);
    return 1;
}
static W32_API void w32_PostQuitMessage(int code) {
    w32_quit = 1;
    w32_quit_code = code;
    w32_post(w32_top_index, WM_QUIT, (w32_u64)code, 0);
}
static W32_API w32_i64 w32_SendDlgItemMessageA(void* parent, int id,
                                               w32_u32 message,
                                               w32_u64 wparam,
                                               w32_i64 lparam) {
    void* item = w32_GetDlgItem(parent, id);
    return item ? w32_SendMessageA(item, message, wparam, lparam) : 0;
}

// ---- input translation ------------------------------------------------

// Hit test in frame coordinates. Returns window index, or -2 for a
// caption button (which in *caption), or -1 for the top client area.
static int w32_hit_test(int fx, int fy, int* caption) {
    *caption = -1;
    for (int i = 0; i < 3; ++i) {
        int x, y, w, h;
        w32_caption_button_rect(i, &x, &y, &w, &h);
        if (fx >= x && fx < x + w && fy >= y && fy < y + h) {
            *caption = i;
            return -2;
        }
    }
    int ox, oy;
    w32_client_origin(&ox, &oy);
    int cx = fx - ox, cy = fy - oy;
    // Topmost child last created wins.
    for (int i = W32_MAX_WINDOWS - 1; i >= 0; --i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->parent != w32_top_index || !win->visible)
            continue;
        if (cx >= win->x && cx < win->x + win->w && cy >= win->y &&
            cy < win->y + win->h) {
            return i;
        }
    }
    return -1;
}

static void w32_activate_control(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || !win->enabled) return;
    if (win->control_kind == W32_CTRL_BUTTON) {
        int type = (int)(win->style & 0xF);
        if (type == 3 || type == 5) { // auto checkbox
            win->checked = !win->checked;
        } else if (type == 9) { // auto radio: clear siblings
            for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
                if (w32_windows[i].used &&
                    w32_windows[i].parent == win->parent &&
                    w32_windows[i].control_kind == W32_CTRL_BUTTON &&
                    (w32_windows[i].style & 0xF) == 9) {
                    w32_windows[i].checked = 0;
                }
            }
            win->checked = 1;
        }
        if (win->parent >= 0) {
            w32_post(win->parent, WM_COMMAND,
                     (w32_u64)(win->id & 0xFFFF) |
                         ((w32_u64)0 << 16), // BN_CLICKED
                     (w32_i64)(unsigned long)w32_hwnd_of(index));
        }
    } else if (win->control_kind == W32_CTRL_LISTBOX) {
        int item_h = 18;
        int oy;
        int ox;
        w32_client_origin(&ox, &oy);
        int rel_y = w32_mouse_y - oy - win->y - 1;
        int sel = rel_y / item_h;
        if (sel >= 0 && sel < win->list_count) {
            win->list_sel = sel;
            if (win->parent >= 0) {
                w32_post(win->parent, WM_COMMAND,
                         (w32_u64)(win->id & 0xFFFF) | ((w32_u64)1 << 16),
                         (w32_i64)(unsigned long)w32_hwnd_of(index));
            }
        }
    }
    w32_invalidate_top();
}

// Poll desktop input once; queue translated messages. Returns 1 if
// anything changed visually (hover/press), so callers can repaint.
static int w32_poll_input(void) {
    if (!w32_frame_open) return 0;
    int changed = 0;
    struct sagami_window_event event;
    while (sagami_window_poll_event(&w32_frame, &event)) {
        if (event.type == SAGAMI_WINDOW_EVENT_POINTER) {
            int fx = event.x, fy = event.y;
            int buttons = (int)event.buttons;
            int was_down = (w32_mouse_buttons & 1) != 0;
            int is_down = (buttons & 1) != 0;
            w32_mouse_x = fx;
            w32_mouse_y = fy;
            w32_mouse_buttons = buttons;
            int caption;
            int hit = w32_hit_test(fx, fy, &caption);
            int hover_caption = caption;
            int hover_control =
                hit >= 0 && w32_windows[hit].control_kind ==
                                W32_CTRL_BUTTON
                    ? hit
                    : -1;
            if (hover_caption != w32_hover_caption ||
                hover_control != w32_hover_control) {
                w32_hover_caption = hover_caption;
                w32_hover_control = hover_control;
                changed = 1;
            }
            int ox, oy;
            w32_client_origin(&ox, &oy);
            int cx = fx - ox, cy = fy - oy;
            w32_i64 lparam = (w32_i64)(((cy & 0xFFFF) << 16) | (cx & 0xFFFF));
            if (is_down && !was_down) {
                if (caption >= 0) {
                    w32_press_caption = caption;
                    changed = 1;
                } else if (hit >= 0) {
                    w32_press_control = hit;
                    w32_SetFocus(w32_hwnd_of(hit));
                    struct W32Window* win = w32_win(hit);
                    int rx = cx - win->x, ry = cy - win->y;
                    w32_post(hit, WM_LBUTTONDOWN, 1,
                             (w32_i64)(((ry & 0xFFFF) << 16) |
                                       (rx & 0xFFFF)));
                    changed = 1;
                } else if (w32_top_index >= 0 && fy >= W32_CAPTION) {
                    w32_post(w32_top_index, WM_LBUTTONDOWN, 1, lparam);
                }
            } else if (!is_down && was_down) {
                if (w32_press_caption >= 0) {
                    int which = w32_press_caption;
                    w32_press_caption = -1;
                    changed = 1;
                    if (caption == which && w32_top_index >= 0) {
                        if (which == 2) {
                            w32_post(w32_top_index, WM_CLOSE, 0, 0);
                        }
                        // Minimize/maximize are not modelled; the
                        // window keeps its size (documented).
                    }
                } else if (w32_press_control >= 0) {
                    int pressed = w32_press_control;
                    w32_press_control = -1;
                    changed = 1;
                    struct W32Window* win = w32_win(pressed);
                    if (win) {
                        int rx = cx - win->x, ry = cy - win->y;
                        w32_post(pressed, WM_LBUTTONUP, 0,
                                 (w32_i64)(((ry & 0xFFFF) << 16) |
                                           (rx & 0xFFFF)));
                    }
                    if (hit == pressed) w32_activate_control(pressed);
                } else if (w32_top_index >= 0 && fy >= W32_CAPTION) {
                    w32_post(w32_top_index, WM_LBUTTONUP, 0, lparam);
                }
            } else {
                if (hit >= 0) {
                    struct W32Window* win = w32_win(hit);
                    int rx = cx - win->x, ry = cy - win->y;
                    w32_post(hit, WM_MOUSEMOVE, is_down ? 1 : 0,
                             (w32_i64)(((ry & 0xFFFF) << 16) |
                                       (rx & 0xFFFF)));
                } else if (w32_top_index >= 0 && fy >= W32_CAPTION) {
                    w32_post(w32_top_index, WM_MOUSEMOVE, is_down ? 1 : 0,
                             lparam);
                }
            }
            if ((buttons & 2) && w32_top_index >= 0 && fy >= W32_CAPTION) {
                // Right button: single WM_RBUTTONDOWN per poll is
                // enough for menus that open on down.
                static int right_was_down;
                if (!right_was_down)
                    w32_post(w32_top_index, WM_RBUTTONDOWN, 2, lparam);
                right_was_down = 1;
            } else {
                // reset via a fresh static-free path
            }
        } else if (event.type == SAGAMI_WINDOW_EVENT_KEY) {
            if (!event.value) continue; // press only from the desktop
            int code = event.code;
            char ch = sagami_key_char(code);
            int target = w32_focus_index >= 0 ? w32_focus_index
                                              : w32_top_index;
            if (code == 1) { // Ctrl-Q: leave the program
                if (w32_top_index >= 0)
                    w32_post(w32_top_index, WM_CLOSE, 0, 0);
                continue;
            }
            if (code == 10) { // Escape closes, like a dialog
                if (w32_top_index >= 0)
                    w32_post(w32_top_index, WM_CLOSE, 0, 0);
                continue;
            }
            int vk = 0;
            if (ch >= 'a' && ch <= 'z') vk = ch - 'a' + 'A';
            else if (ch >= 'A' && ch <= 'Z') vk = ch;
            else if (ch >= '0' && ch <= '9') vk = ch;
            else if (ch == '\r') vk = 0x0D;
            else if (ch == ' ') vk = 0x20;
            else if (ch == '\b') vk = 0x08;
            else if (code == 3) vk = 0x26; // VK_UP
            else if (code == 4) vk = 0x28; // VK_DOWN
            else if (code == 5) vk = 0x25; // VK_LEFT
            else if (code == 6) vk = 0x27; // VK_RIGHT
            if (target >= 0 && vk) {
                w32_post(target, WM_KEYDOWN, (w32_u64)vk, 0);
                if (ch >= ' ' && ch <= '~')
                    w32_post(target, WM_CHAR, (w32_u64)(unsigned char)ch, 0);
                else if (ch == '\r' || ch == '\b')
                    w32_post(target, WM_CHAR, (w32_u64)(unsigned char)ch, 0);
                w32_post(target, WM_KEYUP, (w32_u64)vk, 0);
                // Edit control text entry.
                struct W32Window* win = w32_win(target);
                if (win && win->control_kind == W32_CTRL_EDIT &&
                    win->enabled) {
                    int len = w32_strlen(win->text);
                    if (ch == '\b' && len > 0) {
                        win->text[len - 1] = '\0';
                        changed = 1;
                    } else if (ch >= ' ' && ch <= '~' &&
                               len + 1 < (int)sizeof(win->text)) {
                        win->text[len] = ch;
                        win->text[len + 1] = '\0';
                        changed = 1;
                    } else if (ch == '\r' &&
                               (win->style & 0x0004u) &&
                               len + 1 < (int)sizeof(win->text)) {
                        win->text[len] = '\n';
                        win->text[len + 1] = '\0';
                        changed = 1;
                    }
                    if (changed && win->parent >= 0) {
                        w32_post(win->parent, WM_COMMAND,
                                 (w32_u64)(win->id & 0xFFFF) |
                                     ((w32_u64)0x0300 << 16), // EN_CHANGE
                                 (w32_i64)(unsigned long)
                                     w32_hwnd_of(target));
                    }
                }
                // Enter activates the default button.
                if (ch == '\r' && w32_top_index >= 0) {
                    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
                        if (w32_windows[i].used &&
                            w32_windows[i].parent == w32_top_index &&
                            w32_windows[i].control_kind ==
                                W32_CTRL_BUTTON &&
                            (w32_windows[i].style & 0xF) == 1) {
                            w32_activate_control(i);
                            break;
                        }
                    }
                }
            }
        }
    }
    // Timers.
    long now = w32_now_ms();
    for (int i = 0; i < W32_MAX_TIMERS; ++i) {
        if (w32_timers[i].used && now >= w32_timers[i].next_ms) {
            w32_timers[i].next_ms = now + (long)w32_timers[i].interval_ms;
            if (w32_timers[i].proc) {
                typedef void (*TimerProc)(void*, w32_u32, w32_u64, w32_u32)
                    __attribute__((ms_abi));
                TimerProc proc = (TimerProc)w32_timers[i].proc;
                proc(w32_hwnd_of(w32_timers[i].window_index), WM_TIMER,
                     w32_timers[i].id, (w32_u32)now);
            } else {
                w32_post(w32_timers[i].window_index, WM_TIMER,
                         w32_timers[i].id, 0);
            }
        }
    }
    if (changed) w32_invalidate_top();
    return changed;
}

struct W32MsgOut {
    void* hwnd;
    w32_u32 message;
    w32_u32 pad;
    w32_u64 wparam;
    w32_i64 lparam;
    w32_u32 time;
    int pt_x, pt_y;
};
static void w32_fill_msg(struct W32MsgOut* out, const struct W32Msg* m) {
    out->hwnd = m->hwnd_index >= 0 ? w32_hwnd_of(m->hwnd_index) : (void*)0;
    out->message = m->message;
    out->pad = 0;
    out->wparam = m->wparam;
    out->lparam = m->lparam;
    out->time = m->time;
    out->pt_x = m->pt_x;
    out->pt_y = m->pt_y;
}

// One pump step: input, timers, paint synthesis. Returns 1 when a
// message is ready in *out.
static int w32_pump_once(struct W32MsgOut* out) {
    w32_poll_input();
    struct W32Msg m;
    if (w32_queue_pop(&m)) {
        w32_fill_msg(out, &m);
        return 1;
    }
    struct W32Window* top = w32_win(w32_top_index);
    if (top && top->needs_paint && top->visible) {
        // WM_PAINT is generated, not queued, like Windows.
        out->hwnd = w32_hwnd_of(w32_top_index);
        out->message = WM_PAINT;
        out->pad = 0;
        out->wparam = 0;
        out->lparam = 0;
        out->time = (w32_u32)w32_now_ms();
        out->pt_x = w32_mouse_x;
        out->pt_y = w32_mouse_y;
        // needs_paint clears in BeginPaint; if the program never
        // calls it, clear here after one delivery to avoid spinning.
        top->needs_paint = 0;
        return 1;
    }
    if (w32_quit) {
        out->hwnd = (void*)0;
        out->message = WM_QUIT;
        out->pad = 0;
        out->wparam = (w32_u64)w32_quit_code;
        out->lparam = 0;
        out->time = (w32_u32)w32_now_ms();
        out->pt_x = 0;
        out->pt_y = 0;
        return 1;
    }
    return 0;
}

static W32_API int w32_GetMessageA(struct W32MsgOut* msg, void* hwnd,
                                   w32_u32 min_filter, w32_u32 max_filter) {
    (void)hwnd; (void)min_filter; (void)max_filter;
    if (!msg) return -1;
    while (1) {
        if (w32_pump_once(msg)) {
            return msg->message == WM_QUIT ? 0 : 1;
        }
        sagami_sleep(5);
        sagami_yield();
    }
}
static W32_API int w32_GetMessageW(struct W32MsgOut* msg, void* hwnd,
                                   w32_u32 min_filter, w32_u32 max_filter) {
    return w32_GetMessageA(msg, hwnd, min_filter, max_filter);
}
static W32_API int w32_PeekMessageA(struct W32MsgOut* msg, void* hwnd,
                                    w32_u32 min_filter, w32_u32 max_filter,
                                    w32_u32 remove) {
    (void)hwnd; (void)min_filter; (void)max_filter;
    if (!msg) return 0;
    struct W32MsgOut tmp;
    if (!w32_pump_once(&tmp)) return 0;
    *msg = tmp;
    if (!remove && tmp.message != WM_PAINT && tmp.message != WM_QUIT) {
        // Put it back at the head.
        w32_queue_head =
            (w32_queue_head + W32_MSG_CAP - 1) % W32_MSG_CAP;
        struct W32Msg* m = &w32_queue[w32_queue_head];
        m->hwnd_index = w32_index_of(tmp.hwnd);
        m->message = tmp.message;
        m->wparam = tmp.wparam;
        m->lparam = tmp.lparam;
        m->time = tmp.time;
        m->pt_x = tmp.pt_x;
        m->pt_y = tmp.pt_y;
    }
    return 1;
}
static W32_API int w32_PeekMessageW(struct W32MsgOut* msg, void* hwnd,
                                    w32_u32 min_filter, w32_u32 max_filter,
                                    w32_u32 remove) {
    return w32_PeekMessageA(msg, hwnd, min_filter, max_filter, remove);
}
static W32_API int w32_TranslateMessage(const struct W32MsgOut* msg) {
    (void)msg;
    return 0; // WM_CHAR is already synthesised with WM_KEYDOWN
}
static W32_API w32_i64 w32_DispatchMessageA(const struct W32MsgOut* msg) {
    if (!msg || !msg->hwnd) return 0;
    int index = w32_index_of(msg->hwnd);
    if (index < 0) return 0;
    return w32_send(index, msg->message, msg->wparam, msg->lparam);
}
static W32_API w32_i64 w32_DispatchMessageW(const struct W32MsgOut* msg) {
    return w32_DispatchMessageA(msg);
}
static W32_API int w32_WaitMessage(void) {
    struct W32MsgOut msg;
    while (!w32_pump_once(&msg)) {
        sagami_sleep(5);
        sagami_yield();
    }
    // Re-queue so GetMessage sees it.
    if (msg.message != WM_PAINT && msg.message != WM_QUIT)
        w32_post(w32_index_of(msg.hwnd), msg.message, msg.wparam,
                 msg.lparam);
    return 1;
}
static W32_API w32_u64 w32_SetTimer(void* hwnd, w32_u64 id,
                                    w32_u32 interval, void* proc) {
    int index = w32_index_of(hwnd);
    for (int i = 0; i < W32_MAX_TIMERS; ++i) {
        if (w32_timers[i].used && w32_timers[i].window_index == index &&
            w32_timers[i].id == id) {
            w32_timers[i].interval_ms = interval ? interval : 1;
            w32_timers[i].next_ms =
                w32_now_ms() + (long)w32_timers[i].interval_ms;
            w32_timers[i].proc = proc;
            return id;
        }
    }
    for (int i = 0; i < W32_MAX_TIMERS; ++i) {
        if (!w32_timers[i].used) {
            w32_timers[i].used = 1;
            w32_timers[i].window_index = index;
            w32_timers[i].id = id ? id : (w32_u64)(i + 1);
            w32_timers[i].interval_ms = interval ? interval : 1;
            w32_timers[i].next_ms =
                w32_now_ms() + (long)w32_timers[i].interval_ms;
            w32_timers[i].proc = proc;
            return w32_timers[i].id;
        }
    }
    return 0;
}
static W32_API int w32_KillTimer(void* hwnd, w32_u64 id) {
    int index = w32_index_of(hwnd);
    for (int i = 0; i < W32_MAX_TIMERS; ++i) {
        if (w32_timers[i].used && w32_timers[i].window_index == index &&
            w32_timers[i].id == id) {
            w32_timers[i].used = 0;
            return 1;
        }
    }
    return 0;
}
static W32_API int w32_GetCursorPos(struct W32Point* point) {
    if (!point) return 0;
    point->x = w32_mouse_x;
    point->y = w32_mouse_y;
    return 1;
}
static W32_API int w32_ScreenToClient(void* hwnd, struct W32Point* point) {
    (void)hwnd;
    if (!point) return 0;
    int ox, oy;
    w32_client_origin(&ox, &oy);
    point->x -= ox;
    point->y -= oy;
    return 1;
}
static W32_API int w32_ClientToScreen(void* hwnd, struct W32Point* point) {
    (void)hwnd;
    if (!point) return 0;
    int ox, oy;
    w32_client_origin(&ox, &oy);
    point->x += ox;
    point->y += oy;
    return 1;
}
static W32_API short w32_GetKeyState(int vk) {
    (void)vk;
    return 0;
}
static W32_API short w32_GetAsyncKeyState(int vk) {
    (void)vk;
    return 0;
}

// ---- MessageBox --------------------------------------------------------
// A real modal dialog drawn with the same Aero frame, centred over
// the owner window. It runs its own input pump (like Windows), so
// the owner does not receive messages while it is up.

static int w32_message_box(const char* text, const char* caption,
                           w32_u32 type) {
    if (!w32_frame_open) {
        // No window yet: report on the terminal instead of failing.
        print(caption ? caption : "Message");
        print(": ");
        print(text ? text : "");
        print("\n");
        return 1; // IDOK
    }
    // Buttons by MB_* type.
    const char* labels[3];
    int ids[3];
    int count = 0;
    switch (type & 0xF) {
    case 1: // MB_OKCANCEL
        labels[0] = "OK"; ids[0] = 1;
        labels[1] = "Cancel"; ids[1] = 2;
        count = 2;
        break;
    case 2: // MB_ABORTRETRYIGNORE
        labels[0] = "Abort"; ids[0] = 3;
        labels[1] = "Retry"; ids[1] = 4;
        labels[2] = "Ignore"; ids[2] = 5;
        count = 3;
        break;
    case 3: // MB_YESNOCANCEL
        labels[0] = "Yes"; ids[0] = 6;
        labels[1] = "No"; ids[1] = 7;
        labels[2] = "Cancel"; ids[2] = 2;
        count = 3;
        break;
    case 4: // MB_YESNO
        labels[0] = "Yes"; ids[0] = 6;
        labels[1] = "No"; ids[1] = 7;
        count = 2;
        break;
    case 5: // MB_RETRYCANCEL
        labels[0] = "Retry"; ids[0] = 4;
        labels[1] = "Cancel"; ids[1] = 2;
        count = 2;
        break;
    default: // MB_OK
        labels[0] = "OK"; ids[0] = 1;
        count = 1;
        break;
    }
    int icon = (int)((type >> 4) & 0xF); // 1 error 2 question 3 warn 4 info
    // Measure text (wrapped at 360px).
    int text_w = 0, lines = 1, line_w = 0;
    const char* p = text ? text : "";
    for (int i = 0; p[i]; ++i) {
        if (p[i] == '\n') {
            if (line_w > text_w) text_w = line_w;
            line_w = 0;
            ++lines;
        } else {
            line_w += sagami_font_char_advance((unsigned char)p[i]) * 15 / 17;
            if (line_w > 360) {
                if (line_w > text_w) text_w = line_w;
                line_w = 0;
                ++lines;
            }
        }
    }
    if (line_w > text_w) text_w = line_w;
    if (text_w > 380) text_w = 380;
    int dlg_w = text_w + (icon ? 76 : 40);
    if (dlg_w < 260) dlg_w = 260;
    if (dlg_w > (int)w32_frame.width - 32)
        dlg_w = (int)w32_frame.width - 32;
    int dlg_h = W32_CAPTION + 24 + lines * 19 + 52;
    int dlg_x = ((int)w32_frame.width - dlg_w) / 2;
    int dlg_y = ((int)w32_frame.height - dlg_h) / 2;
    if (dlg_y < 4) dlg_y = 4;

    int hover_btn = -1, press_btn = -1;
    int hover_cap = -1;
    int result = 0;
    while (!result) {
        // Draw: owner dimmed is skipped (frame is the owner); draw
        // the dialog over it. The owner is repainted afterwards.
        struct W32Canvas c = w32_frame_canvas();
        // Shadow.
        w32_rounded_fill(&c, dlg_x + 4, dlg_y + 5, dlg_w, dlg_h, 6,
                         w32_rgba(0, 0, 0, 55));
        // Glass frame (same recipe as the main window, smaller).
        for (int j = 0; j < dlg_h; ++j) {
            for (int i = 0; i < dlg_w; ++i) {
                if (!w32_rounded_inside(i, j, dlg_w, dlg_h, 6)) continue;
                w32_u32 col;
                if (j < W32_CAPTION) {
                    // Same sampled Aero glass as the main window.
                    int t = j * 255 / W32_CAPTION;
                    col = w32_rgba(162 + t * 39 / 255, 184 + t * 30 / 255,
                                   209 + t * 21 / 255, 255);
                } else {
                    col = w32_rgba(202, 216, 233, 255);
                }
                w32_canvas_put(&c, dlg_x + i, dlg_y + j, col);
            }
        }
        w32_rounded_border(&c, dlg_x, dlg_y, dlg_w, dlg_h, 6,
                           w32_rgba(32, 42, 54, 255));
        // Client.
        w32_fill_rect(&c, dlg_x + W32_BORDER, dlg_y + W32_CAPTION,
                      dlg_w - W32_BORDER * 2,
                      dlg_h - W32_CAPTION - W32_BORDER,
                      w32_rgb(240, 240, 240));
        // Title + glow.
        const char* cap = caption ? caption : "Message";
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                w32_draw_text(&c, dlg_x + 14 + dx, dlg_y + 12 + dy, cap, -1,
                              w32_rgba(255, 255, 255, 45), 15);
            }
        w32_draw_text(&c, dlg_x + 14, dlg_y + 12, cap, -1,
                      w32_rgb(0, 0, 0), 15);
        // Close button only.
        {
            int saved_hover = w32_hover_caption;
            int saved_press = w32_press_caption;
            w32_hover_caption = hover_cap == 2 ? 2 : -1;
            w32_press_caption = -1;
            // Draw at dialog position by temporarily offsetting:
            // caption button rect uses frame width, so draw manually.
            int bx = dlg_x + dlg_w - 12 - 42;
            int by = dlg_y + 9;
            for (int j = 0; j < 24; ++j) {
                w32_u32 col = w32_caption_button_row(
                    2, hover_cap == 2, 0, 1, j, 24);
                for (int i = 0; i < 42; ++i) {
                    if (!w32_rounded_inside(i, j, 42, 24, 3)) continue;
                    int edge = !w32_rounded_inside(i - 1, j, 42, 24, 3) ||
                               !w32_rounded_inside(i + 1, j, 42, 24, 3) ||
                               !w32_rounded_inside(i, j - 1, 42, 24, 3) ||
                               !w32_rounded_inside(i, j + 1, 42, 24, 3);
                    w32_canvas_put(&c, bx + i, by + j,
                                   edge ? w32_rgba(110, 60, 52, 255) : col);
                }
            }
            int cx = bx + 21, cy = by + 12;
            static const int offs[5][2] = {
                {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
            for (int pass = 0; pass < 5; ++pass) {
                w32_u32 col = pass == 4 ? w32_rgb(255, 255, 255)
                                        : w32_rgba(52, 64, 80, 220);
                int ox = offs[pass][0], oy = offs[pass][1];
                w32_line(&c, cx - 6 + ox, cy - 6 + oy, cx + 6 + ox,
                         cy + 6 + oy, col, 3);
                w32_line(&c, cx + 6 + ox, cy - 6 + oy, cx - 6 + ox,
                         cy + 6 + oy, col, 3);
            }
            w32_hover_caption = saved_hover;
            w32_press_caption = saved_press;
        }
        // Icon.
        int text_x = dlg_x + 20;
        if (icon) {
            int ix = dlg_x + 20, iy = dlg_y + W32_CAPTION + 18;
            if (icon == 3) { // warning triangle
                for (int j = 0; j < 32; ++j) {
                    int half = j * 16 / 32;
                    w32_fill_rect(&c, ix + 16 - half, iy + j, half * 2 + 1,
                                  1, w32_rgb(245, 200, 60));
                }
                w32_draw_text(&c, ix + 13, iy + 12, "!", 1,
                              w32_rgb(60, 50, 0), 17);
            } else {
                w32_u32 bg = icon == 1   ? w32_rgb(220, 60, 50)
                             : icon == 2 ? w32_rgb(90, 150, 220)
                                         : w32_rgb(70, 140, 220);
                w32_ellipse(&c, ix, iy, 32, 32, bg, w32_rgb(255, 255, 255),
                            1);
                const char* glyph = icon == 1 ? "X" : icon == 2 ? "?" : "i";
                w32_draw_text(&c, ix + 12, iy + 7, glyph, 1,
                              w32_rgb(255, 255, 255), 17);
            }
            text_x = dlg_x + 68;
        }
        // Text (wrapped).
        {
            int ty = dlg_y + W32_CAPTION + 20;
            int max_w = dlg_x + dlg_w - 20 - text_x;
            const char* s = text ? text : "";
            int i = 0;
            while (s[i]) {
                int line_len = 0, last_space = -1;
                while (s[i + line_len] && s[i + line_len] != '\n') {
                    if (s[i + line_len] == ' ') last_space = line_len;
                    ++line_len;
                    if (w32_text_width_scaled(s + i, line_len, 15) > max_w &&
                        last_space > 0) {
                        line_len = last_space;
                        break;
                    }
                }
                w32_draw_text(&c, text_x, ty, s + i, line_len,
                              w32_rgb(0, 0, 0), 15);
                ty += 19;
                i += line_len;
                if (s[i] == '\n' || s[i] == ' ') ++i;
            }
        }
        // Buttons (right aligned, Win7 order).
        int btn_w = 88, btn_h = 26, gap = 8;
        int total_w = count * btn_w + (count - 1) * gap;
        int btn_x = dlg_x + dlg_w - 16 - total_w;
        int btn_y = dlg_y + dlg_h - W32_BORDER - btn_h - 10;
        for (int i = 0; i < count; ++i) {
            struct W32Window fake;
            for (unsigned int k = 0; k < sizeof(fake); ++k)
                ((unsigned char*)&fake)[k] = 0;
            fake.used = 1;
            fake.w = btn_w;
            fake.h = btn_h;
            fake.enabled = 1;
            fake.style = i == 0 ? 1 : 0; // default button first
            w32_copy_str(fake.title, sizeof(fake.title), labels[i]);
            int saved_hover = w32_hover_control;
            int saved_press = w32_press_control;
            int saved_focus = w32_focus_index;
            w32_hover_control = hover_btn == i ? 1000 : -1;
            w32_press_control = press_btn == i ? 1000 : -1;
            w32_focus_index = -1;
            w32_draw_button(&c, &fake, btn_x + i * (btn_w + gap), btn_y,
                            1000);
            w32_hover_control = saved_hover;
            w32_press_control = saved_press;
            w32_focus_index = saved_focus;
        }
        sagami_window_present(&w32_frame);

        // Modal input pump.
        struct sagami_window_event event;
        int got = 0;
        while (sagami_window_poll_event(&w32_frame, &event)) {
            got = 1;
            if (event.type == SAGAMI_WINDOW_EVENT_POINTER) {
                int fx = event.x, fy = event.y;
                int down = (event.buttons & 1) != 0;
                int was_down = (w32_mouse_buttons & 1) != 0;
                w32_mouse_x = fx;
                w32_mouse_y = fy;
                w32_mouse_buttons = (int)event.buttons;
                hover_cap = -1;
                int close_x = dlg_x + dlg_w - 12 - 42;
                if (fx >= close_x && fx < close_x + 42 &&
                    fy >= dlg_y + 9 && fy < dlg_y + 9 + 24) {
                    hover_cap = 2;
                }
                hover_btn = -1;
                for (int i = 0; i < count; ++i) {
                    int bx = btn_x + i * (btn_w + gap);
                    if (fx >= bx && fx < bx + btn_w && fy >= btn_y &&
                        fy < btn_y + btn_h) {
                        hover_btn = i;
                    }
                }
                if (down && !was_down) {
                    press_btn = hover_btn;
                } else if (!down && was_down) {
                    if (hover_cap == 2) {
                        // Close = cancel when present, else OK.
                        result = ids[count - 1] == 2 ? 2 : ids[0];
                    } else if (press_btn >= 0 && hover_btn == press_btn) {
                        result = ids[press_btn];
                    }
                    press_btn = -1;
                }
            } else if (event.type == SAGAMI_WINDOW_EVENT_KEY &&
                       event.value) {
                char ch = sagami_key_char(event.code);
                if (ch == '\r') result = ids[0];
                else if (event.code == 10) // Escape
                    result = ids[count - 1] == 2 ? 2 : ids[0];
                else if (ch == 'y' || ch == 'Y') {
                    for (int i = 0; i < count; ++i)
                        if (ids[i] == 6) result = 6;
                } else if (ch == 'n' || ch == 'N') {
                    for (int i = 0; i < count; ++i)
                        if (ids[i] == 7) result = 7;
                }
            }
        }
        if (!got) {
            sagami_sleep(5);
            sagami_yield();
        }
    }
    // Repaint the owner.
    w32_invalidate_top();
    w32_present_full();
    return result;
}
static W32_API int w32_MessageBoxA(void* hwnd, const char* text,
                                   const char* caption, w32_u32 type) {
    (void)hwnd;
    return w32_message_box(text, caption, type);
}
static W32_API int w32_MessageBoxW(void* hwnd,
                                   const unsigned short* text,
                                   const unsigned short* caption,
                                   w32_u32 type) {
    (void)hwnd;
    char t[1024], c[256];
    w32_copy_wstr(t, sizeof(t), text);
    w32_copy_wstr(c, sizeof(c), caption);
    return w32_message_box(t, c, type);
}
