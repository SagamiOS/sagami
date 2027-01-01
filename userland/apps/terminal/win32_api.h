#pragma once
// Win32 runtime: user32 window/message layer and kernel32 basics.
//
// Window procedures are called with the Microsoft x64 ABI. Messages
// the runtime synthesises: WM_CREATE, WM_MOVE, WM_SIZE,
// WM_SHOWWINDOW, WM_ACTIVATE, WM_PAINT, WM_COMMAND (controls),
// WM_LBUTTONDOWN/UP/DBLCLK, WM_RBUTTONDOWN/UP, WM_MOUSEMOVE,
// WM_KEYDOWN/WM_CHAR/WM_KEYUP, WM_TIMER, WM_SYSCOMMAND, WM_CLOSE,
// WM_COMMAND/WM_MENUCOMMAND (menu selection), WM_INITMENU,
// WM_INITMENUPOPUP, WM_UNINITMENUPOPUP, WM_MENUSELECT, WM_MENUCHAR,
// WM_ENTERMENULOOP/WM_EXITMENULOOP, WM_CONTEXTMENU, WM_CANCELMODE,
// WM_DESTROY, WM_SETFOCUS/WM_KILLFOCUS, WM_GETMINMAXINFO.
// WM_CTLCOLOR* is not sent (controls use the system colours),
// WM_ERASEBKGND is answered by the background fill in BeginPaint,
// and WM_WINDOWPOSCHANGING/CHANGED are not sent (WM_MOVE/WM_SIZE
// carry the result).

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
#define WM_INITMENU 0x0116
#define WM_INITMENUPOPUP 0x0117
#define WM_MENUSELECT 0x011F
#define WM_MENUCHAR 0x0120
#define WM_ENTERMENULOOP 0x0211
#define WM_EXITMENULOOP 0x0212
#define WM_CONTEXTMENU 0x007B
#define WM_CANCELMODE 0x001F
#define WM_UNINITMENUPOPUP 0x0125
#define WM_MENUCOMMAND 0x0126
#define WM_MENURBUTTONUP 0x0122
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
#define WM_NCCREATE 0x0081
#define WM_NCDESTROY 0x0082
#define WM_NCCALCSIZE 0x0083
#define WM_NCHITTEST 0x0084
#define WM_WINDOWPOSCHANGING 0x0046
#define WM_WINDOWPOSCHANGED 0x0047
#define WM_NCLBUTTONDOWN 0x00A1
#define WM_USER 0x0400

#define WS_POPUP 0x80000000u
#define WS_MINIMIZE 0x20000000u
#define WS_MAXIMIZE 0x01000000u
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
static int w32_menu_right_press_window = -1; // RBUTTONDOWN target
// Caption/resize drag in progress (system modal loop, like Windows:
// the program gets WM_MOVE/WM_SIZE but no mouse messages).
static int w32_drag_window = -1;
static int w32_drag_edges; // 0 = move, else resize edge mask
static int w32_drag_start_x, w32_drag_start_y;
static int w32_drag_rect_x, w32_drag_rect_y;
static int w32_drag_rect_w, w32_drag_rect_h;
static long w32_last_click_ms;
static int w32_last_click_x, w32_last_click_y, w32_last_click_window;
static long w32_start_ms;

static long w32_now_ms(void) { return sagami_clock_ms(); }

// Bounded diagnostic tracing for window lifecycle calls. The
// serial log is the evidence for where a real program stops
// (style/rect/visibility at creation, ShowWindow, first paint);
// paint/move traces are capped so a busy program cannot flood it.
static void w32_trace_hex32(w32_u32 value) {
    print("0x");
    for (int shift = 28; shift >= 0; shift -= 4) {
        int digit = (int)((value >> shift) & 0xF);
        char c = (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
        printn(&c, 1);
    }
}
static void w32_trace_int(int value) {
    if (value < 0) {
        print("-");
        print_uint((unsigned int)(-(value + 1)) + 1u);
    } else {
        print_uint((unsigned int)value);
    }
}
static void w32_trace_rect(int x, int y, int w, int h) {
    print(" rect=");
    w32_trace_int(x); print(",");
    w32_trace_int(y); print(" ");
    w32_trace_int(w); print("x");
    w32_trace_int(h);
}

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
static void w32_menu_dismiss(int cancel_mode);
static void w32_window_client_origin(int index, int* ox, int* oy);
static W32_API void* w32_GetDC(void* hwnd);
static W32_API int w32_ReleaseDC(void* hwnd, void* hdc);
static int w32_menu_is_active(void);
static void w32_invalidate(int index) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    win->needs_paint = 1;
    // The pump only synthesises WM_PAINT for shown top-levels, so
    // a child invalidation must also mark its top ancestor or it
    // would never be repainted (RedrawWindow on a child, layered
    // updates, scrolls all funnel through here).
    int top = w32_top_ancestor(index);
    if (top >= 0) w32_windows[top].needs_paint = 1;
}
static void w32_invalidate_all_tops(void) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_window_shown(w32_win(i))) w32_windows[i].needs_paint = 1;
    }
}
static void w32_present_full(void);
static void w32_shell_hook_notify(int code, int index);
#define W32_HSHELL_WINDOWCREATED 1
#define W32_HSHELL_WINDOWDESTROYED 2
#define W32_HSHELL_WINDOWACTIVATED 4
#define W32_HSHELL_REDRAW 6
#define W32_HSHELL_RUDEAPPACTIVATED 0x8004
static void w32_refit_frame(void);
static int w32_activate(int index);
static void w32_bring_to_front(int index);

// Control kind from a predefined class name.
static int w32_control_kind_of(const char* class_name) {
    if (w32_streq_ci(class_name, "BUTTON")) return W32_CTRL_BUTTON;
    if (w32_streq_ci(class_name, "STATIC")) return W32_CTRL_STATIC;
    if (w32_streq_ci(class_name, "EDIT")) return W32_CTRL_EDIT;
    if (w32_streq_ci(class_name, "LISTBOX")) return W32_CTRL_LISTBOX;
    if (w32_streq_ci(class_name, "COMBOBOX")) return W32_CTRL_COMBOBOX;
    if (w32_streq_ci(class_name, "SCROLLBAR")) return W32_CTRL_SCROLLBAR;
    if (w32_streq_ci(class_name, "msctls_statusbar32"))
        return W32_CTRL_STATUSBAR;
    if (w32_streq_ci(class_name, "SysListView32"))
        return W32_CTRL_LISTVIEW;
    if (w32_streq_ci(class_name, "SysTreeView32"))
        return W32_CTRL_TREEVIEW;
    if (w32_streq_ci(class_name, "SysTabControl32"))
        return W32_CTRL_TABCONTROL;
    if (w32_streq_ci(class_name, "SysHeader32")) return W32_CTRL_HEADER;
    if (w32_streq_ci(class_name, "msctls_progress32"))
        return W32_CTRL_PROGRESS;
    if (w32_streq_ci(class_name, "msctls_trackbar32"))
        return W32_CTRL_TRACKBAR;
    if (w32_streq_ci(class_name, "ToolbarWindow32"))
        return W32_CTRL_TOOLBAR;
    if (w32_streq_ci(class_name, "RebarWindow32")) return W32_CTRL_REBAR;
    if (w32_streq_ci(class_name, "tooltips_class32"))
        return W32_CTRL_TOOLTIP;
    if (w32_streq_ci(class_name, "SysPager")) return W32_CTRL_PAGER;
    if (w32_streq_ci(class_name, "msctls_updown32"))
        return W32_CTRL_SCROLLBAR;
    if (w32_streq_ci(class_name, "SysDateTimePick32") ||
        w32_streq_ci(class_name, "SysMonthCal32") ||
        w32_streq_ci(class_name, "SysIPAddress32") ||
        w32_streq_ci(class_name, "SysLink") ||
        w32_streq_ci(class_name, "ComboBoxEx32"))
        return W32_CTRL_STATIC;
    return W32_CTRL_NONE;
}
static struct W32Class* w32_find_class(const char* name) {
    if (!name) return (struct W32Class*)0;
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (w32_classes[i].used && w32_streq_ci(w32_classes[i].name, name))
            return &w32_classes[i];
    }
    return (struct W32Class*)0;
}
// RegisterClass returns a class atom; CreateWindowEx and friends
// accept that atom in place of the name (MAKEINTATOM). Resolve it
// back to the registered name instead of treating it as a string.
static const char* w32_class_name_of_atom(unsigned long atom) {
    if (atom >= 0xC000 && atom < 0xC000 + W32_MAX_CLASSES &&
        w32_classes[atom - 0xC000].used)
        return w32_classes[atom - 0xC000].name;
    if (atom == 32770) return "#32770"; // dialog class
    return (const char*)0;
}
static unsigned short w32_atom_of_class(const char* name) {
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (w32_classes[i].used && w32_streq_ci(w32_classes[i].name, name))
            return (unsigned short)(0xC000 + i);
    }
    return 0;
}

// ---- frame, compositing, activation, window state ------------------

// Read the display mode once, before the first frame is opened.
// The mode record is only pending until something reads it, so a
// short or failed read means another client got there first; then
// the conservative default screen size stays. Either way the
// desktop scales the frame to the real display, so a wrong guess
// costs sharpness, not correctness.
static void w32_probe_screen(void) {
    if (w32_screen_probed) return;
    w32_screen_probed = 1;
    int fd = sagami_open("/dev/display0", 0);
    if (fd < 0) return;
    struct sagami_display_mode_info mode;
    int got = sagami_read(fd, (char*)&mode, (int)sizeof(mode));
    sagami_close(fd);
    if (got == (int)sizeof(mode) && mode.width >= 320 &&
        mode.width <= 7680 && mode.height >= 240 &&
        mode.height <= 4320) {
        w32_screen_w = (int)mode.width;
        w32_screen_h = (int)mode.height;
    }
}

static int w32_clamp(int value, int low, int high) {
    if (value < low) return low;
    if (value > high) return high;
    return value;
}
// Keep a top-level rect usable on the logical screen. Captioned
// windows get the usual minimum size and stay reachable by
// their caption. Captionless popups keep the exact rect they
// asked for -- a 1024x40 taskbar strip at the bottom edge, a
// tooltip, a splash -- clamped only to the frame limits, with a
// sliver kept on screen like Windows keeps part of a window
// reachable.
static void w32_clamp_top_rect(struct W32Window* win) {
    // The first window creation resets the probed screen size;
    // re-probe before clamping or a bottom-edge strip is pulled
    // up to the conservative default height.
    w32_probe_screen();
    if (w32_window_has_caption(win)) {
        win->w = w32_clamp(win->w, W32_MIN_WINDOW_W, W32_FRAME_MAX_W);
        win->h = w32_clamp(win->h, W32_MIN_WINDOW_H, W32_FRAME_MAX_H);
        win->x = w32_clamp(win->x, 0, w32_screen_w - 80);
        win->y = w32_clamp(win->y, 0, w32_screen_h - 80);
        return;
    }
    win->w = w32_clamp(win->w, 0, W32_FRAME_MAX_W);
    win->h = w32_clamp(win->h, 0, W32_FRAME_MAX_H);
    int sliver_x = win->w < 40 ? win->w : 40;
    int sliver_y = win->h < 40 ? win->h : 40;
    win->x = w32_clamp(win->x, -(win->w - sliver_x),
                       w32_screen_w - sliver_x);
    win->y = w32_clamp(win->y, -(win->h - sliver_y),
                       w32_screen_h - sliver_y);
}

static void w32_open_frame_size(int fw, int fh, const char* title);
static int w32_compositing;
static int w32_composite_dirty;
static int w32_refit_pending;

// Size the submitted frame to the shown windows (plus the taskbar
// strip when something is minimized), reopening it when the size
// changes. Origin stays at screen (0,0), so windows never jump
// when the frame grows or shrinks around them.
static void w32_refit_frame(void) {
    if (w32_compositing) {
        w32_refit_pending = 1;
        w32_composite_dirty = 1;
        return;
    }
    w32_probe_screen();
    int extent_w = 0, extent_h = 0, shown = 0;
    const char* title = "Win32";
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!w32_window_shown(win)) continue;
        ++shown;
        if (win->x + win->w > extent_w) extent_w = win->x + win->w;
        if (win->y + win->h > extent_h) extent_h = win->y + win->h;
    }
    for (int i = 0; i < w32_menu_depth; ++i) {
        int right = w32_menu_levels[i].x + w32_menu_levels[i].w + 4;
        int bottom = w32_menu_levels[i].y + w32_menu_levels[i].h + 4;
        if (right > extent_w) extent_w = right;
        if (bottom > extent_h) extent_h = bottom;
    }
    int minimized = w32_any_minimized();
    if (!shown && !minimized) {
        if (w32_frame_open) {
            sagami_window_close(&w32_frame);
            w32_frame_open = 0;
        }
        return;
    }
    struct W32Window* active = w32_win(w32_top_index);
    if (active && active->visible) {
        title = active->title;
    } else {
        int list[W32_MAX_WINDOWS];
        int count = w32_minimized_list(list);
        if (count > 0) title = w32_windows[list[0]].title;
    }
    int fw, fh;
    if (!shown) {
        // Only the taskbar strip: keep enough frame for the desktop
        // window minimums, strip along the bottom, rest transparent.
        fw = 640;
        fh = 240;
    } else {
        fw = extent_w;
        fh = extent_h + (minimized ? W32_TASKBAR_H : 0);
    }
    fw = w32_clamp(fw, W32_MIN_WINDOW_W, W32_FRAME_MAX_W);
    fh = w32_clamp(fh, W32_MIN_WINDOW_H, W32_FRAME_MAX_H);
    if (w32_frame_open && (int)w32_frame.width == fw &&
        (int)w32_frame.height == fh) {
        sagami_window_set_title(&w32_frame, title);
        return;
    }
    w32_open_frame_size(fw, fh, title);
}

static void w32_open_frame_size(int fw, int fh, const char* title) {
    if (w32_frame_open) {
        sagami_window_close(&w32_frame);
        w32_frame_open = 0;
    }
    int opened = sagami_window_open(&w32_frame, (unsigned int)fw,
                                    (unsigned int)fh, title);
    print("win32 trace: frame open ");
    w32_trace_int(fw); print("x"); w32_trace_int(fh);
    print(" result="); w32_trace_int(opened); print("\n");
    if (opened == 0) {
        w32_frame_open = 1;
        sagami_window_set_raw_chrome(&w32_frame, 1);
        sagami_window_set_title(&w32_frame, title);
    }
}

// During a move/resize drag the pointer cannot leave the frame,
// so grow the frame ahead of it when it nears the right or
// bottom edge; the release refit shrinks it back to the windows.
// The desktop keeps the frame's screen position, so frame
// coordinates do not shift under the pointer.
static void w32_grow_frame_for_drag(int fx, int fy) {
    if (!w32_frame_open) return;
    int fw = (int)w32_frame.width;
    int fh = (int)w32_frame.height;
    int grow_w = fx > fw - 32 && fw < W32_FRAME_MAX_W;
    int grow_h = fy > fh - 32 && fh < W32_FRAME_MAX_H;
    if (!grow_w && !grow_h) return;
    struct W32Window* active = w32_win(w32_top_index);
    w32_open_frame_size(
        grow_w ? w32_clamp(fw + 256, 0, W32_FRAME_MAX_W) : fw,
        grow_h ? w32_clamp(fh + 256, 0, W32_FRAME_MAX_H) : fh,
        active ? active->title : "Win32");
    w32_present_full();
}

// Composite every shown top-level back to front. Each window gets
// background, WM_PAINT, then controls, so overlapping windows
// stack exactly as Windows stacks them. A window that has never
// painted only gets background+controls here; its first WM_PAINT
// comes from the message pump (or UpdateWindow), after creation
// has finished. Structural changes made from inside WM_PAINT set
// the dirty flag and are picked up by another pass.
// Deliver WM_PAINT to visible custom child windows (those with
// their own window procedure or a subclass), recursing into
// grandchildren. Predefined controls are drawn from state by
// w32_render_controls_for and do not get a synthetic WM_PAINT.
static void w32_paint_children(int parent) {
    int children[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(parent, children);
    for (int i = 0; i < count; ++i) {
        struct W32Window* win = w32_win(children[i]);
        if (!win || !win->visible) continue;
        if (win->wndproc || win->subclass_count > 0) {
            { static int n; if (n++ < 60) {
                print("win32 trace: child WM_PAINT class=");
                print(win->class_name);
                w32_trace_rect(win->x, win->y, win->w, win->h);
                print("\n"); } }
            win->needs_paint = 0;
            win->has_painted = 1;
            w32_send(children[i], WM_PAINT, 0, 0);
            if (!w32_win(children[i])) continue;
        }
        w32_paint_children(children[i]);
    }
}


// Sagami Compositor surface buffers, allocated once from the
// runtime heap at frame-max size (4 MiB each) and reused for every
// window and frame: no per-frame allocation, no leak growth.
static int w32_compositor_ensure_buffers(void) {
    int bytes = W32_FRAME_MAX_W * W32_FRAME_MAX_H * 4;
    if (!w32_surface_blur_tmp)
        w32_surface_blur_tmp = (w32_u32*)w32_alloc(bytes, 0);
    if (!w32_surface_blur_tmp2)
        w32_surface_blur_tmp2 = (w32_u32*)w32_alloc(bytes, 0);
    if (!w32_surface_blur_src)
        w32_surface_blur_src = (w32_u32*)w32_alloc(bytes, 0);
    if (!w32_compositor_back_pixels)
        w32_compositor_back_pixels = (w32_u32*)w32_alloc(bytes, 0);
    return w32_surface_blur_tmp && w32_surface_blur_tmp2 &&
           w32_surface_blur_src && w32_compositor_back_pixels;
}
// Acquire (or grow) the independent surface owned by one
// top-level window, sized to its rect. Released surfaces are
// recycled from the free list, so create/destroy churn does
// not grow the bump heap. Returns 0 when allocation fails;
// the caller then keeps the direct path for that window.
static int w32_compositor_acquire_surface(int index) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    struct W32LayeredState* st = &w32_layered[index];
    int w = win->w < 1 ? 1 : win->w;
    int h = win->h < 1 ? 1 : win->h;
    if (w > W32_FRAME_MAX_W) w = W32_FRAME_MAX_W;
    if (h > W32_FRAME_MAX_H) h = W32_FRAME_MAX_H;
    int need = w * h;
    if (!st->surface_pixels || st->surface_capacity < need) {
        w32_compositor_release_surface(st);
        int best = -1;
        for (int i = 0; i < W32_SURFACE_FREELIST; ++i) {
            if (!w32_surface_free_pixels[i] ||
                w32_surface_free_capacity[i] < need)
                continue;
            if (best < 0 || w32_surface_free_capacity[i] <
                                w32_surface_free_capacity[best])
                best = i;
        }
        if (best >= 0) {
            st->surface_pixels = w32_surface_free_pixels[best];
            st->surface_capacity = w32_surface_free_capacity[best];
            w32_surface_free_pixels[best] = (w32_u32*)0;
            w32_surface_free_capacity[best] = 0;
        } else {
            st->surface_pixels =
                (w32_u32*)w32_alloc(need * 4, 0);
            if (!st->surface_pixels) return 0;
            st->surface_capacity = need;
        }
    }
    st->surface_w = w;
    st->surface_h = h;
    w32_surface_pixels = st->surface_pixels;
    w32_surface_win_x = win->x;
    w32_surface_win_y = win->y;
    w32_surface_win_w = w;
    w32_surface_win_h = h;
    return 1;
}
// Opaque client rects of shown top-levels above `index` in
// Z-order, for occlusion clipping of blend and blur.
static void w32_compositor_compute_cover(int* tops, int count,
                                         int pos) {
    w32_cover_count = 0;
    for (int i = pos + 1; i < count &&
                        w32_cover_count < W32_MAX_COVER_RECTS;
         ++i) {
        struct W32Window* win = w32_win(tops[i]);
        if (!w32_window_shown(win) || win->is_desktop ||
            win->message_only)
            continue;
        // A layered window below full alpha, or one presented
        // from an UpdateLayeredWindow surface, does not
        // opaquely cover what is under it.
        struct W32LayeredState* st = &w32_layered[tops[i]];
        if (st->ulw_pixels) continue;
        if ((win->ex_style & W32_WS_EX_LAYERED) && st->set &&
            ((st->flags & W32_LWA_ALPHA) && st->alpha < 255))
            continue;
        if ((win->ex_style & W32_WS_EX_LAYERED) && st->set &&
            (st->flags & W32_LWA_COLORKEY))
            continue;
        int left, top, right, bottom;
        w32_frame_insets(win, &left, &top, &right, &bottom);
        int x0 = win->x + left;
        int y0 = win->y + top + w32_menu_bar_height(win);
        int x1 = win->x + win->w - right;
        int y1 = win->y + win->h - bottom;
        if (x1 <= x0 || y1 <= y0) continue;
        w32_cover_rects[w32_cover_count][0] = x0;
        w32_cover_rects[w32_cover_count][1] = y0;
        w32_cover_rects[w32_cover_count][2] = x1;
        w32_cover_rects[w32_cover_count][3] = y1;
        ++w32_cover_count;
    }
}
static void w32_compositor_clear_surface(struct W32Window* win) {
    (void)win;
    // The surface is exactly the window rect, so clearing it
    // whole leaves nothing stale after a move or resize.
    int n = w32_surface_win_w * w32_surface_win_h;
    for (int i = 0; i < n; ++i) w32_surface_pixels[i] = 0;
}

static void w32_composite(int paint_all) {
    if (w32_compositing) {
        w32_composite_dirty = 1;
        return;
    }
    if (!w32_frame_open) return;
    w32_compositing = 1;
    long composite_start_ms = sagami_clock_ms();
    ++w32_compositor_frames;
    w32_compositor_dirty_x0 = (int)w32_frame.width;
    w32_compositor_dirty_y0 = (int)w32_frame.height;
    w32_compositor_dirty_x1 = 0;
    w32_compositor_dirty_y1 = 0;
    for (int pass = 0; pass < 4; ++pass) {
        w32_composite_dirty = 0;
        // Double buffering: compose into the back buffer; the
        // presented frame is only overwritten with the finished
        // composite below. Backdrop blur therefore samples
        // exactly the windows below in Z-order.
        w32_compositor_target_pixels =
            w32_compositor_ensure_buffers()
                ? w32_compositor_back_pixels
                : (w32_u32*)0;
        struct W32Canvas c = w32_frame_canvas();
        for (int i = 0; i < c.width * c.height; ++i) c.pixels[i] = 0;
        // Loaded theme: desktop background (wallpaper or
        // colorization shade) behind every window.
        w32_ms_draw_desktop(&c);
        if (w32_ms_theme_changed_pending) {
            // Theme applied at run start: notify existing
            // top-level windows once they exist, as Windows
            // broadcasts WM_THEMECHANGED on a theme change.
            int any = 0;
            for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
                struct W32Window* win = w32_win(i);
                if (win && win->parent < 0 && !win->message_only) {
                    w32_post(i, 0x031A, 0, 0); // WM_THEMECHANGED
                    w32_invalidate(i);
                    any = 1;
                }
            }
            if (any) w32_ms_theme_changed_pending = 0;
        }
        int tops[W32_MAX_WINDOWS];
        int count = w32_sorted_siblings(-1, tops);
        for (int i = 0; i < count; ++i) {
            struct W32Window* win = w32_win(tops[i]);
            if (!w32_window_shown(win) || win->is_desktop ||
                win->message_only)
                continue;
            w32_compositor_compute_cover(tops, count, i);
            // UpdateLayeredWindow content replaces painting.
            if ((win->ex_style & W32_WS_EX_LAYERED) &&
                w32_layered[tops[i]].ulw_pixels &&
                w32_compositor_ensure_buffers()) {
                if (w32_layered[tops[i]].blur_enabled)
                    w32_compositor_blur_backdrop(tops[i]);
                if (w32_window_has_caption(win))
                    w32_compositor_draw_shadow(tops[i], 255);
                w32_compositor_blend_ulw(tops[i]);
                continue;
            }
            int use_surface = w32_compositor_needs_surface(tops[i]) &&
                              w32_compositor_ensure_buffers() &&
                              w32_compositor_acquire_surface(tops[i]);
            if (use_surface) {
                w32_compositor_clear_surface(win);
                w32_surface_window = tops[i];
            }
            w32_render_background_for(tops[i]);
            // Paint never-painted windows too when they are
            // invalid: ShowWindow presents immediately, and
            // presenting background-only first showed a blank
            // white window until the pump caught up.
            if (paint_all || win->has_painted || win->needs_paint) {
                win->needs_paint = 0;
                void* erase_dc = w32_GetDC(w32_hwnd_of(tops[i]));
                if (erase_dc) {
                    w32_send(tops[i], WM_ERASEBKGND,
                             (w32_u64)(unsigned long)erase_dc, 0);
                    w32_ReleaseDC(w32_hwnd_of(tops[i]), erase_dc);
                }
                if (!w32_window_shown(w32_win(tops[i]))) {
                    w32_surface_window = -1;
                    continue;
                }
                w32_send(tops[i], WM_PAINT, 0, 0);
                if (w32_window_shown(w32_win(tops[i])))
                    w32_paint_children(tops[i]);
            }
            if (w32_window_shown(w32_win(tops[i])))
                w32_render_controls_for(tops[i]);
            if (use_surface) {
                w32_surface_window = -1;
                if (w32_window_shown(w32_win(tops[i]))) {
                    // Glass: blur what is below, cast the shadow,
                    // then blend the window surface over both.
                    if (w32_window_has_caption(win) ||
                        w32_layered[tops[i]].blur_enabled)
                        w32_compositor_blur_backdrop(tops[i]);
                    int shadow_alpha = 255;
                    if ((win->ex_style & W32_WS_EX_LAYERED) &&
                        w32_layered[tops[i]].set &&
                        (w32_layered[tops[i]].flags & W32_LWA_ALPHA))
                        shadow_alpha = w32_layered[tops[i]].alpha;
                    w32_compositor_draw_shadow(tops[i], shadow_alpha);
                    w32_compositor_blend_surface(tops[i]);
                }
            }
        }
        { static int n; if (n < 12) {
            ++n;
            int opaque = 0, lit = 0;
            for (int i = 0; i < c.width * c.height; ++i) {
                w32_u32 px = c.pixels[i];
                if (px >> 24) ++opaque;
                if (px & 0x00F8F8F8u) ++lit;
            }
            print("win32 trace: composite pixels opaque=");
            w32_trace_int(opaque); print(" lit=");
            w32_trace_int(lit); print("\n");
        } }
        if (w32_dx_composite_hook) w32_dx_composite_hook();
        if (w32_winui_composite_hook) w32_winui_composite_hook();
        w32_draw_taskbar();
        w32_draw_menu_popups();
        if (w32_compositor_target_pixels) {
            int n = (int)w32_frame.width * (int)w32_frame.height;
            for (int i = 0; i < n; ++i)
                w32_frame.pixels[i] = w32_compositor_target_pixels[i];
            w32_compositor_target_pixels = (w32_u32*)0;
        }
        {
            static int present_traces;
            int presented = sagami_window_present(&w32_frame);
            if (present_traces < 8) {
                ++present_traces;
                print("win32 trace: frame present ");
                w32_trace_int((int)w32_frame.width); print("x");
                w32_trace_int((int)w32_frame.height);
                print(" result="); w32_trace_int(presented);
                print("\n");
            }
        }
        if (w32_refit_pending) {
            w32_refit_pending = 0;
            w32_drag_window = -1;
        w32_press_control = -1;
        w32_hover_control = -1;
        w32_mouse_buttons = 0;
        w32_last_click_window = -1;
        w32_compositing = 0;
            w32_refit_frame();
            w32_compositing = 1;
            if (!w32_frame_open) break;
            w32_composite_dirty = 1;
        }
        if (!w32_composite_dirty) break;
    }
    w32_cover_count = 0;
    {
        long elapsed = sagami_clock_ms() - composite_start_ms;
        if (elapsed < 0) elapsed = 0;
        w32_compositor_total_ms += elapsed;
        if (elapsed > w32_compositor_max_ms)
            w32_compositor_max_ms = elapsed;
        int live = 0;
        for (int i = 0; i < W32_MAX_WINDOWS; ++i)
            if (w32_layered[i].surface_pixels) ++live;
        w32_compositor_surfaces_live = live;
        if (live > w32_compositor_surfaces_peak)
            w32_compositor_surfaces_peak = live;
        if (w32_compositor_frames == 10 ||
            w32_compositor_frames % 60 == 0) {
            print("win32 trace: compositor frames=");
            w32_trace_int(w32_compositor_frames);
            print(" avg_ms=");
            w32_trace_int((int)(w32_compositor_total_ms /
                                w32_compositor_frames));
            print(" max_ms=");
            w32_trace_int((int)w32_compositor_max_ms);
            print(" surfaces=");
            w32_trace_int(w32_compositor_surfaces_live);
            print(" blended_px=");
            w32_trace_int((int)w32_compositor_blended_pixels);
            print(" occluded_px=");
            w32_trace_int((int)w32_compositor_occluded_pixels);
            print("\n");
        }
    }
    w32_compositing = 0;
}
static void w32_present_full(void) { w32_composite(0); }

static void w32_rebar_layout(int index);
// Notify a top-level that its rect changed (WM_MOVE then WM_SIZE,
// with SIZE_MINIMIZED / SIZE_MAXIMIZED / SIZE_RESTORED).
static void w32_notify_rect_changed(int index, int old_x, int old_y,
                                    int old_w, int old_h) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    if (win->x != old_x || win->y != old_y) {
        int cx, cy;
        if (win->parent >= 0) {
            cx = win->x;
            cy = win->y;
        } else {
            w32_client_origin_for(win, &cx, &cy);
            cy -= w32_menu_bar_height(win);
        }
        w32_send(index, WM_MOVE, 0,
                 (w32_i64)(((cy & 0xFFFF) << 16) | (cx & 0xFFFF)));
    }
    if (win->w != old_w || win->h != old_h || win->minimized) {
        int cw = 0, ch = 0;
        if (win->parent >= 0) {
            cw = win->w;
            ch = win->h;
        } else if (!win->minimized) {
            w32_client_size(win, &cw, &ch);
        }
        w32_u64 kind = win->minimized   ? 1
                       : win->maximized ? 2
                                        : 0;
        w32_send(index, WM_SIZE, kind,
                 (w32_i64)(((ch & 0xFFFF) << 16) | (cw & 0xFFFF)));
        if (win->control_kind == W32_CTRL_REBAR)
            w32_rebar_layout(index);
    }
    win->needs_paint = 1;
}

// Lay a rebar's band children out left to right at the rebar's
// height; the last band stretches to the right edge. Runs on
// RB_INSERTBAND/SETBANDINFO, on BandSite AddBand hosting, and
// whenever the rebar itself is resized (WM_SIZE), which is how
// a real rebar keeps band windows sized.
static void w32_rebar_layout(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || win->control_kind != W32_CTRL_REBAR) return;
    int x = 0;
    for (int b = 0; b < win->list_count && b < 24; ++b) {
        int ci = w32_rebar_child[index][b];
        struct W32Window* cw = w32_win(ci);
        int bw = w32_rebar_cx[index][b];
        if (bw <= 0) bw = win->w - x;
        if (b + 1 == win->list_count && win->w - x > bw)
            bw = win->w - x;
        if (cw && bw > 0 && win->h > 0) {
            int ox = cw->x, oy = cw->y, ow = cw->w, oh = cw->h;
            cw->parent = index;
            cw->x = x;
            cw->y = 0;
            cw->w = bw;
            cw->h = win->h;
            cw->visible = 1;
            if (ox != cw->x || oy != cw->y || ow != cw->w ||
                oh != cw->h)
                w32_notify_rect_changed(ci, ox, oy, ow, oh);
        }
        x += bw > 0 ? bw : 0;
    }
}

static void w32_bring_to_front(int index) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    win->z = ++w32_z_counter;
    // Owned windows stay above their owner.
    if (win->parent < 0) {
        int tops[W32_MAX_WINDOWS];
        int count = w32_sorted_siblings(-1, tops);
        for (int i = 0; i < count; ++i) {
            struct W32Window* other = w32_win(tops[i]);
            if (other && other->owner == index && other->visible &&
                !other->minimized) {
                other->z = ++w32_z_counter;
            }
        }
    }
}

// Move keyboard focus, sending WM_KILLFOCUS/WM_SETFOCUS with the
// other window in wParam, as Windows does.
static void w32_set_focus_index(int index) {
    int old = w32_focus_index;
    if (old == index) return;
    w32_focus_index = index;
    if (old >= 0 && w32_win(old))
        w32_send(old, WM_KILLFOCUS,
                 index >= 0 ? (w32_u64)(unsigned long)w32_hwnd_of(index)
                            : 0,
                 0);
    if (index >= 0 && w32_win(index))
        w32_send(index, WM_SETFOCUS,
                 old >= 0 ? (w32_u64)(unsigned long)w32_hwnd_of(old) : 0,
                 0);
    w32_invalidate_all_tops();
}

// Make a shown top-level the active window: front of the Z-order,
// WM_ACTIVATE to both sides, focus follows if it was elsewhere.
static int w32_activate(int index) {
    struct W32Window* win = w32_win(index);
    if (!w32_window_shown(win)) return 0;
    int old = w32_top_index;
    w32_bring_to_front(index);
    if (old == index) {
        if (w32_top_ancestor(w32_focus_index) != index)
            w32_set_focus_index(index);
        return 1;
    }
    w32_top_index = index;
    if (old >= 0 && w32_win(old))
        w32_send(old, WM_ACTIVATE, 0,
                 (w32_i64)(unsigned long)w32_hwnd_of(index));
    w32_send(index, WM_ACTIVATE, 1,
             old >= 0 ? (w32_i64)(unsigned long)w32_hwnd_of(old) : 0);
    w32_shell_hook_notify(W32_HSHELL_WINDOWACTIVATED, index);
    w32_shell_hook_notify(W32_HSHELL_RUDEAPPACTIVATED, index);
    if (w32_top_ancestor(w32_focus_index) != index)
        w32_set_focus_index(index);
    w32_invalidate_all_tops();
    return 1;
}

// After the active window goes away, activate the front-most
// remaining shown window, or none.
static void w32_activate_next(void) {
    int tops[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(-1, tops);
    for (int i = count - 1; i >= 0; --i) {
        if (w32_window_shown(w32_win(tops[i]))) {
            w32_activate(tops[i]);
            return;
        }
    }
    int old = w32_top_index;
    w32_top_index = -1;
    if (old >= 0 && w32_win(old)) w32_send(old, WM_ACTIVATE, 0, 0);
    if (w32_focus_index >= 0) w32_set_focus_index(-1);
}

// Save the normal rect before maximizing/minimizing from normal.
static void w32_save_restore_rect(struct W32Window* win) {
    if (!win->maximized && !win->minimized) {
        win->restore_x = win->x;
        win->restore_y = win->y;
        win->restore_w = win->w;
        win->restore_h = win->h;
    }
}
static void w32_sync_state_style(struct W32Window* win) {
    win->style &= ~(WS_MINIMIZE | WS_MAXIMIZE);
    if (win->minimized) win->style |= WS_MINIMIZE;
    if (win->maximized) win->style |= WS_MAXIMIZE;
}

// State transitions shared by ShowWindow, caption buttons (via
// WM_SYSCOMMAND), the taskbar strip and the placement APIs.
// Each refits the frame, notifies, and repaints.
static void w32_minimize_window(int index) {
    struct W32Window* win = w32_win(index);
    if (!win || win->parent >= 0 || win->minimized) return;
    if (w32_menu_owner == index) w32_menu_dismiss(1);
    if (!w32_win(index)) return; // handler destroyed it
    int ox = win->x, oy = win->y, ow = win->w, oh = win->h;
    w32_save_restore_rect(win);
    win->minimized_from_maximized = win->maximized;
    win->minimized = 1;
    win->visible = 1;
    w32_sync_state_style(win);
    if (w32_top_index == index) w32_activate_next();
    w32_refit_frame();
    w32_notify_rect_changed(index, ox, oy, ow, oh);
    w32_invalidate_all_tops();
    w32_present_full();
}
static void w32_maximize_window(int index, int activate) {
    struct W32Window* win = w32_win(index);
    if (!win || win->parent >= 0) return;
    int ox = win->x, oy = win->y, ow = win->w, oh = win->h;
    w32_save_restore_rect(win);
    win->minimized = 0;
    win->maximized = 1;
    win->visible = 1;
    win->x = 0;
    win->y = 0;
    win->w = w32_work_width();
    win->h = w32_work_height();
    w32_sync_state_style(win);
    if (activate) w32_activate(index);
    else w32_bring_to_front(index);
    w32_refit_frame();
    w32_notify_rect_changed(index, ox, oy, ow, oh);
    w32_invalidate_all_tops();
    w32_present_full();
}
static void w32_restore_window(int index, int activate) {
    struct W32Window* win = w32_win(index);
    if (!win || win->parent >= 0) return;
    if (win->minimized && win->minimized_from_maximized) {
        win->minimized = 0;
        w32_maximize_window(index, activate);
        return;
    }
    int ox = win->x, oy = win->y, ow = win->w, oh = win->h;
    int was_minimized = win->minimized;
    win->minimized = 0;
    win->maximized = 0;
    win->visible = 1;
    if (win->restore_w > 0) {
        win->x = win->restore_x;
        win->y = win->restore_y;
        win->w = win->restore_w;
        win->h = win->restore_h;
    }
    w32_clamp_top_rect(win);
    w32_sync_state_style(win);
    if (activate) w32_activate(index);
    else w32_bring_to_front(index);
    w32_refit_frame();
    // Restoring from minimized reports the size even if the rect
    // itself is unchanged.
    w32_notify_rect_changed(index, ox, oy, was_minimized ? -1 : ow,
                            was_minimized ? -1 : oh);
    w32_invalidate_all_tops();
    w32_present_full();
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
                                         void* icon, void* cursor,
                                         unsigned long menu_name,
                                         int cls_extra, int wnd_extra) {
    print("win32 trace: RegisterClass ");
    print(name ? name : "(null)");
    print(" proc_rva=0x");
    {
        unsigned long rva =
            (unsigned long)proc - (unsigned long)w32_image_base;
        for (int shift = 28; shift >= 0; shift -= 4) {
            char digit[2] = {"0123456789abcdef"[(rva >> shift) & 15],
                             0};
            print(digit);
        }
    }
    print("\n");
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
            w32_classes[i].menu_name = menu_name;
            w32_classes[i].cls_extra = cls_extra;
            w32_classes[i].wnd_extra = wnd_extra;
            for (int j = 0; j < 64; ++j)
                w32_classes[i].extra[j] = 0;
            print("win32 trace: RegisterClass extra cls=");
            w32_trace_int(cls_extra);
            print(" wnd="); w32_trace_int(wnd_extra);
            print("\n");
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
                              wc->bg_brush, wc->icon, wc->cursor,
                              (unsigned long)wc->menu_name,
                              wc->cls_extra, wc->wnd_extra);
}
static W32_API unsigned short w32_RegisterClassExA(
    const struct W32WndClassExA* wc) {
    if (!wc) return 0;
    return w32_register_class(wc->class_name, wc->proc, wc->style,
                              wc->bg_brush, wc->icon, wc->cursor,
                              (unsigned long)wc->menu_name,
                              wc->cls_extra, wc->wnd_extra);
}
static W32_API unsigned short w32_RegisterClassW(const void* wc) {
    // WNDCLASSW has the same layout; only the strings are UTF-16.
    const struct W32WndClassA* a = (const struct W32WndClassA*)wc;
    if (!a) return 0;
    char name[64];
    w32_copy_wstr(name, sizeof(name), (const unsigned short*)a->class_name);
    return w32_register_class(name, a->proc, a->style, a->bg_brush,
                              a->icon, a->cursor,
                              (unsigned long)a->menu_name, a->cls_extra,
                              a->wnd_extra);
}
static W32_API unsigned short w32_RegisterClassExW(const void* wc) {
    const struct W32WndClassExA* a = (const struct W32WndClassExA*)wc;
    if (!a) return 0;
    char name[64];
    w32_copy_wstr(name, sizeof(name), (const unsigned short*)a->class_name);
    return w32_register_class(name, a->proc, a->style, a->bg_brush,
                              a->icon, a->cursor,
                              (unsigned long)a->menu_name, a->cls_extra,
                              a->wnd_extra);
}
static W32_API int w32_UnregisterClassA(const char* name, void* instance) {
    (void)instance;
    if ((unsigned long)name < 0x10000)
        name = w32_class_name_of_atom((unsigned long)name);
    struct W32Class* cls = w32_find_class(name);
    if (!cls) return 0;
    cls->used = 0;
    return 1;
}

static W32_API void* w32_LoadMenuW(void* instance,
                                   const unsigned short* name);
static int w32_create_window_wide(w32_u32 ex_style,
                                  const char* class_name,
                                  const char* title, w32_u32 style,
                                  int x, int y, int w, int h,
                                  int parent_index, w32_i64 id,
                                  void* instance, void* param, int wide) {
    (void)instance;
    if (!class_name) return -1;
    int kind = w32_control_kind_of(class_name);
    struct W32Class* cls = w32_find_class(class_name);
    // The predefined dialog class (#32770) always exists on
    // Windows; the common dialogs and template dialogs use it.
    int is_dialog_class = w32_streq_ci(class_name, "#32770") ||
                          w32_streq_ci(class_name, "Dialog");
    if (kind == W32_CTRL_NONE && !cls && !is_dialog_class) {
        w32_last_error = 1407; // ERROR_CANNOT_FIND_WND_CLASS
        return -1;
    }
    // First window of a run: clear per-run interaction state the
    // runtime reset does not know about.
    int any_used = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        if (w32_windows[i].used && !w32_windows[i].is_desktop)
            any_used = 1;
    if (!any_used) {
        w32_z_counter = 0;
        w32_hover_caption_window = -1;
        w32_press_caption_window = -1;
        w32_hover_taskbar = -1;
        w32_press_taskbar = -1;
        w32_compositing = 0;
        w32_composite_dirty = 0;
        w32_refit_pending = 0;
        for (int i = 0; i < W32_MAX_MENUS; ++i) w32_menus[i].used = 0;
        for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i)
            w32_menu_items[i].used = 0;
        w32_menu_close();
        w32_menu_loop_active = 0;
        w32_menu_right_press_window = -1;
        w32_menu_owner = -1;
        w32_menu_hover_bar_window = -1;
        w32_menu_hover_bar_pos = -1;
        w32_menu_track = 0;
        // The probed screen size is a display property, not
        // per-program state: the mode record can only be read
        // once, so resetting it here would lose the real size
        // for every program after the first probe.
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
    win->subclass_level = -1;
    // WS_CHILD with a parent makes a child; a parent without
    // WS_CHILD is an owner, and the window stays top-level.
    int is_child = parent_index >= 0 && (style & WS_CHILD) != 0;
    win->parent = is_child ? parent_index : -1;
    win->owner = !is_child && parent_index >= 0 ? parent_index : -1;
    win->z = ++w32_z_counter;
    w32_copy_str(win->class_name, sizeof(win->class_name), class_name);
    w32_copy_str(win->title, sizeof(win->title), title ? title : "");
    w32_copy_str(win->text, sizeof(win->text), title ? title : "");
    win->style = style;
    win->ex_style = ex_style;
    win->control_kind = kind;
    win->id = id;
    win->enabled = (style & WS_DISABLED) == 0;
    win->visible = (style & WS_VISIBLE) != 0;
    win->band = 1; // ZBID_DESKTOP until CreateWindowInBand says else
    win->needs_paint = 1;
    win->list_sel = -1;
    if (!is_child && w32_menu_index_of((void*)(unsigned long)id) >= 0)
        win->menu = (void*)(unsigned long)id;
    if (!is_child && !win->menu && cls && cls->menu_name) {
        // Class menu (lpszMenuName): Windows loads it for every
        // top-level window of the class.
        win->menu = w32_LoadMenuW(
            instance, (const unsigned short*)cls->menu_name);
    }
    win->scroll_max = 100;
    win->wndproc = cls ? cls->proc : (void*)0;
    if (is_child) {
        win->x = x;
        win->y = y;
        win->w = w;
        win->h = h;
    } else {
        // CW_USEDEFAULT cascades from the top-left, like Windows,
        // so a second default window does not hide the first.
        int cascade = 0;
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            if (i != index && w32_windows[i].used &&
                w32_windows[i].parent < 0 &&
                !w32_windows[i].is_desktop &&
                !w32_windows[i].message_only) {
                ++cascade;
            }
        }
        cascade = (cascade % 8) * 28;
        win->x = x == (int)0x80000000 ? cascade : x;
        win->y = y == (int)0x80000000 ? cascade : y;
        win->w = w == (int)0x80000000 ? 640 : w;
        win->h = h == (int)0x80000000 ? 480 : h;
        w32_clamp_top_rect(win);
        win->restore_x = win->x;
        win->restore_y = win->y;
        win->restore_w = win->w;
        win->restore_h = win->h;
        if (style & WS_MAXIMIZE) {
            win->maximized = 1;
            win->x = 0;
            win->y = 0;
            win->w = w32_work_width();
            win->h = w32_work_height();
        }
        if (style & WS_MINIMIZE) win->minimized = 1;
        w32_sync_state_style(win);
    }
    // CREATESTRUCT for WM_NCCREATE / WM_CREATE. The string fields
    // match the creating API: CREATESTRUCTW carries UTF-16 name
    // and class, CREATESTRUCTA narrow ones. Frameworks read
    // lpCreateParams (and often lpszClass) in WM_NCCREATE to
    // attach their object to the window before WM_CREATE runs.
    struct {
        void* create_params;
        void* instance;
        void* menu;
        void* parent;
        int cy, cx, y, x;
        long style;
        const void* name;
        const void* class_name;
        w32_u32 ex_style;
    } cs;
    unsigned short wide_name[128];
    unsigned short wide_class[64];
    cs.create_params = param;
    cs.instance = instance;
    cs.menu = (void*)(unsigned long)id;
    cs.parent = parent_index >= 0 ? w32_hwnd_of(parent_index) : (void*)0;
    cs.cy = win->h;
    cs.cx = win->w;
    cs.y = win->y;
    cs.x = win->x;
    cs.style = (long)style;
    if (wide) {
        w32_copy_to_wstr(wide_name, 128, win->title);
        w32_copy_to_wstr(wide_class, 64, win->class_name);
        cs.name = wide_name;
        cs.class_name = wide_class;
    } else {
        cs.name = win->title;
        cs.class_name = win->class_name;
    }
    cs.ex_style = ex_style;
    // Windows creation order: WM_NCCREATE (FALSE aborts), then
    // WM_NCCALCSIZE with the proposed window rect, then WM_CREATE
    // (-1 aborts). Skipping the non-client messages leaves
    // framework windows without their attached object.
    if (!w32_send(index, WM_NCCREATE, 0,
                  (w32_i64)(unsigned long)&cs)) {
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            if (w32_windows[i].used && w32_windows[i].parent == index)
                w32_windows[i].used = 0;
        }
        win->used = 0;
        return -1;
    }
    if (!w32_win(index)) return -1; // handler destroyed it
    {
        int proposed[4] = {win->x, win->y, win->x + win->w,
                           win->y + win->h}; // RECT
        w32_send(index, WM_NCCALCSIZE, 0,
                 (w32_i64)(unsigned long)proposed);
        if (!w32_win(index)) return -1;
    }
    w32_i64 result = w32_send(index, WM_CREATE, 0, (w32_i64)(unsigned long)&cs);
    print("win32 trace: WM_CREATE class=");
    print(win->class_name);
    print(" result="); w32_trace_int((int)result); print("\n");
    if (result == -1) {
        // Children created during WM_CREATE go with it.
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            if (w32_windows[i].used && w32_windows[i].parent == index)
                w32_windows[i].used = 0;
        }
        win->used = 0;
        return -1;
    }
    if (!win->message_only && !win->is_desktop) {
        // Windows sends WM_SIZE (and WM_MOVE) after WM_CREATE
        // for child windows too. Sending it only to top-level
        // windows meant a child created at its final size --
        // TrayNotifyWnd, whose WM_SIZE lays out the clock --
        // never ran its layout handler, leaving the clock and
        // task list at their creation size of 0.
        int cw, ch;
        w32_client_size(win, &cw, &ch);
        w32_u64 kind_size = win->minimized   ? 1
                            : win->maximized ? 2
                                             : 0;
        w32_send(index, WM_SIZE, kind_size,
                 (w32_i64)(((ch << 16) & 0xFFFF0000) | (cw & 0xFFFF)));
        if (!w32_win(index)) return index; // handler destroyed it
        w32_send(index, WM_MOVE, 0,
                 (w32_i64)(((win->y << 16) & 0xFFFF0000) |
                           (win->x & 0xFFFF)));
        if (!w32_win(index)) return index;
    }
    if (!is_child && !win->message_only && !win->is_desktop)
        w32_shell_hook_notify(W32_HSHELL_WINDOWCREATED, index);
    if (win->visible && !is_child) {
        if (w32_window_shown(win)) w32_activate(index);
        w32_refit_frame();
        w32_invalidate_all_tops();
        w32_present_full();
    } else if (win->visible) {
        w32_invalidate(w32_top_ancestor(index));
    }
    if (is_child && !(ex_style & 0x00000004u) &&
        w32_win(parent_index)) {
        w32_send(parent_index, WM_PARENTNOTIFY,
                 (w32_u64)(0x0001u | ((w32_u32)id << 16)),
                 (w32_i64)(unsigned long)w32_hwnd_of(index));
    }
    return index;
}

static int w32_create_window(w32_u32 ex_style, const char* class_name,
                             const char* title, w32_u32 style, int x,
                             int y, int w, int h, int parent_index,
                             w32_i64 id, void* instance, void* param) {
    return w32_create_window_wide(ex_style, class_name, title, style, x, y,
                                  w, h, parent_index, id, instance, param,
                                  0);
}
static void* w32_create_window_api(w32_u32 ex_style,
                                   const char* class_name,
                                   const char* title, w32_u32 style,
                                   int x, int y, int w, int h,
                                   void* parent, void* menu,
                                   void* instance, void* param,
                                   int wide) {
    int parent_index = w32_index_of(parent);
    int message_only = parent == (void*)(w32_i64)-3; // HWND_MESSAGE
    if (parent && !message_only && parent_index < 0) {
        w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
        return (void*)0;
    }
    if (parent_index >= 0 && w32_windows[parent_index].is_desktop)
        parent_index = -1; // child of desktop == top-level here
    if (message_only) parent_index = -1;
    // Diagnostic: which windows a program actually creates is the
    // stopping-point evidence (serial log only).
    print("win32: CreateWindowEx class=");
    print(class_name && (unsigned long)class_name >= 0x10000
              ? class_name
              : "(atom)");
    print(" title=");
    print(title && (unsigned long)title >= 0x10000 ? title : "(none)");
    print(" style="); w32_trace_hex32(style);
    print(" ex="); w32_trace_hex32(ex_style);
    w32_trace_rect(x, y, w, h);
    print(" parent="); w32_trace_int(parent_index);
    print("\n");
    int index = w32_create_window_wide(ex_style, class_name, title, style,
                                       x, y, w, h, parent_index,
                                       (w32_i64)(unsigned long)menu,
                                       instance, param, wide);
    print("win32 trace: CreateWindowEx result hwnd=");
    w32_trace_int(index + 1);
    if (index >= 0) {
        struct W32Window* created = w32_win(index);
        if (created) {
            w32_trace_rect(created->x, created->y, created->w,
                           created->h);
            print(" visible="); w32_trace_int(created->visible);
            print(" parent="); w32_trace_int(created->parent);
        }
    }
    print("\n");
    if (index >= 0 && message_only) {
        w32_windows[index].message_only = 1;
        w32_windows[index].visible = 0;
    }
    return index < 0 ? (void*)0 : w32_hwnd_of(index);
}
static W32_API void* w32_CreateWindowExA(w32_u32 ex_style,
                                         const char* class_name,
                                         const char* title, w32_u32 style,
                                         int x, int y, int w, int h,
                                         void* parent, void* menu,
                                         void* instance, void* param) {
    if ((unsigned long)class_name < 0x10000)
        class_name = w32_class_name_of_atom((unsigned long)class_name);
    return w32_create_window_api(ex_style, class_name, title, style, x, y,
                                 w, h, parent, menu, instance, param, 0);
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
        const char* resolved =
            w32_class_name_of_atom((unsigned long)class_name);
        w32_copy_str(cls, sizeof(cls), resolved ? resolved : "");
    } else {
        w32_copy_wstr(cls, sizeof(cls), class_name);
    }
    w32_copy_wstr(ttl, sizeof(ttl), title);
    return w32_create_window_api(ex_style, cls, ttl, style, x, y, w, h,
                                 parent, menu, instance, param, 1);
}
static void w32_shell_window_destroyed(int index); // win32_shell.h

// The desktop window (#32769): a real window slot covering the
// screen, excluded from compositing/hit-testing. GetDesktopWindow
// returns it; creating a window with it as parent makes a
// top-level window, as on Windows.
static int w32_desktop_index = -1;
static void* w32_ensure_desktop(void) {
    if (w32_desktop_index >= 0 && w32_win(w32_desktop_index) &&
        w32_windows[w32_desktop_index].is_desktop)
        return w32_hwnd_of(w32_desktop_index);
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used) continue;
        struct W32Window* win = &w32_windows[i];
        for (unsigned int j = 0; j < sizeof(*win); ++j)
            ((unsigned char*)win)[j] = 0;
        win->used = 1;
        win->is_desktop = 1;
        win->parent = -1;
        win->owner = -1;
        win->subclass_level = -1;
        win->list_sel = -1;
        win->band = 1;
        win->visible = 1;
        win->enabled = 1;
        win->x = 0;
        win->y = 0;
        w32_probe_screen();
        win->w = w32_screen_w;
        win->h = w32_screen_h;
        win->style = 0x96000000u; // WS_POPUP|WS_VISIBLE|WS_CLIPSIBLINGS|WS_CLIPCHILDREN
        w32_copy_str(win->class_name, sizeof(win->class_name), "#32769");
        w32_desktop_index = i;
        return w32_hwnd_of(i);
    }
    return (void*)0;
}
static W32_API int w32_DestroyWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    int was_active = index == w32_top_index;
    if (w32_menu_owner == index) w32_menu_dismiss(0);
    if (!w32_win(index)) return 1; // handler destroyed it
    if (w32_capture_index == index) w32_capture_index = -1;
    if (w32_menu_right_press_window == index)
        w32_menu_right_press_window = -1;
    if (w32_menu_hover_bar_window == index) {
        w32_menu_hover_bar_window = -1;
        w32_menu_hover_bar_pos = -1;
    }
    if (win->parent >= 0 && !(win->ex_style & 0x00000004u) &&
        w32_win(win->parent)) {
        w32_send(win->parent, WM_PARENTNOTIFY,
                 (w32_u64)(0x0002u | ((w32_u32)win->id << 16)),
                 (w32_i64)(unsigned long)hwnd);
    }
    w32_send(index, WM_DESTROY, 0, 0);
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used && w32_windows[i].parent == index)
            w32_DestroyWindow(w32_hwnd_of(i));
    }
    if (w32_win(index)) w32_send(index, WM_NCDESTROY, 0, 0);
    // Owned top-levels are destroyed with their owner.
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used && w32_windows[i].owner == index)
            w32_DestroyWindow(w32_hwnd_of(i));
    }
    if (win->parent < 0 && !win->message_only && !win->is_desktop)
        w32_shell_hook_notify(W32_HSHELL_WINDOWDESTROYED, index);
    w32_compositor_clear_window(index);
    if (index >= 0 && index < W32_MAX_WINDOWS) {
        w32_toolbar_count[index] = 0;
        w32_toolbar_button_w[index] = 0;
        w32_toolbar_button_h[index] = 0;
        w32_toolbar_bitmap_w[index] = 0;
        w32_toolbar_bitmap_h[index] = 0;
        w32_toolbar_struct_size[index] = 0;
        w32_toolbar_image_list[index] = (void*)0;
        w32_toolbar_hot_image_list[index] = (void*)0;
        w32_toolbar_disabled_image_list[index] = (void*)0;
        w32_toolbar_pressed_image_list[index] = (void*)0;
        w32_toolbar_hot_item[index] = -1;
    }
    win->used = 0;
    w32_shell_window_destroyed(index);
    if (w32_focus_index >= 0 && !w32_win(w32_focus_index))
        w32_focus_index = -1;
    if (was_active) {
        w32_top_index = -1;
        w32_activate_next();
    }
    w32_refit_frame();
    w32_invalidate_all_tops();
    w32_present_full();
    return 1;
}
static W32_API int w32_ShowWindow(void* hwnd, int cmd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    print("win32 trace: ShowWindow class=");
    print(win ? win->class_name : "(bad hwnd)");
    print(" cmd="); w32_trace_int(cmd);
    if (win) {
        w32_trace_rect(win->x, win->y, win->w, win->h);
        print(" was_visible="); w32_trace_int(win->visible);
    }
    print("\n");
    if (!win) return 0;
    int was_visible = win->visible;
    if (win->parent >= 0) {
        win->visible = cmd != 0; // SW_HIDE
        w32_send(index, WM_SHOWWINDOW, win->visible ? 1 : 0, 0);
        w32_invalidate(w32_top_ancestor(index));
        w32_present_full();
        return was_visible;
    }
    switch (cmd) {
    case 0: // SW_HIDE
        if (w32_menu_owner == index) w32_menu_dismiss(1);
        if (!w32_win(index)) return was_visible;
        if (win->visible) {
            win->visible = 0;
            w32_send(index, WM_SHOWWINDOW, 0, 0);
            if (w32_top_index == index) w32_activate_next();
            w32_refit_frame();
            w32_invalidate_all_tops();
            w32_present_full();
        }
        break;
    case 2:  // SW_SHOWMINIMIZED
    case 6:  // SW_MINIMIZE
    case 7:  // SW_SHOWMINNOACTIVE
    case 11: // SW_FORCEMINIMIZE
        if (!win->visible) {
            win->visible = 1;
            w32_send(index, WM_SHOWWINDOW, 1, 0);
        }
        w32_minimize_window(index);
        break;
    case 3: // SW_MAXIMIZE / SW_SHOWMAXIMIZED
        if (!win->visible) {
            win->visible = 1;
            w32_send(index, WM_SHOWWINDOW, 1, 0);
        }
        w32_maximize_window(index, 1);
        break;
    case 9: // SW_RESTORE
        if (!win->visible) {
            win->visible = 1;
            w32_send(index, WM_SHOWWINDOW, 1, 0);
        }
        if (win->minimized || win->maximized) {
            w32_restore_window(index, 1);
        } else {
            w32_activate(index);
            w32_refit_frame();
            w32_present_full();
        }
        break;
    case 4: // SW_SHOWNOACTIVATE
    case 8: // SW_SHOWNA
        if (!win->visible) {
            win->visible = 1;
            w32_send(index, WM_SHOWWINDOW, 1, 0);
        }
        if (win->minimized) {
            // Shown without activation: restore in place, keep the
            // current active window (or become it if there is none).
            w32_restore_window(index, w32_top_index < 0);
        } else {
            w32_bring_to_front(index);
            w32_refit_frame();
            w32_invalidate_all_tops();
            w32_present_full();
        }
        break;
    default: // SW_SHOWNORMAL, SW_SHOW, SW_SHOWDEFAULT, ...
        if (!win->visible) {
            win->visible = 1;
            w32_send(index, WM_SHOWWINDOW, 1, 0);
        }
        if (win->minimized) {
            w32_restore_window(index, 1);
        } else {
            w32_activate(index);
            w32_refit_frame();
            w32_invalidate_all_tops();
            w32_present_full();
        }
        break;
    }
    return was_visible;
}
static W32_API int w32_UpdateWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    int top = w32_top_ancestor(index);
    if (top >= 0 && w32_windows[top].needs_paint &&
        w32_window_shown(&w32_windows[top])) {
        w32_composite(1);
    }
    return 1;
}
static W32_API int w32_InvalidateRect(void* hwnd, const void* rect,
                                      int erase) {
    (void)rect; (void)erase;
    int index = w32_index_of(hwnd);
    if (index < 0) index = w32_top_index;
    w32_invalidate(w32_top_ancestor(index));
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
    if (win->parent < 0 && w32_index_of(hwnd) == w32_top_index &&
        w32_frame_open)
        sagami_window_set_title(&w32_frame, win->title);
    w32_invalidate(w32_top_ancestor(w32_index_of(hwnd)));
    if (win->parent < 0 && !win->message_only && !win->is_desktop)
        w32_shell_hook_notify(W32_HSHELL_REDRAW, w32_index_of(hwnd));
    return 1;
}
static W32_API int w32_SetWindowTextW(void* hwnd,
                                      const unsigned short* text) {
    static char buf[8192];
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
    static char buf[8192];
    w32_GetWindowTextA(hwnd, buf, sizeof(buf));
    if (!buffer || cap <= 0) return 0;
    // Stored text is UTF-8; decode it properly instead of
    // widening bytes (which mangled non-ASCII text).
    int total = w32_copy_to_wstr(buffer, cap, buf);
    return total < cap ? total : cap - 1;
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
        int ox = 0, oy = 0;
        w32_window_client_origin(win->parent, &ox, &oy);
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
static W32_API int w32_SetWindowPos(void* hwnd, void* after, int x,
                                    int y, int w, int h,
                                    w32_u32 flags);
static W32_API int w32_MoveWindow(void* hwnd, int x, int y, int w, int h,
                                  int repaint) {
    (void)repaint; // SetWindowPos invalidates either way here
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    { static int n; if (n++ < 40) {
        print("win32 trace: MoveWindow class="); print(win->class_name);
        w32_trace_rect(x, y, w, h); print("\n"); } }
    // MoveWindow is SetWindowPos with SWP_NOZORDER|SWP_NOACTIVATE
    // on Windows, including WM_WINDOWPOSCHANGING/CHANGED. The
    // hand-rolled version skipped those, so windows that lay
    // out their children from WM_WINDOWPOSCHANGED (the tray
    // clock among them) never repositioned on MoveWindow.
    return w32_SetWindowPos(hwnd, (void*)0, x, y, w, h,
                            0x0004u | 0x0010u);
}
// Insert `index` behind `after` in sibling Z-order (renumbering
// siblings so there is always room), or at the back if after < 0.
static void w32_insert_behind(int index, int after) {
    struct W32Window* win = w32_win(index);
    if (!win || after == index) return;
    int siblings[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(win->parent, siblings);
    for (int i = 0; i < count; ++i)
        w32_windows[siblings[i]].z = (i + 1) * 10;
    if (after < 0) {
        win->z = 5;
    } else {
        struct W32Window* other = w32_win(after);
        if (!other || other->parent != win->parent) return;
        win->z = other->z + 5;
        if (win->parent < 0) win->topmost = other->topmost;
    }
    if (w32_z_counter < count * 10 + 10)
        w32_z_counter = count * 10 + 10;
}
static W32_API int w32_SetWindowPos(void* hwnd, void* after, int x, int y,
                                    int w, int h, w32_u32 flags) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    { static int n; if (n++ < 40) {
        print("win32 trace: SetWindowPos class=");
        print(win->class_name);
        w32_trace_rect(x, y, w, h);
        print(" flags="); w32_trace_hex32(flags);
        print(" visible="); w32_trace_int(win->visible);
        print("\n"); } }
    int ox = win->x, oy = win->y, ow = win->w, oh = win->h;
    // WM_WINDOWPOSCHANGING: the handler may adjust the proposed
    // rect/flags in the WINDOWPOS structure.
    struct {
        void* hwnd;
        void* insert_after;
        int x, y, cx, cy;
        w32_u32 flags;
    } pos;
    pos.hwnd = hwnd;
    pos.insert_after = after;
    pos.x = (flags & 0x0002) ? win->x : x;
    pos.y = (flags & 0x0002) ? win->y : y;
    pos.cx = (flags & 0x0001) ? win->w : w;
    pos.cy = (flags & 0x0001) ? win->h : h;
    pos.flags = flags;
    if (!(flags & 0x0400)) { // SWP_NOSENDCHANGING
        w32_send(index, WM_WINDOWPOSCHANGING, 0,
                 (w32_i64)(unsigned long)&pos);
        if (!w32_win(index)) return 1;
        x = pos.x; y = pos.y; w = pos.cx; h = pos.cy;
        flags = pos.flags;
        after = pos.insert_after;
    }
    // Z-order: HWND_TOP / BOTTOM / TOPMOST / NOTOPMOST / a sibling.
    if (!(flags & 0x0004)) { // SWP_NOZORDER
        w32_i64 after_value = (w32_i64)(unsigned long)after;
        if (after_value == 0) { // HWND_TOP
            if (win->parent < 0) win->topmost = 0;
            w32_bring_to_front(index);
        } else if (after_value == 1) { // HWND_BOTTOM
            if (win->parent < 0) win->topmost = 0;
            w32_insert_behind(index, -1);
        } else if (after_value == -1) { // HWND_TOPMOST
            win->topmost = 1;
            w32_bring_to_front(index);
        } else if (after_value == -2) { // HWND_NOTOPMOST
            win->topmost = 0;
            w32_bring_to_front(index);
        } else {
            w32_insert_behind(index, w32_index_of(after));
        }
    }
    if (!(flags & 0x0002)) { // SWP_NOMOVE
        win->x = x;
        win->y = y;
    }
    if (!(flags & 0x0001)) { // SWP_NOSIZE
        win->w = w;
        win->h = h;
    }
    if (win->parent < 0 && (!(flags & 0x0002) || !(flags & 0x0001))) {
        win->maximized = 0;
        w32_clamp_top_rect(win);
        if (!win->minimized) w32_save_restore_rect(win);
        w32_sync_state_style(win);
    }
    if (flags & 0x0040) win->visible = 1; // SWP_SHOWWINDOW
    if (flags & 0x0080) {                 // SWP_HIDEWINDOW
        win->visible = 0;
        if (w32_top_index == index) w32_activate_next();
    }
    if (win->parent < 0) {
        if (!(flags & 0x0010) && w32_window_shown(win) &&
            (flags & 0x0040)) { // shown without SWP_NOACTIVATE
            w32_activate(index);
        }
        w32_refit_frame();
    }
    if (!(flags & 0x0400)) {
        pos.x = win->x; pos.y = win->y;
        pos.cx = win->w; pos.cy = win->h;
        pos.flags = flags;
        w32_send(index, WM_WINDOWPOSCHANGED, 0,
                 (w32_i64)(unsigned long)&pos);
        if (!w32_win(index)) return 1;
    }
    w32_notify_rect_changed(index, ox, oy, ow, oh);
    w32_invalidate_all_tops();
    w32_present_full();
    return 1;
}
static W32_API int w32_EnableWindow(void* hwnd, int enable) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    // Disabling the menu owner cancels menu mode (WM_CANCELMODE).
    if (!enable && w32_menu_owner == w32_index_of(hwnd)) {
        w32_menu_dismiss(1);
        if (!w32_win(w32_index_of(hwnd))) return 0;
    }
    int was = win->enabled;
    win->enabled = enable != 0;
    w32_invalidate(w32_top_ancestor(w32_index_of(hwnd)));
    w32_present_full();
    return !was;
}
static W32_API int w32_IsWindowEnabled(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win && win->enabled;
}
static W32_API int w32_IsWindowVisible(void* hwnd) {
    // WS_VISIBLE up the parent chain; a minimized window still
    // counts as visible, as in Windows (IsIconic says minimized).
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    while (win) {
        if (!win->visible) return 0;
        win = win->parent >= 0 ? w32_win(win->parent) : (struct W32Window*)0;
    }
    return 1;
}
// IsIconic/IsZoomed/CloseWindow/OpenIcon and SetWindowPlacement
// are implemented here but not yet in the import table
// (win32_symbols.h); `used` keeps them until they are registered.
static W32_API __attribute__((used)) int w32_IsIconic(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win && win->parent < 0 && win->minimized;
}
static W32_API __attribute__((used)) int w32_IsZoomed(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win && win->parent < 0 && win->maximized && !win->minimized;
}
static W32_API __attribute__((used)) int w32_CloseWindow(void* hwnd) { // minimize, despite the name
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return 0;
    w32_minimize_window(index);
    return 1;
}
static W32_API __attribute__((used)) int w32_OpenIcon(void* hwnd) { // restore a minimized window
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (win->minimized) w32_restore_window(index, 1);
    return 1;
}
// GetActiveWindow/GetForegroundWindow live in win32_misc.h and
// already return w32_top_index, which is the active window.
static W32_API int w32_SetForegroundWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    int top = w32_top_ancestor(index);
    struct W32Window* top_win = w32_win(top);
    if (!top_win || !top_win->visible) return 0;
    if (top_win->minimized) {
        w32_restore_window(top, 1);
        return 1;
    }
    if (!w32_activate(top)) return 0;
    w32_present_full();
    return 1;
}
static W32_API int w32_BringWindowToTop(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return 0;
    int top = w32_top_ancestor(index);
    if (top >= 0 && w32_window_shown(w32_win(top))) {
        w32_activate(top);
    } else {
        w32_bring_to_front(index);
    }
    w32_present_full();
    return 1;
}
struct W32WindowPlacement {
    w32_u32 length;
    w32_u32 flags;
    w32_u32 show_cmd;
    int min_x, min_y, max_x, max_y;
    int left, top, right, bottom;
};
static W32_API int w32_GetWindowPlacement(
    void* hwnd, struct W32WindowPlacement* placement) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !placement) return 0;
    placement->length = sizeof(*placement);
    placement->flags = 0;
    placement->show_cmd = win->minimized   ? 2  // SW_SHOWMINIMIZED
                          : win->maximized ? 3  // SW_SHOWMAXIMIZED
                          : win->visible   ? 1  // SW_SHOWNORMAL
                                           : 0; // SW_HIDE
    placement->min_x = -1;
    placement->min_y = -1;
    placement->max_x = 0;
    placement->max_y = 0;
    int rx = win->restore_w > 0 ? win->restore_x : win->x;
    int ry = win->restore_w > 0 ? win->restore_y : win->y;
    int rw = win->restore_w > 0 ? win->restore_w : win->w;
    int rh = win->restore_w > 0 ? win->restore_h : win->h;
    placement->left = rx;
    placement->top = ry;
    placement->right = rx + rw;
    placement->bottom = ry + rh;
    return 1;
}
static W32_API __attribute__((used)) int w32_SetWindowPlacement(
    void* hwnd, const struct W32WindowPlacement* placement) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win || !placement || win->parent >= 0) return 0;
    win->restore_x = placement->left;
    win->restore_y = placement->top;
    win->restore_w = placement->right - placement->left;
    win->restore_h = placement->bottom - placement->top;
    if (w32_window_has_caption(win)) {
        if (win->restore_w < W32_MIN_WINDOW_W)
            win->restore_w = W32_MIN_WINDOW_W;
        if (win->restore_h < W32_MIN_WINDOW_H)
            win->restore_h = W32_MIN_WINDOW_H;
    }
    return w32_ShowWindow(hwnd, (int)placement->show_cmd) >= 0;
}
static W32_API int w32_IsWindow(void* hwnd) {
    return w32_win(w32_index_of(hwnd)) != (struct W32Window*)0;
}
static W32_API void* w32_GetParent(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return (void*)0;
    if (win->message_only) return (void*)(w32_i64)-3; // HWND_MESSAGE
    if (win->parent >= 0) return w32_hwnd_of(win->parent);
    if (win->owner >= 0) return w32_hwnd_of(win->owner);
    return (void*)0;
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
    w32_invalidate_all_tops();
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
    if (!w32_win(index)) return old >= 0 ? w32_hwnd_of(old) : (void*)0;
    // Focusing a window activates its top-level ancestor first.
    int top = w32_top_ancestor(index);
    if (top >= 0 && top != w32_top_index &&
        w32_window_shown(w32_win(top))) {
        w32_activate(top); // focus lands on the top-level...
    }
    w32_set_focus_index(index); // ...then on the requested window
    w32_present_full();
    return old >= 0 ? w32_hwnd_of(old) : (void*)0;
}
static W32_API void* w32_GetFocus(void) {
    return w32_focus_index >= 0 ? w32_hwnd_of(w32_focus_index) : (void*)0;
}
// Application caret. One per thread like Windows; Show/Hide nest.
// EDIT controls keep their own insertion caret, so an app caret
// on an EDIT is recorded but not double-drawn.
static W32_API int w32_CreateCaret(void* hwnd, void* bitmap, int width,
                                   int height) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return 0;
    (void)bitmap; // bitmap carets draw as a solid block here
    w32_caret_window = index;
    w32_caret_w = width > 0 ? width : 1;
    w32_caret_h = height > 0 ? height : 16;
    w32_caret_shown = 0;
    w32_caret_touch();
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_DestroyCaret(void) {
    w32_caret_window = -1;
    w32_caret_shown = 0;
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_SetCaretPos(int x, int y) {
    if (w32_caret_window < 0) return 0;
    w32_caret_x = x;
    w32_caret_y = y;
    w32_caret_touch();
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_GetCaretPos(struct W32Point* point) {
    if (!point || w32_caret_window < 0) return 0;
    point->x = w32_caret_x;
    point->y = w32_caret_y;
    return 1;
}
static W32_API int w32_ShowCaret(void* hwnd) {
    if (w32_caret_window < 0 ||
        w32_index_of(hwnd) != w32_caret_window)
        return 0;
    if (w32_caret_shown < 0) ++w32_caret_shown;
    else w32_caret_shown = 1;
    w32_caret_touch();
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_HideCaret(void* hwnd) {
    if (w32_caret_window < 0 ||
        w32_index_of(hwnd) != w32_caret_window)
        return 0;
    --w32_caret_shown;
    w32_invalidate_all_tops();
    return 1;
}
static W32_API w32_u32 w32_GetCaretBlinkTime(void) {
    return (w32_u32)w32_caret_blink_ms;
}
static W32_API int w32_SetCaretBlinkTime(w32_u32 ms) {
    w32_caret_blink_ms = (int)ms;
    w32_caret_touch();
    return 1;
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
    if (class_name && (unsigned long)class_name < 0x10000)
        class_name = w32_class_name_of_atom((unsigned long)class_name);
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
// Extra-byte access shared by the Long/LongPtr forms. Returns 1
// when the offset is inside the class's cbWndExtra (or the
// window is a predefined control, whose extra layout is the
// control's own), 0 with ERROR_INVALID_PARAMETER otherwise.
static int w32_window_extra_ok(struct W32Window* win, int index,
                               int size) {
    if (index < 0 || index + size > 64) {
        w32_last_error = 87;
        return 0;
    }
    struct W32Class* cls = w32_find_class(win->class_name);
    if (cls && index + size > cls->wnd_extra) {
        w32_last_error = 87;
        return 0;
    }
    return 1;
}
static W32_API w32_i64 w32_GetWindowLongPtrA(void* hwnd, int index) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    if (index >= 0) {
        if (!w32_window_extra_ok(win, index, 8)) return 0;
        w32_i64 value = 0;
        for (int i = 0; i < 8; ++i)
            value |= (w32_i64)win->extra[index + i] << (i * 8);
        return value;
    }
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

// EnumDisplaySettings: one display mode, the current framebuffer.
// DEVMODEW is 220 bytes; only the fields callers read for mode
// enumeration are filled, with the real screen size.
static W32_API int w32_EnumDisplaySettingsW(const unsigned short* device,
                                            w32_u32 mode,
                                            unsigned char* devmode) {
    (void)device;
    if (!devmode) return 0;
    if (mode != 0 && mode != 0xFFFFFFFFu && mode != 0xFFFFFFFEu)
        return 0; // no further modes
    w32_probe_screen();
    for (int i = 0; i < 220; ++i) devmode[i] = 0;
    devmode[68] = 220; // dmSize
    devmode[69] = 0;
    w32_u32 fields = 0x00080000u | 0x00100000u | 0x00400000u;
    for (int i = 0; i < 4; ++i)
        devmode[72 + i] = (unsigned char)(fields >> (i * 8));
    devmode[168] = 32; // dmBitsPerPel
    w32_u32 width = (w32_u32)w32_screen_w;
    w32_u32 height = (w32_u32)w32_screen_h;
    for (int i = 0; i < 4; ++i) {
        devmode[172 + i] = (unsigned char)(width >> (i * 8));
        devmode[176 + i] = (unsigned char)(height >> (i * 8));
        devmode[184 + i] = (unsigned char)(60u >> (i * 8));
    }
    return 1;
}
static W32_API w32_i64 w32_SetWindowLongPtrA(void* hwnd, int index,
                                             w32_i64 value) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    w32_i64 old = w32_GetWindowLongPtrA(hwnd, index);
    if (index >= 0) {
        if (!w32_window_extra_ok(win, index, 8)) return 0;
        for (int i = 0; i < 8; ++i)
            win->extra[index + i] =
                (unsigned char)((value >> (i * 8)) & 0xFF);
        return old;
    }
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
    w32_probe_screen();
    switch (index) {
    case 0: return w32_screen_w;  // SM_CXSCREEN
    case 1: return w32_screen_h;  // SM_CYSCREEN
    case 4: return W32_CAPTION;   // SM_CYCAPTION
    case 5: case 6: return 1;     // SM_CXBORDER/YBORDER
    case 7: case 8: return W32_BORDER; // SM_CXDLGFRAME
    case 11: return 32;           // SM_CXICON
    case 12: return 32;           // SM_CYICON
    case 13: return 32;           // SM_CXCURSOR
    case 14: return 32;           // SM_CYCURSOR
    case 15: return W32_MENUBAR_H; // SM_CYMENU
    case 16: return w32_work_width();  // SM_CXFULLSCREEN
    case 17: return w32_work_height() - W32_CAPTION - W32_BORDER;
    case 21: return 17;           // SM_CXHSCROLL
    case 2: return 17;            // SM_CXVSCROLL
    case 28: return W32_MIN_WINDOW_W; // SM_CXMIN
    case 29: return W32_MIN_WINDOW_H; // SM_CYMIN
    case 30: return 42;           // SM_CXSIZE
    case 31: return 24;           // SM_CYSIZE
    case 32: case 33: return W32_BORDER; // SM_CXFRAME/YFRAME
    case 34: return W32_MIN_WINDOW_W; // SM_CXMINTRACK
    case 35: return W32_MIN_WINDOW_H; // SM_CYMINTRACK
    case 43: return 3;            // SM_CMOUSEBUTTONS
    case 59: return W32_FRAME_MAX_W; // SM_CXMAXTRACK
    case 60: return W32_FRAME_MAX_H; // SM_CYMAXTRACK
    case 61: return w32_work_width();  // SM_CXMAXIMIZED
    case 62: return w32_work_height(); // SM_CYMAXIMIZED
    case 78: return w32_screen_w; // SM_CXVIRTUALSCREEN
    case 79: return w32_screen_h; // SM_CYVIRTUALSCREEN
    case 67: return 0;            // SM_CLEANBOOT
    case 73: return 0;            // SM_SLOWMACHINE
    // 96-DPI defaults for the rest of the standard table; a 0
    // here sizes shell controls (small icons, edges, menu
    // buttons, padded border) to nothing.
    case 3: return 17;            // SM_CYHSCROLL
    case 9: case 10: return 17;   // SM_CYVTHUMB/CXHTHUMB
    case 18: return 0;            // SM_CYKANJIWINDOW
    case 19: return 1;            // SM_MOUSEPRESENT
    case 20: return 17;           // SM_CYVSCROLL
    case 22: return 0;            // SM_DEBUG
    case 23: return 0;            // SM_SWAPBUTTON
    case 36: case 37: return 4;   // SM_CX/YDOUBLECLK
    case 38: case 39: return 75;  // SM_CX/YICONSPACING
    case 40: return 0;            // SM_MENUDROPALIGNMENT
    case 41: return 0;            // SM_PENWINDOWS
    case 42: return 0;            // SM_DBCSENABLED
    case 44: return 0;            // SM_SECURE
    case 45: case 46: return 2;   // SM_CX/YEDGE
    case 47: return 154;          // SM_CXMINSPACING
    case 48: return 28;           // SM_CYMINSPACING
    case 49: case 50: return 16;  // SM_CX/YSMICON
    case 51: return 18;           // SM_CYSMCAPTION
    case 52: case 53: return 18;  // SM_CX/YSMSIZE
    case 54: case 55: return 18;  // SM_CX/YMENUSIZE
    case 56: return 8;            // SM_ARRANGE (ARW_BOTTOMLEFT)
    case 57: return 154;          // SM_CXMINIMIZED
    case 58: return 28;           // SM_CYMINIMIZED
    case 63: return 1;            // SM_NETWORK (bit0: present)
    case 68: case 69: return 4;   // SM_CX/YDRAG
    case 70: return 0;            // SM_SHOWSOUNDS
    case 71: case 72: return 15;  // SM_CX/YMENUCHECK
    case 74: return 0;            // SM_MIDEASTENABLED
    case 75: return 1;            // SM_MOUSEWHEELPRESENT
    case 76: case 77: return 0;   // SM_X/YVIRTUALSCREEN
    case 80: return 1;            // SM_CMONITORS
    case 81: return 1;            // SM_SAMEDISPLAYFORMAT
    case 82: return 0;            // SM_IMMENABLED
    case 83: case 84: return 1;   // SM_CX/YFOCUSBORDER
    case 86: case 87: case 88: case 89: return 0; // tablet/media/starter/R2
    case 90: return 0;            // (unused)
    case 91: return 0;            // SM_MOUSEHORIZONTALWHEELPRESENT
    case 92: return 4;            // SM_CXPADDEDBORDER
    case 94: return 0;            // SM_DIGITIZER
    case 95: return 0;            // SM_MAXIMUMTOUCHES
    case 97: return 0;            // SM_SHUTTINGDOWN
    case 98: return 0;            // SM_REMOTECONTROL
    case 99: return 0;            // SM_CARETBLINKINGENABLED
    case 100: return 0;           // SM_CONVERTIBLESLATEMODE
    case 101: return 0;           // SM_SYSTEMDOCKED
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
// GDI clips window DCs against w32_top_index, so while a DC for
// another window is out, the active index is swapped to that
// window and restored when the DC goes back. The saved value is
// kept per DC slot.
static int w32_dc_saved_top[W32_MAX_DC];
static int w32_dc_swap_top(struct W32DC* dc, int index) {
    int slot = (int)(dc - w32_dcs);
    w32_dc_saved_top[slot] = w32_top_index;
    int top = w32_top_ancestor(index);
    if (top >= 0) w32_top_index = top;
    return top;
}
static void w32_dc_restore_top(struct W32DC* dc) {
    int slot = (int)(dc - w32_dcs);
    w32_top_index = w32_dc_saved_top[slot];
}
// Frame coords of a window's client origin (children included).
static void w32_window_client_origin(int index, int* ox, int* oy) {
    struct W32Window* win = w32_win(index);
    *ox = 0;
    *oy = 0;
    if (!win) return;
    if (win->parent < 0) {
        w32_client_origin_for(win, ox, oy);
    } else {
        w32_window_client_origin(win->parent, ox, oy);
        *ox += win->x;
        *oy += win->y;
    }
}
static W32_API void* w32_BeginPaint(void* hwnd,
                                    struct W32PaintStruct* ps) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win || !ps) return (void*)0;
    win->needs_paint = 0;
    int top = w32_top_ancestor(index);
    if (top >= 0) w32_windows[top].has_painted = 1;
    // Inside a composite the background is already down; outside
    // one (direct BeginPaint) draw it now and let the windows
    // above repaint on the next pump.
    if (!w32_compositing && top >= 0 &&
        w32_window_shown(&w32_windows[top])) {
        w32_render_background_for(top);
        int tops[W32_MAX_WINDOWS];
        int count = w32_sorted_siblings(-1, tops);
        int above = 0;
        for (int i = 0; i < count; ++i) {
            if (tops[i] == top) above = 1;
            else if (above) w32_windows[tops[i]].needs_paint = 1;
        }
    }
    struct W32DC* dc = w32_dc_new(index);
    if (!dc) return (void*)0;
    w32_dc_swap_top(dc, index);
    w32_window_client_origin(index, &dc->origin_x, &dc->origin_y);
    ps->hdc = w32_dc_handle(dc);
    ps->erase = 0;
    int cw, ch;
    if (win->parent < 0) {
        w32_client_size(win, &cw, &ch);
    } else {
        cw = win->w;
        ch = win->h;
    }
    ps->paint.left = 0;
    ps->paint.top = 0;
    ps->paint.right = cw;
    ps->paint.bottom = ch;
    return ps->hdc;
}
static W32_API int w32_EndPaint(void* hwnd,
                                const struct W32PaintStruct* ps) {
    int index = w32_index_of(hwnd);
    if (ps && ps->hdc) {
        struct W32DC* dc = w32_dc_of(ps->hdc);
        if (dc) {
            w32_dc_restore_top(dc);
            dc->used = 0;
        }
    }
    int top = w32_top_ancestor(index);
    if (top >= 0 && w32_window_shown(&w32_windows[top]))
        w32_render_controls_for(top);
    if (!w32_compositing && w32_frame_open)
        sagami_window_present(&w32_frame);
    return 1;
}
static W32_API void* w32_GetDCEx(void* hwnd, void* clip,
                                 w32_u32 flags);
static W32_API void* w32_GetDC(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (index < 0) index = w32_top_index;
    struct W32DC* dc = w32_dc_new(index);
    if (!dc) return (void*)0;
    w32_dc_swap_top(dc, index);
    w32_window_client_origin(index, &dc->origin_x, &dc->origin_y);
    return w32_dc_handle(dc);
}
static W32_API void* w32_GetDCEx(void* hwnd, void* clip,
                                 w32_u32 flags) {
    // DCX flags (clip region, parent clip, cache) do not change
    // which surface is returned in this runtime: the window's
    // own DC, or the screen DC for NULL. The clip region is not
    // applied yet (documented limit).
    (void)clip;
    (void)flags;
    return w32_GetDC(hwnd);
}
static W32_API int w32_ReleaseDC(void* hwnd, void* hdc) {
    (void)hwnd;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int top = w32_top_ancestor(dc->window_index);
    w32_dc_restore_top(dc);
    dc->used = 0;
    // Drawing through GetDC should become visible, controls back
    // on top of it.
    if (top >= 0 && w32_window_shown(&w32_windows[top]))
        w32_render_controls_for(top);
    if (!w32_compositing && w32_frame_open)
        sagami_window_present(&w32_frame);
    return 1;
}
static W32_API void* w32_GetWindowDC(void* hwnd) {
    // Window DC origin is the window's own corner (caption included).
    int index = w32_index_of(hwnd);
    void* hdc = w32_GetDC(hwnd);
    struct W32DC* dc = w32_dc_of(hdc);
    struct W32Window* win = w32_win(index);
    if (dc && win) {
        if (win->parent < 0) {
            dc->origin_x = win->x;
            dc->origin_y = win->y;
        } else {
            w32_window_client_origin(index, &dc->origin_x,
                                     &dc->origin_y);
            struct W32Window* parent = w32_win(win->parent);
            int left, top, right, bottom;
            w32_frame_insets(parent, &left, &top, &right, &bottom);
            dc->origin_x -= left;
            dc->origin_y -= top + w32_menu_bar_height(parent);
        }
    }
    return hdc;
}

// DrawText with DT_* flags (word wrap, alignment, single line).
static W32_API int w32_DrawTextA(void* hdc, const char* text, int length,
                                 struct W32Rect* rect, w32_u32 format) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !text || !rect) return 0;
    struct W32Canvas c;
    // DT_CALCRECT is pure measurement: it must work before any
    // frame/surface exists. The tray clock measures its sample
    // strings during taskbar creation, before the frame opens;
    // failing here cached a desired width of 0 forever.
    if (!(format & 0x400) && !w32_dc_canvas(dc, &c)) return 0;
    if (length < 0) length = w32_strlen(text);
    int fh = w32_dc_font_height(dc);
    int line_h = fh + 2;
    int width = rect->right - rect->left;
    int y = rect->top;
    int i = 0;
    int lines = 0;
    int max_tw = 0;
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
        if (tw > max_tw) max_tw = tw;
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
    if (format & 0x400) {
        // DT_CALCRECT: report the needed width too. Callers size
        // controls (tray clock, task buttons) from rect.right-left
        // after passing a zero-width rect; leaving right untouched
        // made those windows width 0. With DT_WORDBREAK the given
        // width constrains wrapping, so keep it.
        if (!(format & 0x10)) rect->right = rect->left + max_tw;
        rect->bottom = rect->top + lines * line_h;
        W32_PAINT_TRACE("DrawTextCALCRECT", rect->left, rect->top,
                        rect->right - rect->left,
                        rect->bottom - rect->top, format);
    }
    return lines * line_h;
}
static W32_API int w32_DrawTextW(void* hdc, const unsigned short* text,
                                 int length, struct W32Rect* rect,
                                 w32_u32 format) {
    // UTF-16 -> UTF-8 (like TextOutW) so kana/fullwidth text
    // measures and draws as itself instead of '?'.
    unsigned short wide[512];
    char buf[1536];
    if (!text) return 0;
    if (length < 0) length = w32_wstrlen(text);
    if (length > 511) length = 511;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    return w32_DrawTextA(hdc, buf, -1, rect, format);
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
// SHFillRectClr (shlwapi ordinal 197, also imported through
// api-ms-win-shlwapi-winrt-storage-l1-1-1): fill a rect with a
// COLORREF. Explorer's tray/taskbar WM_PAINT calls it for the
// background; the unimplemented stub left that fill undone.
static W32_API int w32_SHFillRectClr(void* hdc,
                                     const struct W32Rect* rect,
                                     w32_u32 color) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    W32_PAINT_TRACE("SHFillRectClr", rect->left, rect->top,
                    rect->right - rect->left,
                    rect->bottom - rect->top, color);
    w32_fill_rect(&c, rect->left, rect->top, rect->right - rect->left,
                  rect->bottom - rect->top, w32_colorref(color));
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

// Hit testing (defined with input translation below).
enum W32HitKind {
    W32_HIT_NONE = 0,
    W32_HIT_TASKBAR,
    W32_HIT_CAPTION_BUTTON,
    W32_HIT_CAPTION,
    W32_HIT_RESIZE,
    W32_HIT_CLIENT,
    W32_HIT_CONTROL,
    W32_HIT_MENUBAR,
    W32_HIT_MENUPOPUP,
};
struct W32Hit {
    int kind;
    int window;  // top-level index (control index for W32_HIT_CONTROL)
    int caption; // caption button 0/1/2, else -1
    int edges;   // resize edges: 1 left, 2 right, 4 top, 8 bottom
    int menu_level; // popup level for W32_HIT_MENUPOPUP, else -1
    int menu_pos;   // menu item position, else -1
};
static void w32_hit_test(int fx, int fy, struct W32Hit* hit);

// ---- default window procedure / control messages ---------------------

// One-level EDIT undo snapshot (the control it belongs to + text).
static char w32_edit_undo_text[8192];
static int w32_edit_undo_window = -1;
static int w32_edit_undo_valid;

// Status bar part texts live in the window's list_items, the count
// in list_count, and right-edges in w32_status_edges (render.h).

static w32_i64 w32_control_message(int index, w32_u32 message,
                                   w32_u64 wparam, w32_i64 lparam) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (message == WM_SETFONT) {
        // Copy the metrics: the app may delete the HFONT right
        // after setting it (Notepad's font dialog path does).
        win->font_handle = (void*)(unsigned long)wparam;
        int gi = w32_gdi_index(win->font_handle, W32_GDI_FONT);
        if (gi >= 0) {
            win->font_height = w32_gdi[gi].height;
            win->font_weight = w32_gdi[gi].style;
            win->font_italic = w32_gdi[gi].italic;
            win->font_underline = w32_gdi[gi].underline;
        } else {
            win->font_height = 0;
            win->font_weight = 0;
            win->font_italic = 0;
            win->font_underline = 0;
        }
        win->edit_scroll_x = 0;
        if (lparam) w32_invalidate_all_tops(); // fRedraw
        return 0;
    }
    if (message == WM_GETFONT)
        return (w32_i64)(unsigned long)win->font_handle;

    // Common controls. Item text is stored in list_items (24 slots,
    // the same cap as LISTBOX); counts/selection in list_count/
    // list_sel; columns in w32_cc_columns + w32_status_edges widths.
    // Messages not handled here fall through to DefWindowProc (0),
    // they do not fake success for data they did not store.
    if (win->control_kind >= W32_CTRL_LISTVIEW) {
        const unsigned char* item =
            (const unsigned char*)(unsigned long)lparam;
        // LVITEMW/TCITEMW/HDITEMW pszText offsets differ; read the
        // wide text pointer for the *W message forms.
        if (win->control_kind == W32_CTRL_LISTVIEW) {
            if (message == 0x1004) return win->list_count; // GETITEMCOUNT
            if (message == 0x1032) // GETSELECTEDCOUNT
                return win->list_sel >= 0 ? 1 : 0;
            if (message == 0x1009) { // DELETEALLITEMS
                win->list_count = 0; win->list_sel = -1;
                w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x1008) { // DELETEITEM
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                for (int i = at; i + 1 < win->list_count; ++i) {
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i + 1]);
                    w32_cc_state[index][i] = w32_cc_state[index][i + 1];
                }
                --win->list_count; w32_invalidate_all_tops(); return 1;
            }
            if ((message == 0x1007 || message == 0x104D) && item) {
                // INSERTITEMA/W: iItem at +4, pszText at +24.
                if (win->list_count >= 24) return -1;
                int at = *(const int*)(item + 4);
                if (at < 0 || at > win->list_count) at = win->list_count;
                for (int i = win->list_count; i > at; --i) {
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i - 1]);
                    w32_cc_state[index][i] = w32_cc_state[index][i - 1];
                }
                void* text = *(void* const*)(item + 24);
                if (message == 0x104D)
                    w32_copy_wstr(win->list_items[at], 64,
                                  (const unsigned short*)text);
                else
                    w32_copy_str(win->list_items[at], 64,
                                 (const char*)text);
                w32_cc_state[index][at] = 0;
                ++win->list_count; w32_invalidate_all_tops();
                return at;
            }
            if ((message == 0x1005 || message == 0x104B) && item) {
                // GETITEMA/W
                int at = *(const int*)(item + 4);
                if (at < 0 || at >= win->list_count) return 0;
                void* text = *(void* const*)(item + 24);
                int cap = *(const int*)(item + 32);
                if (text && cap > 0) {
                    if (message == 0x104B)
                        w32_copy_to_wstr((unsigned short*)text, cap,
                                         win->list_items[at]);
                    else
                        w32_copy_str((char*)text, cap,
                                     win->list_items[at]);
                }
                return 1;
            }
            if ((message == 0x1006 || message == 0x104C) && item) {
                int at = *(const int*)(item + 4);
                if (at < 0 || at >= win->list_count) return 0;
                void* text = *(void* const*)(item + 24);
                if (text) {
                    if (message == 0x104C)
                        w32_copy_wstr(win->list_items[at], 64,
                                      (const unsigned short*)text);
                    else
                        w32_copy_str(win->list_items[at], 64,
                                     (const char*)text);
                }
                w32_invalidate_all_tops(); return 1;
            }
            if ((message == 0x101B || message == 0x1061) && item) {
                // INSERTCOLUMNA/W: LVCOLUMN pszText at +16, cx at +8.
                int col = (int)wparam;
                if (col < 0) col = w32_cc_col_count[index];
                if (col >= 8) return -1;
                if (col >= w32_cc_col_count[index])
                    w32_cc_col_count[index] = col + 1;
                void* text = *(void* const*)(item + 16);
                if (message == 0x1061)
                    w32_copy_wstr(w32_cc_columns[index][col], 32,
                                  (const unsigned short*)text);
                else
                    w32_copy_str(w32_cc_columns[index][col], 32,
                                 (const char*)text);
                int cx = *(const int*)(item + 8);
                if (cx > 0) w32_status_edges[index][col] = cx;
                w32_invalidate_all_tops(); return col;
            }
            if (message == 0x101E) { // SETCOLUMNWIDTH
                int col = (int)wparam;
                if (col < 0 || col >= 8) return 0;
                w32_status_edges[index][col] = (int)lparam;
                w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x101D) { // GETCOLUMNWIDTH
                int col = (int)wparam;
                if (col < 0 || col >= 8) return 0;
                return w32_status_edges[index][col];
            }
            if (message == 0x100C) { // GETNEXTITEM (selected only)
                if ((wparam & 2) && win->list_sel > (int)lparam)
                    return win->list_sel;
                return -1;
            }
            if (message == 0x102B && item) { // SETITEMSTATE
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                w32_u32 state = *(const w32_u32*)(item + 12);
                w32_cc_state[index][at] = (int)state;
                if (state & 2) win->list_sel = at; // LVIS_SELECTED
                w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x102C) { // GETITEMSTATE
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                return w32_cc_state[index][at] & (int)lparam;
            }
            if (message == 0x1013 || message == 0x102A) return 1;
            if (message == 0x1036 || message == 0x1037)
                return win->scroll_page; // extended style slot
            if (message == 0x1003) return 0; // SETIMAGELIST: old = none
            if (message == 0x101F) return 0; // GETHEADER: no child yet
        }
        if (win->control_kind == W32_CTRL_TREEVIEW) {
            if (message == 0x1105) return win->list_count; // GETCOUNT
            if ((message == 0x1100 || message == 0x114A) && item) {
                // INSERTITEM: TVINSERTSTRUCT pszText at +40.
                if (win->list_count >= 24) return 0;
                int at = win->list_count++;
                void* text = *(void* const*)(item + 40);
                if (message == 0x114A)
                    w32_copy_wstr(win->list_items[at], 64,
                                  (const unsigned short*)text);
                else
                    w32_copy_str(win->list_items[at], 64,
                                 (const char*)text);
                void* parent = *(void* const*)item;
                int level = 0;
                if (parent) {
                    int pi = (int)(unsigned long)parent - 0x7000;
                    if (pi >= 0 && pi < at)
                        level = w32_cc_level[index][pi] + 1;
                }
                w32_cc_level[index][at] = level;
                w32_invalidate_all_tops();
                return 0x7000 + at; // HTREEITEM tag
            }
            if (message == 0x1101) { // DELETEITEM (TVI_ROOT = all)
                if ((unsigned long)lparam == 0xFFFF0000UL ||
                    lparam == 0) {
                    win->list_count = 0; win->list_sel = -1;
                    w32_invalidate_all_tops(); return 1;
                }
                int at = (int)(unsigned long)lparam - 0x7000;
                if (at < 0 || at >= win->list_count) return 0;
                for (int i = at; i + 1 < win->list_count; ++i) {
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i + 1]);
                    w32_cc_level[index][i] = w32_cc_level[index][i + 1];
                }
                --win->list_count; w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x110B) { // SELECTITEM
                int at = (int)(unsigned long)lparam - 0x7000;
                if (at < 0 || at >= win->list_count) return 0;
                win->list_sel = at; w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x1102) return 1; // EXPAND: all shown
            if (message == 0x1109) return 0; // SETIMAGELIST old
        }
        if (win->control_kind == W32_CTRL_TABCONTROL) {
            if (message == 0x1304) return win->list_count;
            if (message == 0x130B) return win->list_sel;
            if (message == 0x130C) {
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return -1;
                int old = win->list_sel; win->list_sel = at;
                w32_invalidate_all_tops(); return old;
            }
            if (message == 0x1309) {
                win->list_count = 0; win->list_sel = -1;
                w32_invalidate_all_tops(); return 1;
            }
            if ((message == 0x1307 || message == 0x133E) && item) {
                // INSERTITEM: TCITEM pszText at +16.
                if (win->list_count >= 24) return -1;
                int at = (int)wparam;
                if (at < 0 || at > win->list_count) at = win->list_count;
                for (int i = win->list_count; i > at; --i)
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i - 1]);
                void* text = *(void* const*)(item + 16);
                if (message == 0x133E)
                    w32_copy_wstr(win->list_items[at], 64,
                                  (const unsigned short*)text);
                else
                    w32_copy_str(win->list_items[at], 64,
                                 (const char*)text);
                ++win->list_count;
                if (win->list_sel < 0) win->list_sel = 0;
                w32_invalidate_all_tops(); return at;
            }
        }
        if (win->control_kind == W32_CTRL_HEADER) {
            if (message == 0x1200) return win->list_count;
            if ((message == 0x1201 || message == 0x120A) && item) {
                // INSERTITEM: HDITEM cxy +4, pszText +8.
                if (win->list_count >= 8) return -1;
                int at = (int)wparam;
                if (at < 0 || at > win->list_count) at = win->list_count;
                for (int i = win->list_count; i > at; --i) {
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i - 1]);
                    w32_status_edges[index][i] =
                        w32_status_edges[index][i - 1];
                }
                void* text = *(void* const*)(item + 8);
                if (message == 0x120A)
                    w32_copy_wstr(win->list_items[at], 64,
                                  (const unsigned short*)text);
                else
                    w32_copy_str(win->list_items[at], 64,
                                 (const char*)text);
                int cx = *(const int*)(item + 4);
                w32_status_edges[index][at] = cx > 0 ? cx : 100;
                ++win->list_count;
                w32_cc_col_count[index] = win->list_count;
                w32_invalidate_all_tops(); return at;
            }
        }
        if (win->control_kind == W32_CTRL_PROGRESS) {
            if (message == 0x401) { // SETRANGE (packed lo/hi)
                win->scroll_min = (short)(lparam & 0xFFFF);
                win->scroll_max = (short)((lparam >> 16) & 0xFFFF);
                w32_invalidate_all_tops(); return 0;
            }
            if (message == 0x402) { // SETPOS
                int old = win->scroll_pos;
                win->scroll_pos = (int)wparam;
                w32_invalidate_all_tops(); return old;
            }
            if (message == 0x404) { win->scroll_page = (int)wparam; return 0; }
            if (message == 0x405) { // STEPIT
                int old = win->scroll_pos;
                win->scroll_pos += win->scroll_page ? win->scroll_page : 1;
                if (win->scroll_pos > win->scroll_max)
                    win->scroll_pos = win->scroll_min;
                w32_invalidate_all_tops(); return old;
            }
            if (message == 0x408) return win->scroll_pos; // GETPOS
            if (message == 0x407) { // GETRANGE
                if (wparam) return win->scroll_min;
                return win->scroll_max;
            }
        }
        if (win->control_kind == W32_CTRL_TRACKBAR) {
            if (message == 0x400) return win->scroll_pos;
            if (message == 0x401) return win->scroll_min;
            if (message == 0x402) return win->scroll_max;
            if (message == 0x405) {
                win->scroll_pos = (int)lparam;
                w32_invalidate_all_tops(); return 0;
            }
            if (message == 0x406) {
                win->scroll_min = (short)(lparam & 0xFFFF);
                win->scroll_max = (short)((lparam >> 16) & 0xFFFF);
                w32_invalidate_all_tops(); return 0;
            }
            if (message == 0x407) { win->scroll_min = (int)lparam; return 0; }
            if (message == 0x408) { win->scroll_max = (int)lparam; return 0; }
        }
        if (win->control_kind == W32_CTRL_TOOLBAR) {
            // Toolbar state is real button state (render.h), not
            // the string table: TB_ADDSTRING only fills list_items,
            // TB_ADDBUTTONS/INSERTBUTTON create buttons.
            if (message == 0x418) // TB_BUTTONCOUNT
                return w32_toolbar_count[index];
            if (message == 0x421) return 0; // TB_AUTOSIZE
            if (message == 0x41E) { // TB_BUTTONSTRUCTSIZE
                w32_toolbar_struct_size[index] = (int)wparam;
                return 0;
            }
            if (message == 0x41F) { // TB_SETBUTTONSIZE
                w32_toolbar_button_w[index] =
                    (short)(lparam & 0xFFFF);
                w32_toolbar_button_h[index] =
                    (short)((lparam >> 16) & 0xFFFF);
                w32_invalidate_all_tops();
                return 1;
            }
            if (message == 0x420) { // TB_SETBITMAPSIZE
                w32_toolbar_bitmap_w[index] =
                    (short)(lparam & 0xFFFF);
                w32_toolbar_bitmap_h[index] =
                    (short)((lparam >> 16) & 0xFFFF);
                w32_invalidate_all_tops();
                return 1;
            }
            if (message == 0x43A) { // TB_GETBUTTONSIZE
                int bw = w32_toolbar_button_w[index];
                int bh = w32_toolbar_button_h[index];
                if (bw <= 0) bw = 24;
                if (bh <= 0) bh = win->h > 6 ? win->h - 6 : win->h;
                return (w32_i64)(((w32_u32)bh << 16) |
                                 ((w32_u32)bw & 0xFFFFu));
            }
            if (message == 0x43B) { // TB_SETBUTTONWIDTH
                // cxMin/cxMax are bounds for autosized buttons,
                // not a fixed width.
                w32_toolbar_min_width[index] =
                    (short)(lparam & 0xFFFF);
                w32_toolbar_max_width[index] =
                    (short)((lparam >> 16) & 0xFFFF);
                return 1;
            }
            if (message == 0x430 || message == 0x434 ||
                message == 0x436) { // SET[HOT|DISABLED]IMAGELIST
                void** slot = message == 0x430
                    ? &w32_toolbar_image_list[index]
                    : message == 0x434
                        ? &w32_toolbar_hot_image_list[index]
                        : &w32_toolbar_disabled_image_list[index];
                void* old = *slot;
                *slot = (void*)(unsigned long)lparam;
                w32_invalidate_all_tops();
                return (w32_i64)(unsigned long)old;
            }
            if (message == 0x431 || message == 0x435 ||
                message == 0x437) { // GET[HOT|DISABLED]IMAGELIST
                void* list = message == 0x431
                    ? w32_toolbar_image_list[index]
                    : message == 0x435
                        ? w32_toolbar_hot_image_list[index]
                        : w32_toolbar_disabled_image_list[index];
                return (w32_i64)(unsigned long)list;
            }
            if ((message == 0x41C || message == 0x44D) && item) {
                // TB_ADDSTRINGA/W: NUL-separated, double-NUL
                // terminated. Returns the first string index.
                if ((unsigned long)item < 0x10000) return -1;
                int first = win->list_count;
                int added = 0;
                if (message == 0x44D) {
                    const unsigned short* q =
                        (const unsigned short*)item;
                    while (*q && win->list_count < 24) {
                        w32_copy_wstr(win->list_items[win->list_count],
                                      64, q);
                        ++win->list_count; ++added;
                        while (*q) ++q;
                        ++q;
                    }
                } else {
                    const char* q = (const char*)item;
                    while (*q && win->list_count < 24) {
                        w32_copy_str(win->list_items[win->list_count],
                                     64, q);
                        ++win->list_count; ++added;
                        while (*q) ++q;
                        ++q;
                    }
                }
                w32_invalidate_all_tops();
                return added ? first : -1;
            }
            if ((message == 0x414 || message == 0x444 ||
                 message == 0x415 || message == 0x443) && item) {
                // TB_ADDBUTTONSA/W (wparam=count) /
                // TB_INSERTBUTTONA/W (wparam=index).
                // TBBUTTON (x64): iBitmap +0, idCommand +4,
                // fsState +8, fsStyle +9, dwData +16, iString +24.
                int wide = message == 0x444 || message == 0x443;
                int insert = message == 0x415 || message == 0x443;
                int count = insert ? 1 : (int)wparam;
                int at = insert ? (int)wparam
                                : w32_toolbar_count[index];
                if (count < 0 || at < 0 ||
                    at > w32_toolbar_count[index] ||
                    w32_toolbar_count[index] + count >
                        W32_TB_MAX_BUTTONS)
                    return 0;
                for (int i = w32_toolbar_count[index] - 1;
                     i >= at; --i)
                    w32_toolbar_buttons[index][i + count] =
                        w32_toolbar_buttons[index][i];
                for (int i = 0; i < count; ++i) {
                    const unsigned char* b = item + i * 32;
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][at + i];
                    btn->image = *(const int*)(b + 0);
                    btn->id = *(const int*)(b + 4);
                    btn->state = b[8];
                    btn->style = b[9];
                    btn->data =
                        (unsigned long)*(const w32_u64*)(b + 16);
                    btn->string_value =
                        (long)*(const w32_i64*)(b + 24);
                    btn->icon = (void*)0;
                    btn->text[0] = 0;
                    if (btn->string_value > 0xFFFF) {
                        if (wide)
                            w32_copy_wstr(
                                btn->text, 64,
                                (const unsigned short*)(unsigned long)
                                    btn->string_value);
                        else
                            w32_copy_str(
                                btn->text, 64,
                                (const char*)(unsigned long)
                                    btn->string_value);
                    } else if (btn->string_value >= 0 &&
                               btn->string_value < win->list_count) {
                        w32_copy_str(
                            btn->text, 64,
                            win->list_items[btn->string_value]);
                    }
                }
                w32_toolbar_count[index] += count;
                w32_invalidate_all_tops();
                return 1;
            }
            if (message == 0x416) { // TB_DELETEBUTTON
                int at = (int)wparam;
                if (at < 0 || at >= w32_toolbar_count[index])
                    return 0;
                for (int i = at + 1;
                     i < w32_toolbar_count[index]; ++i)
                    w32_toolbar_buttons[index][i - 1] =
                        w32_toolbar_buttons[index][i];
                --w32_toolbar_count[index];
                w32_invalidate_all_tops();
                return 1;
            }
            if (message == 0x417 && item) { // TB_GETBUTTON
                int at = (int)wparam;
                if (at < 0 || at >= w32_toolbar_count[index])
                    return 0;
                struct W32ToolbarButton* btn =
                    &w32_toolbar_buttons[index][at];
                unsigned char* b = (unsigned char*)item;
                for (int i = 0; i < 32; ++i) b[i] = 0;
                *(int*)(b + 0) = btn->image;
                *(int*)(b + 4) = btn->id;
                b[8] = btn->state;
                b[9] = btn->style;
                *(w32_u64*)(b + 16) = btn->data;
                *(w32_i64*)(b + 24) = btn->string_value;
                return 1;
            }
            if (message == 0x419) { // TB_COMMANDTOINDEX
                for (int i = 0; i < w32_toolbar_count[index]; ++i)
                    if (w32_toolbar_buttons[index][i].id ==
                        (int)wparam)
                        return i;
                return -1;
            }
            if (message == 0x41D && item) { // TB_GETITEMRECT
                int at = (int)wparam;
                if (at < 0 || at >= w32_toolbar_count[index])
                    return 0;
                int tx = 4;
                int tw = 0;
                for (int i = 0; i <= at; ++i) {
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][i];
                    tw = (btn->style & 0x01)
                        ? 8 : w32_toolbar_button_w[index];
                    if (tw <= 0) {
                        tw = w32_text_width_scaled(btn->text, -1,
                                                   15) + 16;
                        if (btn->image >= 0 && tw < 28) tw = 28;
                        if (tw < 24) tw = 24;
                    }
                    if (i < at) tx += tw + 3;
                }
                int th = w32_toolbar_button_h[index];
                if (th <= 0 || th > win->h - 4) th = win->h - 6;
                if (th < 1) th = win->h;
                int ty = (win->h - th) / 2;
                int* rect = (int*)item;
                rect[0] = tx; rect[1] = ty;
                rect[2] = tx + tw; rect[3] = ty + th;
                return 1;
            }
            if (message >= 0x401 && message <= 0x412) {
                // State queries/toggles address buttons by id.
                int at = -1;
                for (int i = 0; i < w32_toolbar_count[index]; ++i)
                    if (w32_toolbar_buttons[index][i].id ==
                        (int)wparam)
                        at = i;
                if (message == 0x412) // TB_GETSTATE
                    return at < 0 ? -1
                        : w32_toolbar_buttons[index][at].state;
                if (at < 0) return 0;
                struct W32ToolbarButton* btn =
                    &w32_toolbar_buttons[index][at];
                int bit = 0;
                if (message == 0x401 || message == 0x409)
                    bit = 0x04; // ENABLED
                else if (message == 0x402 || message == 0x40A)
                    bit = 0x01; // CHECKED
                else if (message == 0x403 || message == 0x40B)
                    bit = 0x02; // PRESSED
                else if (message == 0x404 || message == 0x40C)
                    bit = 0x08; // HIDDEN
                else if (message == 0x405 || message == 0x40D)
                    bit = 0x10; // INDETERMINATE
                else if (message == 0x406 || message == 0x40E)
                    bit = 0x80; // MARKED
                if (message >= 0x409 && message <= 0x40E)
                    return (btn->state & bit) != 0;
                if (message == 0x411) // TB_SETSTATE
                    btn->state = (unsigned char)lparam;
                else if (bit) {
                    if (lparam) btn->state |= (unsigned char)bit;
                    else btn->state &= (unsigned char)~bit;
                } else return 0;
                w32_invalidate_all_tops();
                return 1;
            }
            if (message == 0x42A) { // TB_SETCMDID
                int at = (int)wparam;
                if (at < 0 || at >= w32_toolbar_count[index])
                    return 0;
                w32_toolbar_buttons[index][at].id = (int)lparam;
                return 1;
            }
            if (message == 0x42B) { // TB_CHANGEBITMAP
                for (int i = 0; i < w32_toolbar_count[index]; ++i) {
                    if (w32_toolbar_buttons[index][i].id !=
                        (int)wparam)
                        continue;
                    w32_toolbar_buttons[index][i].image =
                        (short)(lparam & 0xFFFF);
                    w32_invalidate_all_tops();
                    return 1;
                }
                return 0;
            }
            if (message == 0x42C) { // TB_GETBITMAP
                for (int i = 0; i < w32_toolbar_count[index]; ++i)
                    if (w32_toolbar_buttons[index][i].id ==
                        (int)wparam)
                        return w32_toolbar_buttons[index][i].image;
                return -1;
            }
            if ((message == 0x42D || message == 0x44B) && item) {
                // TB_GETBUTTONTEXTA/W (wparam=id, lparam=buffer)
                for (int i = 0; i < w32_toolbar_count[index]; ++i) {
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][i];
                    if (btn->id != (int)wparam) continue;
                    if (message == 0x44B)
                        return w32_copy_to_wstr(
                            (unsigned short*)item, 64, btn->text);
                    w32_copy_str((char*)item, 64, btn->text);
                    int len = 0;
                    while (btn->text[len]) ++len;
                    return len;
                }
                return -1;
            }
            if ((message == 0x43F || message == 0x440 ||
                 message == 0x441 || message == 0x442) && item) {
                // TB_[GET|SET]BUTTONINFO[W|A]. TBBUTTONINFO
                // (x64): cbSize +0, dwMask +4, idCommand +8,
                // iImage +12, fsState +16, fsStyle +17, cx +18,
                // lParam +24, pszText +32, cchText +40.
                int get = message == 0x43F || message == 0x441;
                int wide = message == 0x43F || message == 0x440;
                unsigned char* info = (unsigned char*)item;
                w32_u32 mask = *(const w32_u32*)(info + 4);
                int at = -1;
                if (mask & 0x80000000u) { // TBIF_BYINDEX
                    at = (int)wparam;
                    if (at < 0 || at >= w32_toolbar_count[index])
                        at = -1;
                } else {
                    for (int i = 0;
                         i < w32_toolbar_count[index]; ++i)
                        if (w32_toolbar_buttons[index][i].id ==
                            (int)wparam)
                            at = i;
                }
                if (at < 0) return -1;
                struct W32ToolbarButton* btn =
                    &w32_toolbar_buttons[index][at];
                if (get) {
                    if (mask & 0x01) // TBIF_IMAGE
                        *(int*)(info + 12) = btn->image;
                    if (mask & 0x04) info[16] = btn->state;
                    if (mask & 0x08) info[17] = btn->style;
                    if (mask & 0x10)
                        *(w32_u64*)(info + 24) = btn->data;
                    if (mask & 0x20)
                        *(int*)(info + 8) = btn->id;
                    if (mask & 0x40) {
                        int tw = w32_toolbar_button_w[index];
                        *(unsigned short*)(info + 18) =
                            (unsigned short)(tw > 0 ? tw : 24);
                    }
                    if ((mask & 0x02) &&
                        *(void* const*)(info + 32)) {
                        int cap = *(const int*)(info + 40);
                        if (cap > 0) {
                            if (wide)
                                w32_copy_to_wstr(
                                    *(unsigned short**)(info + 32),
                                    cap, btn->text);
                            else
                                w32_copy_str(
                                    *(char**)(info + 32), cap,
                                    btn->text);
                        }
                    }
                } else {
                    if (mask & 0x01)
                        btn->image = *(const int*)(info + 12);
                    if (mask & 0x04) btn->state = info[16];
                    if (mask & 0x08) btn->style = info[17];
                    if (mask & 0x10)
                        btn->data =
                            (unsigned long)*(const w32_u64*)(info + 24);
                    if (mask & 0x20)
                        btn->id = *(const int*)(info + 8);
                    if ((mask & 0x02) &&
                        *(void* const*)(info + 32)) {
                        if (wide)
                            w32_copy_wstr(
                                btn->text, 64,
                                *(const unsigned short* const*)
                                    (info + 32));
                        else
                            w32_copy_str(
                                btn->text, 64,
                                *(const char* const*)(info + 32));
                    }
                    w32_invalidate_all_tops();
                }
                return at;
            }
            if (message == 0x423) // TB_GETTOOLTIPS
                return (w32_i64)(unsigned long)
                    w32_toolbar_tooltips[index];
            if (message == 0x424) { // TB_SETTOOLTIPS
                w32_toolbar_tooltips[index] =
                    (void*)(unsigned long)wparam;
                return 0;
            }
            if (message == 0x425) { // TB_SETPARENT
                void* old = w32_toolbar_parent[index];
                w32_toolbar_parent[index] =
                    (void*)(unsigned long)wparam;
                return (w32_i64)(unsigned long)old;
            }
            if (message == 0x427) { // TB_SETROWS
                w32_toolbar_rows[index] = (short)(wparam & 0xFFFF);
                return 0;
            }
            if (message == 0x428) // TB_GETROWS
                return w32_toolbar_rows[index] > 0
                    ? w32_toolbar_rows[index] : 1;
            if (message == 0x429) // TB_GETBITMAPFLAGS
                return w32_toolbar_bitmap_w[index] > 16 ? 1 : 0;
            if (message == 0x42F) { // TB_SETINDENT
                w32_toolbar_indent[index] = (int)wparam;
                return 1;
            }
            if (message == 0x43C) { // TB_SETMAXTEXTROWS
                w32_toolbar_max_text_rows[index] = (int)wparam;
                return 1;
            }
            if (message == 0x43D) // TB_GETTEXTROWS
                return w32_toolbar_max_text_rows[index];
            if (message == 0x445) { // TB_HITTEST (POINT* in lparam)
                if (!item) return -1;
                int px = *(const int*)item;
                int py = *(const int*)(item + 4);
                int tx = 4;
                for (int i = 0; i < w32_toolbar_count[index];
                     ++i) {
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][i];
                    int tw = (btn->style & 0x01)
                        ? 8 : w32_toolbar_button_w[index];
                    if (tw <= 0) {
                        tw = w32_text_width_scaled(btn->text, -1,
                                                   15) + 16;
                        if (tw < 24) tw = 24;
                    }
                    if (px >= tx && px < tx + tw && py >= 0 &&
                        py < win->h)
                        return i;
                    tx += tw + 3;
                }
                return -1;
            }
            if (message == 0x447) // TB_GETHOTITEM
                return w32_toolbar_hot_item[index];
            if (message == 0x448) { // TB_SETHOTITEM
                int old = w32_toolbar_hot_item[index];
                w32_toolbar_hot_item[index] = (int)wparam;
                return old;
            }
            if (message == 0x454) { // TB_SETEXTENDEDSTYLE
                int old = w32_toolbar_extended_style[index];
                w32_toolbar_extended_style[index] =
                    (old & ~(int)wparam) | ((int)lparam & (int)wparam);
                return old;
            }
            if (message == 0x455) // TB_GETEXTENDEDSTYLE
                return w32_toolbar_extended_style[index];
            if (message == 0x456) // TB_GETPADDING
                return (w32_i64)(((w32_u32)w32_toolbar_pad_y[index]
                                  << 16) |
                                 ((w32_u32)w32_toolbar_pad_x[index] &
                                  0xFFFFu));
            if (message == 0x457) { // TB_SETPADDING
                int old = (w32_toolbar_pad_y[index] << 16) |
                          (w32_toolbar_pad_x[index] & 0xFFFF);
                w32_toolbar_pad_x[index] =
                    (short)(lparam & 0xFFFF);
                w32_toolbar_pad_y[index] =
                    (short)((lparam >> 16) & 0xFFFF);
                return old;
            }
            if (message == 0x460) { // TB_SETLISTGAP
                w32_toolbar_list_gap[index] = (int)wparam;
                return 0;
            }
            if (message == 0x462) // TB_GETIMAGELISTCOUNT
                return w32_toolbar_image_list[index] ? 1 : 0;
            if (message == 0x463 && item) { // TB_GETIDEALSIZE
                int total = 4;
                for (int i = 0; i < w32_toolbar_count[index];
                     ++i) {
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][i];
                    int tw = (btn->style & 0x01)
                        ? 8 : w32_toolbar_button_w[index];
                    if (tw <= 0) {
                        tw = w32_text_width_scaled(btn->text, -1,
                                                   15) + 16;
                        if (btn->image >= 0 && tw < 28) tw = 28;
                        if (tw < 24) tw = 24;
                    }
                    total += tw + 3;
                }
                int* size = (int*)item;
                if (wparam) { // fHeight: width is the constraint
                    size[1] = win->h;
                } else {
                    size[0] = total;
                    size[1] = win->h;
                }
                return 1;
            }
            if (message == 0x468 || message == 0x469) {
                // TB_SETPRESSEDIMAGELIST / GET
                void* old = w32_toolbar_pressed_image_list[index];
                if (message == 0x468)
                    w32_toolbar_pressed_image_list[index] =
                        (void*)(unsigned long)lparam;
                return (w32_i64)(unsigned long)old;
            }
            if (message == 0x453 && item) { // TB_GETMAXSIZE
                int total = 4;
                for (int i = 0; i < w32_toolbar_count[index]; ++i) {
                    struct W32ToolbarButton* btn =
                        &w32_toolbar_buttons[index][i];
                    int tw = (btn->style & 0x01)
                        ? 8 : w32_toolbar_button_w[index];
                    if (tw <= 0) {
                        tw = w32_text_width_scaled(btn->text, -1,
                                                   15) + 16;
                        if (tw < 24) tw = 24;
                    }
                    total += tw + 3;
                }
                int* size = (int*)item;
                size[0] = total;
                size[1] = win->h;
                return 1;
            }
        }
        if (win->control_kind == W32_CTRL_REBAR) {
            if (message == 0x40C) return win->list_count; // GETBANDCOUNT
            if (message == 0x40D) // RB_GETROWCOUNT
                return win->list_count > 0 ? 1 : 0;
            if (message == 0x40E) // RB_GETROWHEIGHT
                return win->h;
            if (message == 0x41B) // RB_GETBARHEIGHT
                return win->h;
            if (message == 0x409 && item) { // RB_GETRECT
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                int x = 0;
                for (int b = 0; b < at; ++b)
                    x += w32_rebar_cx[index][b] > 0
                             ? w32_rebar_cx[index][b] : 0;
                int bw = w32_rebar_cx[index][at];
                if (bw <= 0 || at + 1 == win->list_count)
                    bw = win->w - x;
                int* rect = (int*)item;
                rect[0] = x; rect[1] = 0;
                rect[2] = x + bw; rect[3] = win->h;
                return 1;
            }
            if ((message == 0x41C || message == 0x41D) && item) {
                // RB_GETBANDINFOW/A: fill REBARBANDINFO from the
                // stored band. Leaving it untouched made the
                // tray read cyChild/cx as 0 and shrink itself
                // from 40 to 32, losing the clock's date line.
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                int ci = w32_rebar_child[index][at];
                struct W32Window* cw = w32_win(ci);
                int bw = cw ? cw->w : w32_rebar_cx[index][at];
                *(int*)(item + 48) = 0;          // cxMinChild
                *(int*)(item + 52) = win->h;     // cyMinChild
                *(int*)(item + 56) = bw;         // cx
                *(void**)(item + 40) =
                    ci >= 0 ? w32_hwnd_of(ci) : (void*)0;
                *(w32_u32*)(item + 72) = (w32_u32)at; // wID
                *(int*)(item + 76) = win->h;     // cyChild
                *(int*)(item + 80) = win->h;     // cyMaxChild
                *(int*)(item + 84) = 0;          // cyIntegral
                *(int*)(item + 88) = bw;         // cxIdeal
                return 1;
            }
            if ((message == 0x401 || message == 0x40A ||
                 message == 0x406 || message == 0x40B) && item) {
                // INSERTBAND / SETBANDINFO: REBARBANDINFO (x64)
                // fMask +4, lpText +24, hwndChild +40, cxMinChild
                // +48, cyMinChild +52, cx +56, cyChild +76,
                // cxIdeal +88. The rebar sizes and positions the
                // band child; a band child left at 0x0 (the task
                // list in Explorer's tray) never paints.
                int insert = message == 0x401 || message == 0x40A;
                int at = insert ? win->list_count : (int)wparam;
                if (at < 0 || at >= 24) return 0;
                if (insert) {
                    if (win->list_count >= 24) return 0;
                    ++win->list_count;
                    w32_rebar_child[index][at] = -1;
                    w32_rebar_cx[index][at] = 0;
                }
                w32_u32 mask = *(const w32_u32*)(item + 4);
                if (mask & 0x0004) { // RBBIM_TEXT
                    void* text = *(void* const*)(item + 24);
                    if (message == 0x40A || message == 0x40B)
                        w32_copy_wstr(win->list_items[at], 64,
                                      (const unsigned short*)text);
                    else
                        w32_copy_str(win->list_items[at], 64,
                                     (const char*)text);
                }
                if (mask & 0x0010) { // RBBIM_CHILD
                    void* child = *(void* const*)(item + 40);
                    w32_rebar_child[index][at] =
                        child ? w32_index_of(child) : -1;
                }
                int cx = *(const int*)(item + 56);
                int cx_ideal = *(const int*)(item + 88);
                int cx_min = *(const int*)(item + 48);
                if (mask & 0x0040) // RBBIM_SIZE
                    w32_rebar_cx[index][at] = cx;
                if (w32_rebar_cx[index][at] <= 0 && cx_ideal > 0)
                    w32_rebar_cx[index][at] = cx_ideal;
                if (w32_rebar_cx[index][at] < cx_min)
                    w32_rebar_cx[index][at] = cx_min;
                { static int n; if (n++ < 20) {
                    int ci = w32_rebar_child[index][at];
                    struct W32Window* cw = w32_win(ci);
                    print("win32 trace: ReBar band at=");
                    w32_trace_int(at); print(" child=");
                    print(cw ? cw->class_name : "(none)");
                    print(" cx="); w32_trace_int(cx);
                    print(" ideal="); w32_trace_int(cx_ideal);
                    print(" mask="); w32_trace_hex32(mask);
                    print("\n"); } }
                w32_rebar_layout(index);
                w32_invalidate_all_tops(); return 1;
            }
            if (message == 0x402) { // DELETEBAND
                int at = (int)wparam;
                if (at < 0 || at >= win->list_count) return 0;
                for (int i = at; i + 1 < win->list_count; ++i)
                    w32_copy_str(win->list_items[i], 64,
                                 win->list_items[i + 1]);
                --win->list_count; w32_invalidate_all_tops(); return 1;
            }
        }
    }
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
            w32_invalidate_all_tops();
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
            w32_invalidate_all_tops();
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
            w32_invalidate_all_tops();
            return win->list_count;
        }
        if (message == base + 5) { // RESETCONTENT
            win->list_count = 0;
            win->list_sel = -1;
            w32_invalidate_all_tops();
            return 0;
        }
        if (message == base + 6) { // SETCURSEL
            win->list_sel = (int)wparam;
            if (win->list_sel >= win->list_count) win->list_sel = -1;
            w32_invalidate_all_tops();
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
    // Edit messages (EM_*). Selection, modify flag, limit, line
    // queries and a one-level undo snapshot are real state, because
    // a Notepad-class program drives the control through them.
    if (win->control_kind == W32_CTRL_EDIT) {
        int length = w32_strlen(win->text);
        if (message == 0x0301 || message == 0x0300) { // WM_COPY/CUT
            int start = win->edit_sel_start;
            int end = win->edit_sel_end;
            if (start > end) {
                int swap = start;
                start = end;
                end = swap;
            }
            if (start < 0) start = 0;
            if (end > length) end = length;
            if (end > start)
                w32_clipboard_set(win->text + start, end - start);
            if (message == 0x0300 && end > start) { // WM_CUT
                w32_control_message(index, 0x00C5, 0,
                                    (w32_i64)(unsigned long) "");
            }
            return 0;
        }
        if (message == 0x0302) { // WM_PASTE
            if (w32_clipboard_has_text) {
                w32_control_message(
                    index, 0x00C5, 0,
                    (w32_i64)(unsigned long)w32_clipboard_text);
            }
            return 0;
        }
        if (message == 0x0303) { // WM_CLEAR
            w32_control_message(index, 0x00C5, 0,
                                (w32_i64)(unsigned long) "");
            return 0;
        }
        if (message == 0x00B1) { // EM_SETSEL
            int start = (int)wparam;
            int end = (int)lparam;
            if (start < 0) {
                win->edit_sel_start = win->edit_sel_end = length;
            } else {
                if (start > length) start = length;
                if (end < 0 || end > length) end = length;
                win->edit_sel_start = start;
                win->edit_sel_end = end;
            }
            win->edit_caret = win->edit_sel_end;
            w32_invalidate_all_tops();
            return 0;
        }
        if (message == 0x00B0) { // EM_GETSEL
            if (wparam)
                *(w32_u32*)(unsigned long)wparam =
                    (w32_u32)win->edit_sel_start;
            if (lparam)
                *(w32_u32*)(unsigned long)lparam =
                    (w32_u32)win->edit_sel_end;
            return (w32_i64)((w32_u32)win->edit_sel_start |
                             ((w32_u32)win->edit_sel_end << 16));
        }
        if (message == 0x00C5) { // EM_REPLACESEL
            const char* add = (const char*)(unsigned long)lparam;
            int start = win->edit_sel_start;
            int end = win->edit_sel_end;
            if (start > end) {
                int swap = start;
                start = end;
                end = swap;
            }
            if (start < 0) start = 0;
            if (end > length) end = length;
            int add_length = add ? w32_strlen(add) : 0;
            int limit = win->edit_limit > 0
                            ? win->edit_limit
                            : (int)sizeof(win->text) - 1;
            int new_length = length - (end - start) + add_length;
            if (new_length > limit) {
                add_length -= new_length - limit;
                if (add_length < 0) add_length = 0;
                new_length = length - (end - start) + add_length;
            }
            // Snapshot for EM_UNDO before mutating.
            w32_copy_str(w32_edit_undo_text, sizeof(w32_edit_undo_text),
                         win->text);
            w32_edit_undo_window = index;
            w32_edit_undo_valid = 1;
            // Move the tail, then insert.
            int tail = length - end;
            if (add_length > end - start) {
                for (int i = tail; i >= 0; --i)
                    win->text[start + add_length + i] = win->text[end + i];
            } else {
                for (int i = 0; i <= tail; ++i)
                    win->text[start + add_length + i] = win->text[end + i];
            }
            for (int i = 0; i < add_length; ++i)
                win->text[start + i] = add[i];
            win->text[new_length] = '\0';
            win->edit_sel_start = win->edit_sel_end = start + add_length;
            win->edit_caret = win->edit_sel_end;
            win->edit_modified = 1;
            // Keep the caret visible (typing past the bottom
            // scrolls, like Windows).
            if ((win->style & 0x0004u) && win->h > 40) {
                int line = 0;
                for (int i = 0; i < win->edit_caret && win->text[i];
                     ++i)
                    if (win->text[i] == '\n') ++line;
                int visible = (win->h - 6) / w32_edit_line_height(win);
                if (visible < 1) visible = 1;
                if (line < win->edit_scroll_line)
                    win->edit_scroll_line = line;
                if (line >= win->edit_scroll_line + visible)
                    win->edit_scroll_line = line - visible + 1;
            }
            w32_invalidate_all_tops();
            return 0;
        }
        if (message == 0x00BA) { // EM_GETLINECOUNT
            int lines = 1;
            for (int i = 0; win->text[i]; ++i)
                if (win->text[i] == '\n') ++lines;
            return lines;
        }
        if (message == 0x00BB) { // EM_LINEINDEX
            int want = (int)wparam;
            if (want < 0) {
                // Line containing the caret.
                int line = 0;
                int at = 0;
                for (int i = 0; i < win->edit_caret && win->text[i];
                     ++i) {
                    if (win->text[i] == '\n') {
                        ++line;
                        at = i + 1;
                    }
                }
                (void)line;
                return at;
            }
            int line = 0;
            if (want == 0) return 0;
            for (int i = 0; win->text[i]; ++i) {
                if (win->text[i] == '\n' && ++line == want)
                    return i + 1;
            }
            return -1;
        }
        if (message == 0x00C1) { // EM_LINELENGTH
            int at = (int)wparam;
            if (at < 0) at = win->edit_caret;
            if (at > length) return 0;
            int start = at;
            while (start > 0 && win->text[start - 1] != '\n') --start;
            int end = start;
            while (win->text[end] && win->text[end] != '\n' &&
                   win->text[end] != '\r')
                ++end;
            return end - start;
        }
        if (message == 0x00C4) { // EM_GETLINE
            int want = (int)wparam;
            char* out = (char*)(unsigned long)lparam;
            if (!out) return 0;
            int capacity = (unsigned char)out[0] |
                           ((unsigned char)out[1] << 8);
            int line = 0;
            int start = 0;
            if (want > 0) {
                start = -1;
                for (int i = 0; win->text[i]; ++i) {
                    if (win->text[i] == '\n' && ++line == want) {
                        start = i + 1;
                        break;
                    }
                }
                if (start < 0) return 0;
            }
            int copied = 0;
            while (win->text[start + copied] &&
                   win->text[start + copied] != '\n' &&
                   copied < capacity) {
                out[copied] = win->text[start + copied];
                ++copied;
            }
            return copied;
        }
        if (message == 0x00B8) return win->edit_modified; // EM_GETMODIFY
        if (message == 0x00B9) {                          // EM_SETMODIFY
            win->edit_modified = wparam != 0;
            return 0;
        }
        if (message == 0x00C6) return w32_edit_undo_valid &&
                                      w32_edit_undo_window == index;
        if (message == 0x00C7) { // EM_UNDO
            if (!w32_edit_undo_valid || w32_edit_undo_window != index)
                return 0;
            static char swap_text[8192];
            w32_copy_str(swap_text, sizeof(swap_text), win->text);
            w32_copy_str(win->text, sizeof(win->text),
                         w32_edit_undo_text);
            w32_copy_str(w32_edit_undo_text, sizeof(w32_edit_undo_text),
                         swap_text);
            win->edit_modified = 1;
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x00D1) { // EM_EMPTYUNDOBUFFER
            w32_edit_undo_valid = 0;
            return 0;
        }
        if (message == 0x00D3) { // EM_SCROLLCARET
            int line = 0;
            for (int i = 0; i < win->edit_caret && win->text[i]; ++i)
                if (win->text[i] == '\n') ++line;
            int visible = (win->h - 6) / w32_edit_line_height(win);
            if (visible < 1) visible = 1;
            if (line < win->edit_scroll_line)
                win->edit_scroll_line = line;
            if (line >= win->edit_scroll_line + visible)
                win->edit_scroll_line = line - visible + 1;
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x00D5) {                // EM_SETLIMITTEXT
            win->edit_limit = (int)wparam;
            return 0;
        }
        if (message == 0x00D6) // EM_GETLIMITTEXT
            return win->edit_limit > 0 ? win->edit_limit
                                       : (int)sizeof(win->text) - 1;
        if (message == 0x00BC) { // EM_GETHANDLE: the text block itself
            return (w32_i64)(unsigned long)win->text;
        }
        if (message == 0x00BE) { // EM_SETHANDLE
            const char* source = (const char*)(unsigned long)wparam;
            if (source)
                w32_copy_str(win->text, sizeof(win->text), source);
            win->edit_modified = 0;
            w32_invalidate_all_tops();
            return 0;
        }
        if (message == 0x00B2) { // EM_GETRECT
            int* rect = (int*)(unsigned long)lparam;
            if (rect) {
                rect[0] = 0;
                rect[1] = 0;
                rect[2] = win->w;
                rect[3] = win->h;
            }
            return 0;
        }
        if (message == 0x00B3 || message == 0x00B4) return 0; // SETRECT
        if (message == 0x00D0) return 0; // EM_SETREADONLY handled by style
        if (message == 0x00CC) {         // EM_SETPASSWORDCHAR
            return 0;
        }
        if (message == 0x00D2) return 0; // EM_GETPASSWORDCHAR
        if (message == 0x00BD) return win->edit_scroll_line; // GETTHUMB
        if (message == 0x00B6) { // EM_LINESCROLL (lParam = lines)
            win->edit_scroll_line += (int)lparam;
            if (win->edit_scroll_line < 0) win->edit_scroll_line = 0;
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x00B5) { // EM_SCROLL (SB_* in wParam)
            int visible = (win->h - 6) / w32_edit_line_height(win);
            if (visible < 1) visible = 1;
            if (wparam == 0) win->edit_scroll_line -= 1;       // LINEUP
            else if (wparam == 1) win->edit_scroll_line += 1;  // LINEDOWN
            else if (wparam == 2) win->edit_scroll_line -= visible;
            else if (wparam == 3) win->edit_scroll_line += visible;
            if (win->edit_scroll_line < 0) win->edit_scroll_line = 0;
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x00BF) return 0; // EM_FMTLINES
        if (message == 0x00C8) { // EM_LINEFROMCHAR
            int at = (int)wparam;
            if (at < 0) at = win->edit_caret;
            int line = 0;
            for (int i = 0; i < at && win->text[i]; ++i)
                if (win->text[i] == '\n') ++line;
            return line;
        }
        if (message == 0x00D7) { // EM_POSFROMCHAR
            int px, py;
            w32_edit_pos_from_char(win, (int)wparam, &px, &py);
            if (lparam) { // POINT* form (rich-edit style)
                int* point = (int*)(unsigned long)lparam;
                point[0] = px;
                point[1] = py;
            }
            return (w32_i64)(((py & 0xFFFF) << 16) | (px & 0xFFFF));
        }
        if (message == 0x00CE) // EM_GETFIRSTVISIBLELINE
            return (win->style & 0x0004u) ? win->edit_scroll_line : 0;
        if (message == 0x00D8) { // EM_CHARFROMPOS
            // lParam packs client coordinates (MAKELPARAM x, y);
            // a POINT pointer is also accepted. The character is
            // the one nearest the point under the real font
            // metrics, so mouse placement and this message agree.
            // Always the packed form for an EDIT control: a
            // y of 7 already makes lParam > 0x10000, so guessing
            // "pointer" from the value dereferences coordinates.
            int px = (short)(lparam & 0xFFFF);
            int py = (short)((lparam >> 16) & 0xFFFF);
            int at = w32_edit_char_from_point(win, px, py);
            int line = 0;
            for (int i = 0; i < at && win->text[i]; ++i)
                if (win->text[i] == '\n') ++line;
            return (w32_i64)((line << 16) | (at & 0xFFFF));
        }
    }
    // Status bar messages (SB_* = WM_USER + n).
    if (win->control_kind == W32_CTRL_STATUSBAR) {
        if (message == 0x0404) { // SB_SETPARTS
            int count = (int)wparam;
            const int* edges = (const int*)(unsigned long)lparam;
            if (count < 0) count = 0;
            if (count > 8) count = 8;
            win->list_count = count;
            for (int i = 0; i < count; ++i)
                w32_status_edges[index][i] = edges ? edges[i] : -1;
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x0406) { // SB_GETPARTS
            int capacity = (int)wparam;
            int* edges = (int*)(unsigned long)lparam;
            int count = win->list_count > 0 ? win->list_count : 1;
            if (edges) {
                for (int i = 0; i < count && i < capacity; ++i)
                    edges[i] = w32_status_edges[index][i];
            }
            return count;
        }
        if (message == 0x0401) { // SB_SETTEXT (part in low byte)
            int part = (int)(wparam & 0xFF);
            const char* text = (const char*)(unsigned long)lparam;
            if (part >= 0 && part < 8) {
                if (win->list_count <= part) win->list_count = part + 1;
                w32_copy_str(win->list_items[part],
                             sizeof(win->list_items[part]),
                             text ? text : "");
                if (part == 0)
                    w32_copy_str(win->text, sizeof(win->text),
                                 text ? text : "");
            }
            w32_invalidate_all_tops();
            return 1;
        }
        if (message == 0x0402) { // SB_GETTEXT
            int part = (int)(wparam & 0xFF);
            char* out = (char*)(unsigned long)lparam;
            if (part < 0 || part >= 8) return 0;
            if (out)
                w32_copy_str(out, 256, win->list_items[part]);
            return w32_strlen(win->list_items[part]);
        }
        if (message == 0x0403) { // SB_GETTEXTLENGTH
            int part = (int)(wparam & 0xFF);
            if (part < 0 || part >= 8) return 0;
            return w32_strlen(win->list_items[part]);
        }
        if (message == 0x0400) { // SB_SETMINHEIGHT / SB_SIMPLEID
            return 0;
        }
        if (message == 0x0405) { // SB_GETBORDERS
            int* borders = (int*)(unsigned long)lparam;
            if (borders) {
                borders[0] = 0;
                borders[1] = 2;
                borders[2] = 2;
            }
            return 1;
        }
        if (message == 0x0409) return 0; // SB_ISSIMPLE
        if (message == 0x0408) return 0; // SB_SIMPLE
        if (message == 0x040A) {         // SB_GETRECT
            int part = (int)wparam;
            int* rect = (int*)(unsigned long)lparam;
            if (!rect || part < 0 || part >= 8) return 0;
            rect[0] = part > 0 ? w32_status_edges[index][part - 1] : 0;
            if (rect[0] < 0) rect[0] = 0;
            int edge = w32_status_edges[index][part];
            rect[2] = edge < 0 ? win->w : edge;
            rect[1] = 0;
            rect[3] = win->h;
            return 1;
        }
    }
    // Button messages (BM_*).
    if (win->control_kind == W32_CTRL_BUTTON) {
        if (message == 0x00F0) return win->checked ? 1 : 0; // BM_GETCHECK
        if (message == 0x00F1) { // BM_SETCHECK
            win->checked = wparam != 0;
            w32_invalidate_all_tops();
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
            w32_invalidate_all_tops();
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
    case WM_NCCREATE:
        return 1; // TRUE: creation continues
    case WM_NCCALCSIZE:
        return 0; // client rect is the proposed rect minus frame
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
    case WM_CANCELMODE:
        // DefWindowProc cancels menu processing and releases capture.
        if (w32_menu_owner == index) w32_menu_dismiss(0);
        if (w32_capture_index == index) w32_capture_index = -1;
        if (w32_drag_window == index) w32_drag_window = -1;
        return 0;
    case WM_RBUTTONUP: {
        // DefWindowProc turns a right-button release into
        // WM_CONTEXTMENU (screen coordinates), delivered to the
        // parent when the click landed on a child window. An app
        // that handles WM_RBUTTONUP itself and does not call
        // DefWindowProc therefore gets no WM_CONTEXTMENU, as on
        // Windows.
        int ox, oy;
        w32_window_client_origin(index, &ox, &oy);
        int sx = ox + (short)(lparam & 0xFFFF);
        int sy = oy + (short)((lparam >> 16) & 0xFFFF);
        int target = win->parent >= 0 ? win->parent : index;
        w32_post(target, WM_CONTEXTMENU,
                 (w32_u64)(unsigned long)w32_hwnd_of(index),
                 (w32_i64)(((sy & 0xFFFF) << 16) | (sx & 0xFFFF)));
        return 0;
    }
    case WM_SYSCOMMAND:
        switch (wparam & 0xFFF0) {
        case 0xF020: // SC_MINIMIZE
            w32_minimize_window(index);
            return 0;
        case 0xF030: // SC_MAXIMIZE
            w32_maximize_window(index, 1);
            return 0;
        case 0xF120: // SC_RESTORE
            w32_restore_window(index, 1);
            return 0;
        case 0xF060: // SC_CLOSE
            w32_post(index, WM_CLOSE, 0, 0);
            return 0;
        default: // SC_MOVE / SC_SIZE keyboard modes are not modelled
            return 0;
        }
    case WM_GETMINMAXINFO: {
        int* info = (int*)(unsigned long)lparam;
        if (!info) return 0;
        info[2] = w32_work_width();  // ptMaxSize
        info[3] = w32_work_height();
        info[4] = 0;                 // ptMaxPosition
        info[5] = 0;
        info[6] = w32_window_has_caption(win)
                      ? W32_MIN_WINDOW_W
                      : 1; // ptMinTrackSize
        info[7] = w32_window_has_caption(win) ? W32_MIN_WINDOW_H : 1;
        info[8] = W32_FRAME_MAX_W;   // ptMaxTrackSize
        info[9] = W32_FRAME_MAX_H;
        return 0;
    }
    case WM_SETTEXT:
        w32_SetWindowTextA(hwnd, (const char*)(unsigned long)lparam);
        return 1;
    case WM_GETTEXT:
        return w32_GetWindowTextA(hwnd, (char*)(unsigned long)lparam,
                                  (int)wparam);
    case WM_GETTEXTLENGTH:
        return w32_GetWindowTextLengthA(hwnd);
    case WM_NCHITTEST: {
        int fx = (short)(lparam & 0xFFFF);
        int fy = (short)((lparam >> 16) & 0xFFFF);
        struct W32Hit hit;
        w32_hit_test(fx, fy, &hit);
        if (hit.window != index && hit.kind != W32_HIT_CONTROL)
            return 0; // HTNOWHERE: another window is in front there
        switch (hit.kind) {
        case W32_HIT_MENUBAR:
        case W32_HIT_MENUPOPUP: return 5;      // HTMENU
        case W32_HIT_CAPTION: return 2;        // HTCAPTION
        case W32_HIT_CAPTION_BUTTON:
            return hit.caption == 0 ? 8        // HTMINBUTTON
                   : hit.caption == 1 ? 9      // HTMAXBUTTON
                                      : 20;    // HTCLOSE
        case W32_HIT_RESIZE:
            if (hit.edges == (1 | 4)) return 13; // HTTOPLEFT
            if (hit.edges == (2 | 4)) return 14; // HTTOPRIGHT
            if (hit.edges == (1 | 8)) return 16; // HTBOTTOMLEFT
            if (hit.edges == (2 | 8)) return 17; // HTBOTTOMRIGHT
            if (hit.edges & 1) return 10;        // HTLEFT
            if (hit.edges & 2) return 11;        // HTRIGHT
            if (hit.edges & 4) return 12;        // HTTOP
            return 15;                           // HTBOTTOM
        default: return 1;                       // HTCLIENT
        }
    }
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

typedef w32_i64 (*W32SubclassProc)(void*, w32_u32, w32_u64, w32_i64,
                                   unsigned long, unsigned long)
    __attribute__((ms_abi));
static w32_i64 w32_dispatch_subclass(int index, int level,
                                     w32_u32 message, w32_u64 wparam,
                                     w32_i64 lparam) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (level < 0 || level >= win->subclass_count) {
        if (win->wndproc) {
            W32WndProc proc = (W32WndProc)win->wndproc;
            return proc(w32_hwnd_of(index), message, wparam, lparam);
        }
        return w32_DefWindowProcA(w32_hwnd_of(index), message, wparam,
                                  lparam);
    }
    int saved = win->subclass_level;
    win->subclass_level = level;
    W32SubclassProc proc =
        (W32SubclassProc)win->subclass[level].proc;
    w32_i64 result = proc(w32_hwnd_of(index), message, wparam, lparam,
                          win->subclass[level].id,
                          win->subclass[level].ref);
    win = w32_win(index);
    if (win) win->subclass_level = saved;
    return result;
}
static w32_i64 w32_send(int index, w32_u32 message, w32_u64 wparam,
                        w32_i64 lparam) {
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    if (win->parent < 0 &&
        (message == WM_CREATE || message == WM_DESTROY ||
         message == WM_SHOWWINDOW || message == WM_WINDOWPOSCHANGING ||
         message == WM_WINDOWPOSCHANGED ||
         message == WM_NCCREATE || message == WM_NCDESTROY ||
         message == WM_NCCALCSIZE)) {
        print("win32 trace: msg class="); print(win->class_name);
        print(" msg="); w32_trace_hex32(message);
        print(" wparam="); w32_trace_hex32((w32_u32)wparam);
        w32_trace_rect(win->x, win->y, win->w, win->h);
        print(" visible="); w32_trace_int(win->visible);
        print("\n");
    } else if (win->parent < 0 && message == WM_PAINT) {
        static int paint_traces;
        if (paint_traces++ < 20) {
            print("win32 trace: WM_PAINT class=");
            print(win->class_name);
            w32_trace_rect(win->x, win->y, win->w, win->h);
            print(" visible="); w32_trace_int(win->visible);
            print("\n");
        }
    }
    if (message == 0x0005) { // WM_SIZE
        static int size_traces;
        if (size_traces++ < 160) {
            print("win32 trace: WM_SIZE class="); print(win->class_name);
            print(" wparam="); w32_trace_hex32((w32_u32)wparam);
            print(" lparam="); w32_trace_hex32((w32_u32)lparam);
            w32_trace_rect(win->x, win->y, win->w, win->h);
            print("\n");
        }
    }
    if (win->subclass_count > 0)
        return w32_dispatch_subclass(index, win->subclass_count - 1,
                                     message, wparam, lparam);
    if (win->wndproc) {
        W32WndProc proc = (W32WndProc)win->wndproc;
        return proc(w32_hwnd_of(index), message, wparam, lparam);
    }
    return w32_DefWindowProcA(w32_hwnd_of(index), message, wparam, lparam);
}
static W32_API w32_i64 w32_SendMessageA(void* hwnd, w32_u32 message,
                                        w32_u64 wparam, w32_i64 lparam) {
    int index = w32_index_of(hwnd);
    { static int n; struct W32Window* win = w32_win(index);
      if (win && n++ < 250) {
        print("win32 trace: SendMessage class=");
        print(win->class_name);
        print(" msg="); w32_trace_hex32(message);
        print(" wparam="); w32_trace_hex32((w32_u32)wparam);
        print("\n"); } }
    if ((unsigned long)hwnd == 0xFFFFul) {
        // HWND_BROADCAST: deliver to every top-level window
        // (TaskbarCreated and friends).
        w32_i64 result = 0;
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            struct W32Window* top = w32_win(i);
            if (top && top->parent < 0)
                result = w32_send(i, message, wparam, lparam);
        }
        return result;
    }
    if (index < 0) return 0;
    return w32_send(index, message, wparam, lparam);
}
static W32_API w32_i64 w32_SendMessageW(void* hwnd, w32_u32 message,
                                        w32_u64 wparam, w32_i64 lparam) {
    // Messages whose lParam is a string arrive as UTF-16 through
    // the W entry point; the control layer stores UTF-8, so
    // convert here (WM_SETTEXT, EM_REPLACESEL, LB/CB_ADDSTRING,
    // LB/CB_INSERTSTRING, SB_SETTEXT).
    if (lparam && (message == 0x000C || message == 0x00C5 ||
                   message == 0x0180 || message == 0x0181 ||
                   message == 0x0143 || message == 0x0144 ||
                   message == 0x0401)) {
        static char narrow[8192];
        w32_copy_wstr(narrow, sizeof(narrow),
                      (const unsigned short*)(unsigned long)lparam);
        return w32_SendMessageA(hwnd, message, wparam,
                                (w32_i64)(unsigned long)narrow);
    }
    {
        w32_i64 result = w32_SendMessageA(hwnd, message, wparam, lparam);
        return result;
    }
}
static W32_API int w32_PostMessageA(void* hwnd, w32_u32 message,
                                    w32_u64 wparam, w32_i64 lparam) {
    int index = w32_index_of(hwnd);
    { static int n; if (n++ < 60) {
        struct W32Window* win = w32_win(index);
        print("win32 trace: PostMessage class=");
        print(win ? win->class_name : "(broadcast/thread)");
        print(" msg="); w32_trace_hex32(message);
        print(" wparam="); w32_trace_hex32((w32_u32)wparam);
        print("\n"); } }
    if ((unsigned long)hwnd == 0xFFFFul) {
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            struct W32Window* top = w32_win(i);
            if (top && top->parent < 0)
                w32_post(i, message, wparam, lparam);
        }
        return 1;
    }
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

// Hit test in frame (= screen) coordinates, front window first.
static void w32_hit_test(int fx, int fy, struct W32Hit* hit) {
    hit->kind = W32_HIT_NONE;
    hit->window = -1;
    hit->caption = -1;
    hit->edges = 0;
    hit->menu_level = -1;
    hit->menu_pos = -1;
    int popup_pos;
    int popup_level = w32_menu_popup_hit(fx, fy, &popup_pos);
    if (popup_level >= 0) {
        hit->kind = W32_HIT_MENUPOPUP;
        hit->window = w32_menu_owner;
        hit->menu_level = popup_level;
        hit->menu_pos = popup_pos;
        return;
    }
    int taskbar = w32_taskbar_hit(fx, fy);
    if (taskbar >= 0) {
        hit->kind = W32_HIT_TASKBAR;
        hit->window = taskbar;
        return;
    }
    int tops[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(-1, tops);
    for (int t = count - 1; t >= 0; --t) {
        int index = tops[t];
        struct W32Window* win = w32_win(index);
        if (!w32_window_shown(win)) continue;
        if (fx < win->x || fx >= win->x + win->w || fy < win->y ||
            fy >= win->y + win->h) {
            continue;
        }
        hit->window = index;
        for (int i = 0; w32_window_has_caption(win) && i < 3; ++i) {
            int x, y, w, h;
            w32_caption_button_rect(win, i, &x, &y, &w, &h);
            if (fx >= x && fx < x + w && fy >= y && fy < y + h) {
                hit->kind = W32_HIT_CAPTION_BUTTON;
                hit->caption = i;
                return;
            }
        }
        // Resize edges: the frame border, generous enough for a
        // real mouse. Only WS_THICKFRAME windows, never maximized.
        if ((win->style & WS_THICKFRAME) && !win->maximized) {
            int edges = 0;
            if (fx < win->x + W32_BORDER) edges |= 1;
            if (fx >= win->x + win->w - W32_BORDER) edges |= 2;
            if (fy < win->y + 6) edges |= 4;
            if (fy >= win->y + win->h - W32_BORDER) edges |= 8;
            if (edges) {
                hit->kind = W32_HIT_RESIZE;
                hit->edges = edges;
                return;
            }
        }
        int inset_l, inset_t, inset_r, inset_b;
        w32_frame_insets(win, &inset_l, &inset_t, &inset_r, &inset_b);
        if (w32_window_has_caption(win) && fy < win->y + inset_t) {
            hit->kind = W32_HIT_CAPTION;
            return;
        }
        if (fy < win->y + inset_t + w32_menu_bar_height(win)) {
            hit->kind = W32_HIT_MENUBAR;
            hit->menu_pos = w32_menu_bar_hit(index, fx, fy);
            return;
        }
        int ox, oy;
        w32_client_origin_for(win, &ox, &oy);
        int cx = fx - ox, cy = fy - oy;
        int children[W32_MAX_WINDOWS];
        int child_count = w32_sorted_siblings(index, children);
        for (int i = child_count - 1; i >= 0; --i) {
            struct W32Window* child = w32_win(children[i]);
            if (!child || !child->visible) continue;
            if (cx >= child->x && cx < child->x + child->w &&
                cy >= child->y && cy < child->y + child->h) {
                hit->kind = W32_HIT_CONTROL;
                hit->window = children[i];
                return;
            }
        }
        hit->kind = W32_HIT_CLIENT;
        return;
    }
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
    } else if (win->control_kind == W32_CTRL_TOOLBAR) {
        int ox, oy;
        w32_window_client_origin(index, &ox, &oy);
        int px = w32_mouse_x - ox, py = w32_mouse_y - oy;
        int tx = 4;
        for (int i = 0; i < w32_toolbar_count[index]; ++i) {
            struct W32ToolbarButton* btn =
                &w32_toolbar_buttons[index][i];
            int tw = (btn->style & 0x01)
                ? 8 : w32_toolbar_button_w[index];
            if (tw <= 0) {
                tw = w32_text_width_scaled(btn->text, -1, 15) + 16;
                if (btn->image >= 0 && tw < 28) tw = 28;
                if (tw < 24) tw = 24;
            }
            if (px >= tx && px < tx + tw && py >= 0 &&
                py < win->h) {
                if (!(btn->style & 0x01) &&
                    (btn->state & 0x04)) {
                    if (w32_toolbar_notify_click_hook)
                        w32_toolbar_notify_click_hook(
                            index, i, WM_LBUTTONUP, w32_mouse_x,
                            w32_mouse_y);
                    if (win->parent >= 0)
                        w32_post(win->parent, WM_COMMAND,
                                 (w32_u64)(btn->id & 0xFFFF),
                                 (w32_i64)(unsigned long)
                                     w32_hwnd_of(index));
                }
                break;
            }
            tx += tw + 3;
        }
    } else if (win->control_kind == W32_CTRL_LISTBOX) {
        int item_h = 18;
        int ox, oy;
        w32_window_client_origin(index, &ox, &oy);
        int rel_y = w32_mouse_y - oy - 1;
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
    w32_invalidate_all_tops();
}

static w32_i64 w32_point_lparam(int x, int y) {
    return (w32_i64)(((y & 0xFFFF) << 16) | (x & 0xFFFF));
}
// Client coords of a frame point for a window (child or top-level).
static void w32_client_point(int index, int fx, int fy, int* cx,
                             int* cy) {
    int ox, oy;
    w32_window_client_origin(index, &ox, &oy);
    *cx = fx - ox;
    *cy = fy - oy;
}

// ---- menu input ----------------------------------------------------
// Click a bar item to open its popup, click again (or elsewhere, or
// Escape) to close; hovering another bar item switches, hovering a
// submenu item opens it. Selection happens on button release over
// an enabled leaf item, so press-drag-release works like Windows.
//
// Message order follows Windows: WM_ENTERMENULOOP, WM_INITMENU,
// WM_MENUSELECT (title), WM_INITMENUPOPUP (before the popup is
// sized/shown, so the handler can still change its items), then on
// close WM_UNINITMENUPOPUP per popup (deepest first),
// WM_MENUSELECT with wParam 0xFFFF0000, WM_EXITMENULOOP, and only
// then WM_COMMAND (posted) or WM_MENUCOMMAND (sent, for menus with
// MNS_NOTIFYBYPOS). TPM_NONOTIFY suppresses all of those
// notifications and the command; TPM_RETURNCMD returns the id
// instead of sending a command. TPM_LEFTBUTTON (0) selects with
// the left button only (a right click cancels); TPM_RIGHTBUTTON
// also selects on right-button release. TPM_HORIZONTAL (0) and
// TPM_VERTICAL only choose which alignment is accommodated first
// around an excluded rectangle; TrackPopupMenuEx's rectangle is
// not passed through yet (win32_misc.h), so they have no effect
// here. TPM_RECURSE (a second TrackPopupMenu while one is already
// displayed) likewise needs a saved-state stack in the
// TrackPopupMenu loop itself; right-clicking a bar-menu item does
// deliver WM_MENURBUTTONUP, but a recursive call replaces the
// outer menu instead of nesting inside it.

#define W32_TPM_RECURSE 0x0001u
#define W32_TPM_RIGHTBUTTON 0x0002u
#define W32_TPM_VERTICAL 0x0040u
#define W32_TPM_NONOTIFY 0x0080u
#define W32_TPM_RETURNCMD 0x0100u
#define W32_MNS_NOTIFYBYPOS 0x08000000u
#define W32_MF_MOUSESELECT 0x8000u

static int w32_menu_valid(int menu) {
    return menu >= 0 && menu < W32_MAX_MENUS && w32_menus[menu].used;
}
static int w32_menu_is_active(void) {
    return w32_menu_depth > 0 || w32_menu_track ||
           w32_menu_kbd_bar >= 0 || w32_menu_loop_active;
}
static int w32_menu_notify_allowed(void) {
    return !(w32_menu_track &&
             (w32_menu_track_flags & W32_TPM_NONOTIFY));
}
// Popups that received WM_INITMENUPOPUP and still owe a matching
// WM_UNINITMENUPOPUP, by level. The HMENU value is kept so the
// message can still be sent after DestroyMenu.
static int w32_menu_notified[W32_MENU_MAX_DEPTH];
static int w32_menu_notified_count;
static int w32_menu_notified_owner = -2;
static int w32_menu_loop_track;   // wParam for WM_EXITMENULOOP
static int w32_menu_loop_notify = 1;
static int w32_menu_swallow_left_up;
static int w32_menu_swallow_right_up;
static int w32_menu_right_armed; // 1 = tracked item, 2 = bar item

static int w32_menu_last_select_menu = -1;
static int w32_menu_last_select_pos = -1;
// WM_MENUSELECT for `pos` in `menu`, or the "no selection" form
// (menu < 0): wParam 0xFFFF0000, lParam NULL. For a popup item
// the low word is its position, otherwise the command id; the
// high word carries MF_* flags plus MF_HILITE (and
// MF_MOUSESELECT when the pointer made the selection).
static void w32_menu_notify_select(int menu, int pos, int mouse) {
    if (menu == w32_menu_last_select_menu &&
        pos == w32_menu_last_select_pos)
        return;
    w32_menu_last_select_menu = menu;
    w32_menu_last_select_pos = pos;
    if (w32_menu_owner < 0 || !w32_win(w32_menu_owner)) return;
    if (!w32_menu_notify_allowed()) return;
    if (menu < 0 || pos < 0) {
        w32_send(w32_menu_owner, WM_MENUSELECT, 0xFFFF0000u, 0);
        return;
    }
    int at = w32_menu_item_at(menu, pos);
    if (at < 0) return;
    struct W32MenuItem* item = &w32_menu_items[at];
    w32_u32 flags = (item->flags & 0xFFFFu) | W32_MF_HILITE;
    if (item->submenu >= 0) flags |= W32_MF_POPUP;
    if (mouse) flags |= W32_MF_MOUSESELECT;
    w32_u64 low = item->submenu >= 0 ? (w32_u64)pos
                                     : (item->id & 0xFFFF);
    w32_send(w32_menu_owner, WM_MENUSELECT,
             low | ((w32_u64)flags << 16),
             (w32_i64)(unsigned long)w32_hmenu_of(menu));
}
// Send WM_UNINITMENUPOPUP for every notified level >= `level`,
// deepest first, and forget them.
static void w32_menu_uninit_from(int level) {
    while (w32_menu_notified_count > level) {
        int menu = w32_menu_notified[--w32_menu_notified_count];
        if (menu < 0) continue;
        if (w32_menu_notified_owner != w32_menu_owner) continue;
        if (w32_menu_owner < 0 || !w32_win(w32_menu_owner)) continue;
        if (!w32_menu_notify_allowed()) continue;
        w32_send(w32_menu_owner, WM_UNINITMENUPOPUP,
                 (w32_u64)(unsigned long)w32_hmenu_of(menu), 0);
    }
}
// Collapse the open chain to `depth` levels, notifying as above.
static void w32_menu_pop_to(int depth) {
    if (depth < 0) depth = 0;
    w32_menu_uninit_from(depth);
    if (w32_menu_depth > depth) w32_menu_depth = depth;
    if (depth == 0) w32_menu_bar_pos = -1;
    w32_refit_frame();
}
// WM_INITMENUPOPUP for a popup about to open at `level`; sent
// before it is sized or shown so the handler can add, remove or
// enable items and have that reflected in the popup. Returns 0
// when the handler destroyed the menu/owner or ended the menu,
// in which case the caller must not open anything.
static int w32_menu_notify_popup_at(int level, int menu, int pos) {
    if (!w32_menu_valid(menu)) return 0;
    if (w32_menu_owner < 0 || !w32_win(w32_menu_owner)) return 0;
    if (!w32_menu_notify_allowed()) return 1; // TPM_NONOTIFY
    if (w32_menu_notified_owner != w32_menu_owner) {
        w32_menu_notified_count = 0;
        w32_menu_notified_owner = w32_menu_owner;
    }
    w32_menu_uninit_from(level); // replacing a popup at this level
    while (w32_menu_notified_count < level)
        w32_menu_notified[w32_menu_notified_count++] = -1;
    w32_menu_notified[level] = menu;
    w32_menu_notified_count = level + 1;
    w32_send(w32_menu_owner, WM_INITMENUPOPUP,
             (w32_u64)(unsigned long)w32_hmenu_of(menu),
             pos & 0xFFFF); // high word: MF_SYSMENU, never here
    return w32_menu_valid(menu) && w32_win(w32_menu_owner) &&
           w32_menu_loop_active;
}
// TrackPopupMenu's top-level popup (win32_misc.h opens the level,
// then calls this): same notification, plus ending the tracked
// loop cleanly if the handler destroyed the menu or the owner.
static void w32_menu_notify_popup(int menu, int pos) {
    if (!w32_menu_track || w32_menu_track_done ||
        w32_menu_depth == 0 || w32_menu_levels[0].menu != menu ||
        !w32_menu_notify_popup_at(0, menu, pos)) {
        if (w32_menu_track && !w32_menu_track_done)
            w32_menu_dismiss(0);
        return;
    }
    // The handler may have changed the items: resize in place.
    int x = w32_menu_levels[0].x, y = w32_menu_levels[0].y;
    w32_menu_open_level(0, menu, x, y);
}
static void w32_menu_loop_begin(int track) {
    if (w32_menu_loop_active) return;
    w32_menu_loop_active = 1;
    w32_menu_loop_track = track != 0;
    w32_menu_loop_notify = w32_menu_notify_allowed();
    w32_menu_last_select_menu = -1;
    w32_menu_last_select_pos = -1;
    if (w32_menu_notified_owner != w32_menu_owner)
        w32_menu_notified_count = 0;
    if (w32_menu_owner < 0 || !w32_win(w32_menu_owner)) return;
    // Menu mode takes mouse capture; the previous holder is told.
    int old_capture = w32_capture_index;
    w32_capture_index = w32_menu_owner;
    if (old_capture >= 0 && old_capture != w32_menu_owner &&
        w32_win(old_capture)) {
        w32_send(old_capture, WM_CAPTURECHANGED, 0,
                 (w32_i64)(unsigned long)w32_hwnd_of(w32_menu_owner));
    }
    if (!w32_menu_loop_notify) return;
    w32_send(w32_menu_owner, WM_ENTERMENULOOP, track ? 1 : 0, 0);
    if (!w32_win(w32_menu_owner)) return;
    void* menu = track && w32_menu_depth > 0
                     ? w32_hmenu_of(w32_menu_levels[0].menu)
                     : w32_win(w32_menu_owner)->menu;
    if (menu)
        w32_send(w32_menu_owner, WM_INITMENU,
                 (w32_u64)(unsigned long)menu, 0);
}
static void w32_menu_loop_end(void) {
    int was_active = w32_menu_loop_active;
    if (!was_active && w32_menu_depth == 0 &&
        w32_menu_notified_count == 0)
        return;
    w32_menu_loop_active = 0;
    int owner = w32_menu_owner;
    int notify = was_active ? w32_menu_loop_notify
                            : w32_menu_notify_allowed();
    // The popups are gone before WM_UNINITMENUPOPUP, as on Windows.
    w32_menu_depth = 0;
    w32_menu_bar_pos = -1;
    w32_menu_kbd_bar = -1;
    w32_menu_press = 0;
    w32_menu_right_armed = 0;
    if (w32_capture_index == owner && owner >= 0) {
        w32_capture_index = -1;
        if (w32_win(owner))
            w32_send(owner, WM_CAPTURECHANGED, 0, 0);
    }
    if (notify) {
        w32_menu_uninit_from(0);
        w32_menu_notify_select(-1, -1, 0);
    } else {
        w32_menu_notified_count = 0;
        w32_menu_last_select_menu = -1;
        w32_menu_last_select_pos = -1;
    }
    if (was_active && notify && owner >= 0 && w32_win(owner))
        w32_send(owner, WM_EXITMENULOOP,
                 w32_menu_loop_track ? 1 : 0, 0);
    w32_menu_loop_track = 0;
    w32_menu_loop_notify = 1;
}
// Close the menu without a choice. With `cancel_mode`, the owner
// first receives WM_CANCELMODE (the system-initiated cancel:
// minimize, hide, disable, a modal dialog appearing); the menu
// is dismissed either way, even if the handler does not pass the
// message to DefWindowProc.
static void w32_menu_dismiss(int cancel_mode) {
    if (!w32_menu_is_active()) return;
    int owner = w32_menu_owner;
    if (cancel_mode && owner >= 0 && w32_win(owner) &&
        w32_menu_notify_allowed()) {
        w32_send(owner, WM_CANCELMODE, 0, 0);
        if (!w32_menu_is_active()) return; // handler dismissed it
    }
    w32_menu_loop_end();
    w32_menu_close();
    if (w32_menu_track) {
        w32_menu_track_result = 0;
        w32_menu_track_done = 1;
    }
    w32_refit_frame();
}
// Reconcile state the menu APIs in win32_misc.h can change behind
// our back: DestroyMenu/SetMenu close the chain without ending
// the loop, and destroying the tracked menu or its owner must
// still let TrackPopupMenu return instead of spinning.
static void w32_menu_reconcile(void) {
    if (w32_menu_notified_owner != w32_menu_owner)
        w32_menu_notified_count = 0;
    if (w32_menu_depth > 0) {
        int bad = w32_menu_owner < 0 || !w32_win(w32_menu_owner);
        for (int i = 0; i < w32_menu_depth && !bad; ++i)
            bad = !w32_menu_valid(w32_menu_levels[i].menu);
        if (bad) {
            w32_menu_dismiss(0);
            return;
        }
        for (int i = 0; i < w32_menu_notified_count &&
                        i < w32_menu_depth; ++i) {
            if (w32_menu_notified[i] >= 0 &&
                w32_menu_notified[i] != w32_menu_levels[i].menu) {
                w32_menu_uninit_from(i);
                break;
            }
        }
        if (w32_menu_notified_count > w32_menu_depth)
            w32_menu_uninit_from(w32_menu_depth);
    } else if (w32_menu_track) {
        w32_menu_dismiss(0); // tracked menu/owner destroyed
    } else if (w32_menu_loop_active && w32_menu_kbd_bar < 0 &&
               w32_menu_bar_pos < 0) {
        w32_menu_loop_end(); // chain closed by DestroyMenu/SetMenu
        w32_menu_close();
    }
}
// Open the popup under bar item `pos` of `window`. A leaf or
// disabled title just closes any popup and stays selected;
// selection is on release (mouse) or Enter (keyboard).
static void w32_menu_open_bar(int window, int pos, int mouse) {
    struct W32Window* win = w32_win(window);
    if (!win) return;
    int menu = w32_menu_index_of(win->menu);
    int at = menu >= 0 ? w32_menu_item_at(menu, pos) : -1;
    if (at < 0) return;
    w32_menu_owner = window;
    w32_menu_loop_begin(0);
    // WM_INITMENU may have rebuilt the bar: look the item up again.
    win = w32_win(window);
    menu = win ? w32_menu_index_of(win->menu) : -1;
    at = menu >= 0 ? w32_menu_item_at(menu, pos) : -1;
    if (at < 0 || !w32_menu_loop_active) {
        w32_menu_dismiss(0);
        return;
    }
    struct W32MenuItem* item = &w32_menu_items[at];
    int submenu = item->submenu;
    w32_menu_notify_select(menu, pos, mouse);
    if (!w32_win(window) || !w32_menu_loop_active) {
        w32_menu_dismiss(0);
        return;
    }
    if (submenu < 0 || !w32_menu_valid(submenu) ||
        !w32_menu_item_enabled(item)) {
        w32_menu_pop_to(0);
        w32_menu_bar_pos = pos;
        return;
    }
    if (w32_menu_depth > 0 && w32_menu_bar_pos == pos &&
        w32_menu_levels[0].menu == submenu) {
        return; // already open
    }
    if (!w32_menu_notify_popup_at(0, submenu, pos)) {
        if (w32_menu_loop_active) w32_menu_dismiss(0);
        return;
    }
    win = w32_win(window);
    int x, y, w, h;
    if (!win || !w32_menu_bar_item_rect(win, pos, &x, &y, &w, &h)) {
        w32_menu_dismiss(0);
        return;
    }
    w32_menu_bar_pos = pos;
    w32_menu_open_level(0, submenu, x, y + h - 1);
    w32_refit_frame();
}
// Track hover inside the open chain; opens/closes submenus and
// switches bar popups. Returns 1 when the picture changed.
static int w32_menu_hover(int fx, int fy, struct W32Hit* hit) {
    int changed = 0;
    int bar_window = hit->kind == W32_HIT_MENUBAR ? hit->window : -1;
    int bar_pos = hit->kind == W32_HIT_MENUBAR ? hit->menu_pos : -1;
    if (bar_window != w32_menu_hover_bar_window ||
        bar_pos != w32_menu_hover_bar_pos) {
        w32_menu_hover_bar_window = bar_window;
        w32_menu_hover_bar_pos = bar_pos;
        changed = 1;
    }
    if (w32_menu_is_active() && !w32_menu_track &&
        hit->kind == W32_HIT_MENUBAR && bar_pos >= 0 &&
        hit->window == w32_menu_owner && bar_pos != w32_menu_bar_pos) {
        w32_menu_open_bar(hit->window, bar_pos, 1);
        return 1;
    }
    int pos;
    int level = w32_menu_popup_hit(fx, fy, &pos);
    if (level < 0) {
        // Pointer left the popups: clear the selection (the chain
        // itself stays open until a click, Escape or a new title).
        for (int i = 0; i < w32_menu_depth; ++i) {
            if (w32_menu_levels[i].hover != -1) {
                w32_menu_levels[i].hover = -1;
                changed = 1;
            }
        }
        if (w32_menu_depth > 0 && hit->kind != W32_HIT_MENUBAR)
            w32_menu_notify_select(-1, -1, 1);
        return changed;
    }
    for (int i = 0; i < w32_menu_depth; ++i) {
        int want = i == level ? pos : w32_menu_levels[i].hover;
        if (i > level) want = -1;
        if (w32_menu_levels[i].hover != want) {
            w32_menu_levels[i].hover = want;
            changed = 1;
        }
    }
    int menu = w32_menu_levels[level].menu;
    struct W32MenuItem* item = w32_menu_level_item(level, pos);
    if (pos >= 0) w32_menu_notify_select(menu, pos, 1);
    else w32_menu_notify_select(-1, -1, 1);
    // The handler may have destroyed the menu or ended the loop.
    if (!w32_menu_is_active() || level >= w32_menu_depth ||
        w32_menu_levels[level].menu != menu || !w32_menu_valid(menu) ||
        w32_menu_owner < 0 || !w32_win(w32_menu_owner))
        return 1;
    item = w32_menu_level_item(level, pos);
    if (item && item->submenu >= 0 && w32_menu_valid(item->submenu) &&
        w32_menu_item_enabled(item)) {
        if (w32_menu_depth == level + 1 ||
            w32_menu_levels[level + 1].menu != item->submenu) {
            int submenu = item->submenu;
            if (!w32_menu_notify_popup_at(level + 1, submenu, pos)) {
                if (w32_menu_loop_active) w32_menu_dismiss(0);
                return 1;
            }
            int x, y, w, h;
            if (level < w32_menu_depth &&
                w32_menu_level_item_rect(level, pos, &x, &y, &w, &h)) {
                int px = w32_menu_levels[level].x +
                         w32_menu_levels[level].w - 3;
                int pw, ph;
                w32_menu_popup_size(submenu, &pw, &ph);
                if (w32_frame_open && px + pw > (int)w32_frame.width)
                    px = w32_menu_levels[level].x - pw + 3;
                w32_menu_open_level(level + 1, submenu, px, y);
                w32_refit_frame();
                changed = 1;
            }
        }
    } else if (w32_menu_depth > level + 1) {
        w32_menu_pop_to(level + 1);
        changed = 1;
    }
    return changed;
}
// Deliver a chosen leaf item. Everything needed is copied out
// first: WM_UNINITMENUPOPUP/WM_EXITMENULOOP handlers may destroy
// the menu or the owner before the command is delivered.
static void w32_menu_choose(int menu, int pos,
                            struct W32MenuItem* item) {
    if (!item || !item->used || !w32_menu_valid(menu)) return;
    int owner = w32_menu_owner;
    w32_u64 id = item->id;
    int by_pos = (w32_menus[menu].style & W32_MNS_NOTIFYBYPOS) != 0;
    int track = w32_menu_track;
    int notify = w32_menu_notify_allowed();
    w32_menu_loop_end();
    w32_menu_close();
    if (track) {
        if (w32_menu_track_return) {
            w32_menu_track_result = (int)id;
        } else if (notify && owner >= 0 && w32_win(owner)) {
            if (by_pos) {
                w32_send(owner, WM_MENUCOMMAND, (w32_u64)pos,
                         (w32_i64)(unsigned long)w32_hmenu_of(menu));
            } else {
                w32_post(owner, WM_COMMAND, id & 0xFFFF, 0);
            }
        }
        w32_menu_track_done = 1;
        w32_refit_frame();
        return;
    }
    // Repaint without the popup first: the handler may open a
    // modal dialog over the current frame (MessageBox does).
    w32_refit_frame();
    w32_invalidate_all_tops();
    w32_present_full();
    if (owner < 0 || !w32_win(owner)) return;
    if (by_pos) {
        w32_send(owner, WM_MENUCOMMAND, (w32_u64)pos,
                 (w32_i64)(unsigned long)w32_hmenu_of(menu));
    } else {
        w32_post(owner, WM_COMMAND, id & 0xFFFF, 0);
    }
}
// Left-button press. Returns 1 when the menu system consumed it.
static int w32_menu_press_down(int fx, int fy, struct W32Hit* hit) {
    if (hit->kind == W32_HIT_MENUPOPUP) {
        w32_menu_press = 1;
        w32_menu_hover(fx, fy, hit);
        return 1;
    }
    if (hit->kind == W32_HIT_MENUBAR && !w32_menu_track) {
        w32_activate(hit->window);
        if (hit->menu_pos >= 0 && w32_menu_depth > 0 &&
            w32_menu_owner == hit->window &&
            w32_menu_bar_pos == hit->menu_pos) {
            w32_menu_dismiss(0); // second click toggles shut
            w32_menu_swallow_left_up = 1;
        } else if (hit->menu_pos >= 0) {
            w32_menu_open_bar(hit->window, hit->menu_pos, 1);
            w32_menu_press = 1;
        } else if (w32_menu_is_active()) {
            w32_menu_dismiss(0);
            w32_menu_swallow_left_up = 1;
        }
        return 1;
    }
    if (w32_menu_is_active()) {
        // Click outside cancels; the click (press and release) is
        // swallowed so the target window gets no stray button
        // messages, but it still activates, like Windows.
        w32_menu_dismiss(0);
        w32_menu_swallow_left_up = 1;
        if (hit->window >= 0)
            w32_activate(w32_top_ancestor(hit->window));
        return 1;
    }
    return 0;
}
// Left-button release. Returns 1 when consumed by the menu system.
static int w32_menu_press_up(int fx, int fy, struct W32Hit* hit) {
    (void)fx;
    (void)fy;
    if (w32_menu_swallow_left_up) {
        w32_menu_swallow_left_up = 0;
        return 1;
    }
    if (!w32_menu_press) return 0;
    w32_menu_press = 0;
    if (hit->kind == W32_HIT_MENUPOPUP) {
        struct W32MenuItem* item =
            w32_menu_level_item(hit->menu_level, hit->menu_pos);
        if (item && item->submenu < 0 &&
            !(item->flags & W32_MF_SEPARATOR) &&
            w32_menu_item_enabled(item)) {
            w32_menu_choose(w32_menu_levels[hit->menu_level].menu,
                            hit->menu_pos, item);
        }
        return 1;
    }
    if (hit->kind == W32_HIT_MENUBAR && !w32_menu_track &&
        hit->window == w32_menu_owner && hit->menu_pos >= 0) {
        struct W32Window* win = w32_win(hit->window);
        int menu = win ? w32_menu_index_of(win->menu) : -1;
        int at = menu >= 0 ? w32_menu_item_at(menu, hit->menu_pos) : -1;
        if (at >= 0) {
            struct W32MenuItem* item = &w32_menu_items[at];
            if (item->submenu < 0 &&
                !(item->flags & W32_MF_SEPARATOR) &&
                w32_menu_item_enabled(item)) {
                w32_menu_choose(menu, hit->menu_pos, item);
            }
        }
        return 1;
    }
    return 1; // released outside: popup stays open (click mode)
}
// Right-button press while a menu is open. On a tracked popup
// item it arms selection when TPM_RIGHTBUTTON is set, on a
// bar-menu item it arms WM_MENURBUTTONUP; anywhere else (or with
// TPM_LEFTBUTTON) it cancels, swallowing the release so no
// WM_RBUTTONUP/WM_CONTEXTMENU reaches the window underneath.
static void w32_menu_right_down(int fx, int fy, struct W32Hit* hit) {
    if (hit->kind == W32_HIT_MENUPOPUP &&
        (!w32_menu_track ||
         (w32_menu_track_flags & W32_TPM_RIGHTBUTTON))) {
        w32_menu_right_armed = w32_menu_track ? 1 : 2;
        w32_menu_hover(fx, fy, hit);
        return;
    }
    w32_menu_dismiss(0);
    w32_menu_swallow_right_up = 1;
    if (hit->window >= 0)
        w32_activate(w32_top_ancestor(hit->window));
}
static void w32_menu_right_up(struct W32Hit* hit) {
    int armed = w32_menu_right_armed;
    w32_menu_right_armed = 0;
    if (!armed || hit->kind != W32_HIT_MENUPOPUP) return;
    struct W32MenuItem* item =
        w32_menu_level_item(hit->menu_level, hit->menu_pos);
    if (!item) return;
    int menu = w32_menu_levels[hit->menu_level].menu;
    if (armed == 1) {
        if (item->submenu < 0 &&
            !(item->flags & W32_MF_SEPARATOR) &&
            w32_menu_item_enabled(item)) {
            w32_menu_choose(menu, hit->menu_pos, item);
        }
    } else if (w32_menu_owner >= 0 && w32_win(w32_menu_owner) &&
               hit->menu_pos >= 0) {
        w32_send(w32_menu_owner, WM_MENURBUTTONUP,
                 (w32_u64)hit->menu_pos,
                 (w32_i64)(unsigned long)w32_hmenu_of(menu));
    }
}


// ---- menu keyboard -------------------------------------------------
// Key ordinals mirror kernel Key / sagami_key_char: arrows 3-6,
// Return 7, Space 8, Escape 10, Tab 105, Alt 106, Home 107,
// End 108, PageUp 109, PageDown 110, Delete 111, Insert 112,
// F1..F12 = 113..124. The desktop delivers presses only, so Alt
// is a tap that enters menu-bar keyboard mode (like F10); the
// next key is then an access key or an arrow, as in Windows.
// No shift state or Menu (Apps) key is delivered, so Shift+F10
// cannot be told apart from F10 and does not send
// WM_CONTEXTMENU with (-1, -1) yet.
#define W32_KEY_TAB 105
#define W32_KEY_ALT 106
#define W32_KEY_HOME 107
#define W32_KEY_END 108
#define W32_KEY_F10 122
static int w32_menu_selectable(struct W32MenuItem* item) {
    return w32_menu_item_visible(item) &&
           !(item->flags & W32_MF_SEPARATOR);
}
static char w32_menu_mnemonic(const char* text) {
    for (int i = 0; text[i] && text[i] != '\t'; ++i) {
        if (text[i] == '&' && text[i + 1] && text[i + 1] != '&' &&
            text[i + 1] != '\t') {
            char c = text[i + 1];
            if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
            return c;
        }
    }
    return 0;
}
// First selectable position in `menu` at/after `from` stepping
// `dir` (+1/-1), wrapping; -1 when there is none.
static int w32_menu_step(int menu, int from, int dir) {
    if (!w32_menu_valid(menu)) return -1;
    int count = w32_menu_item_count(menu);
    for (int n = 0; n < count; ++n) {
        int pos = from + dir * n;
        pos = ((pos % count) + count) % count;
        int at = w32_menu_item_at(menu, pos);
        if (at >= 0 && w32_menu_selectable(&w32_menu_items[at]))
            return pos;
    }
    return -1;
}
static void w32_menu_kbd_hover(int level, int pos) {
    if (level < 0 || level >= w32_menu_depth) return;
    w32_menu_levels[level].hover = pos;
    if (pos >= 0)
        w32_menu_notify_select(w32_menu_levels[level].menu, pos, 0);
}
// Open the submenu of the hovered item at `level`, if any.
static int w32_menu_kbd_open_sub(int level) {
    if (level < 0 || level >= w32_menu_depth) return 0;
    int parent_pos = w32_menu_levels[level].hover;
    struct W32MenuItem* item = w32_menu_level_item(level, parent_pos);
    if (!item || item->submenu < 0 ||
        !w32_menu_valid(item->submenu) ||
        !w32_menu_item_enabled(item))
        return 0;
    int submenu = item->submenu;
    if (w32_menu_depth > level + 1 &&
        w32_menu_levels[level + 1].menu == submenu)
        return 1; // already open
    if (!w32_menu_notify_popup_at(level + 1, submenu, parent_pos)) {
        if (w32_menu_loop_active) w32_menu_dismiss(0);
        return 0;
    }
    int x, y, w, h;
    if (level >= w32_menu_depth ||
        !w32_menu_level_item_rect(level, parent_pos, &x, &y, &w, &h))
        return 0;
    int px = w32_menu_levels[level].x + w32_menu_levels[level].w - 3;
    int pw, ph;
    w32_menu_popup_size(submenu, &pw, &ph);
    if (w32_frame_open && px + pw > (int)w32_frame.width)
        px = w32_menu_levels[level].x - pw + 3;
    w32_menu_open_level(level + 1, submenu, px, y);
    int first = w32_menu_step(submenu, 0, 1);
    if (first >= 0) w32_menu_kbd_hover(level + 1, first);
    w32_refit_frame();
    return 1;
}
// Move the bar selection; opens the new popup when one was open.
static void w32_menu_kbd_bar_move(int dir) {
    struct W32Window* win = w32_win(w32_menu_owner);
    if (!win) return;
    int menu = w32_menu_index_of(win->menu);
    if (menu < 0) return;
    int from = (w32_menu_kbd_bar >= 0 ? w32_menu_kbd_bar
                                      : w32_menu_bar_pos) +
               dir;
    int pos = w32_menu_step(menu, from, dir);
    if (pos < 0) return;
    int was_open = w32_menu_depth > 0;
    w32_menu_kbd_bar = pos;
    if (was_open) {
        w32_menu_open_bar(w32_menu_owner, pos, 0);
        if (w32_menu_depth > 0) {
            int first = w32_menu_step(w32_menu_levels[0].menu, 0, 1);
            if (first >= 0) w32_menu_kbd_hover(0, first);
        }
    } else {
        w32_menu_notify_select(menu, pos, 0);
    }
    w32_refit_frame();
}
static void w32_menu_kbd_exit(void) { w32_menu_dismiss(0); }
// Returns 1 when the menu system consumed the key.
static int w32_menu_key(int code, char ch) {
    int in_menu = w32_menu_is_active();
    if (!in_menu) {
        if (code != W32_KEY_ALT && code != W32_KEY_F10) return 0;
        if (w32_drag_window >= 0) return 0; // not during a drag
        struct W32Window* win = w32_win(w32_top_index);
        if (!win || !w32_menu_bar_height(win)) return 0;
        int menu = w32_menu_index_of(win->menu);
        int first = w32_menu_step(menu, 0, 1);
        if (first < 0) return 0;
        w32_menu_owner = w32_top_index;
        w32_menu_loop_begin(0);
        // WM_INITMENU may have rebuilt or destroyed the bar.
        win = w32_win(w32_menu_owner);
        menu = win ? w32_menu_index_of(win->menu) : -1;
        first = menu >= 0 ? w32_menu_step(menu, 0, 1) : -1;
        if (first < 0 || !w32_menu_loop_active) {
            w32_menu_dismiss(0);
            return 1;
        }
        w32_menu_kbd_bar = first;
        w32_menu_notify_select(menu, first, 0);
        return 1;
    }
    if (code == W32_KEY_ALT || code == W32_KEY_F10) {
        w32_menu_kbd_exit();
        return 1;
    }
    if (code == 10) { // Escape: one level, then the bar, then out
        if (w32_menu_depth > 1) {
            w32_menu_pop_to(w32_menu_depth - 1);
            int lvl = w32_menu_depth - 1;
            if (lvl >= 0 && w32_menu_levels[lvl].hover >= 0)
                w32_menu_notify_select(w32_menu_levels[lvl].menu,
                                       w32_menu_levels[lvl].hover, 0);
        } else if (w32_menu_depth == 1 && !w32_menu_track &&
                   w32_menu_kbd_bar >= 0) {
            w32_menu_pop_to(0);
            struct W32Window* win = w32_win(w32_menu_owner);
            int menu = win ? w32_menu_index_of(win->menu) : -1;
            if (menu >= 0)
                w32_menu_notify_select(menu, w32_menu_kbd_bar, 0);
        } else {
            w32_menu_kbd_exit();
        }
        return 1;
    }
    int level = w32_menu_depth - 1;
    if (code == 3 || code == 4) { // Up / Down
        if (level < 0) {
            // Bar mode: Down opens the popup, Up opens it with the
            // last item selected, like Windows.
            if (w32_menu_kbd_bar < 0) return 1;
            w32_menu_open_bar(w32_menu_owner, w32_menu_kbd_bar, 0);
            if (w32_menu_depth > 0) {
                int menu = w32_menu_levels[0].menu;
                int pos = code == 4
                              ? w32_menu_step(menu, 0, 1)
                              : w32_menu_step(
                                    menu,
                                    w32_menu_item_count(menu) - 1, -1);
                if (pos >= 0) w32_menu_kbd_hover(0, pos);
            }
            w32_refit_frame();
            return 1;
        }
        int dir = code == 4 ? 1 : -1;
        int menu = w32_menu_levels[level].menu;
        int from = w32_menu_levels[level].hover + dir;
        if (w32_menu_levels[level].hover < 0)
            from = dir > 0 ? 0 : w32_menu_item_count(menu) - 1;
        int pos = w32_menu_step(menu, from, dir);
        if (pos >= 0) w32_menu_kbd_hover(level, pos);
        return 1;
    }
    if (code == W32_KEY_HOME || code == W32_KEY_END) {
        if (level < 0) return 1;
        int menu = w32_menu_levels[level].menu;
        int pos = code == W32_KEY_HOME
                      ? w32_menu_step(menu, 0, 1)
                      : w32_menu_step(menu,
                                      w32_menu_item_count(menu) - 1,
                                      -1);
        if (pos >= 0) w32_menu_kbd_hover(level, pos);
        return 1;
    }
    if (code == 5 || code == 6) { // Left / Right
        int dir = code == 6 ? 1 : -1;
        if (level > 0) {
            if (dir > 0) {
                if (!w32_menu_kbd_open_sub(level) && !w32_menu_track)
                    w32_menu_kbd_bar_move(1);
            } else {
                w32_menu_pop_to(level);
                int lvl = level - 1;
                if (lvl >= 0 && w32_menu_levels[lvl].hover >= 0)
                    w32_menu_notify_select(
                        w32_menu_levels[lvl].menu,
                        w32_menu_levels[lvl].hover, 0);
            }
            return 1;
        }
        if (w32_menu_track) {
            if (dir > 0 && level == 0) w32_menu_kbd_open_sub(0);
            return 1;
        }
        if (level == 0 && dir > 0 && w32_menu_kbd_open_sub(0))
            return 1;
        w32_menu_kbd_bar_move(dir);
        return 1;
    }
    if (code == 7 || code == 8) { // Return / Space
        if (level < 0) {
            if (w32_menu_kbd_bar >= 0) {
                struct W32Window* win = w32_win(w32_menu_owner);
                int menu = win ? w32_menu_index_of(win->menu) : -1;
                int at = menu >= 0
                             ? w32_menu_item_at(menu, w32_menu_kbd_bar)
                             : -1;
                if (at >= 0) {
                    struct W32MenuItem* item = &w32_menu_items[at];
                    if (item->submenu >= 0) {
                        w32_menu_open_bar(w32_menu_owner,
                                          w32_menu_kbd_bar, 0);
                        if (w32_menu_depth > 0) {
                            int first = w32_menu_step(
                                w32_menu_levels[0].menu, 0, 1);
                            if (first >= 0) w32_menu_kbd_hover(0, first);
                        }
                        w32_refit_frame();
                    } else if (w32_menu_item_enabled(item) &&
                               w32_menu_selectable(item)) {
                        w32_menu_choose(menu, w32_menu_kbd_bar, item);
                    }
                }
            }
            return 1;
        }
        int hover = w32_menu_levels[level].hover;
        struct W32MenuItem* item = w32_menu_level_item(level, hover);
        if (item && item->submenu >= 0) {
            w32_menu_kbd_open_sub(level);
        } else if (item && w32_menu_item_enabled(item) &&
                   w32_menu_selectable(item)) {
            w32_menu_choose(w32_menu_levels[level].menu, hover, item);
        }
        return 1;
    }
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if ((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9')) {
        // Access key in the deepest popup, else on the bar.
        int menu = -1, start = 0;
        if (level >= 0) {
            menu = w32_menu_levels[level].menu;
            start = w32_menu_levels[level].hover + 1;
        } else if (w32_menu_kbd_bar >= 0) {
            struct W32Window* win = w32_win(w32_menu_owner);
            menu = win ? w32_menu_index_of(win->menu) : -1;
        }
        if (menu >= 0) {
            int count = w32_menu_item_count(menu);
            int matches = 0, found = -1;
            for (int n = 0; n < count; ++n) {
                int pos = ((start + n) % count + count) % count;
                int at = w32_menu_item_at(menu, pos);
                if (at < 0) continue;
                struct W32MenuItem* item = &w32_menu_items[at];
                if (w32_menu_selectable(item) &&
                    w32_menu_mnemonic(item->text) == ch) {
                    if (found < 0) found = pos;
                    ++matches;
                }
            }
            if (found >= 0) {
                int at = w32_menu_item_at(menu, found);
                struct W32MenuItem* item = &w32_menu_items[at];
                if (level < 0) {
                    w32_menu_kbd_bar = found;
                    if (item->submenu >= 0 &&
                        w32_menu_item_enabled(item)) {
                        w32_menu_open_bar(w32_menu_owner, found, 0);
                        if (w32_menu_depth > 0) {
                            int first = w32_menu_step(
                                w32_menu_levels[0].menu, 0, 1);
                            if (first >= 0) w32_menu_kbd_hover(0, first);
                        }
                        w32_refit_frame();
                    } else if (w32_menu_item_enabled(item)) {
                        w32_menu_choose(menu, found, item);
                    }
                } else if (matches > 1) {
                    w32_menu_kbd_hover(level, found);
                } else if (item->submenu >= 0) {
                    w32_menu_kbd_hover(level, found);
                    w32_menu_kbd_open_sub(level);
                } else if (w32_menu_item_enabled(item)) {
                    w32_menu_choose(menu, found, item);
                } else {
                    w32_menu_kbd_hover(level, found);
                }
                return 1;
            }
        }
        // No mnemonic matched: WM_MENUCHAR. wParam low word is
        // the character, high word MF_POPUP when a popup is open;
        // lParam is the menu. The return value's high word is
        // MNC_IGNORE (0), MNC_CLOSE (1), MNC_EXECUTE (2) or
        // MNC_SELECT (3), with the item index in the low word.
        if (menu >= 0 && w32_menu_owner >= 0 &&
            w32_win(w32_menu_owner) && w32_menu_notify_allowed()) {
            w32_i64 result = w32_send(
                w32_menu_owner, WM_MENUCHAR,
                (w32_u64)(unsigned char)ch |
                    (level >= 0 ? (w32_u64)W32_MF_POPUP << 16 : 0),
                (w32_i64)(unsigned long)w32_hmenu_of(menu));
            int action = (int)((result >> 16) & 0xFFFF);
            int index = (int)(result & 0xFFFF);
            int at = w32_menu_valid(menu)
                         ? w32_menu_item_at(menu, index)
                         : -1;
            if (action == 1) {
                w32_menu_kbd_exit();
            } else if (at >= 0 && (action == 2 || action == 3)) {
                struct W32MenuItem* item = &w32_menu_items[at];
                if (!w32_menu_selectable(item)) return 1;
                if (level < 0) {
                    w32_menu_kbd_bar = index;
                    if (action == 2 && item->submenu >= 0 &&
                        w32_menu_item_enabled(item)) {
                        w32_menu_open_bar(w32_menu_owner, index, 0);
                        if (w32_menu_depth > 0) {
                            int first = w32_menu_step(
                                w32_menu_levels[0].menu, 0, 1);
                            if (first >= 0)
                                w32_menu_kbd_hover(0, first);
                        }
                        w32_refit_frame();
                    } else if (action == 2 &&
                               w32_menu_item_enabled(item)) {
                        w32_menu_choose(menu, index, item);
                    } else {
                        w32_menu_notify_select(menu, index, 0);
                    }
                } else if (action == 3) {
                    w32_menu_kbd_hover(level, index);
                } else if (item->submenu >= 0) {
                    w32_menu_kbd_hover(level, index);
                    if (w32_menu_is_active())
                        w32_menu_kbd_open_sub(level);
                } else if (w32_menu_item_enabled(item)) {
                    w32_menu_choose(menu, index, item);
                }
            }
        }
        return 1;
    }
    return 1; // modal: other keys do not reach the window
}

// Byte offset of the character before/after `at` in EDIT text
// (UTF-8 sequences move as one character, like Windows).
static int w32_edit_prev_char(struct W32Window* win, int at) {
    if (at <= 0) return 0;
    int i = at - 1;
    while (i > 0 && ((unsigned char)win->text[i] & 0xC0) == 0x80) --i;
    return i;
}
static int w32_edit_next_char(struct W32Window* win, int at) {
    int length = w32_strlen(win->text);
    if (at >= length) return length;
    return at + w32_text_char_len(win->text, at, length - at);
}
static int w32_edit_is_word_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_' ||
           (unsigned char)c >= 0x80;
}
static int w32_edit_word_left(struct W32Window* win, int at) {
    while (at > 0 && !w32_edit_is_word_char(win->text[at - 1]))
        at = w32_edit_prev_char(win, at);
    while (at > 0 && w32_edit_is_word_char(win->text[at - 1]))
        at = w32_edit_prev_char(win, at);
    return at;
}
static int w32_edit_word_right(struct W32Window* win, int at) {
    int length = w32_strlen(win->text);
    while (at < length && w32_edit_is_word_char(win->text[at]))
        at = w32_edit_next_char(win, at);
    while (at < length && !w32_edit_is_word_char(win->text[at]))
        at = w32_edit_next_char(win, at);
    return at;
}

// Poll desktop input once; queue translated messages. Returns 1 if
// anything changed visually (hover/press), so callers can repaint.
static int w32_poll_input(void) {
    if (!w32_frame_open) return 0;
    w32_menu_reconcile();
    int changed = 0;
    struct sagami_window_event event;
    while (sagami_window_poll_event(&w32_frame, &event)) {
        if (event.type == SAGAMI_WINDOW_EVENT_POINTER) {
            int fx = event.x, fy = event.y;
            int buttons = (int)event.buttons;
            int was_down = (w32_mouse_buttons & 1) != 0;
            int is_down = (buttons & 1) != 0;
            int was_right = (w32_mouse_buttons & 2) != 0;
            int is_right = (buttons & 2) != 0;
            w32_mouse_x = fx;
            w32_mouse_y = fy;
            w32_mouse_buttons = buttons;
            struct W32Hit hit;
            w32_hit_test(fx, fy, &hit);
            int dragging = w32_drag_window >= 0;
            if (!dragging && w32_menu_hover(fx, fy, &hit))
                changed = 1;
            if (!dragging && !w32_menu_is_active()) {
                int hover_caption =
                    hit.kind == W32_HIT_CAPTION_BUTTON ? hit.caption : -1;
                int hover_caption_window =
                    hit.kind == W32_HIT_CAPTION_BUTTON ? hit.window : -1;
                int hover_control =
                    hit.kind == W32_HIT_CONTROL &&
                            w32_windows[hit.window].control_kind ==
                                W32_CTRL_BUTTON
                        ? hit.window
                        : -1;
                int hover_taskbar =
                    hit.kind == W32_HIT_TASKBAR ? hit.window : -1;
                if (hover_caption != w32_hover_caption ||
                    hover_caption_window != w32_hover_caption_window ||
                    hover_control != w32_hover_control ||
                    hover_taskbar != w32_hover_taskbar) {
                    w32_hover_caption = hover_caption;
                    w32_hover_caption_window = hover_caption_window;
                    w32_hover_control = hover_control;
                    w32_hover_taskbar = hover_taskbar;
                    changed = 1;
                }
            }
            if (is_down && !was_down) {
                w32_menu_swallow_left_up = 0;
                long now = w32_now_ms();
                int double_click =
                    now - w32_last_click_ms <= 500 &&
                    fx - w32_last_click_x >= -6 &&
                    fx - w32_last_click_x <= 6 &&
                    fy - w32_last_click_y >= -6 &&
                    fy - w32_last_click_y <= 6 &&
                    hit.window == w32_last_click_window &&
                    hit.window >= 0;
                w32_last_click_ms = now;
                w32_last_click_x = fx;
                w32_last_click_y = fy;
                w32_last_click_window = hit.window;
                if (w32_menu_press_down(fx, fy, &hit)) {
                    changed = 1;
                } else switch (hit.kind) {
                case W32_HIT_TASKBAR:
                    w32_press_taskbar = hit.window;
                    changed = 1;
                    break;
                case W32_HIT_CAPTION_BUTTON:
                    w32_activate(hit.window);
                    w32_press_caption = hit.caption;
                    w32_press_caption_window = hit.window;
                    changed = 1;
                    break;
                case W32_HIT_CAPTION: {
                    struct W32Window* win = w32_win(hit.window);
                    w32_activate(hit.window);
                    if (double_click && win &&
                        (win->style & WS_MAXIMIZEBOX)) {
                        w32_post(hit.window, WM_SYSCOMMAND,
                                 win->maximized ? 0xF120 : 0xF030, 0);
                    } else if (win && !win->maximized) {
                        w32_drag_window = hit.window;
                        w32_drag_edges = 0;
                        w32_drag_start_x = fx;
                        w32_drag_start_y = fy;
                        w32_drag_rect_x = win->x;
                        w32_drag_rect_y = win->y;
                        w32_drag_rect_w = win->w;
                        w32_drag_rect_h = win->h;
                    }
                    changed = 1;
                    break;
                }
                case W32_HIT_RESIZE: {
                    struct W32Window* win = w32_win(hit.window);
                    w32_activate(hit.window);
                    if (win) {
                        w32_drag_window = hit.window;
                        w32_drag_edges = hit.edges;
                        w32_drag_start_x = fx;
                        w32_drag_start_y = fy;
                        w32_drag_rect_x = win->x;
                        w32_drag_rect_y = win->y;
                        w32_drag_rect_w = win->w;
                        w32_drag_rect_h = win->h;
                    }
                    changed = 1;
                    break;
                }
                case W32_HIT_CONTROL: {
                    int top = w32_top_ancestor(hit.window);
                    if (top >= 0) w32_activate(top);
                    w32_press_control = hit.window;
                    w32_set_focus_index(hit.window);
                    int cx, cy;
                    w32_client_point(hit.window, fx, fy, &cx, &cy);
                    {
                        // EDIT: click places the caret, drag
                        // selects, double-click selects the word
                        // (Windows behaviour; coordinates are the
                        // control's own client coords).
                        struct W32Window* ew = w32_win(hit.window);
                        if (ew && ew->control_kind == W32_CTRL_EDIT &&
                            ew->enabled) {
                            int at = w32_edit_char_from_point(
                                ew, cx - ew->x, cy - ew->y);
                            if (double_click) {
                                int len = w32_strlen(ew->text);
                                int a = at, b = at;
                                while (a > 0 &&
                                       ew->text[a - 1] != ' ' &&
                                       ew->text[a - 1] != '\n' &&
                                       ew->text[a - 1] != '\t' &&
                                       ew->text[a - 1] != '\r')
                                    --a;
                                while (b < len && ew->text[b] != ' ' &&
                                       ew->text[b] != '\n' &&
                                       ew->text[b] != '\t' &&
                                       ew->text[b] != '\r')
                                    ++b;
                                ew->edit_sel_start = a;
                                ew->edit_sel_end = b;
                                w32_edit_drag_window = -1;
                            } else {
                                ew->edit_sel_start = ew->edit_sel_end = at;
                                w32_edit_drag_window = hit.window;
                                w32_edit_drag_anchor = at;
                            }
                            ew->edit_caret = ew->edit_sel_end;
                            w32_caret_touch();
                        }
                    }
                    w32_post(hit.window,
                             double_click ? WM_LBUTTONDBLCLK
                                          : WM_LBUTTONDOWN,
                             1, w32_point_lparam(cx, cy));
                    changed = 1;
                    break;
                }
                case W32_HIT_CLIENT: {
                    w32_activate(hit.window);
                    if (w32_top_ancestor(w32_focus_index) != hit.window)
                        w32_set_focus_index(hit.window);
                    int cx, cy;
                    w32_client_point(hit.window, fx, fy, &cx, &cy);
                    w32_post(hit.window,
                             double_click ? WM_LBUTTONDBLCLK
                                          : WM_LBUTTONDOWN,
                             1, w32_point_lparam(cx, cy));
                    changed = 1;
                    break;
                }
                default:
                    break;
                }
            } else if (!is_down && was_down) {
                w32_edit_drag_window = -1;
                if (w32_menu_press_up(fx, fy, &hit)) {
                    changed = 1;
                } else if (w32_drag_window >= 0) {
                    w32_drag_window = -1;
                    w32_refit_frame();
                    changed = 1;
                } else if (w32_press_taskbar >= 0) {
                    int pressed = w32_press_taskbar;
                    w32_press_taskbar = -1;
                    changed = 1;
                    if (hit.kind == W32_HIT_TASKBAR &&
                        hit.window == pressed) {
                        w32_restore_window(pressed, 1);
                    }
                } else if (w32_press_caption >= 0) {
                    int which = w32_press_caption;
                    int window = w32_press_caption_window;
                    w32_press_caption = -1;
                    w32_press_caption_window = -1;
                    changed = 1;
                    struct W32Window* win = w32_win(window);
                    if (win && hit.kind == W32_HIT_CAPTION_BUTTON &&
                        hit.window == window && hit.caption == which) {
                        if (which == 0 &&
                            (win->style & WS_MINIMIZEBOX)) {
                            w32_post(window, WM_SYSCOMMAND, 0xF020, 0);
                        } else if (which == 1 &&
                                   (win->style & WS_MAXIMIZEBOX)) {
                            w32_post(window, WM_SYSCOMMAND,
                                     win->maximized ? 0xF120 : 0xF030,
                                     0);
                        } else if (which == 2 &&
                                   (win->style & WS_SYSMENU)) {
                            w32_post(window, WM_CLOSE, 0, 0);
                        }
                    }
                } else if (w32_press_control >= 0) {
                    int pressed = w32_press_control;
                    w32_press_control = -1;
                    changed = 1;
                    if (w32_win(pressed)) {
                        int cx, cy;
                        w32_client_point(pressed, fx, fy, &cx, &cy);
                        w32_post(pressed, WM_LBUTTONUP, 0,
                                 w32_point_lparam(cx, cy));
                    }
                    if (hit.kind == W32_HIT_CONTROL &&
                        hit.window == pressed) {
                        w32_activate_control(pressed);
                    }
                } else if (hit.kind == W32_HIT_CLIENT ||
                           hit.kind == W32_HIT_CONTROL) {
                    int cx, cy;
                    w32_client_point(hit.window, fx, fy, &cx, &cy);
                    w32_post(hit.window, WM_LBUTTONUP, 0,
                             w32_point_lparam(cx, cy));
                }
            } else if (is_down && dragging) {
                w32_grow_frame_for_drag(fx, fy);
                struct W32Window* win = w32_win(w32_drag_window);
                if (win) {
                    int dx = fx - w32_drag_start_x;
                    int dy = fy - w32_drag_start_y;
                    int ox = win->x, oy = win->y;
                    int ow = win->w, oh = win->h;
                    int limit_y = (int)w32_frame.height -
                                  (w32_any_minimized() ? W32_TASKBAR_H
                                                       : 0);
                    if (w32_drag_edges == 0) { // move
                        win->x = w32_clamp(w32_drag_rect_x + dx, 0,
                                           (int)w32_frame.width - 80);
                        win->y = w32_clamp(w32_drag_rect_y + dy, 0,
                                           limit_y - 40);
                    } else { // resize
                        int min_w = W32_MIN_WINDOW_W;
                        int min_h = W32_MIN_WINDOW_H;
                        int info[10] = {0};
                        w32_send(w32_drag_window, WM_GETMINMAXINFO, 0,
                                 (w32_i64)(unsigned long)info);
                        if (info[6] > min_w) min_w = info[6];
                        if (info[7] > min_h) min_h = info[7];
                        int x = w32_drag_rect_x, y = w32_drag_rect_y;
                        int w = w32_drag_rect_w, h = w32_drag_rect_h;
                        if (w32_drag_edges & 1) {
                            x += dx;
                            w -= dx;
                            if (w < min_w) {
                                x -= min_w - w;
                                w = min_w;
                            }
                            if (x < 0) {
                                w += x;
                                x = 0;
                            }
                        }
                        if (w32_drag_edges & 2) {
                            w += dx;
                            if (w < min_w) w = min_w;
                            if (x + w > (int)w32_frame.width)
                                w = (int)w32_frame.width - x;
                        }
                        if (w32_drag_edges & 4) {
                            y += dy;
                            h -= dy;
                            if (h < min_h) {
                                y -= min_h - h;
                                h = min_h;
                            }
                            if (y < 0) {
                                h += y;
                                y = 0;
                            }
                        }
                        if (w32_drag_edges & 8) {
                            h += dy;
                            if (h < min_h) h = min_h;
                            if (y + h > limit_y) h = limit_y - y;
                        }
                        win->x = x;
                        win->y = y;
                        win->w = w;
                        win->h = h;
                    }
                    if (win->x != ox || win->y != oy || win->w != ow ||
                        win->h != oh) {
                        w32_save_restore_rect(win);
                        w32_notify_rect_changed(w32_drag_window, ox, oy,
                                                ow, oh);
                        w32_invalidate_all_tops();
                        changed = 1;
                    }
                }
            } else if (is_down && w32_edit_drag_window >= 0 &&
                       w32_win(w32_edit_drag_window)) {
                // Drag-selection inside an EDIT control.
                struct W32Window* ew = w32_win(w32_edit_drag_window);
                int cx, cy;
                w32_client_point(w32_edit_drag_window, fx, fy, &cx, &cy);
                int at = w32_edit_char_from_point(ew, cx - ew->x,
                                                  cy - ew->y);
                ew->edit_sel_start = w32_edit_drag_anchor;
                ew->edit_sel_end = at;
                ew->edit_caret = at;
                w32_caret_touch();
                changed = 1;
            } else if (!dragging && !w32_menu_is_active() &&
                       (hit.kind == W32_HIT_CLIENT ||
                        hit.kind == W32_HIT_CONTROL)) {
                // Menu mode is modal: the owner gets menu
                // notifications, not mouse messages.
                int cx, cy;
                w32_client_point(hit.window, fx, fy, &cx, &cy);
                w32_post(hit.window, WM_MOUSEMOVE, is_down ? 1 : 0,
                         w32_point_lparam(cx, cy));
            }
            if (is_right && !was_right) {
                w32_menu_swallow_right_up = 0;
                if (w32_menu_is_active()) {
                    w32_menu_right_down(fx, fy, &hit);
                    changed = 1;
                } else if (hit.kind == W32_HIT_CLIENT ||
                           hit.kind == W32_HIT_CONTROL) {
                    int top = w32_top_ancestor(hit.window);
                    if (top >= 0) w32_activate(top);
                    w32_set_focus_index(hit.window);
                    w32_menu_right_press_window = hit.window;
                    int cx, cy;
                    w32_client_point(hit.window, fx, fy, &cx, &cy);
                    w32_post(hit.window, WM_RBUTTONDOWN, 2,
                             w32_point_lparam(cx, cy));
                    changed = 1;
                }
            } else if (!is_right && was_right) {
                if (w32_menu_swallow_right_up) {
                    // Press cancelled a menu: no WM_RBUTTONUP and
                    // no WM_CONTEXTMENU for the release.
                    w32_menu_swallow_right_up = 0;
                    changed = 1;
                } else if (w32_menu_right_armed) {
                    w32_menu_right_up(&hit);
                    changed = 1;
                } else if (w32_menu_right_press_window >= 0 &&
                           w32_win(w32_menu_right_press_window)) {
                    // Release goes to the window the press landed
                    // on, even if the pointer has left it; its
                    // DefWindowProc posts WM_CONTEXTMENU.
                    int target = w32_menu_right_press_window;
                    w32_menu_right_press_window = -1;
                    int cx, cy;
                    w32_client_point(target, fx, fy, &cx, &cy);
                    w32_post(target, WM_RBUTTONUP, 0,
                             w32_point_lparam(cx, cy));
                    changed = 1;
                } else if (hit.kind == W32_HIT_CLIENT ||
                           hit.kind == W32_HIT_CONTROL) {
                    int cx, cy;
                    w32_client_point(hit.window, fx, fy, &cx, &cy);
                    w32_post(hit.window, WM_RBUTTONUP, 0,
                             w32_point_lparam(cx, cy));
                    changed = 1;
                }
            }
        } else if (event.type == SAGAMI_WINDOW_EVENT_KEY) {
            if (!event.value) continue; // press only from the desktop
            int code = event.code;
            char ch = sagami_key_char(code);
            char ctrl_letter = sagami_key_ctrl_letter(code);
            w32_key_control_down = ctrl_letter != 0;
            w32_key_shift_down = ch >= 'A' && ch <= 'Z';
            w32_key_alt_down = code == W32_KEY_ALT;
            int target = w32_focus_index >= 0 ? w32_focus_index
                                              : w32_top_index;
            if (code == 1 || code == 10) {
                // Ctrl-Q / Escape: leave the program. A window
                // shown with SW_SHOWNOACTIVATE is never the active
                // window, so fall back to the front-most shown
                // top-level rather than dropping the key.
                int close_target = w32_top_index;
                if (close_target < 0) {
                    int tops[W32_MAX_WINDOWS];
                    int count = w32_sorted_siblings(-1, tops);
                    for (int i = count - 1; i >= 0; --i) {
                        if (w32_window_shown(w32_win(tops[i]))) {
                            close_target = tops[i];
                            break;
                        }
                    }
                }
                if (close_target >= 0)
                    w32_post(close_target, WM_CLOSE, 0, 0);
                continue;
            }
            if (w32_menu_key(code, ch)) {
                changed = 1;
                continue;
            }
            int vk = 0;
            if (ctrl_letter) vk = ctrl_letter - 'a' + 'A';
            else if (ch >= 'a' && ch <= 'z') vk = ch - 'a' + 'A';
            else if (ch >= 'A' && ch <= 'Z') vk = ch;
            else if (ch >= '0' && ch <= '9') vk = ch;
            else if (ch == '\r') vk = 0x0D;
            else if (ch == ' ') vk = 0x20;
            else if (ch == '-') vk = 0xBD; // VK_OEM_MINUS
            else if (ch == '=') vk = 0xBB;
            else if (ch == '[') vk = 0xDB;
            else if (ch == ']') vk = 0xDD;
            else if (ch == ';') vk = 0xBA;
            else if (ch == '\'') vk = 0xDE;
            else if (ch == ',') vk = 0xBC;
            else if (ch == '.') vk = 0xBE;
            else if (ch == '/') vk = 0xBF;
            else if (ch == '\\') vk = 0xDC;
            else if (ch == '`') vk = 0xC0;
            else if (ch == '\b') vk = 0x08;
            else if (code == 3) vk = 0x26; // VK_UP
            else if (code == 4) vk = 0x28; // VK_DOWN
            else if (code == 5) vk = 0x25; // VK_LEFT
            else if (code == 6) vk = 0x27; // VK_RIGHT
            else if (code == W32_KEY_TAB) vk = 0x09;
            else if (code == W32_KEY_ALT) vk = 0x12; // VK_MENU
            else if (code == W32_KEY_HOME) vk = 0x24;
            else if (code == W32_KEY_END) vk = 0x23;
            else if (code == 109) vk = 0x21; // VK_PRIOR
            else if (code == 110) vk = 0x22; // VK_NEXT
            else if (code == 111) vk = 0x2E; // VK_DELETE
            else if (code == 112) vk = 0x2D; // VK_INSERT
            else if (code >= 113 && code <= 124)
                vk = 0x70 + code - 113; // VK_F1..VK_F12
            if (target >= 0 && vk) {
                print(w32_win(target) ? w32_win(target)->class_name
                                      : "?");
                print(" kind=");
                print(w32_win(target) &&
                              w32_win(target)->control_kind ==
                                  W32_CTRL_EDIT
                          ? "edit"
                          : "other");
                print("\n");
                w32_post(target, WM_KEYDOWN, (w32_u64)vk, 0);
                if (ctrl_letter)
                    w32_post(target, WM_CHAR,
                             (w32_u64)(ctrl_letter - 'a' + 1), 0);
                else if (ch >= ' ' && ch <= '~')
                    w32_post(target, WM_CHAR, (w32_u64)(unsigned char)ch, 0);
                else if (ch == '\r' || ch == '\b')
                    w32_post(target, WM_CHAR, (w32_u64)(unsigned char)ch, 0);
                w32_post(target, WM_KEYUP, (w32_u64)vk, 0);
                // Edit control text entry.
                struct W32Window* win = w32_win(target);
                if (win && win->control_kind == W32_CTRL_EDIT &&
                    win->enabled) {
                    // Insert at the caret, replacing any selection,
                    // through the same EM_REPLACESEL path programs
                    // use, so selection/modify/undo stay consistent.
                    // Caret navigation. Clipboard shortcuts are
                    // left to the program's accelerator table
                    // (Ctrl+X/V/Z would double-apply if handled
                    // here as well); copy/select-all are
                    // idempotent, so they are handled directly.
                    int length = w32_strlen(win->text);
                    if (ctrl_letter == 'c') {
                        w32_control_message(target, 0x0301, 0, 0);
                    } else if (ctrl_letter == 'a') {
                        win->edit_sel_start = 0;
                        win->edit_sel_end = length;
                        win->edit_caret = length;
                        changed = 1;
                    } else if (code == 5) { // Left
                        if (w32_key_control_down) {
                            int at = w32_edit_word_left(
                                win, win->edit_sel_end);
                            win->edit_sel_start = win->edit_sel_end = at;
                        } else if (win->edit_sel_start !=
                                   win->edit_sel_end) {
                            int at = win->edit_sel_start <
                                             win->edit_sel_end
                                         ? win->edit_sel_start
                                         : win->edit_sel_end;
                            win->edit_sel_start = win->edit_sel_end = at;
                        } else {
                            int at = w32_edit_prev_char(
                                win, win->edit_sel_start);
                            win->edit_sel_start = win->edit_sel_end = at;
                        }
                        win->edit_caret = win->edit_sel_end;
                        changed = 1;
                    } else if (code == 6) { // Right
                        if (w32_key_control_down) {
                            int at = w32_edit_word_right(
                                win, win->edit_sel_end);
                            win->edit_sel_start = win->edit_sel_end = at;
                        } else if (win->edit_sel_start !=
                                   win->edit_sel_end) {
                            int at = win->edit_sel_start >
                                             win->edit_sel_end
                                         ? win->edit_sel_start
                                         : win->edit_sel_end;
                            win->edit_sel_start = win->edit_sel_end = at;
                        } else {
                            int at = w32_edit_next_char(
                                win, win->edit_sel_end);
                            win->edit_sel_start = win->edit_sel_end = at;
                        }
                        win->edit_caret = win->edit_sel_end;
                        changed = 1;
                    } else if (code == 3 || code == 4) { // Up/Down
                        int caret = win->edit_sel_end;
                        int col = caret;
                        while (col > 0 && win->text[col - 1] != '\n')
                            --col;
                        col = caret - col;
                        int at = caret;
                        if (code == 3) {
                            while (at > 0 && win->text[at - 1] != '\n')
                                --at;
                            if (at > 0) {
                                int prev_end = at - 1;
                                int prev = prev_end;
                                while (prev > 0 &&
                                       win->text[prev - 1] != '\n')
                                    --prev;
                                at = prev + col;
                                if (at > prev_end) at = prev_end;
                            }
                        } else {
                            while (at < length && win->text[at] != '\n')
                                ++at;
                            if (at < length) {
                                int next = at + 1;
                                int next_end = next;
                                while (next_end < length &&
                                       win->text[next_end] != '\n')
                                    ++next_end;
                                at = next + col;
                                if (at > next_end) at = next_end;
                            }
                        }
                        win->edit_sel_start = win->edit_sel_end = at;
                        win->edit_caret = at;
                        w32_control_message(target, 0x00D3, 0, 0);
                        changed = 1;
                    } else if (code == W32_KEY_HOME) {
                        int at = win->edit_sel_end;
                        while (at > 0 && win->text[at - 1] != '\n') --at;
                        win->edit_sel_start = win->edit_sel_end = at;
                        win->edit_caret = at;
                        changed = 1;
                    } else if (code == W32_KEY_END) {
                        int at = win->edit_sel_end;
                        while (at < length && win->text[at] != '\n') ++at;
                        win->edit_sel_start = win->edit_sel_end = at;
                        win->edit_caret = at;
                        changed = 1;
                    } else if (code == 109 || code == 110) { // PgUp/Dn
                        w32_control_message(target, 0x00B5,
                                            code == 109 ? 2 : 3, 0);
                        changed = 1;
                    } else if (code == 111) { // Delete
                        if (win->edit_sel_start == win->edit_sel_end &&
                            win->edit_sel_end < length)
                            win->edit_sel_end = w32_edit_next_char(
                                win, win->edit_sel_end);
                        w32_control_message(
                            target, 0x00C5, 0,
                            (w32_i64)(unsigned long) "");
                        changed = 1;
                    }
                    char insert[2] = {0, 0};
                    if (!ctrl_letter && ch >= ' ' && ch <= '~')
                        insert[0] = ch;
                    if (ch == '\r' && (win->style & 0x0004u))
                        insert[0] = '\n';
                    if (ch == '\b' &&
                        win->edit_sel_start == win->edit_sel_end &&
                        win->edit_sel_start > 0) {
                        win->edit_sel_start = w32_edit_prev_char(
                            win, win->edit_sel_start);
                    }
                    if (insert[0] || ch == '\b') {
                        w32_control_message(
                            target, 0x00C5 /* EM_REPLACESEL */, 0,
                            (w32_i64)(unsigned long)insert);
                        changed = 1;
                    }
                    if (changed) {
                        w32_caret_touch();
                        w32_control_message(target, 0x00D3, 0, 0);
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
    w32_menu_reconcile();
    if (changed) w32_invalidate_all_tops();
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
// message is ready in *out. WM_PAINT is generated, not queued,
// like Windows: when any shown window needs paint and the queue
// is empty, the composite runs here and delivers WM_PAINT to each
// window's procedure directly.
static void w32_tp_timers_pump(void); // win32_notepad.h
static int w32_coop_yield(void);      // win32_kernel.h
static int w32_pump_once(struct W32MsgOut* out) {
    w32_tp_timers_pump();
    w32_poll_input();
    {
        // Caret blink: repaint when the phase flips while a
        // caret (EDIT insertion or application) is on screen.
        static int last_blink = -1;
        int blink = w32_caret_blink_visible();
        if (blink != last_blink) {
            last_blink = blink;
            struct W32Window* focus = w32_win(w32_focus_index);
            if ((focus && focus->control_kind == W32_CTRL_EDIT) ||
                (w32_caret_window >= 0 && w32_caret_shown > 0))
                w32_invalidate_all_tops();
        }
    }
    struct W32Msg m;
    if (w32_queue_pop(&m)) {
        w32_fill_msg(out, &m);
        return 1;
    }
    int needs_paint = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (w32_window_shown(win) && win->needs_paint) needs_paint = 1;
    }
    if (needs_paint && w32_frame_open) {
        w32_composite(1);
        if (w32_queue_pop(&m)) {
            w32_fill_msg(out, &m);
            return 1;
        }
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
    { static int n; if (n++ < 5) print("win32 trace: GetMessage\n"); }
    (void)hwnd; (void)min_filter; (void)max_filter;
    if (!msg) return -1;
    while (1) {
        if (w32_pump_once(msg)) {
            return msg->message == WM_QUIT ? 0 : 1;
        }
        // No message: this context blocks, so another thread
        // (the shell's tray/desktop) gets its turn.
        if (!w32_coop_yield()) {
            sagami_sleep(5);
            sagami_yield();
        }
    }
}
static W32_API int w32_GetMessageW(struct W32MsgOut* msg, void* hwnd,
                                   w32_u32 min_filter, w32_u32 max_filter) {
    return w32_GetMessageA(msg, hwnd, min_filter, max_filter);
}
static W32_API int w32_PeekMessageA(struct W32MsgOut* msg, void* hwnd,
                                    w32_u32 min_filter, w32_u32 max_filter,
                                    w32_u32 remove) {
    { static int n; if (n++ < 5) print("win32 trace: PeekMessage\n"); }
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
    { static int n; if (n++ < 5) print("win32 trace: WaitMessage\n"); }
    struct W32MsgOut msg;
    while (!w32_pump_once(&msg)) {
        if (!w32_coop_yield()) {
            sagami_sleep(5);
            sagami_yield();
        }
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
    { static int n; if (n++ < 40) {
        struct W32Window* win = w32_win(index);
        print("win32 trace: SetTimer class=");
        print(win ? win->class_name : "(thread)");
        print(" id="); print_uint((unsigned int)id);
        print(" ms="); print_uint(interval);
        print("\n"); } }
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
    if (!point) return 0;
    int ox, oy;
    w32_window_client_origin(w32_index_of(hwnd), &ox, &oy);
    point->x -= ox;
    point->y -= oy;
    return 1;
}
static W32_API int w32_ClientToScreen(void* hwnd, struct W32Point* point) {
    if (!point) return 0;
    int ox, oy;
    w32_window_client_origin(w32_index_of(hwnd), &ox, &oy);
    point->x += ox;
    point->y += oy;
    return 1;
}
static W32_API short w32_GetKeyState(int vk) {
    if (vk == 0x11 && w32_key_control_down) return (short)0x8000;
    if (vk == 0x10 && w32_key_shift_down) return (short)0x8000;
    if (vk == 0x12 && w32_key_alt_down) return (short)0x8000;
    return 0;
}
static W32_API short w32_GetAsyncKeyState(int vk) {
    return w32_GetKeyState(vk);
}

// ---- MessageBox --------------------------------------------------------
// A real modal dialog drawn with the same Aero frame, centred over
// the owner window. It runs its own input pump (like Windows), so
// the owner does not receive messages while it is up.

static int w32_message_box_buttons(const char* text,
                                   const char* caption,
                                   const char* const* in_labels,
                                   const int* in_ids, int in_count,
                                   int icon) {
    if (w32_menu_is_active()) w32_menu_dismiss(1);
    if (!w32_frame_open) {
        print(caption ? caption : "Message");
        print(": ");
        print(text ? text : "");
        print("\n");
        return in_count > 0 ? in_ids[0] : 1;
    }
    const char* labels[3];
    int ids[3];
    int count = in_count > 3 ? 3 : in_count;
    for (int i = 0; i < count; ++i) {
        labels[i] = in_labels[i];
        ids[i] = in_ids[i];
    }
    // Measure text (wrapped at 360px).
    int text_w = 0, lines = 1, line_w = 0;
    const char* p = text ? text : "";
    for (int i = 0; p[i]; ++i) {
        if (p[i] == '\n') {
            if (line_w > text_w) text_w = line_w;
            line_w = 0;
            ++lines;
        } else {
            line_w += w32_text_width_scaled(p + i, 1, 15);
            if (line_w > 300) {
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
    // Centre over the active window when there is one.
    struct W32Window* owner = w32_win(w32_top_index);
    int centre_x = (int)w32_frame.width / 2;
    int centre_y = (int)w32_frame.height / 2;
    if (w32_window_shown(owner)) {
        centre_x = owner->x + owner->w / 2;
        centre_y = owner->y + owner->h / 2;
    }
    int dlg_x = centre_x - dlg_w / 2;
    int dlg_y = centre_y - dlg_h / 2;
    if (dlg_x < 4) dlg_x = 4;
    if (dlg_y < 4) dlg_y = 4;
    if (dlg_x + dlg_w > (int)w32_frame.width - 4)
        dlg_x = (int)w32_frame.width - 4 - dlg_w;
    if (dlg_y + dlg_h > (int)w32_frame.height - 4)
        dlg_y = (int)w32_frame.height - 4 - dlg_h;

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
    w32_invalidate_all_tops();
    w32_present_full();
    return result;
}
static int w32_message_box(const char* text, const char* caption,
                           w32_u32 type) {
    const char* labels[3];
    int ids[3];
    int count = 0;
    switch (type & 0xF) {
    case 1:
        labels[0] = "OK"; ids[0] = 1;
        labels[1] = "Cancel"; ids[1] = 2;
        count = 2;
        break;
    case 2:
        labels[0] = "Abort"; ids[0] = 3;
        labels[1] = "Retry"; ids[1] = 4;
        labels[2] = "Ignore"; ids[2] = 5;
        count = 3;
        break;
    case 3:
        labels[0] = "Yes"; ids[0] = 6;
        labels[1] = "No"; ids[1] = 7;
        labels[2] = "Cancel"; ids[2] = 2;
        count = 3;
        break;
    case 4:
        labels[0] = "Yes"; ids[0] = 6;
        labels[1] = "No"; ids[1] = 7;
        count = 2;
        break;
    case 5:
        labels[0] = "Retry"; ids[0] = 4;
        labels[1] = "Cancel"; ids[1] = 2;
        count = 2;
        break;
    default:
        labels[0] = "OK"; ids[0] = 1;
        count = 1;
        break;
    }
    return w32_message_box_buttons(text, caption, labels, ids, count,
                                   (int)((type >> 4) & 0xF));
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
