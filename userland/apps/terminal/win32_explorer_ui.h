#pragma once
// Win32 runtime: remaining USER32 / GDI32 surface plus UxTheme and
// dwmapi, for shell programs. Included after win32_notepad.h, so
// the window model, DCs and drawing helpers are all available.
// Same rule as the other explorer batches: real behaviour within
// the model, or the Windows error code, never a fake success.
// Known model limits are noted at each function (single 96-DPI
// display, no compositor alpha/thumbnail surface). UxTheme
// draws real .msstyles parts when a theme is loaded (the
// `theme` shell command); without one it falls back to the
// flat Aero palette, part by part.

#define W32_E_INVALIDARG ((w32_hresult)0x80070057u)
#define W32_E_OUTOFMEMORY ((w32_hresult)0x8007000Eu)
#define W32_E_PROP_ID_UNSUPPORTED ((w32_hresult)0x80070490u)

// ---- per-window / per-DC state owned by this layer -----------------
// Layered-window / DWM glass state lives in win32_compositor.h
// (w32_layered), next to the surface blending that consumes it.
static int w32_dwm_attrs[W32_MAX_WINDOWS][40];
static unsigned char w32_dwm_attr_set[W32_MAX_WINDOWS][40];
static int w32_display_affinity[W32_MAX_WINDOWS];
static w32_u32 w32_context_help_id[W32_MAX_WINDOWS];
static void* w32_window_rgn[W32_MAX_WINDOWS]; // owned region or NULL
static char w32_window_theme_app[W32_MAX_WINDOWS][64];
static char w32_window_theme_sub[W32_MAX_WINDOWS][64];
static int w32_dc_text_align[W32_MAX_DC];   // TA_* bits, 0 = default
static int w32_dc_stretch_mode[W32_MAX_DC]; // 0 = default (COLORONCOLOR)
static int w32_process_dpi_aware = 1; // matches the -4 context below
static void* w32_thread_dpi_context = (void*)(unsigned long)-4;
static int w32_theme_active = 1;
static w32_u32 w32_theme_app_props = 7; // STAP_ALLOW_* all
static long w32_last_input_ms;

static struct W32Window* w32_ui_win(void* hwnd) {
    return w32_win(w32_index_of(hwnd));
}
static int w32_ui_bad_hwnd(void) {
    w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
    return 0;
}

// ---- USER32: window identity / text --------------------------------
static W32_API int w32_IsTopLevelWindow(void* hwnd) {
    struct W32Window* win = w32_ui_win(hwnd);
    return win && win->parent < 0;
}
static W32_API int w32_InternalGetWindowText(void* hwnd,
                                             unsigned short* buffer,
                                             int capacity) {
    // Like GetWindowTextW but reads the stored text directly
    // instead of sending WM_GETTEXT; our store is that text.
    if (!w32_ui_win(hwnd)) return w32_ui_bad_hwnd();
    if (!buffer || capacity <= 0) {
        w32_last_error = 87;
        return 0;
    }
    return w32_GetWindowTextW(hwnd, buffer, capacity);
}
static W32_API int w32_IsChild(void* parent, void* child) {
    int p = w32_index_of(parent);
    struct W32Window* win = w32_ui_win(child);
    if (p < 0 || !win) return 0;
    while (win && win->parent >= 0) {
        if (win->parent == p) return 1;
        win = w32_win(win->parent);
    }
    return 0;
}
static W32_API int w32_IsWindowUnicode(void* hwnd) {
    return w32_ui_win(hwnd) != (struct W32Window*)0;
}
static W32_API int w32_IsHungAppWindow(void* hwnd) {
    (void)hwnd;
    return 0; // one thread; a hung window would hang the caller
}
static W32_API int w32_GetClassNameW(void* hwnd, unsigned short* buffer,
                                     int capacity) {
    struct W32Window* win = w32_ui_win(hwnd);
    if (!win) return w32_ui_bad_hwnd();
    if (!buffer || capacity <= 0) return 0;
    int total = w32_copy_to_wstr(buffer, capacity, win->class_name);
    return total < capacity ? total : capacity - 1;
}
static W32_API w32_u32 w32_RealGetWindowClassW(void* hwnd,
                                               unsigned short* buffer,
                                               w32_u32 capacity) {
    int n = w32_GetClassNameW(hwnd, buffer, (int)capacity);
    return n > 0 ? (w32_u32)n : 0;
}
static W32_API w32_u32 w32_GetWindowModuleFileNameW(
    void* hwnd, unsigned short* buffer, w32_u32 capacity) {
    if (!w32_ui_win(hwnd)) return (w32_u32)w32_ui_bad_hwnd();
    if (!buffer || capacity == 0) return 0;
    int total = w32_copy_to_wstr(buffer, (int)capacity, w32_exe_path);
    return (w32_u32)(total < (int)capacity ? total : (int)capacity - 1);
}
struct W32WindowInfo {
    w32_u32 size;
    struct W32Rect window_rect, client_rect;
    w32_u32 style, ex_style, window_status;
    w32_u32 cx_borders, cy_borders;
    unsigned short atom;
    unsigned short creator_version;
};
static W32_API int w32_GetWindowInfo(void* hwnd,
                                     struct W32WindowInfo* info) {
    struct W32Window* win = w32_ui_win(hwnd);
    if (!win) return w32_ui_bad_hwnd();
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    w32_GetWindowRect(hwnd, &info->window_rect);
    w32_GetClientRect(hwnd, &info->client_rect);
    info->style = win->style;
    info->ex_style = win->ex_style;
    info->window_status = w32_top_index == w32_index_of(hwnd) ? 1 : 0;
    info->cx_borders = win->parent < 0 ? W32_BORDER : 0;
    info->cy_borders = win->parent < 0 ? W32_BORDER : 0;
    info->atom = 0;
    info->creator_version = 0;
    return 1;
}
struct W32GuiThreadInfo {
    w32_u32 size, flags;
    void *active, *focus, *capture, *menu_owner, *move_size, *caret;
    struct W32Rect caret_rect;
};
static W32_API int w32_GetGUIThreadInfo(w32_u32 thread,
                                        struct W32GuiThreadInfo* info) {
    (void)thread; // single GUI thread
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    info->flags = 0;
    info->active = w32_top_index >= 0 ? w32_hwnd_of(w32_top_index)
                                      : (void*)0;
    info->focus = w32_focus_index >= 0 ? w32_hwnd_of(w32_focus_index)
                                       : (void*)0;
    info->capture = w32_capture_index >= 0
                        ? w32_hwnd_of(w32_capture_index)
                        : (void*)0;
    info->menu_owner = w32_menu_owner >= 0 ? w32_hwnd_of(w32_menu_owner)
                                           : (void*)0;
    info->move_size = w32_drag_window >= 0 ? w32_hwnd_of(w32_drag_window)
                                           : (void*)0;
    info->caret = w32_caret_window >= 0 ? w32_hwnd_of(w32_caret_window)
                                        : (void*)0;
    info->caret_rect.left = w32_caret_x;
    info->caret_rect.top = w32_caret_y;
    info->caret_rect.right = w32_caret_x + w32_caret_w;
    info->caret_rect.bottom = w32_caret_y + w32_caret_h;
    return 1;
}
static W32_API w32_u32 w32_GetWindowContextHelpId(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return (w32_u32)w32_ui_bad_hwnd();
    return w32_context_help_id[index];
}
static W32_API int w32_SetWindowContextHelpId(void* hwnd, w32_u32 id) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    w32_context_help_id[index] = id;
    return 1;
}
static W32_API int w32_GetWindowDisplayAffinity(void* hwnd,
                                                w32_u32* affinity) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    if (!affinity) {
        w32_last_error = 87;
        return 0;
    }
    *affinity = (w32_u32)w32_display_affinity[index];
    return 1;
}
static W32_API int w32_SetWindowDisplayAffinity(void* hwnd,
                                                w32_u32 affinity) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    if (affinity > 0x11) { // WDA_NONE / MONITOR / EXCLUDEFROMCAPTURE
        w32_last_error = 87;
        return 0;
    }
    // Recorded; capture exclusion is not enforced by the frame.
    w32_display_affinity[index] = (int)affinity;
    return 1;
}

// ---- USER32: Z-order walk / hit testing ---------------------------
static W32_API void* w32_GetWindow(void* hwnd, w32_u32 command) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) {
        w32_ui_bad_hwnd();
        return (void*)0;
    }
    int siblings[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(win->parent, siblings);
    int pos = -1;
    for (int i = 0; i < count; ++i)
        if (siblings[i] == index) pos = i;
    switch (command) {
    case 0: // GW_HWNDFIRST (front-most sibling)
        return count ? w32_hwnd_of(siblings[count - 1]) : (void*)0;
    case 1: // GW_HWNDLAST
        return count ? w32_hwnd_of(siblings[0]) : (void*)0;
    case 2: // GW_HWNDNEXT (behind)
        return pos > 0 ? w32_hwnd_of(siblings[pos - 1]) : (void*)0;
    case 3: // GW_HWNDPREV (in front)
        return pos >= 0 && pos + 1 < count
                   ? w32_hwnd_of(siblings[pos + 1])
                   : (void*)0;
    case 4: // GW_OWNER
        return win->owner >= 0 ? w32_hwnd_of(win->owner) : (void*)0;
    case 5: { // GW_CHILD (front-most child)
        int kids[W32_MAX_WINDOWS];
        int n = w32_sorted_siblings(index, kids);
        return n ? w32_hwnd_of(kids[n - 1]) : (void*)0;
    }
    case 6: // GW_ENABLEDPOPUP: first enabled owned popup, else self
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            struct W32Window* w = w32_win(i);
            if (w && w->parent < 0 && w->owner == index && w->enabled &&
                w->visible)
                return w32_hwnd_of(i);
        }
        return hwnd;
    default:
        w32_last_error = 87;
        return (void*)0;
    }
}
static int w32_ui_point_in_window(int index, int x, int y) {
    struct W32Rect r;
    if (!w32_GetWindowRect(w32_hwnd_of(index), &r)) return 0;
    return x >= r.left && x < r.right && y >= r.top && y < r.bottom;
}
static W32_API void* w32_ChildWindowFromPoint(void* parent,
                                              struct W32Point point) {
    int p = w32_index_of(parent);
    struct W32Window* win = w32_win(p);
    if (!win) return (void*)0;
    // point is in parent client coords; child rects are too.
    int kids[W32_MAX_WINDOWS];
    int n = w32_sorted_siblings(p, kids);
    for (int i = n - 1; i >= 0; --i) {
        struct W32Window* kid = &w32_windows[kids[i]];
        if (!kid->visible) continue;
        if (point.x >= kid->x && point.x < kid->x + kid->w &&
            point.y >= kid->y && point.y < kid->y + kid->h)
            return w32_hwnd_of(kids[i]);
    }
    return parent;
}
static W32_API void* w32_WindowFromPoint(struct W32Point point) {
    int tops[W32_MAX_WINDOWS];
    int n = w32_sorted_siblings(-1, tops);
    for (int i = n - 1; i >= 0; --i) {
        struct W32Window* top = &w32_windows[tops[i]];
        if (!w32_window_shown(top)) continue;
        if (!w32_ui_point_in_window(tops[i], point.x, point.y))
            continue;
        int ox, oy;
        w32_window_client_origin(tops[i], &ox, &oy);
        struct W32Point client = {point.x - ox, point.y - oy};
        void* child = w32_ChildWindowFromPoint(w32_hwnd_of(tops[i]),
                                               client);
        return child ? child : w32_hwnd_of(tops[i]);
    }
    return (void*)0;
}

// ---- USER32: layered windows ---------------------------------------
static W32_API int w32_SetLayeredWindowAttributes(void* hwnd,
                                                  w32_u32 key_color,
                                                  unsigned char alpha,
                                                  w32_u32 flags) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return w32_ui_bad_hwnd();
    if (!(win->ex_style & 0x00080000u)) { // WS_EX_LAYERED
        w32_last_error = 87;
        return 0;
    }
    if (flags & ~3u) {
        w32_last_error = 87;
        return 0;
    }
    // The compositor blends constant alpha and colour-key over
    // the backdrop on the next composite.
    w32_layered[index].set = 1;
    w32_layered[index].key_color = key_color;
    w32_layered[index].alpha = alpha;
    w32_layered[index].flags = flags;
    w32_invalidate(index);
    return 1;
}
static W32_API int w32_GetLayeredWindowAttributes(void* hwnd,
                                                  w32_u32* key_color,
                                                  unsigned char* alpha,
                                                  w32_u32* flags) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return w32_ui_bad_hwnd();
    if (!(win->ex_style & 0x00080000u) || !w32_layered[index].set) {
        w32_last_error = 87;
        return 0;
    }
    if (key_color) *key_color = w32_layered[index].key_color;
    if (alpha) *alpha = w32_layered[index].alpha;
    if (flags) *flags = w32_layered[index].flags;
    return 1;
}
// BLENDFUNCTION as passed by pointer to UpdateLayeredWindow.
struct W32BlendFunction {
    unsigned char blend_op;    // AC_SRC_OVER
    unsigned char blend_flags; // must be 0
    unsigned char constant_alpha;
    unsigned char alpha_format; // 0 or AC_SRC_ALPHA
};
static W32_API int w32_UpdateLayeredWindow(
    void* hwnd, void* dst_dc, struct W32Point* dst_pos,
    struct W32Size* size, void* src_dc, struct W32Point* src_pos,
    w32_u32 key_color, const void* blend_ptr, w32_u32 flags) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return w32_ui_bad_hwnd();
    if (!(win->ex_style & W32_WS_EX_LAYERED)) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    if (flags & ~(W32_ULW_COLORKEY | W32_ULW_ALPHA | W32_ULW_OPAQUE)) {
        w32_last_error = 87;
        return 0;
    }
    if (dst_dc && !w32_dc_of(dst_dc)) {
        w32_last_error = 6; // ERROR_INVALID_HANDLE
        return 0;
    }
    const struct W32BlendFunction* blend =
        (const struct W32BlendFunction*)blend_ptr;
    if (flags & W32_ULW_ALPHA) {
        if (!blend || blend->blend_op != W32_AC_SRC_OVER ||
            blend->blend_flags != 0 ||
            (blend->alpha_format != 0 &&
             blend->alpha_format != W32_AC_SRC_ALPHA)) {
            w32_last_error = 87;
            return 0;
        }
    }
    struct W32LayeredState* st = &w32_layered[index];
    int old_x = win->x, old_y = win->y, old_w = win->w, old_h = win->h;
    if (!src_dc) {
        // Position/size-only update of an existing surface.
        if (!st->ulw_pixels) {
            w32_last_error = 87;
            return 0;
        }
    } else {
        struct W32DC* dc = w32_dc_of(src_dc);
        if (!dc || dc->bitmap < 0 ||
            !w32_gdi[dc->bitmap].pixels) {
            w32_last_error = 6;
            return 0;
        }
        struct W32GdiObject* bmp = &w32_gdi[dc->bitmap];
        int w = size ? size->cx : bmp->width;
        int h = size ? size->cy : bmp->height;
        int sx = src_pos ? src_pos->x : 0;
        int sy = src_pos ? src_pos->y : 0;
        if (w <= 0 || h <= 0 || w > W32_FRAME_MAX_W ||
            h > W32_FRAME_MAX_H || sx < 0 || sy < 0 ||
            sx >= bmp->width || sy >= bmp->height) {
            w32_last_error = 87;
            return 0;
        }
        if (w > bmp->width - sx) w = bmp->width - sx;
        if (h > bmp->height - sy) h = bmp->height - sy;
        if (st->ulw_capacity < w * h) {
            w32_u32* pixels =
                (w32_u32*)w32_alloc(w * h * 4, 0);
            if (!pixels) {
                w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
                return 0;
            }
            st->ulw_pixels = pixels;
            st->ulw_capacity = w * h;
        }
        int per_pixel = blend &&
                        blend->alpha_format == W32_AC_SRC_ALPHA &&
                        (flags & W32_ULW_ALPHA);
        for (int y = 0; y < h; ++y) {
            // DIB sections created bottom-up store the last row
            // first (marked in the bitmap's x field).
            int src_y = bmp->x ? bmp->height - 1 - (sy + y) : sy + y;
            for (int x = 0; x < w; ++x) {
                w32_u32 p =
                    bmp->pixels[src_y * bmp->width + sx + x];
                if (per_pixel) {
                    // Source is premultiplied BGRA; store straight
                    // alpha for the compositor.
                    int a = (int)(p >> 24);
                    if (a == 0) {
                        p = 0;
                    } else if (a < 255) {
                        int r = ((int)((p >> 16) & 0xFF) * 255 + a / 2) / a;
                        int g = ((int)((p >> 8) & 0xFF) * 255 + a / 2) / a;
                        int b = ((int)(p & 0xFF) * 255 + a / 2) / a;
                        if (r > 255) r = 255;
                        if (g > 255) g = 255;
                        if (b > 255) b = 255;
                        p = w32_rgba(r, g, b, a);
                    }
                } else {
                    p |= 0xFF000000u;
                }
                st->ulw_pixels[y * w + x] = p;
            }
        }
        st->ulw_width = w;
        st->ulw_height = h;
        st->ulw_alpha = blend ? blend->constant_alpha : 255;
        st->ulw_per_pixel = per_pixel;
        st->ulw_flags = flags;
        st->ulw_key_color = key_color;
        if (size) { win->w = w; win->h = h; }
    }
    if (dst_pos) { win->x = dst_pos->x; win->y = dst_pos->y; }
    if (win->x != old_x || win->y != old_y || win->w != old_w ||
        win->h != old_h)
        w32_notify_rect_changed(index, old_x, old_y, old_w, old_h);
    if (!w32_win(index)) return 1; // handler destroyed it
    w32_invalidate(index);
    w32_present_full();
    return 1;
}
struct W32UpdateLayeredWindowInfo {
    w32_u32 size;
    void* dst_dc;
    struct W32Point* dst_pos;
    struct W32Size* size_ptr;
    void* src_dc;
    struct W32Point* src_pos;
    w32_u32 key_color;
    const void* blend;
    w32_u32 flags;
    const struct W32Rect* dirty;
};
static W32_API int w32_UpdateLayeredWindowIndirect(
    void* hwnd, const struct W32UpdateLayeredWindowInfo* info) {
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    return w32_UpdateLayeredWindow(hwnd, info->dst_dc, info->dst_pos,
                                   info->size_ptr, info->src_dc,
                                   info->src_pos, info->key_color,
                                   info->blend, info->flags);
}
static W32_API int w32_SetWindowRgn(void* hwnd, void* region,
                                    int redraw) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    if (region && w32_gdi_index(region, W32_GDI_REGION) < 0) {
        w32_last_error = 1402; // ERROR_INVALID_CURSOR_HANDLE-ish
        return 0;
    }
    if (w32_window_rgn[index]) w32_DeleteObject(w32_window_rgn[index]);
    w32_window_rgn[index] = region; // ownership transfers, as Windows
    if (redraw) w32_invalidate(index);
    return 1;
}
static W32_API int w32_GetWindowRgn(void* hwnd, void* region) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    int dst = w32_gdi_index(region, W32_GDI_REGION);
    if (dst < 0) {
        w32_last_error = 87;
        return 0; // ERROR
    }
    void* src_handle = w32_window_rgn[index];
    if (!src_handle) {
        // No region set: the whole window rect.
        struct W32Window* win = &w32_windows[index];
        w32_gdi[dst].x = 0;
        w32_gdi[dst].y = 0;
        w32_gdi[dst].width = win->w;
        w32_gdi[dst].height = win->h;
        w32_gdi[dst].shape = 0;
        return 1; // SIMPLEREGION
    }
    int src = w32_gdi_index(src_handle, W32_GDI_REGION);
    if (src < 0) return 0;
    w32_gdi[dst].x = w32_gdi[src].x;
    w32_gdi[dst].y = w32_gdi[src].y;
    w32_gdi[dst].width = w32_gdi[src].width;
    w32_gdi[dst].height = w32_gdi[src].height;
    w32_gdi[dst].shape = w32_gdi[src].shape;
    return 1;
}

// ---- USER32: DPI (fixed 96-DPI single display) ---------------------
static W32_API int w32_IsProcessDPIAware(void) {
    return w32_process_dpi_aware;
}
static W32_API int w32_SetProcessDPIAware(void) {
    w32_process_dpi_aware = 1;
    return 1;
}
static W32_API int w32_SetProcessDpiAwarenessContext(void* context) {
    if (!context) {
        w32_last_error = 87;
        return 0;
    }
    w32_thread_dpi_context = context;
    w32_process_dpi_aware =
        (w32_i64)(unsigned long)context != -1; // DPI_AWARENESS_UNAWARE
    return 1;
}
static W32_API void* w32_GetThreadDpiAwarenessContext(void) {
    return w32_thread_dpi_context;
}
static W32_API void* w32_GetWindowDpiAwarenessContext(void* hwnd) {
    (void)hwnd;
    return w32_thread_dpi_context;
}
static W32_API void* w32_GetDpiAwarenessContextForProcess(void* process) {
    (void)process;
    return w32_thread_dpi_context;
}
static W32_API int w32_AreDpiAwarenessContextsEqual(void* a, void* b) {
    return a == b;
}
static W32_API int w32_EnableNonClientDpiScaling(void* hwnd) {
    if (!w32_ui_win(hwnd)) return w32_ui_bad_hwnd();
    return 1; // 96 DPI: non-client area is already at scale 1
}
static W32_API w32_u32 w32_GetDpiForSystem(void) { return 96; }
static W32_API w32_u32 w32_GetSystemDpiForProcess(void* process) {
    (void)process;
    return 96;
}
static W32_API int w32_GetSystemMetricsForDpi(int index, w32_u32 dpi) {
    if (dpi == 0) {
        w32_last_error = 87;
        return 0;
    }
    int value = w32_GetSystemMetrics(index);
    // Counts / booleans do not scale with DPI.
    if (index == 43 || index == 67 || index == 73 || index == 80 ||
        index == 81 || index == 82 || index == 83 || index == 84 ||
        index == 85 || index == 86 || index == 87 || index == 88 ||
        index == 89 || index == 90 || index == 91)
        return value;
    return value * (int)dpi / 96;
}
static W32_API int w32_AdjustWindowRectExForDpi(struct W32Rect* rect,
                                                w32_u32 style, int menu,
                                                w32_u32 ex_style,
                                                w32_u32 dpi) {
    (void)ex_style;
    if (!rect || dpi == 0) return 0;
    int border = W32_BORDER * (int)dpi / 96;
    int caption = W32_CAPTION * (int)dpi / 96;
    if (style & 0x00C00000u) { // WS_CAPTION
        rect->left -= border;
        rect->right += border;
        rect->top -= caption + (menu ? W32_MENUBAR_H * (int)dpi / 96 : 0);
        rect->bottom += border;
    } else if (style & 0x00800000u) { // WS_BORDER
        rect->left -= 1;
        rect->top -= 1;
        rect->right += 1;
        rect->bottom += 1;
    }
    return 1;
}
static W32_API int w32_SystemParametersInfoForDpi(w32_u32 action,
                                                  w32_u32 param,
                                                  void* data,
                                                  w32_u32 win_ini,
                                                  w32_u32 dpi) {
    (void)dpi; // values are already at 96 DPI
    return w32_SystemParametersInfoA(action, param, data, win_ini);
}

// ---- USER32: monitors (one display, handle matches
// MonitorFromWindow's 0x10001) --------------------------------------
#define W32_MONITOR_HANDLE ((void*)(unsigned long)0x10001)
static int w32_ui_point_on_screen(int x, int y) {
    w32_probe_screen();
    return x >= 0 && y >= 0 && x < w32_screen_w && y < w32_screen_h;
}
static W32_API void* w32_MonitorFromPoint(struct W32Point point,
                                          w32_u32 flags) {
    if (w32_ui_point_on_screen(point.x, point.y))
        return W32_MONITOR_HANDLE;
    // MONITOR_DEFAULTTONULL = 0; NEAREST/PRIMARY fall back to the
    // one display.
    return flags == 0 ? (void*)0 : W32_MONITOR_HANDLE;
}
static W32_API void* w32_MonitorFromRect(const struct W32Rect* rect,
                                         w32_u32 flags) {
    if (!rect) return flags == 0 ? (void*)0 : W32_MONITOR_HANDLE;
    w32_probe_screen();
    int intersects = rect->left < w32_screen_w && rect->right > 0 &&
                     rect->top < w32_screen_h && rect->bottom > 0;
    if (intersects) return W32_MONITOR_HANDLE;
    return flags == 0 ? (void*)0 : W32_MONITOR_HANDLE;
}
struct W32UiMonitorInfo {
    w32_u32 size;
    struct W32Rect monitor, work;
    w32_u32 flags;
};
static int w32_ui_monitor_info(void* monitor, void* info, int wide) {
    if (monitor != W32_MONITOR_HANDLE || !info) {
        w32_last_error = 1461; // ERROR_INVALID_MONITOR_HANDLE
        return 0;
    }
    struct W32UiMonitorInfo* mi = (struct W32UiMonitorInfo*)info;
    if (mi->size < sizeof(*mi)) {
        w32_last_error = 87;
        return 0;
    }
    w32_probe_screen();
    mi->monitor.left = 0;
    mi->monitor.top = 0;
    mi->monitor.right = w32_screen_w;
    mi->monitor.bottom = w32_screen_h;
    mi->work.left = 0;
    mi->work.top = 0;
    mi->work.right = w32_work_width();
    mi->work.bottom = w32_work_height();
    mi->flags = 1; // MONITORINFOF_PRIMARY
    if (mi->size >= sizeof(*mi) + 32 * (wide ? 2 : 1)) {
        const char* name = "\\\\.\\DISPLAY1";
        if (wide) {
            w32_copy_to_wstr((unsigned short*)((char*)info + sizeof(*mi)),
                             32, name);
        } else {
            w32_copy_str((char*)info + sizeof(*mi), 32, name);
        }
    }
    return 1;
}
static W32_API int w32_GetMonitorInfoA(void* monitor, void* info) {
    return w32_ui_monitor_info(monitor, info, 0);
}

// ---- USER32: mouse tracking / hot keys -----------------------------
struct W32TrackMouseEvent {
    w32_u32 size, flags; // TME_HOVER 1 / LEAVE 2 / QUERY 0x40000000 /
                         // CANCEL 0x80000000
    void* hwnd;
    w32_u32 hover_time;
};
static struct W32TrackMouseEvent w32_track_mouse;
static W32_API int w32_TrackMouseEvent(struct W32TrackMouseEvent* event) {
    if (!event || event->size < sizeof(*event)) {
        w32_last_error = 87;
        return 0;
    }
    if (event->flags & 0x40000000u) { // TME_QUERY
        *event = w32_track_mouse;
        event->size = sizeof(*event);
        return 1;
    }
    int index = w32_index_of(event->hwnd);
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    if (event->flags & 0x80000000u) { // TME_CANCEL
        if (w32_track_mouse.hwnd == event->hwnd) {
            w32_track_mouse.flags &= ~(event->flags & 3u);
            if (!(w32_track_mouse.flags & 3u))
                w32_track_mouse.hwnd = (void*)0;
        }
        return 1;
    }
    w32_track_mouse = *event;
    // If the pointer is already outside, Windows posts
    // WM_MOUSELEAVE straight away. Leave/hover on later movement
    // needs an input hook this layer does not have (noted limit):
    // the request is recorded and queryable, delivery is not.
    if ((event->flags & 2u) &&
        !w32_ui_point_in_window(index, w32_mouse_x, w32_mouse_y)) {
        w32_post(index, 0x02A3, 0, 0); // WM_MOUSELEAVE
        w32_track_mouse.hwnd = (void*)0;
        w32_track_mouse.flags = 0;
    }
    return 1;
}
#define W32_MAX_HOTKEYS 32
struct W32HotKey {
    int used;
    int window_index; // -1 = thread hot key
    int id;
    w32_u32 modifiers, vk;
};
static struct W32HotKey w32_hotkeys[W32_MAX_HOTKEYS];
static W32_API int w32_RegisterHotKey(void* hwnd, int id,
                                      w32_u32 modifiers, w32_u32 vk) {
    int index = hwnd ? w32_index_of(hwnd) : -1;
    if (hwnd && !w32_win(index)) return w32_ui_bad_hwnd();
    if (vk == 0) {
        w32_last_error = 87;
        return 0;
    }
    // Registration and conflicts are real; WM_HOTKEY delivery
    // needs global key capture the desktop does not offer yet.
    for (int i = 0; i < W32_MAX_HOTKEYS; ++i) {
        if (!w32_hotkeys[i].used) continue;
        if (w32_hotkeys[i].window_index == index &&
            w32_hotkeys[i].id == id) {
            w32_last_error = 1409; // ERROR_HOTKEY_ALREADY_REGISTERED
            return 0;
        }
        if (!(modifiers & 0x4000u) && // MOD_NOREPEAT aside, the
            w32_hotkeys[i].modifiers == modifiers && // combo itself
            w32_hotkeys[i].vk == vk) {               // is taken
            w32_last_error = 1409;
            return 0;
        }
    }
    for (int i = 0; i < W32_MAX_HOTKEYS; ++i) {
        if (w32_hotkeys[i].used) continue;
        w32_hotkeys[i].used = 1;
        w32_hotkeys[i].window_index = index;
        w32_hotkeys[i].id = id;
        w32_hotkeys[i].modifiers = modifiers;
        w32_hotkeys[i].vk = vk;
        return 1;
    }
    w32_last_error = 8;
    return 0;
}
static W32_API int w32_UnregisterHotKey(void* hwnd, int id) {
    int index = hwnd ? w32_index_of(hwnd) : -1;
    for (int i = 0; i < W32_MAX_HOTKEYS; ++i) {
        if (w32_hotkeys[i].used &&
            w32_hotkeys[i].window_index == index &&
            w32_hotkeys[i].id == id) {
            w32_hotkeys[i].used = 0;
            return 1;
        }
    }
    w32_last_error = 1419; // ERROR_HOTKEY_NOT_REGISTERED
    return 0;
}

// ---- USER32: window properties -------------------------------------
#define W32_MAX_PROPS 128
struct W32Prop {
    int used;
    int window_index;
    w32_u32 atom; // nonzero when the name was an atom
    char name[64];
    void* data;
};
static struct W32Prop w32_props[W32_MAX_PROPS];
static int w32_ui_prop_slot(int window, const char* name, w32_u32 atom,
                            int create) {
    int free_slot = -1;
    for (int i = 0; i < W32_MAX_PROPS; ++i) {
        if (!w32_props[i].used) {
            if (free_slot < 0) free_slot = i;
            continue;
        }
        if (w32_props[i].window_index != window) continue;
        if (atom ? w32_props[i].atom == atom
                 : !w32_props[i].atom &&
                       w32_streq_ci(w32_props[i].name, name))
            return i;
    }
    if (!create || free_slot < 0) return -1;
    struct W32Prop* prop = &w32_props[free_slot];
    prop->used = 1;
    prop->window_index = window;
    prop->atom = atom;
    w32_copy_str(prop->name, sizeof(prop->name), name ? name : "");
    prop->data = (void*)0;
    return free_slot;
}
static int w32_ui_prop_key(const void* name, char* narrow, int cap,
                           w32_u32* atom, int wide) {
    unsigned long v = (unsigned long)name;
    if (v == 0) return 0;
    if (v < 0x10000) {
        *atom = (w32_u32)v;
        narrow[0] = '\0';
        return 1;
    }
    *atom = 0;
    if (wide)
        w32_copy_wstr(narrow, cap, (const unsigned short*)name);
    else
        w32_copy_str(narrow, cap, (const char*)name);
    return narrow[0] != '\0';
}
static void* w32_ui_get_prop(void* hwnd, const void* name, int wide) {
    int index = w32_index_of(hwnd);
    char narrow[64];
    w32_u32 atom;
    if (!w32_win(index) ||
        !w32_ui_prop_key(name, narrow, sizeof(narrow), &atom, wide)) {
        w32_last_error = 87;
        return (void*)0;
    }
    int slot = w32_ui_prop_slot(index, narrow, atom, 0);
    { static int n; if (n++ < 40) {
        print("win32 trace: GetProp class=");
        print(w32_windows[index].class_name);
        print(" name="); print(narrow);
        print(" found="); w32_trace_int(slot >= 0); print("\n"); } }
    if (slot < 0) {
        w32_last_error = 2; // ERROR_FILE_NOT_FOUND
        return (void*)0;
    }
    return w32_props[slot].data;
}
static int w32_ui_set_prop(void* hwnd, const void* name, void* data,
                           int wide) {
    int index = w32_index_of(hwnd);
    char narrow[64];
    w32_u32 atom;
    if (!w32_win(index)) return w32_ui_bad_hwnd();
    if (!w32_ui_prop_key(name, narrow, sizeof(narrow), &atom, wide)) {
        w32_last_error = 87;
        return 0;
    }
    int slot = w32_ui_prop_slot(index, narrow, atom, 1);
    if (slot < 0) {
        w32_last_error = 8;
        return 0;
    }
    w32_props[slot].data = data;
    { static int n; if (n++ < 40) {
        print("win32 trace: SetProp class=");
        print(w32_windows[index].class_name);
        print(" name="); print(narrow); print("\n"); } }
    return 1;
}
static void* w32_ui_remove_prop(void* hwnd, const void* name, int wide) {
    int index = w32_index_of(hwnd);
    char narrow[64];
    w32_u32 atom;
    if (!w32_win(index) ||
        !w32_ui_prop_key(name, narrow, sizeof(narrow), &atom, wide))
        return (void*)0;
    int slot = w32_ui_prop_slot(index, narrow, atom, 0);
    if (slot < 0) return (void*)0;
    void* data = w32_props[slot].data;
    w32_props[slot].used = 0;
    return data;
}
static W32_API void* w32_GetPropW(void* hwnd, const unsigned short* name) {
    return w32_ui_get_prop(hwnd, name, 1);
}
static W32_API void* w32_GetPropA(void* hwnd, const char* name) {
    return w32_ui_get_prop(hwnd, name, 0);
}
static W32_API int w32_SetPropW(void* hwnd, const unsigned short* name,
                                void* data) {
    return w32_ui_set_prop(hwnd, name, data, 1);
}
static W32_API int w32_SetPropA(void* hwnd, const char* name,
                                void* data) {
    return w32_ui_set_prop(hwnd, name, data, 0);
}
static W32_API void* w32_RemovePropW(void* hwnd,
                                     const unsigned short* name) {
    return w32_ui_remove_prop(hwnd, name, 1);
}
static W32_API void* w32_RemovePropA(void* hwnd, const char* name) {
    return w32_ui_remove_prop(hwnd, name, 0);
}
typedef int (*W32PropEnumProcW)(void*, const unsigned short*, void*,
                                w32_i64) __attribute__((ms_abi));
typedef int (*W32PropEnumProcA)(void*, const char*, void*, w32_i64)
    __attribute__((ms_abi));
static W32_API int w32_EnumPropsExW(void* hwnd, W32PropEnumProcW proc,
                                    w32_i64 param) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || !proc) return -1;
    int count = 0;
    for (int i = 0; i < W32_MAX_PROPS; ++i) {
        if (!w32_props[i].used || w32_props[i].window_index != index)
            continue;
        unsigned short wide[64];
        const unsigned short* name;
        if (w32_props[i].atom) {
            name = (const unsigned short*)(unsigned long)w32_props[i].atom;
        } else {
            w32_copy_to_wstr(wide, 64, w32_props[i].name);
            name = wide;
        }
        ++count;
        if (!proc(hwnd, name, w32_props[i].data, param)) break;
    }
    return count;
}
static W32_API int w32_EnumPropsExA(void* hwnd, W32PropEnumProcA proc,
                                    w32_i64 param) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || !proc) return -1;
    int count = 0;
    for (int i = 0; i < W32_MAX_PROPS; ++i) {
        if (!w32_props[i].used || w32_props[i].window_index != index)
            continue;
        const char* name = w32_props[i].atom
                               ? (const char*)(unsigned long)
                                     w32_props[i].atom
                               : w32_props[i].name;
        ++count;
        if (!proc(hwnd, name, w32_props[i].data, param)) break;
    }
    return count;
}

// Plain EnumProps callbacks take three arguments; adapt them to
// the Ex form with a zero parameter. The runtime is cooperative
// and single-threaded here, so the current callback can be held
// in file-scope variables for the duration of the enumeration.
typedef int (*W32PropEnumProcPlainW)(void*, const unsigned short*,
                                     void*) __attribute__((ms_abi));
typedef int (*W32PropEnumProcPlainA)(void*, const char*, void*)
    __attribute__((ms_abi));
static W32PropEnumProcPlainW w32_enum_props_plain_w;
static W32PropEnumProcPlainA w32_enum_props_plain_a;
static int __attribute__((ms_abi)) w32_enum_props_adapter_w(
    void* hwnd, const unsigned short* name, void* data,
    w32_i64 param) {
    (void)param;
    return w32_enum_props_plain_w(hwnd, name, data);
}
static int __attribute__((ms_abi)) w32_enum_props_adapter_a(
    void* hwnd, const char* name, void* data, w32_i64 param) {
    (void)param;
    return w32_enum_props_plain_a(hwnd, name, data);
}
static W32_API int w32_EnumPropsW(void* hwnd,
                                  W32PropEnumProcPlainW proc) {
    if (!proc) return -1;
    w32_enum_props_plain_w = proc;
    int result = w32_EnumPropsExW(hwnd, w32_enum_props_adapter_w, 0);
    w32_enum_props_plain_w = (W32PropEnumProcPlainW)0;
    return result;
}
static W32_API int w32_EnumPropsA(void* hwnd,
                                  W32PropEnumProcPlainA proc) {
    if (!proc) return -1;
    w32_enum_props_plain_a = proc;
    int result = w32_EnumPropsExA(hwnd, w32_enum_props_adapter_a, 0);
    w32_enum_props_plain_a = (W32PropEnumProcPlainA)0;
    return result;
}

// ---- USER32: icons and cursors -------------------------------------
// LoadIcon/LoadCursor hand out 0x20000+id / 0x10000+id shared
// handles; copied/created icons live in this table (0x40000+slot).
#define W32_MAX_ICONS 32
struct W32Icon {
    int used;
    int is_cursor;
    w32_u32 stock_id; // shared-icon id, 0 when bitmap-backed
    int width, height;
    int hotspot_x, hotspot_y;
    void* color_bitmap; // owned GDI bitmap or NULL (generic glyph)
    void* mask_bitmap;
};
static struct W32Icon w32_icons[W32_MAX_ICONS];
static struct W32Icon* w32_ui_icon_of(void* handle, int* stock_id) {
    unsigned long v = (unsigned long)handle;
    if (stock_id) *stock_id = -1;
    if (v >= 0x40001 && v < 0x40001 + W32_MAX_ICONS) {
        struct W32Icon* icon = &w32_icons[v - 0x40001];
        return icon->used ? icon : (struct W32Icon*)0;
    }
    if (stock_id && v >= 0x10000 && v < 0x30000)
        *stock_id = (int)(v & 0xFFFF);
    return (struct W32Icon*)0;
}
static void* w32_ui_icon_new(int is_cursor, w32_u32 stock_id, int w,
                             int h) {
    for (int i = 0; i < W32_MAX_ICONS; ++i) {
        if (w32_icons[i].used) continue;
        struct W32Icon* icon = &w32_icons[i];
        icon->used = 1;
        icon->is_cursor = is_cursor;
        icon->stock_id = stock_id;
        icon->width = w > 0 ? w : 32;
        icon->height = h > 0 ? h : 32;
        icon->hotspot_x = 0;
        icon->hotspot_y = 0;
        icon->color_bitmap = (void*)0;
        icon->mask_bitmap = (void*)0;
        return (void*)(unsigned long)(0x40001 + i);
    }
    w32_last_error = 8;
    return (void*)0;
}
static void* w32_ui_copy_icon(void* handle, int is_cursor) {
    int stock_id;
    struct W32Icon* src = w32_ui_icon_of(handle, &stock_id);
    if (!src && stock_id < 0) {
        w32_last_error = 1402; // ERROR_INVALID_CURSOR_HANDLE
        return (void*)0;
    }
    void* copy = w32_ui_icon_new(is_cursor,
                                 src ? src->stock_id : (w32_u32)stock_id,
                                 src ? src->width : 32,
                                 src ? src->height : 32);
    if (!copy) return (void*)0;
    struct W32Icon* dst = w32_ui_icon_of(copy, (int*)0);
    if (src) {
        dst->hotspot_x = src->hotspot_x;
        dst->hotspot_y = src->hotspot_y;
        // Bitmaps are shared with the source; DestroyIcon only
        // frees bitmaps of icons that own them outright, tracked
        // by clearing the source slot is overkill here: copies
        // keep NULL bitmaps and draw from the source dimensions.
        if (src->color_bitmap) {
            int bi = w32_gdi_index(src->color_bitmap, W32_GDI_BITMAP);
            if (bi >= 0 && w32_gdi[bi].pixels) {
                dst->color_bitmap = w32_CreateBitmap(
                    w32_gdi[bi].width, w32_gdi[bi].height, 1, 32,
                    w32_gdi[bi].pixels);
                int di = w32_gdi_index(dst->color_bitmap,
                                       W32_GDI_BITMAP);
                if (di >= 0)
                    for (int p = 0;
                         p < w32_gdi[bi].width * w32_gdi[bi].height; ++p)
                        w32_gdi[di].pixels[p] = w32_gdi[bi].pixels[p];
            }
        }
    }
    return copy;
}
static W32_API void* w32_CopyIcon(void* icon) {
    return w32_ui_copy_icon(icon, 0);
}
static W32_API void* w32_CopyCursor(void* cursor) {
    return w32_ui_copy_icon(cursor, 1);
}
static int w32_ui_destroy_icon(void* handle) {
    struct W32Icon* icon = w32_ui_icon_of(handle, (int*)0);
    if (!icon) {
        // Shared (LoadIcon/LoadCursor) icons must not be destroyed.
        w32_last_error = 1402;
        return 0;
    }
    if (icon->color_bitmap) w32_DeleteObject(icon->color_bitmap);
    if (icon->mask_bitmap) w32_DeleteObject(icon->mask_bitmap);
    icon->used = 0;
    icon->color_bitmap = (void*)0;
    icon->mask_bitmap = (void*)0;
    return 1;
}
static W32_API int w32_DestroyIcon(void* icon) {
    return w32_ui_destroy_icon(icon);
}
static W32_API int w32_DestroyCursor(void* cursor) {
    return w32_ui_destroy_icon(cursor);
}
struct W32IconInfo {
    int is_icon;
    w32_u32 hotspot_x, hotspot_y;
    void* mask_bitmap;
    void* color_bitmap;
};
static void w32_ui_draw_generic_icon(struct W32Canvas* c, int x, int y,
                                     int w, int h) {
    // The same folder-like glyph the frame uses for a window icon,
    // scaled to the requested box.
    int tab_w = w * 2 / 5, tab_h = h / 6 > 1 ? h / 6 : 1;
    w32_fill_rect(c, x, y, tab_w, tab_h, w32_rgb(120, 175, 165));
    w32_fill_rect(c, x, y + tab_h, w, h - tab_h,
                  w32_rgb(205, 220, 235));
    w32_frame_rect(c, x, y + tab_h, w, h - tab_h, w32_rgb(90, 110, 130));
    w32_fill_rect(c, x + w / 8, y + h / 2, w * 3 / 4,
                  h / 8 > 1 ? h / 8 : 1, w32_rgb(220, 228, 238));
}
static W32_API int w32_GetIconInfo(void* handle,
                                   struct W32IconInfo* info) {
    if (!info) {
        w32_last_error = 87;
        return 0;
    }
    int stock_id;
    struct W32Icon* icon = w32_ui_icon_of(handle, &stock_id);
    if (!icon && stock_id < 0) {
        w32_last_error = 1402;
        return 0;
    }
    int w = icon ? icon->width : 32;
    int h = icon ? icon->height : 32;
    info->is_icon = icon ? !icon->is_cursor : 1;
    info->hotspot_x = icon ? (w32_u32)icon->hotspot_x : 0;
    info->hotspot_y = icon ? (w32_u32)icon->hotspot_y : 0;
    // Caller owns (and deletes) both bitmaps, as on Windows.
    info->color_bitmap = w32_CreateBitmap(w, h, 1, 32, (const void*)0);
    info->mask_bitmap = w32_CreateBitmap(w, h, 1, 32, (const void*)0);
    if (!info->color_bitmap || !info->mask_bitmap) {
        if (info->color_bitmap) w32_DeleteObject(info->color_bitmap);
        if (info->mask_bitmap) w32_DeleteObject(info->mask_bitmap);
        w32_last_error = 8;
        return 0;
    }
    int ci = w32_gdi_index(info->color_bitmap, W32_GDI_BITMAP);
    if (icon && icon->color_bitmap) {
        int si = w32_gdi_index(icon->color_bitmap, W32_GDI_BITMAP);
        if (ci >= 0 && si >= 0 && w32_gdi[si].pixels) {
            int sw = w32_gdi[si].width, sh = w32_gdi[si].height;
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i)
                    w32_gdi[ci].pixels[j * w + i] =
                        w32_gdi[si].pixels[(j * sh / h) * sw +
                                           i * sw / w];
        }
    } else if (ci >= 0) {
        struct W32Canvas c;
        c.pixels = w32_gdi[ci].pixels;
        c.width = w;
        c.height = h;
        c.stride = w;
        c.origin_x = 0;
        c.origin_y = 0;
        c.clip_x0 = 0;
        c.clip_y0 = 0;
        c.clip_x1 = w;
        c.clip_y1 = h;
        w32_ui_draw_generic_icon(&c, 0, 0, w, h);
    }
    // Mask stays all-zero = fully opaque in this model.
    return 1;
}
static W32_API void* w32_CreateIconIndirect(
    const struct W32IconInfo* info) {
    W32_PAINT_TRACE("CreateIconIndirect", 0, 0, 0, 0, 0);
    if (!info) {
        w32_last_error = 87;
        return (void*)0;
    }
    int w = 32, h = 32;
    int bi = w32_gdi_index(info->color_bitmap, W32_GDI_BITMAP);
    if (bi >= 0) {
        w = w32_gdi[bi].width;
        h = w32_gdi[bi].height;
    }
    void* handle = w32_ui_icon_new(!info->is_icon, 0, w, h);
    if (!handle) return (void*)0;
    struct W32Icon* icon = w32_ui_icon_of(handle, (int*)0);
    icon->hotspot_x = (int)info->hotspot_x;
    icon->hotspot_y = (int)info->hotspot_y;
    // The icon takes its own copy; the caller's bitmaps stay theirs.
    if (bi >= 0 && w32_gdi[bi].pixels) {
        icon->color_bitmap =
            w32_CreateBitmap(w, h, 1, 32, w32_gdi[bi].pixels);
        int di = w32_gdi_index(icon->color_bitmap, W32_GDI_BITMAP);
        if (di >= 0)
            for (int p = 0; p < w * h; ++p)
                w32_gdi[di].pixels[p] = w32_gdi[bi].pixels[p];
    }
    return handle;
}
static W32_API void* w32_CreateCursor(void* instance, int hotspot_x,
                                      int hotspot_y, int w, int h,
                                      const void* and_plane,
                                      const void* xor_plane) {
    (void)instance;
    if (w <= 0 || h <= 0 || w > 256 || h > 256 || !and_plane ||
        !xor_plane) {
        w32_last_error = 87;
        return (void*)0;
    }
    void* handle = w32_ui_icon_new(1, 0, w, h);
    if (!handle) return (void*)0;
    struct W32Icon* icon = w32_ui_icon_of(handle, (int*)0);
    icon->hotspot_x = hotspot_x;
    icon->hotspot_y = hotspot_y;
    icon->color_bitmap = w32_CreateBitmap(w, h, 1, 32, (const void*)0);
    int bi = w32_gdi_index(icon->color_bitmap, W32_GDI_BITMAP);
    if (bi < 0) {
        w32_ui_destroy_icon(handle);
        return (void*)0;
    }
    // 1-bpp AND/XOR planes, rows padded to a WORD boundary.
    const unsigned char* and_bits = (const unsigned char*)and_plane;
    const unsigned char* xor_bits = (const unsigned char*)xor_plane;
    int row_bytes = ((w + 15) / 16) * 2;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int byte = j * row_bytes + i / 8;
            int bit = 7 - (i % 8);
            int a = (and_bits[byte] >> bit) & 1;
            int x = (xor_bits[byte] >> bit) & 1;
            w32_gdi[bi].pixels[j * w + i] =
                a && !x ? 0u /* transparent */
                        : x ? w32_rgb(255, 255, 255)
                            : w32_rgb(0, 0, 0);
        }
    }
    return handle;
}
static W32_API int w32_DrawIconEx(void* hdc, int x, int y, void* handle,
                                  int w, int h, w32_u32 step,
                                  void* flicker_brush, w32_u32 flags) {
    (void)step; (void)flicker_brush;
    W32_PAINT_TRACE("DrawIconEx", x, y, w, h, flags);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int stock_id;
    struct W32Icon* icon = w32_ui_icon_of(handle, &stock_id);
    if (!icon && stock_id < 0) {
        w32_last_error = 1402;
        return 0;
    }
    if (w <= 0) w = (flags & 8) ? 32 : (icon ? icon->width : 32);
    if (h <= 0) h = (flags & 8) ? 32 : (icon ? icon->height : 32);
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    if (flags & 1) { // DI_MASK: mask is all-opaque here
        if (!(flags & 2)) {
            w32_fill_rect(&c, x, y, w, h, w32_rgb(0, 0, 0));
            return 1;
        }
    }
    if (icon && icon->color_bitmap) {
        int bi = w32_gdi_index(icon->color_bitmap, W32_GDI_BITMAP);
        if (bi >= 0 && w32_gdi[bi].pixels) {
            int sw = w32_gdi[bi].width, sh = w32_gdi[bi].height;
            for (int j = 0; j < h; ++j) {
                for (int i = 0; i < w; ++i) {
                    w32_u32 pixel =
                        w32_gdi[bi].pixels[(j * sh / h) * sw + i * sw / w];
                    if ((pixel >> 24) == 0) continue; // transparent
                    w32_canvas_put(&c, x + i, y + j, pixel);
                }
            }
            return 1;
        }
    }
    w32_ui_draw_generic_icon(&c, x, y, w, h);
    return 1;
}
static W32_API int w32_DrawIcon(void* hdc, int x, int y, void* handle) {
    return w32_DrawIconEx(hdc, x, y, handle, 0, 0, 0, (void*)0, 3);
}

// ---- USER32: character classification / keyboard mapping -----------
static int w32_ui_is_alpha_cp(w32_u32 ch) {
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z')) return 1;
    if (ch >= 0xFF21 && ch <= 0xFF3A) return 1; // fullwidth A-Z
    if (ch >= 0xFF41 && ch <= 0xFF5A) return 1; // fullwidth a-z
    if (ch >= 0x3040 && ch <= 0x30FF) return 1; // hiragana/katakana
    if (ch >= 0x4E00 && ch <= 0x9FFF) return 1; // CJK ideographs
    if (ch >= 0xFF66 && ch <= 0xFF9D) return 1; // halfwidth kana
    return 0;
}
static W32_API int w32_IsCharAlphaW(unsigned short ch) {
    return w32_ui_is_alpha_cp(ch);
}
static W32_API int w32_IsCharAlphaNumericW(unsigned short ch) {
    return w32_ui_is_alpha_cp(ch) || (ch >= '0' && ch <= '9') ||
           (ch >= 0xFF10 && ch <= 0xFF19);
}
static W32_API int w32_IsCharUpperW(unsigned short ch) {
    return (ch >= 'A' && ch <= 'Z') || (ch >= 0xFF21 && ch <= 0xFF3A);
}
static W32_API int w32_IsCharLowerW(unsigned short ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 0xFF41 && ch <= 0xFF5A);
}
static W32_API int w32_CharUpperBuffW(unsigned short* text, w32_u32 len) {
    if (!text) return 0;
    w32_u32 i;
    for (i = 0; i < len && text[i]; ++i) {
        if (text[i] >= 'a' && text[i] <= 'z')
            text[i] = (unsigned short)(text[i] - 'a' + 'A');
        else if (text[i] >= 0xFF41 && text[i] <= 0xFF5A)
            text[i] = (unsigned short)(text[i] - 0x20);
    }
    return (int)i;
}
// Set-1 scan codes for the keys a shell program maps. Extended
// keys carry the 0xE0 prefix in the high byte (VK_TO_VSC_EX).
struct W32KeyMap {
    unsigned char vk;
    unsigned char scan;
    unsigned char extended;
    char unshifted;
    char shifted;
};
static const struct W32KeyMap w32_key_map[] = {
    {0x1B, 0x01, 0, 0x1B, 0x1B}, {'1', 0x02, 0, '1', '!'},
    {'2', 0x03, 0, '2', '@'},     {'3', 0x04, 0, '3', '#'},
    {'4', 0x05, 0, '4', '$'},     {'5', 0x06, 0, '5', '%'},
    {'6', 0x07, 0, '6', '^'},     {'7', 0x08, 0, '7', '&'},
    {'8', 0x09, 0, '8', '*'},     {'9', 0x0A, 0, '9', '('},
    {'0', 0x0B, 0, '0', ')'},     {0xBD, 0x0C, 0, '-', '_'},
    {0xBB, 0x0D, 0, '=', '+'},    {0x08, 0x0E, 0, 0x08, 0x08},
    {0x09, 0x0F, 0, 0x09, 0x09}, {'Q', 0x10, 0, 'q', 'Q'},
    {'W', 0x11, 0, 'w', 'W'},     {'E', 0x12, 0, 'e', 'E'},
    {'R', 0x13, 0, 'r', 'R'},     {'T', 0x14, 0, 't', 'T'},
    {'Y', 0x15, 0, 'y', 'Y'},     {'U', 0x16, 0, 'u', 'U'},
    {'I', 0x17, 0, 'i', 'I'},     {'O', 0x18, 0, 'o', 'O'},
    {'P', 0x19, 0, 'p', 'P'},     {0xDB, 0x1A, 0, '[', '{'},
    {0xDD, 0x1B, 0, ']', '}'},    {0x0D, 0x1C, 0, 0x0D, 0x0D},
    {0x11, 0x1D, 0, 0, 0},        {'A', 0x1E, 0, 'a', 'A'},
    {'S', 0x1F, 0, 's', 'S'},     {'D', 0x20, 0, 'd', 'D'},
    {'F', 0x21, 0, 'f', 'F'},     {'G', 0x22, 0, 'g', 'G'},
    {'H', 0x23, 0, 'h', 'H'},     {'J', 0x24, 0, 'j', 'J'},
    {'K', 0x25, 0, 'k', 'K'},     {'L', 0x26, 0, 'l', 'L'},
    {0xBA, 0x27, 0, ';', ':'},    {0xDE, 0x28, 0, '\'', '"'},
    {0xC0, 0x29, 0, '`', '~'},    {0x10, 0x2A, 0, 0, 0},
    {0xDC, 0x2B, 0, '\\', '|'},   {'Z', 0x2C, 0, 'z', 'Z'},
    {'X', 0x2D, 0, 'x', 'X'},     {'C', 0x2E, 0, 'c', 'C'},
    {'V', 0x2F, 0, 'v', 'V'},     {'B', 0x30, 0, 'b', 'B'},
    {'N', 0x31, 0, 'n', 'N'},     {'M', 0x32, 0, 'm', 'M'},
    {0xBC, 0x33, 0, ',', '<'},    {0xBE, 0x34, 0, '.', '>'},
    {0xBF, 0x35, 0, '/', '?'},    {0xA0, 0x2A, 0, 0, 0},
    {0xA1, 0x36, 0, 0, 0},        {0x6A, 0x37, 0, '*', '*'},
    {0x12, 0x38, 0, 0, 0},        {0x20, 0x39, 0, ' ', ' '},
    {0x14, 0x3A, 0, 0, 0},        {0x70, 0x3B, 0, 0, 0},
    {0x71, 0x3C, 0, 0, 0},        {0x72, 0x3D, 0, 0, 0},
    {0x73, 0x3E, 0, 0, 0},        {0x74, 0x3F, 0, 0, 0},
    {0x75, 0x40, 0, 0, 0},        {0x76, 0x41, 0, 0, 0},
    {0x77, 0x42, 0, 0, 0},        {0x78, 0x43, 0, 0, 0},
    {0x79, 0x44, 0, 0, 0},        {0x7A, 0x45, 0, 0, 0},
    {0x90, 0x45, 0, 0, 0},        {0x91, 0x46, 0, 0, 0},
    {0x67, 0x47, 0, '7', '7'},    {0x68, 0x48, 0, '8', '8'},
    {0x69, 0x49, 0, '9', '9'},    {0x6D, 0x4A, 0, '-', '-'},
    {0x64, 0x4B, 0, '4', '4'},    {0x65, 0x4C, 0, '5', '5'},
    {0x66, 0x4D, 0, '6', '6'},    {0x6B, 0x4E, 0, '+', '+'},
    {0x61, 0x4F, 0, '1', '1'},    {0x62, 0x50, 0, '2', '2'},
    {0x63, 0x51, 0, '3', '3'},    {0x60, 0x52, 0, '0', '0'},
    {0x6E, 0x53, 0, '.', '.'},    {0x7B, 0x57, 0, 0, 0},
    {0x7C, 0x58, 0, 0, 0},        {0x0D, 0x1C, 1, 0x0D, 0x0D},
    {0xA3, 0x1D, 1, 0, 0},        {0x6F, 0x35, 1, '/', '/'},
    {0xA5, 0x38, 1, 0, 0},        {0x13, 0x45, 1, 0, 0},
    {0x24, 0x47, 1, 0, 0},        {0x26, 0x48, 1, 0, 0},
    {0x21, 0x49, 1, 0, 0},        {0x25, 0x4B, 1, 0, 0},
    {0x27, 0x4D, 1, 0, 0},        {0x23, 0x4F, 1, 0, 0},
    {0x28, 0x50, 1, 0, 0},        {0x22, 0x51, 1, 0, 0},
    {0x2D, 0x52, 1, 0, 0},        {0x2E, 0x53, 1, 0, 0},
    {0x5B, 0x5B, 1, 0, 0},        {0x5C, 0x5C, 1, 0, 0},
    {0x5D, 0x5D, 1, 0, 0},
};
#define W32_KEY_MAP_COUNT \
    ((int)(sizeof(w32_key_map) / sizeof(w32_key_map[0])))
static w32_u32 w32_ui_map_virtual_key(w32_u32 code, w32_u32 map_type) {
    // MAPVK_VK_TO_VSC 0 / VSC_TO_VK 1 / VK_TO_CHAR 2 /
    // VSC_TO_VK_EX 3 / VK_TO_VSC_EX 4
    if (map_type == 0 || map_type == 4 || map_type == 2) {
        for (int i = 0; i < W32_KEY_MAP_COUNT; ++i) {
            if (w32_key_map[i].vk != code) continue;
            if (map_type == 2) {
                char ch = w32_key_map[i].unshifted;
                if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
                return (w32_u32)(unsigned char)ch;
            }
            if (map_type == 4 && w32_key_map[i].extended)
                return 0xE000u | w32_key_map[i].scan;
            if (!w32_key_map[i].extended)
                return w32_key_map[i].scan;
        }
        return 0;
    }
    if (map_type == 1 || map_type == 3) {
        int extended = (code & 0xFF00u) == 0xE000u;
        w32_u32 scan = code & 0xFFu;
        for (int i = 0; i < W32_KEY_MAP_COUNT; ++i) {
            if (w32_key_map[i].scan != scan) continue;
            if (map_type == 3 && w32_key_map[i].extended != extended)
                continue;
            if (map_type == 1 && w32_key_map[i].extended) continue;
            return w32_key_map[i].vk;
        }
        return 0;
    }
    return 0;
}
static W32_API w32_u32 w32_MapVirtualKeyW(w32_u32 code, w32_u32 map_type) {
    return w32_ui_map_virtual_key(code, map_type);
}
static W32_API w32_u32 w32_MapVirtualKeyA(w32_u32 code, w32_u32 map_type) {
    return w32_ui_map_virtual_key(code, map_type);
}
static W32_API w32_u32 w32_MapVirtualKeyExW(w32_u32 code, w32_u32 map_type,
                                            void* layout) {
    (void)layout; // one ja-JP layout
    return w32_ui_map_virtual_key(code, map_type);
}
static W32_API w32_u32 w32_MapVirtualKeyExA(w32_u32 code, w32_u32 map_type,
                                            void* layout) {
    (void)layout;
    return w32_ui_map_virtual_key(code, map_type);
}
static short w32_ui_vk_key_scan(w32_u32 ch) {
    for (int i = 0; i < W32_KEY_MAP_COUNT; ++i) {
        if (!w32_key_map[i].unshifted) continue;
        if ((w32_u32)(unsigned char)w32_key_map[i].unshifted == ch)
            return (short)w32_key_map[i].vk;
        if ((w32_u32)(unsigned char)w32_key_map[i].shifted == ch)
            return (short)(w32_key_map[i].vk | 0x100); // shift needed
    }
    return -1;
}
static W32_API short w32_VkKeyScanW(unsigned short ch) {
    return w32_ui_vk_key_scan(ch);
}
static W32_API short w32_VkKeyScanA(char ch) {
    return w32_ui_vk_key_scan((unsigned char)ch);
}
static W32_API short w32_VkKeyScanExW(unsigned short ch, void* layout) {
    (void)layout;
    return w32_ui_vk_key_scan(ch);
}
static W32_API int w32_GetKeyboardLayoutNameW(unsigned short* buffer) {
    if (!buffer) return 0;
    w32_copy_to_wstr(buffer, 10, "00000411"); // ja-JP
    return 1;
}

// ---- USER32: cursor / last input -----------------------------------
struct W32CursorInfo {
    w32_u32 size, flags; // CURSOR_SHOWING 1
    void* cursor;
    struct W32Point screen_pos;
};
static W32_API int w32_GetCursorInfo(struct W32CursorInfo* info) {
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    info->flags = 1;
    info->cursor = w32_GetCursor();
    info->screen_pos.x = w32_mouse_x;
    info->screen_pos.y = w32_mouse_y;
    return 1;
}
static W32_API int w32_GetPhysicalCursorPos(struct W32Point* point) {
    return w32_GetCursorPos(point); // 96 DPI: physical == logical
}
static W32_API int w32_SetPhysicalCursorPos(int x, int y) {
    return w32_SetCursorPos(x, y);
}
struct W32LastInputInfo {
    w32_u32 size, time;
};
static W32_API int w32_GetLastInputInfo(struct W32LastInputInfo* info) {
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    long last = w32_last_input_ms;
    if (w32_last_click_ms > last) last = w32_last_click_ms;
    if (last <= 0) last = w32_start_ms;
    info->time = (w32_u32)last;
    return 1;
}

// ---- USER32: show / animate / flash / arrange ----------------------
static W32_API int w32_ShowWindowAsync(void* hwnd, int command) {
    if (!w32_ui_win(hwnd)) return w32_ui_bad_hwnd();
    w32_ShowWindow(hwnd, command); // same thread: applies at once
    return 1;
}
static W32_API int w32_AnimateWindow(void* hwnd, w32_u32 time,
                                     w32_u32 flags) {
    (void)time;
    if (!w32_ui_win(hwnd)) return w32_ui_bad_hwnd();
    // End state is real; the slide/fade animation is not drawn.
    if (flags & 0x00010000u) // AW_HIDE
        w32_ShowWindow(hwnd, 0);
    else
        w32_ShowWindow(hwnd, 5); // SW_SHOW
    return 1;
}
struct W32FlashInfo {
    w32_u32 size;
    void* hwnd;
    w32_u32 flags, count, timeout;
};
static W32_API int w32_FlashWindowEx(struct W32FlashInfo* info) {
    if (!info || info->size < sizeof(*info) || !w32_ui_win(info->hwnd)) {
        w32_last_error = 87;
        return 0;
    }
    // No taskbar-button flashing in the frame; fail honestly
    // instead of pretending the button flashed.
    w32_last_error = 50; // ERROR_NOT_SUPPORTED
    return 0;
}
static W32_API int w32_FlashWindow(void* hwnd, int invert) {
    (void)invert;
    if (!w32_ui_win(hwnd)) return w32_ui_bad_hwnd();
    w32_last_error = 50;
    return 0;
}
static int w32_ui_arrange_list(void* parent, const void* const* kids,
                               int count, int* out) {
    int n = 0;
    if (kids && count > 0) {
        for (int i = 0; i < count; ++i) {
            int index = w32_index_of((void*)kids[i]);
            if (w32_win(index)) out[n++] = index;
        }
        return n;
    }
    int parent_index = parent ? w32_index_of(parent) : -1;
    int siblings[W32_MAX_WINDOWS];
    int total = w32_sorted_siblings(parent_index, siblings);
    for (int i = 0; i < total; ++i) {
        struct W32Window* win = &w32_windows[siblings[i]];
        if (parent_index < 0 &&
            (!win->visible || win->minimized || win->owner >= 0))
            continue;
        if (parent_index >= 0 && !win->visible) continue;
        out[n++] = siblings[i];
    }
    return n;
}
static W32_API unsigned short w32_CascadeWindows(
    void* parent, w32_u32 flags, const struct W32Rect* rect,
    w32_u32 count, const void* const* kids) {
    (void)flags;
    int list[W32_MAX_WINDOWS];
    int n = w32_ui_arrange_list(parent, kids, (int)count, list);
    if (n == 0) return 0;
    w32_probe_screen();
    int area_x = rect ? rect->left : 0;
    int area_y = rect ? rect->top : 0;
    int area_w = rect ? rect->right - rect->left : w32_work_width();
    int area_h = rect ? rect->bottom - rect->top : w32_work_height();
    int step = 28;
    int w = area_w - step * (n - 1);
    int h = area_h - step * (n - 1);
    if (w < W32_MIN_WINDOW_W) w = W32_MIN_WINDOW_W;
    if (h < W32_MIN_WINDOW_H) h = W32_MIN_WINDOW_H;
    for (int i = 0; i < n; ++i) {
        struct W32Window* win = &w32_windows[list[i]];
        int cw = win->parent < 0 ? w : win->w;
        int ch = win->parent < 0 ? h : win->h;
        w32_MoveWindow(w32_hwnd_of(list[i]), area_x + step * i,
                       area_y + step * i, cw, ch, 1);
        w32_bring_to_front(list[i]);
    }
    return (unsigned short)n;
}
static W32_API unsigned short w32_TileWindows(
    void* parent, w32_u32 flags, const struct W32Rect* rect,
    w32_u32 count, const void* const* kids) {
    int list[W32_MAX_WINDOWS];
    int n = w32_ui_arrange_list(parent, kids, (int)count, list);
    if (n == 0) return 0;
    w32_probe_screen();
    int area_x = rect ? rect->left : 0;
    int area_y = rect ? rect->top : 0;
    int area_w = rect ? rect->right - rect->left : w32_work_width();
    int area_h = rect ? rect->bottom - rect->top : w32_work_height();
    int cols = 1;
    while (cols * cols < n) ++cols; // MDITILE_VERTICAL-ish grid
    if (flags & 1) {                // MDITILE_HORIZONTAL
        int rows = cols;
        cols = (n + rows - 1) / rows;
    }
    int rows = (n + cols - 1) / cols;
    int cell_w = area_w / cols;
    int cell_h = area_h / rows;
    for (int i = 0; i < n; ++i) {
        int col = i % cols, row = i / cols;
        w32_MoveWindow(w32_hwnd_of(list[i]), area_x + col * cell_w,
                       area_y + row * cell_h, cell_w, cell_h, 1);
    }
    return (unsigned short)n;
}
static W32_API int w32_ExitWindowsEx(w32_u32 flags, w32_u32 reason) {
    (void)flags; (void)reason;
    // Shutting down / logging off is the desktop's call, not a
    // client program's; refuse rather than fake it.
    w32_last_error = 1314; // ERROR_PRIVILEGE_NOT_HELD
    return 0;
}
static W32_API int w32_LockWorkStation(void) {
    w32_last_error = 50; // ERROR_NOT_SUPPORTED: no lock screen
    return 0;
}
static W32_API int w32_AllowSetForegroundWindow(w32_u32 process_id) {
    (void)process_id;
    return 1; // one process: foreground is never locked out
}
static W32_API int w32_LockSetForegroundWindow(w32_u32 lock_code) {
    (void)lock_code;
    w32_last_error = 50;
    return 0;
}
static W32_API void w32_SwitchToThisWindow(void* hwnd, int alt_tab) {
    (void)alt_tab;
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return;
    int top = w32_top_ancestor(index);
    if (top >= 0) w32_ShowWindow(w32_hwnd_of(top), 9); // SW_RESTORE
}
static W32_API int w32_PrintWindow(void* hwnd, void* hdc, w32_u32 flags) {
    (void)flags;
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!win) return w32_ui_bad_hwnd();
    if (!dc) return 0;
    if (!w32_frame_open || !w32_window_shown(
                                &w32_windows[w32_top_ancestor(index)])) {
        w32_last_error = 50;
        return 0;
    }
    w32_composite(1);
    struct W32Canvas dst;
    if (!w32_dc_canvas(dc, &dst)) return 0;
    struct W32Rect r;
    w32_GetWindowRect(hwnd, &r);
    for (int j = 0; j < r.bottom - r.top; ++j) {
        for (int i = 0; i < r.right - r.left; ++i) {
            int px = r.left + i, py = r.top + j;
            if (px < 0 || py < 0 || px >= (int)w32_frame.width ||
                py >= (int)w32_frame.height)
                continue;
            w32_canvas_put(&dst, i, j,
                           w32_frame.pixels[py * w32_frame.width + px]);
        }
    }
    return 1;
}

// ---- GDI32 ----------------------------------------------------------
static W32_API int w32_SetTextAlign(void* hdc, w32_u32 align) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return -1; // GDI_ERROR
    int slot = (int)(dc - w32_dcs);
    int old = w32_dc_text_align[slot];
    w32_dc_text_align[slot] = (int)align;
    return old;
}
static W32_API w32_u32 w32_GetTextAlign(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu; // GDI_ERROR
    return (w32_u32)w32_dc_text_align[(int)(dc - w32_dcs)];
}
static W32_API int w32_ExtTextOutW(void* hdc, int x, int y,
                                   w32_u32 options,
                                   const struct W32Rect* rect,
                                   const unsigned short* text,
                                   w32_u32 length, const int* dx) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !text) return 0;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    int fh = w32_dc_font_height(dc);
    // Convert once (bounded like TextOutW).
    unsigned short wide[256];
    char buf[768];
    int len = (int)length;
    if (len > 255) len = 255;
    for (int i = 0; i < len; ++i) wide[i] = text[i];
    wide[len] = 0;
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    int text_w = 0;
    if (dx) {
        for (int i = 0; i < len; ++i) text_w += dx[i];
    } else {
        text_w = w32_text_width_scaled(buf, -1, fh);
    }
    // TA_LEFT 0 / RIGHT 2 / CENTER 6; TA_TOP 0 / BOTTOM 8 /
    // BASELINE 24; TA_UPDATECP 1 uses and moves the current pos.
    int align = w32_dc_text_align[(int)(dc - w32_dcs)];
    if (align & 1) {
        x = dc->cur_x;
        y = dc->cur_y;
    }
    int draw_x = x;
    if ((align & 6) == 2) draw_x = x - text_w;
    if ((align & 6) == 6) draw_x = x - text_w / 2;
    int draw_y = y;
    if ((align & 24) == 8) draw_y = y - fh;
    if ((align & 24) == 24) draw_y = y - fh * 4 / 5;
    int saved_clip[4] = {c.clip_x0, c.clip_y0, c.clip_x1, c.clip_y1};
    if ((options & 4) && rect) { // ETO_CLIPPED
        if (c.origin_x + rect->left > c.clip_x0)
            c.clip_x0 = c.origin_x + rect->left;
        if (c.origin_y + rect->top > c.clip_y0)
            c.clip_y0 = c.origin_y + rect->top;
        if (c.origin_x + rect->right < c.clip_x1)
            c.clip_x1 = c.origin_x + rect->right;
        if (c.origin_y + rect->bottom < c.clip_y1)
            c.clip_y1 = c.origin_y + rect->bottom;
    }
    if ((options & 2) && rect) { // ETO_OPAQUE
        w32_fill_rect(&c, rect->left, rect->top,
                      rect->right - rect->left,
                      rect->bottom - rect->top,
                      w32_colorref(dc->bk_color));
    } else if (dc->bk_mode == 2) {
        w32_fill_rect(&c, draw_x, draw_y, text_w, fh,
                      w32_colorref(dc->bk_color));
    }
    int bold = 0, italic = 0, underline = 0;
    if (dc->font >= 0) {
        bold = w32_gdi[dc->font].style >= 600;
        italic = w32_gdi[dc->font].italic;
        underline = w32_gdi[dc->font].underline;
    }
    if (dx) {
        // Per-character advances: draw each UTF-8 character at its
        // dx position (dx is per UTF-16 unit; BMP text assumed).
        int cx = draw_x;
        int i = 0, unit = 0;
        int avail = w32_strlen(buf);
        while (i < avail && unit < len) {
            int clen = w32_text_char_len(buf, i, avail - i);
            w32_draw_text_ex(&c, cx, draw_y, buf + i, clen,
                             w32_colorref(dc->text_color), fh, bold,
                             italic, underline);
            cx += dx[unit];
            i += clen;
            ++unit;
        }
    } else {
        w32_draw_text_ex(&c, draw_x, draw_y, buf, -1,
                         w32_colorref(dc->text_color), fh, bold, italic,
                         underline);
    }
    c.clip_x0 = saved_clip[0];
    c.clip_y0 = saved_clip[1];
    c.clip_x1 = saved_clip[2];
    c.clip_y1 = saved_clip[3];
    dc->cur_x = draw_x + text_w;
    dc->cur_y = draw_y;
    return 1;
}
static W32_API int w32_GetClipBox(void* hdc, struct W32Rect* rect) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return 0; // ERROR
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return 0;
    rect->left = c.clip_x0 - c.origin_x;
    rect->top = c.clip_y0 - c.origin_y;
    rect->right = c.clip_x1 - c.origin_x;
    rect->bottom = c.clip_y1 - c.origin_y;
    if (rect->left >= rect->right || rect->top >= rect->bottom)
        return 0; // NULLREGION is 1; an empty box reports ERROR
    return 1;     // SIMPLEREGION
}
static W32_API int w32_SetStretchBltMode(void* hdc, int mode) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    if (mode < 1 || mode > 4) { // BLACKONWHITE..HALFTONE
        w32_last_error = 87;
        return 0;
    }
    int slot = (int)(dc - w32_dcs);
    int old = w32_dc_stretch_mode[slot] ? w32_dc_stretch_mode[slot] : 3;
    // Recorded; StretchBlt samples nearest-neighbour, which is
    // COLORONCOLOR (3). HALFTONE filtering is not done (limit).
    w32_dc_stretch_mode[slot] = mode;
    return old;
}
static W32_API int w32_GetStretchBltMode(void* hdc) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0;
    int mode = w32_dc_stretch_mode[(int)(dc - w32_dcs)];
    return mode ? mode : 3;
}
static W32_API int w32_OffsetRgn(void* region, int dx, int dy) {
    int i = w32_gdi_index(region, W32_GDI_REGION);
    if (i < 0) return 0; // ERROR
    w32_gdi[i].x += dx;
    w32_gdi[i].y += dy;
    return 1; // SIMPLEREGION
}
static W32_API int w32_SetRectRgn(void* region, int left, int top,
                                  int right, int bottom) {
    int i = w32_gdi_index(region, W32_GDI_REGION);
    if (i < 0) return 0;
    w32_gdi[i].x = left;
    w32_gdi[i].y = top;
    w32_gdi[i].width = right - left;
    w32_gdi[i].height = bottom - top;
    w32_gdi[i].shape = 0;
    return 1;
}
static W32_API void* w32_CreateRectRgnIndirect(
    const struct W32Rect* rect) {
    if (!rect) return (void*)0;
    return w32_CreateRectRgn(rect->left, rect->top, rect->right,
                             rect->bottom);
}
static W32_API int w32_RectInRegion(void* region,
                                    const struct W32Rect* rect) {
    int i = w32_gdi_index(region, W32_GDI_REGION);
    if (i < 0 || !rect) return 0;
    // Bounding-box test; exact for rectangular regions.
    return rect->left < w32_gdi[i].x + w32_gdi[i].width &&
           rect->right > w32_gdi[i].x &&
           rect->top < w32_gdi[i].y + w32_gdi[i].height &&
           rect->bottom > w32_gdi[i].y;
}
static W32_API int w32_EqualRgn(void* a, void* b) {
    int ia = w32_gdi_index(a, W32_GDI_REGION);
    int ib = w32_gdi_index(b, W32_GDI_REGION);
    if (ia < 0 || ib < 0) return 0;
    return w32_gdi[ia].x == w32_gdi[ib].x &&
           w32_gdi[ia].y == w32_gdi[ib].y &&
           w32_gdi[ia].width == w32_gdi[ib].width &&
           w32_gdi[ia].height == w32_gdi[ib].height &&
           w32_gdi[ia].shape == w32_gdi[ib].shape;
}
struct W32TextMetricW {
    int height, ascent, descent, internal_leading, external_leading;
    int ave_char_width, max_char_width, weight, overhang;
    int digitized_aspect_x, digitized_aspect_y;
    unsigned short first_char, last_char, default_char, break_char;
    unsigned char italic, underlined, struck_out, pitch_and_family;
    unsigned char char_set;
};
static W32_API int w32_GetTextMetricsW(void* hdc,
                                       struct W32TextMetricW* tm) {
    if (!tm) return 0;
    struct W32TextMetricA a;
    if (!w32_GetTextMetricsA(hdc, &a)) return 0;
    unsigned char* p = (unsigned char*)tm;
    for (unsigned int i = 0; i < sizeof(*tm); ++i) p[i] = 0;
    tm->height = a.height;
    tm->ascent = a.ascent;
    tm->descent = a.descent;
    tm->internal_leading = a.internal_leading;
    tm->external_leading = a.external_leading;
    tm->ave_char_width = a.ave_char_width;
    tm->max_char_width = a.max_char_width;
    tm->weight = a.weight;
    tm->overhang = a.overhang;
    tm->digitized_aspect_x = 96;
    tm->digitized_aspect_y = 96;
    tm->first_char = 0x20;
    tm->last_char = 0xFFFD;
    tm->default_char = '?';
    tm->break_char = ' ';
    tm->italic = a.italic;
    tm->underlined = a.underlined;
    tm->struck_out = a.struck_out;
    tm->pitch_and_family = a.pitch_and_family;
    tm->char_set = a.char_set;
    return 1;
}
struct W32GlyphMetrics {
    w32_u32 black_box_x, black_box_y;
    struct W32Point glyph_origin;
    short cell_inc_x, cell_inc_y;
};
static W32_API w32_u32 w32_GetGlyphOutlineW(
    void* hdc, w32_u32 ch, w32_u32 format,
    struct W32GlyphMetrics* metrics, w32_u32 buffer_size, void* buffer,
    const void* mat2) {
    (void)buffer_size; (void)buffer; (void)mat2;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return 0xFFFFFFFFu; // GDI_ERROR
    int fh = w32_dc_font_height(dc);
    int advance = w32_char_advance_scaled(ch, fh);
    if (metrics) {
        metrics->black_box_x = (w32_u32)(advance > 1 ? advance - 1 : 1);
        metrics->black_box_y = (w32_u32)fh;
        metrics->glyph_origin.x = 0;
        metrics->glyph_origin.y = fh * 4 / 5;
        metrics->cell_inc_x = (short)advance;
        metrics->cell_inc_y = 0;
    }
    if (format == 0) return 0; // GGO_METRICS: metrics only
    // GGO_BITMAP / GGO_GRAY* need outline rasterisation the baked
    // font does not expose; fail instead of inventing pixels.
    w32_last_error = 50; // ERROR_NOT_SUPPORTED
    return 0xFFFFFFFFu;
}
struct W32OutlineTextMetricW {
    struct W32TextMetricW text_metrics;
    unsigned char filler;
    unsigned char panose[10];
    w32_u32 fs_selection, fs_type;
    int char_slope_rise, char_slope_run;
    int italic_angle;
    w32_u32 em_square;
    int ascent, descent;
    w32_u32 line_gap;
    w32_u32 cap_em_height, x_height;
    struct W32Rect font_box;
    int mac_ascent, mac_descent;
    w32_u32 mac_line_gap;
    w32_u32 minimum_ppem;
    struct W32Point subscript_size, subscript_position;
    struct W32Point superscript_size, superscript_position;
    w32_u32 strikeout_size;
    int strikeout_position;
    int underscore_size, underscore_position;
    void* family_name; // offsets from the struct start, as Windows
    void* face_name;
    void* style_name;
    void* full_name;
};
static W32_API w32_u32 w32_GetOutlineTextMetricsW(
    void* hdc, w32_u32 size, struct W32OutlineTextMetricW* otm) {
    struct W32TextMetricW tm;
    if (!w32_GetTextMetricsW(hdc, &tm)) return 0;
    // Size query: struct plus four short wide strings.
    w32_u32 needed = (w32_u32)sizeof(struct W32OutlineTextMetricW) + 64;
    if (!otm) return needed;
    if (size < sizeof(*otm)) {
        w32_last_error = 122; // ERROR_INSUFFICIENT_BUFFER
        return 0;
    }
    unsigned char* p = (unsigned char*)otm;
    for (unsigned int i = 0; i < sizeof(*otm); ++i) p[i] = 0;
    otm->text_metrics = tm;
    otm->fs_selection = tm.italic ? 1 : 0x40; // ITALIC / REGULAR
    otm->em_square = 2048;
    otm->ascent = tm.ascent;
    otm->descent = -tm.descent;
    otm->line_gap = (w32_u32)tm.external_leading;
    otm->cap_em_height = (w32_u32)(tm.height * 7 / 10);
    otm->x_height = (w32_u32)(tm.height / 2);
    otm->font_box.left = 0;
    otm->font_box.top = -tm.descent;
    otm->font_box.right = tm.max_char_width;
    otm->font_box.bottom = tm.ascent;
    otm->mac_ascent = tm.ascent;
    otm->mac_descent = -tm.descent;
    otm->minimum_ppem = 8;
    otm->subscript_size.x = tm.ave_char_width;
    otm->subscript_size.y = tm.height * 2 / 3;
    otm->superscript_size = otm->subscript_size;
    otm->superscript_position.y = tm.height / 2;
    otm->strikeout_size = 1;
    otm->strikeout_position = tm.height / 3;
    otm->underscore_size = 1;
    otm->underscore_position = -2;
    // Family/face/style/full names follow the struct when the
    // caller's buffer has room; offsets, not pointers.
    if (size >= needed) {
        unsigned short* strings =
            (unsigned short*)((char*)otm + sizeof(*otm));
        const char* names[4] = {"System", "System", "Regular",
                                "System Regular"};
        void** slots[4] = {&otm->family_name, &otm->face_name,
                           &otm->style_name, &otm->full_name};
        int offset = 0;
        for (int i = 0; i < 4; ++i) {
            *slots[i] =
                (void*)(unsigned long)(sizeof(*otm) + offset * 2);
            int total = w32_copy_to_wstr(strings + offset, 16, names[i]);
            offset += total + 1;
        }
    }
    return needed;
}

// ---- UxTheme ---------------------------------------------------------
// With a loaded .msstyles (win32_msstyles.h) parts draw their
// real theme images and properties answer from the records;
// parts the theme does not define fall back to flat rendering
// in the runtime's Aero palette.
#define W32_MAX_THEMES 128 // shell keeps many themes open
struct W32Theme {
    int used;
    char class_name[64];
    int class_id; // CMAP index in the loaded theme, or -1
};
static struct W32Theme w32_themes[W32_MAX_THEMES];
static struct W32Theme* w32_ui_theme_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if (v < 0x30001 || v >= 0x30001 + W32_MAX_THEMES)
        return (struct W32Theme*)0;
    struct W32Theme* theme = &w32_themes[v - 0x30001];
    return theme->used ? theme : (struct W32Theme*)0;
}
static void* w32_ui_open_theme(const unsigned short* class_list) {
    if (!class_list || !class_list[0]) return (void*)0;
    if (!w32_theme_active) return (void*)0;
    char narrow[128];
    w32_copy_wstr(narrow, sizeof(narrow), class_list);
    // Class list is ';'-separated fallbacks; take the first.
    for (int i = 0; narrow[i]; ++i)
        if (narrow[i] == ';') narrow[i] = '\0';
    for (int i = 0; i < W32_MAX_THEMES; ++i) {
        if (w32_themes[i].used) continue;
        w32_themes[i].used = 1;
        w32_copy_str(w32_themes[i].class_name,
                     sizeof(w32_themes[i].class_name), narrow);
        w32_themes[i].class_id = w32_ms_class_id(narrow);
        return (void*)(unsigned long)(0x30001 + i);
    }
    w32_last_error = 8;
    return (void*)0;
}
static W32_API void* w32_OpenThemeData(void* hwnd,
                                       const unsigned short* class_list) {
    (void)hwnd;
    void* theme = w32_ui_open_theme(class_list);
    { static int n; if (n++ < 40) {
        char narrow[64]; w32_copy_wstr(narrow, sizeof(narrow), class_list);
        print("win32 trace: OpenThemeData class="); print(narrow);
        print(" result="); w32_trace_int(theme != (void*)0);
        print("\n"); } }
    return theme;
}
static W32_API void* w32_OpenThemeDataForDpi(
    void* hwnd, const unsigned short* class_list, w32_u32 dpi) {
    (void)hwnd;
    void* theme = w32_ui_open_theme(class_list);
    { static int n; if (n++ < 60) {
        char narrow[96]; narrow[0] = 0;
        if (class_list) w32_copy_wstr(narrow, sizeof(narrow), class_list);
        print("win32 trace: OpenThemeDataForDpi class="); print(narrow);
        print(" dpi="); print_uint(dpi);
        print(" result="); w32_trace_int(theme != (void*)0);
        print("\n"); } }
    return theme;
}
static W32_API w32_hresult w32_CloseThemeData(void* theme) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t) return W32_E_INVALIDARG;
    t->used = 0;
    return W32_S_OK;
}
static W32_API int w32_IsThemeActive(void) { return w32_theme_active; }
// Undocumented dark-mode ordinals (Windows 10 1809+): the runtime
// theme is light, so the Should* queries answer FALSE for real.
static W32_API int w32_ShouldSystemUseDarkMode(void) { return 0; }
static W32_API int w32_ShouldAppsUseDarkMode(void) { return 0; }
static W32_API int w32_IsAppThemed(void) { return w32_theme_active; }
static W32_API int w32_IsCompositionActive(void) {
    return 1; // the frame is composited with Aero glass
}
static W32_API w32_hresult w32_EnableTheming(int enable) {
    w32_theme_active = enable != 0;
    return W32_S_OK;
}
static W32_API void w32_SetThemeAppProperties(w32_u32 flags) {
    w32_theme_app_props = flags;
}
static W32_API w32_u32 w32_GetThemeAppProperties(void) {
    return w32_theme_app_props;
}
static W32_API w32_hresult w32_GetCurrentThemeName(
    unsigned short* theme_file, int theme_chars,
    unsigned short* color, int color_chars, unsigned short* size,
    int size_chars) {
    if (!w32_ms_loaded) {
        // No .msstyles file behind the flat rendering.
        return W32_E_NOTIMPL;
    }
    if (theme_file && theme_chars > 0)
        w32_copy_to_wstr(theme_file, theme_chars,
                         w32_ms_msstyles_path);
    if (color && color_chars > 0)
        w32_copy_to_wstr(color, color_chars,
                         w32_ms_color_style[0]
                             ? w32_ms_color_style
                             : "NormalColor");
    if (size && size_chars > 0)
        w32_copy_to_wstr(size, size_chars,
                         w32_ms_size_name[0] ? w32_ms_size_name
                                             : "NormalSize");
    return W32_S_OK;
}
static int w32_ui_theme_is(const struct W32Theme* theme,
                           const char* class_name) {
    // "Explorer::ListView" style names match on the suffix too.
    const char* name = theme->class_name;
    if (w32_streq_ci(name, class_name)) return 1;
    for (int i = 0; name[i]; ++i) {
        if (name[i] == ':' && name[i + 1] == ':' &&
            w32_streq_ci(name + i + 2, class_name))
            return 1;
    }
    return 0;
}
static w32_u32 w32_ui_theme_fill_color(const struct W32Theme* theme,
                                       int part, int state) {
    int value;
    if (w32_ms_get_property(theme->class_id, part, state, 3802,
                            &value))
        return (w32_u32)value; // TMT_FILLCOLOR from the theme
    (void)part;
    if (w32_ui_theme_is(theme, "Edit") ||
        w32_ui_theme_is(theme, "ListView") ||
        w32_ui_theme_is(theme, "TreeView"))
        return w32_sys_color(5); // COLOR_WINDOW
    if (w32_ui_theme_is(theme, "Menu"))
        return w32_sys_color(4); // COLOR_MENU
    if (w32_ui_theme_is(theme, "Window"))
        return w32_sys_color(2); // COLOR_ACTIVECAPTION
    if (w32_ui_theme_is(theme, "Taskbar") ||
        w32_ui_theme_is(theme, "Start"))
        return 0x00504030; // dark taskbar glass, COLORREF
    // Button-like parts: state 2 hot, 3 pressed, 4 disabled.
    if (state == 3) return 0x00D8C8B8;
    if (state == 2) return 0x00F8E8D8;
    if (state == 4) return w32_sys_color(15);
    return w32_sys_color(15); // COLOR_BTNFACE
}
static w32_u32 w32_ui_theme_text_color(const struct W32Theme* theme,
                                       int part, int state) {
    int value;
    if (w32_ms_get_property(theme->class_id, part, state, 3803,
                            &value))
        return (w32_u32)value; // TMT_TEXTCOLOR from the theme
    (void)part;
    if (state == 4) return w32_sys_color(17); // COLOR_GRAYTEXT
    if (w32_ui_theme_is(theme, "Window"))
        return 0x00FFFFFF;
    // Light taskbar (ShouldSystemUseDarkMode answers FALSE):
    // taskbar/clock text is dark. White here was invisible
    // on the light strip Explorer paints.
    if (w32_ui_theme_is(theme, "Taskbar") ||
        w32_ui_theme_is(theme, "Start") ||
        w32_ui_theme_is(theme, "Clock") ||
        w32_ui_theme_is(theme, "TrayNotify"))
        return 0x00000000;
    if (w32_ui_theme_is(theme, "Menu")) return w32_sys_color(7);
    return w32_sys_color(18); // COLOR_BTNTEXT
}
static W32_API w32_hresult w32_GetThemeColor(void* theme, int part,
                                             int state, int property,
                                             w32_u32* color) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !color) return W32_E_INVALIDARG;
    int record_value;
    if (property >= 3801 && property <= 3821 &&
        w32_ms_get_property(t->class_id, part, state, property,
                            &record_value)) {
        *color = (w32_u32)record_value;
        return W32_S_OK;
    }
    switch (property) {
    case 3801: *color = 0x00A0A0A0; return W32_S_OK; // BORDERCOLOR
    case 3802: // FILLCOLOR
        *color = w32_ui_theme_fill_color(t, part, state);
        return W32_S_OK;
    case 3803: // TEXTCOLOR
        *color = w32_ui_theme_text_color(t, part, state);
        return W32_S_OK;
    case 3804: case 3805: *color = 0x00FFFFFF; return W32_S_OK;
    case 3806: case 3807: *color = 0x006D6D6D; return W32_S_OK;
    case 3808: // EDGEFILLCOLOR
        *color = w32_ui_theme_fill_color(t, part, state);
        return W32_S_OK;
    case 3815: *color = 0x00808080; return W32_S_OK; // SHADOWCOLOR
    case 3816: *color = 0x00FFFFFF; return W32_S_OK; // GLOWCOLOR
    case 3819: // GLYPHTEXTCOLOR
        *color = w32_ui_theme_text_color(t, part, state);
        return W32_S_OK;
    default:
        return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API w32_hresult w32_GetThemeInt(void* theme, int part,
                                           int state, int property,
                                           int* value) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !value) return W32_E_INVALIDARG;
    if (w32_ms_get_property(t->class_id, part, state, property,
                            value))
        return W32_S_OK;
    switch (property) {
    case 2401: *value = 1; return W32_S_OK;   // TMT_IMAGECOUNT
    case 2402: *value = 255; return W32_S_OK; // TMT_ALPHALEVEL
    case 2403: *value = 1; return W32_S_OK;   // TMT_BORDERSIZE
    case 2404: case 2405: *value = 0; return W32_S_OK; // round corner
    default: return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API w32_hresult w32_GetThemeBool(void* theme, int part,
                                            int state, int property,
                                            int* value) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !value) return W32_E_INVALIDARG;
    if (w32_ms_get_property(t->class_id, part, state, property,
                            value)) {
        *value = *value != 0;
        return W32_S_OK;
    }
    switch (property) {
    case 2204: *value = 1; return W32_S_OK; // TMT_COMPOSITED
    case 2201: case 2202: case 2203: case 2205: case 2206: case 2207:
    case 2208: case 2209: case 2210: case 2211: case 2212:
    case 2213: case 2214: case 2215: case 2216:
        *value = 0;
        return W32_S_OK;
    default:
        return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API w32_hresult w32_GetThemeEnumValue(void* theme, int part,
                                                 int state, int property,
                                                 int* value) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !value) return W32_E_INVALIDARG;
    if (w32_ms_get_property(t->class_id, part, state, property,
                            value))
        return W32_S_OK;
    switch (property) {
    case 4001: *value = 1; return W32_S_OK; // TMT_BGTYPE: BT_BORDERFILL
    case 4002: *value = 0; return W32_S_OK; // TMT_BORDERTYPE
    case 4003: *value = 0; return W32_S_OK; // TMT_FILLTYPE
    case 4004: *value = 0; return W32_S_OK; // TMT_SIZINGTYPE
    case 4005: *value = 0; return W32_S_OK; // TMT_HALIGN
    case 4006: *value = 0; return W32_S_OK; // TMT_VALIGN
    case 4007: *value = 0; return W32_S_OK; // TMT_OFFSETTYPE
    case 4008: *value = 0; return W32_S_OK; // TMT_ICONEFFECT
    case 4009: *value = 0; return W32_S_OK; // TMT_TEXTSHADOWTYPE
    case 4010: *value = 0; return W32_S_OK; // TMT_GLYPHTYPE
    case 4011: *value = 0; return W32_S_OK; // TMT_IMAGESELECTTYPE
    case 4012: *value = 0; return W32_S_OK; // TMT_GLYPHFONTSIZINGTYPE
    case 4013: *value = 0; return W32_S_OK; // TMT_TRUESIZESCALINGTYPE
    default: return W32_E_PROP_ID_UNSUPPORTED;
    }
}
struct W32Margins {
    int left_width, right_width, top_height, bottom_height;
};
static W32_API w32_hresult w32_GetThemeMargins(
    void* theme, void* hdc, int part, int state, int property,
    const struct W32Rect* rect, struct W32Margins* margins) {
    (void)hdc; (void)rect;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !margins) return W32_E_INVALIDARG;
    struct W32MsMargins ms_margins;
    if (w32_ms_get_margins(t->class_id, part, state, property,
                           &ms_margins)) {
        margins->left_width = ms_margins.left;
        margins->right_width = ms_margins.right;
        margins->top_height = ms_margins.top;
        margins->bottom_height = ms_margins.bottom;
        return W32_S_OK;
    }
    switch (property) {
    case 3601: case 3602: case 3603: // sizing/content/caption
        margins->left_width = 2;
        margins->right_width = 2;
        margins->top_height = 2;
        margins->bottom_height = 2;
        return W32_S_OK;
    default:
        return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API w32_hresult w32_GetThemeMetric(void* theme, void* hdc,
                                              int part, int state,
                                              int property, int* value) {
    (void)hdc;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !value) return W32_E_INVALIDARG;
    if (w32_ms_get_property(t->class_id, part, state, property,
                            value))
        return W32_S_OK;
    switch (property) {
    case 2416: *value = 16; return W32_S_OK; // TMT_WIDTH
    case 2417: *value = 16; return W32_S_OK; // TMT_HEIGHT
    case 2418: *value = 19; return W32_S_OK; // CAPTIONBARWIDTH-ish
    case 2419: *value = 19; return W32_S_OK;
    case 2420: *value = 17; return W32_S_OK; // scrollbar width-ish
    case 2421: *value = 17; return W32_S_OK;
    default: return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API w32_hresult w32_GetThemePartSize(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, int size_type, struct W32Size* size) {
    (void)hdc; (void)rect; (void)size_type;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !size) return W32_E_INVALIDARG;
    if (w32_ms_part_size(t->class_id, part, state, &size->cx,
                         &size->cy))
        return W32_S_OK; // true frame size from the theme
    if (w32_ui_theme_is(t, "ScrollBar")) {
        size->cx = 17;
        size->cy = 17;
    } else if (w32_ui_theme_is(t, "Button")) {
        size->cx = 75;
        size->cy = 23;
    } else if (w32_ui_theme_is(t, "Tab")) {
        size->cx = 64;
        size->cy = 24;
    } else {
        size->cx = 16;
        size->cy = 16;
    }
    return W32_S_OK;
}
struct W32LogFontW {
    int height, width, escapement, orientation, weight;
    unsigned char italic, underline, strikeout, charset;
    unsigned char out_precision, clip_precision, quality;
    unsigned char pitch_and_family;
    unsigned short face_name[32];
};
static W32_API w32_hresult w32_GetThemeFont(void* theme, void* hdc,
                                            int part, int state,
                                            int property,
                                            struct W32LogFontW* font) {
    (void)hdc; (void)part; (void)state; (void)property;
    if (!w32_ui_theme_of(theme) || !font) return W32_E_INVALIDARG;
    unsigned char* p = (unsigned char*)font;
    for (unsigned int i = 0; i < sizeof(*font); ++i) p[i] = 0;
    font->height = -15;
    font->weight = 400;
    font->charset = 1; // DEFAULT_CHARSET
    w32_copy_to_wstr(font->face_name, 32,
                     w32_ms_font_name[0] ? w32_ms_font_name
                                         : "System");
    return W32_S_OK;
}
static W32_API int w32_IsThemePartDefined(void* theme, int part,
                                          int state) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t) return 0;
    if (w32_ms_loaded && t->class_id >= 0)
        return w32_ms_part_defined(t->class_id, part, state);
    return 1; // flat fallback defines every part it is asked for
}
static W32_API int w32_IsThemeBackgroundPartiallyTransparent(
    void* theme, int part, int state) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t) return 0;
    if (w32_ms_loaded)
        return w32_ms_part_transparent(t->class_id, part, state);
    return 0; // flat fills are opaque
}
static W32_API w32_hresult w32_DrawThemeBackground(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, const struct W32Rect* clip) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!t || !dc || !rect) return W32_E_INVALIDARG;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return W32_E_INVALIDARG;
    int saved[4] = {c.clip_x0, c.clip_y0, c.clip_x1, c.clip_y1};
    if (clip) {
        if (c.origin_x + clip->left > c.clip_x0)
            c.clip_x0 = c.origin_x + clip->left;
        if (c.origin_y + clip->top > c.clip_y0)
            c.clip_y0 = c.origin_y + clip->top;
        if (c.origin_x + clip->right < c.clip_x1)
            c.clip_x1 = c.origin_x + clip->right;
        if (c.origin_y + clip->bottom < c.clip_y1)
            c.clip_y1 = c.origin_y + clip->bottom;
    }
    int w = rect->right - rect->left;
    int h = rect->bottom - rect->top;
    if (w32_paint_trace_count < 300) {
        print("win32 trace: paint DrawThemeBackground theme=");
        print(t->class_name);
        print(" part="); print_uint((unsigned int)part);
        print(" state="); print_uint((unsigned int)state);
        print("\n");
    }
    W32_PAINT_TRACE("DrawThemeBackground", rect->left, rect->top,
                    w, h, (unsigned int)part);
    if (w32_paint_trace_count < 300) {
        print("win32 trace: paint DrawThemeDC win=");
        w32_trace_int(dc->window_index);
        print(" origin="); w32_trace_int(dc->origin_x);
        print(","); w32_trace_int(dc->origin_y);
        print(" viewport="); w32_trace_int(dc->viewport_org_x);
        print(","); w32_trace_int(dc->viewport_org_y);
        print(" windoworg="); w32_trace_int(dc->window_org_x);
        print(","); w32_trace_int(dc->window_org_y);
        print(" canvas="); w32_trace_int(c.origin_x);
        print(","); w32_trace_int(c.origin_y);
        print(" "); w32_trace_int(c.width);
        print("x"); w32_trace_int(c.height);
        print(" bitmap="); w32_trace_int(dc->bitmap);
        print(" clip="); w32_trace_int(c.clip_x0);
        print(","); w32_trace_int(c.clip_y0);
        print("-"); w32_trace_int(c.clip_x1);
        print(","); w32_trace_int(c.clip_y1);
        print("\n");
    }
    if (clip && w32_paint_trace_count < 300)
        W32_PAINT_TRACE("DrawThemeClip", clip->left, clip->top,
                        clip->right - clip->left,
                        clip->bottom - clip->top, 0);
    if (w32_ms_loaded &&
        w32_ms_draw_part(&c, t->class_id, part, state, rect->left,
                         rect->top, w, h, 0)) {
        // Real .msstyles part (Explorer taskbar/start parts
        // included). Undefined parts fall through to the flat
        // drawing below.
    } else if (w32_ui_theme_is(t, "TaskbarPearl")) {
        // The Start pearl: a four-pane window glyph on a
        // transparent ground (the taskbar shows through), white
        // at rest and brighter on the accent when hot/pressed.
        // Filling the rect with a button face and framing it --
        // the generic part drawing -- is not the pearl.
        if (state >= 2)
            w32_fill_rect(&c, rect->left - 14, rect->top - 7,
                          w + 28, h + 14,
                          state >= 3 ? w32_rgb(0, 90, 158)
                                     : w32_rgb(43, 43, 43));
        int gap = w >= 14 ? 2 : 1;
        int left_w = (w - gap) * 42 / 100;
        int right_w = w - gap - left_w;
        int top_h = (h - gap) * 46 / 100;
        int bottom_h = h - gap - top_h;
        // Light taskbar at rest: the pearl is dark (white on
        // the light strip was invisible); hot/pressed it sits
        // on the dark/accent ground and turns white.
        w32_u32 glyph = state >= 2 ? w32_rgb(255, 255, 255)
                                   : w32_rgb(0, 0, 0);
        w32_fill_rect(&c, rect->left, rect->top, left_w, top_h, glyph);
        w32_fill_rect(&c, rect->left + left_w + gap, rect->top,
                      right_w, top_h, glyph);
        w32_fill_rect(&c, rect->left, rect->top + top_h + gap,
                      left_w, bottom_h, glyph);
        w32_fill_rect(&c, rect->left + left_w + gap,
                      rect->top + top_h + gap, right_w, bottom_h,
                      glyph);
    } else {
        w32_fill_rect(&c, rect->left, rect->top, w, h,
                      w32_colorref(w32_ui_theme_fill_color(t, part,
                                                           state)));
        w32_frame_rect(&c, rect->left, rect->top, w, h,
                       w32_rgb(160, 160, 160));
    }
    c.clip_x0 = saved[0];
    c.clip_y0 = saved[1];
    c.clip_x1 = saved[2];
    c.clip_y1 = saved[3];
    if (w32_paint_trace_count < 300) {
        int nonzero = 0;
        for (int j = 0; j < c.height; ++j)
            for (int i = 0; i < c.width; ++i)
                if (c.pixels[j * c.stride + i]) ++nonzero;
        print("win32 trace: paint DrawThemeDone bitmap=");
        w32_trace_int(dc->bitmap);
        print(" nonzero="); w32_trace_int(nonzero);
        print("\n");
    }
    return W32_S_OK;
}
struct W32DtBgOptions {
    w32_u32 size, flags;
    struct W32Rect clip_rect;
};
static W32_API w32_hresult w32_DrawThemeBackgroundEx(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, const struct W32DtBgOptions* options) {
    const struct W32Rect* clip =
        options && (options->flags & 1) ? &options->clip_rect
                                        : (const struct W32Rect*)0;
    return w32_DrawThemeBackground(theme, hdc, part, state, rect, clip);
}
static W32_API w32_hresult w32_GetThemeBackgroundContentRect(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, struct W32Rect* content) {
    (void)hdc;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !rect || !content) return W32_E_INVALIDARG;
    struct W32MsMargins m;
    int have = w32_ms_get_margins(t->class_id, part, state, 3602,
                                  &m); // TMT_CONTENTMARGINS
    *content = *rect;
    content->left += have ? m.left : 2;
    content->top += have ? m.top : 2;
    content->right -= have ? m.right : 2;
    content->bottom -= have ? m.bottom : 2;
    return W32_S_OK;
}
static W32_API w32_hresult w32_GetThemeBackgroundExtent(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* content, struct W32Rect* extent) {
    (void)hdc;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !content || !extent) return W32_E_INVALIDARG;
    struct W32MsMargins m;
    int have = w32_ms_get_margins(t->class_id, part, state, 3602,
                                  &m);
    *extent = *content;
    extent->left -= have ? m.left : 2;
    extent->top -= have ? m.top : 2;
    extent->right += have ? m.right : 2;
    extent->bottom += have ? m.bottom : 2;
    return W32_S_OK;
}
static W32_API w32_hresult w32_DrawThemeEdge(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, w32_u32 edge, w32_u32 flags,
    struct W32Rect* content) {
    (void)part; (void)state; (void)edge;
    if (!w32_ui_theme_of(theme)) return W32_E_INVALIDARG;
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc || !rect) return W32_E_INVALIDARG;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return W32_E_INVALIDARG;
    int w = rect->right - rect->left;
    int h = rect->bottom - rect->top;
    if (flags & 0x2000) // BF_MIDDLE: fill the interior too
        w32_fill_rect(&c, rect->left, rect->top, w, h,
                      w32_colorref(w32_sys_color(15)));
    w32_frame_rect(&c, rect->left, rect->top, w, h,
                   w32_rgb(160, 160, 160));
    if (content) {
        *content = *rect;
        content->left += 1;
        content->top += 1;
        content->right -= 1;
        content->bottom -= 1;
    }
    return W32_S_OK;
}
static W32_API w32_hresult w32_DrawThemeIcon(
    void* theme, void* hdc, int part, int state,
    const struct W32Rect* rect, void* image_list, int index) {
    (void)part; (void)state;
    if (!w32_ui_theme_of(theme) || !rect) return W32_E_INVALIDARG;
    return w32_ImageList_Draw(image_list, index, hdc, rect->left,
                              rect->top, 0)
               ? W32_S_OK
               : W32_E_INVALIDARG;
}
struct W32DttOptions {
    w32_u32 size, flags;
    w32_u32 text_color, border_color, shadow_color;
    int shadow_type;
    struct W32Point shadow_offset;
    int border_size, font_prop_id, color_prop_id, state_id;
    int apply_overlay;
    int glow_size;
    void* callback;
    w32_i64 param;
};
static W32_API w32_hresult w32_DrawThemeTextEx(
    void* theme, void* hdc, int part, int state,
    const unsigned short* text, int length, w32_u32 flags,
    struct W32Rect* rect, const struct W32DttOptions* options) {
    struct W32Theme* t = w32_ui_theme_of(theme);
    struct W32DC* dc = w32_dc_of(hdc);
    if (!t || !dc || !text || !rect) return W32_E_INVALIDARG;
    w32_u32 color = w32_ui_theme_text_color(t, part, state);
    if (options && (options->flags & 1)) // DTT_TEXTCOLOR
        color = options->text_color;
    w32_u32 old = dc->text_color;
    int old_bk = dc->bk_mode;
    dc->text_color = color;
    dc->bk_mode = 1; // transparent over the themed background
    char buf[1024];
    if (length < 0) length = w32_wstrlen(text);
    unsigned short wide[512];
    if (length > 511) length = 511;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    // DT_CALCRECT (0x400) inside flags is honoured by DrawTextA.
    int in_w = rect->right - rect->left;
    int in_h = rect->bottom - rect->top;
    w32_DrawTextA(hdc, buf, -1, rect, flags);
    { static int n; if (n++ < 60) {
        print("win32 trace: DrawThemeTextEx theme="); print(t->class_name);
        print(" part="); print_uint((unsigned int)part);
        print(" flags="); print_uint(flags);
        print(" in="); w32_trace_int(in_w);
        print("x"); w32_trace_int(in_h);
        print(" out="); w32_trace_int(rect->right - rect->left);
        print("x"); w32_trace_int(rect->bottom - rect->top);
        print(" text="); print(buf); print("\n"); } }
    dc->text_color = old;
    dc->bk_mode = old_bk;
    return W32_S_OK;
}
static W32_API w32_hresult w32_DrawThemeText(
    void* theme, void* hdc, int part, int state,
    const unsigned short* text, int length, w32_u32 flags,
    w32_u32 flags2, const struct W32Rect* rect) {
    (void)flags2;
    if (!rect) return W32_E_INVALIDARG;
    struct W32Rect copy = *rect;
    return w32_DrawThemeTextEx(theme, hdc, part, state, text, length,
                               flags, &copy,
                               (const struct W32DttOptions*)0);
}
static W32_API w32_hresult w32_GetThemeTextExtent(
    void* theme, void* hdc, int part, int state,
    const unsigned short* text, int length, w32_u32 flags,
    const struct W32Rect* bounding, struct W32Rect* extent) {
    (void)part; (void)state;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !hdc || !text || !extent) return W32_E_INVALIDARG;
    if (length < 0) length = w32_wstrlen(text);
    unsigned short wide[512];
    if (length > 511) length = 511;
    for (int i = 0; i < length; ++i) wide[i] = text[i];
    wide[length] = 0;
    char buf[1024];
    w32_copy_wstr(buf, (int)sizeof(buf), wide);
    struct W32Rect rect = bounding ? *bounding
                                  : (struct W32Rect){0, 0, 0, 0};
    // Measure with DT_CALCRECT; a zero-width bounding rect means
    // "natural width", so widen it before measuring.
    if (rect.right - rect.left <= 0) rect.right = rect.left + 4096;
    w32_DrawTextA(hdc, buf, -1, &rect, flags | 0x400u);
    *extent = rect;
    return W32_S_OK;
}
static W32_API w32_hresult w32_DrawThemeParentBackground(
    void* hwnd, void* hdc, const struct W32Rect* rect) {
    struct W32DC* dc = w32_dc_of(hdc);
    if (!dc) return W32_E_INVALIDARG;
    struct W32Canvas c;
    if (!w32_dc_canvas(dc, &c)) return W32_E_INVALIDARG;
    struct W32Rect area;
    if (rect) {
        area = *rect;
    } else if (w32_ui_win(hwnd)) {
        w32_GetClientRect(hwnd, &area);
    } else {
        return W32_E_INVALIDARG;
    }
    // Parent background in this model is the window colour.
    w32_fill_rect(&c, area.left, area.top, area.right - area.left,
                  area.bottom - area.top,
                  w32_colorref(w32_sys_color(5)));
    return W32_S_OK;
}
static W32_API w32_hresult w32_SetWindowTheme(
    void* hwnd, const unsigned short* app_name,
    const unsigned short* sub_id_list) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return W32_E_INVALIDARG;
    if (app_name)
        w32_copy_wstr(w32_window_theme_app[index], 64, app_name);
    else
        w32_window_theme_app[index][0] = '\0';
    if (sub_id_list)
        w32_copy_wstr(w32_window_theme_sub[index], 64, sub_id_list);
    else
        w32_window_theme_sub[index][0] = '\0';
    w32_post(index, 0x031A, 0, 0); // WM_THEMECHANGED
    w32_invalidate(index);
    return W32_S_OK;
}
static W32_API void* w32_GetWindowTheme(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return (void*)0;
    const char* sub = w32_window_theme_sub[index];
    if (!sub[0]) sub = "Window";
    unsigned short wide[64];
    w32_copy_to_wstr(wide, 64, sub);
    return w32_ui_open_theme(wide);
}
static W32_API w32_u32 w32_GetThemeSysColor(void* theme, int color_id) {
    (void)theme;
    return w32_sys_color(color_id);
}
static W32_API void* w32_GetThemeSysColorBrush(void* theme,
                                               int color_id) {
    (void)theme;
    return w32_GetSysColorBrush(color_id);
}
static W32_API int w32_GetThemeSysInt(void* theme, int int_id,
                                      int* value) {
    (void)theme;
    if (!value) return W32_E_INVALIDARG;
    switch (int_id) {
    case 1301: *value = 32; return W32_S_OK; // TMT_MINCOLORDEPTH
    default: return W32_E_PROP_ID_UNSUPPORTED;
    }
}
static W32_API int w32_GetThemeSysBool(void* theme, int bool_id) {
    (void)theme;
    switch (bool_id) {
    case 1001: return 0; // TMT_FLATMENUS
    default: return 0;
    }
}
static W32_API w32_hresult w32_GetThemeSysFont(void* theme, int font_id,
                                               struct W32LogFontW* font) {
    (void)font_id;
    return w32_GetThemeFont(theme, (void*)0, 0, 0, 0, font);
}
static W32_API w32_hresult w32_GetThemeTransitionDuration(
    void* theme, int part, int state_from, int state_to,
    int property, w32_u32* duration) {
    (void)part; (void)state_from; (void)state_to; (void)property;
    if (!w32_ui_theme_of(theme) || !duration) return W32_E_INVALIDARG;
    *duration = 0; // state changes are instant in this runtime
    return W32_S_OK;
}

static W32_API w32_hresult w32_DrawThemeParentBackground(
    void* hwnd, void* hdc, const struct W32Rect* rect);
// Theme APIs that were unregistered: the generic import stub
// returned 0, which for HRESULT APIs reads as S_OK with the
// output untouched (a NULL bitmap the caller then blits --
// one way the Start glyph stayed invisible). Answer honestly.
static W32_API void* w32_OpenThemeDataEx(void* hwnd,
                                         const unsigned short* class_list,
                                         w32_u32 flags) {
    (void)flags;
    return w32_OpenThemeData(hwnd, class_list);
}
static W32_API w32_hresult w32_GetThemeBitmap(void* theme, int part,
                                              int state, int property,
                                              w32_u32 flags,
                                              void** bitmap) {
    (void)flags;
    struct W32Theme* t = w32_ui_theme_of(theme);
    if (!t || !bitmap) return W32_E_INVALIDARG;
    *bitmap = (void*)0;
    // Real part bitmap from the loaded theme, one state frame.
    int image_id = 0;
    int prop = property == 3002 ? 3002 : 3001;
    if (!w32_ms_get_property(t->class_id, part, state, prop,
                             &image_id))
        return W32_E_PROP_ID_UNSUPPORTED;
    struct W32MsImage* img = w32_ms_image(image_id);
    if (!img) return W32_E_PROP_ID_UNSUPPORTED;
    int count = 1;
    w32_ms_get_property(t->class_id, part, state, 2401, &count);
    int fw, fh, vertical;
    count = w32_ms_frame_size(img, count, &fw, &fh, &vertical);
    int frame = state > 0 ? state - 1 : 0;
    if (frame >= count) frame = count - 1;
    void* bmp = w32_CreateBitmap(fw, fh, 1, 32, (const void*)0);
    if (!bmp) return W32_E_OUTOFMEMORY;
    int index = w32_gdi_index(bmp, W32_GDI_BITMAP);
    if (index >= 0 && w32_gdi[index].pixels) {
        int x0 = vertical ? 0 : frame * fw;
        int y0 = vertical ? frame * fh : 0;
        for (int j = 0; j < fh; ++j)
            for (int i = 0; i < fw; ++i)
                w32_gdi[index].pixels[j * fw + i] =
                    img->pixels[(y0 + j) * img->width + x0 + i];
    }
    *bitmap = bmp;
    return W32_S_OK;
}
static W32_API w32_hresult w32_GetThemeString(void* theme, int part,
                                              int state, int property,
                                              unsigned short* buffer,
                                              int capacity) {
    (void)part; (void)state; (void)property;
    if (!w32_ui_theme_of(theme) || !buffer || capacity <= 0)
        return W32_E_INVALIDARG;
    buffer[0] = 0;
    return W32_E_PROP_ID_UNSUPPORTED;
}
static W32_API w32_hresult w32_GetThemePosition(void* theme, int part,
                                                int state, int property,
                                                struct W32Point* point) {
    (void)part; (void)state; (void)property;
    if (!w32_ui_theme_of(theme) || !point) return W32_E_INVALIDARG;
    point->x = 0;
    point->y = 0;
    return W32_E_PROP_ID_UNSUPPORTED;
}
static W32_API w32_hresult w32_GetThemeRect(void* theme, int part,
                                            int state, int property,
                                            struct W32Rect* rect) {
    (void)part; (void)state; (void)property;
    if (!w32_ui_theme_of(theme) || !rect) return W32_E_INVALIDARG;
    rect->left = rect->top = rect->right = rect->bottom = 0;
    return W32_E_PROP_ID_UNSUPPORTED;
}
static W32_API w32_hresult w32_GetThemeFilename(void* theme, int part,
                                                int state, int property,
                                                unsigned short* buffer,
                                                int capacity) {
    (void)part; (void)state; (void)property;
    if (!w32_ui_theme_of(theme) || !buffer || capacity <= 0)
        return W32_E_INVALIDARG;
    buffer[0] = 0;
    return W32_E_PROP_ID_UNSUPPORTED;
}
static W32_API w32_hresult w32_DrawThemeParentBackgroundEx(
    void* hwnd, void* hdc, w32_u32 flags, const struct W32Rect* rect) {
    (void)flags;
    return w32_DrawThemeParentBackground(hwnd, hdc, rect);
}

// ---- UxTheme: buffered paint -----------------------------------------
#define W32_MAX_BUFFERED_PAINTS 16
struct W32BufferedPaint {
    int used;
    void* target_dc;
    void* mem_dc;
    void* bitmap;
    struct W32Rect rect;
    int format; // BPBF_COMPATIBLEBITMAP 0 / TOPDOWNDIB 1 / DIB 2 /
                // TOPDOWNMONODIB 3
    w32_u32 flags;      // BPPF_* from BP_PAINTPARAMS
    w32_u32 blend;      // BLENDFUNCTION by value, 0 = none given
    int has_blend;
};
static struct W32BufferedPaint w32_buffered[W32_MAX_BUFFERED_PAINTS];
static int w32_buffered_paint_refs;
static struct W32BufferedPaint* w32_ui_buffered_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if (v < 0x38001 || v >= 0x38001 + W32_MAX_BUFFERED_PAINTS)
        return (struct W32BufferedPaint*)0;
    struct W32BufferedPaint* bp = &w32_buffered[v - 0x38001];
    return bp->used ? bp : (struct W32BufferedPaint*)0;
}
struct W32BpPaintParams {
    w32_u32 size, flags;
    const struct W32Rect* exclude;
    const void* blend;
};
static W32_API w32_hresult w32_BufferedPaintInit(void) {
    ++w32_buffered_paint_refs;
    return W32_S_OK;
}
static W32_API w32_hresult w32_BufferedPaintUnInit(void) {
    if (w32_buffered_paint_refs > 0) --w32_buffered_paint_refs;
    return W32_S_OK;
}
static W32_API void* w32_BeginBufferedPaint(
    void* target_dc, const struct W32Rect* rect, int format,
    const struct W32BpPaintParams* params, void** mem_dc_out) {
    if (!w32_dc_of(target_dc) || !rect || !mem_dc_out)
        return (void*)0;
    int w = rect->right - rect->left;
    int h = rect->bottom - rect->top;
    W32_PAINT_TRACE("BeginBufferedPaint", rect->left, rect->top,
                    w, h, (unsigned int)format);
    if (w <= 0 || h <= 0) return (void*)0;
    for (int i = 0; i < W32_MAX_BUFFERED_PAINTS; ++i) {
        if (w32_buffered[i].used) continue;
        struct W32BufferedPaint* bp = &w32_buffered[i];
        bp->bitmap = w32_CreateBitmap(w, h, 1, 32, (const void*)0);
        bp->mem_dc = w32_CreateCompatibleDC(target_dc);
        if (!bp->bitmap || !bp->mem_dc) {
            if (bp->bitmap) w32_DeleteObject(bp->bitmap);
            if (bp->mem_dc) w32_DeleteDC(bp->mem_dc);
            return (void*)0;
        }
        w32_SelectObject(bp->mem_dc, bp->bitmap);
        bp->used = 1;
        bp->target_dc = target_dc;
        bp->rect = *rect;
        bp->format = format;
        bp->flags = params ? params->flags : 0;
        bp->has_blend = params && params->blend != (const void*)0;
        bp->blend = bp->has_blend
                        ? *(const w32_u32*)params->blend
                        : 0;
        if (bp->flags & 0x00000001u) { // BPPF_ERASE
            // Erased buffer starts transparent black; the caller
            // paints with alpha and End blends it over the
            // target. Copying the target in here (the old code)
            // and blitting back opaque painted black rectangles
            // over the taskbar buttons.
            int bi = w32_gdi_index(bp->bitmap, W32_GDI_BITMAP);
            if (bi >= 0 && w32_gdi[bi].pixels)
                for (int k = 0; k < w * h; ++k)
                    w32_gdi[bi].pixels[k] = 0;
        } else {
            // Start from the target's current pixels so partial
            // painting composes over what is already there.
            w32_BitBlt(bp->mem_dc, 0, 0, w, h, target_dc,
                       rect->left, rect->top, 0x00CC0020);
        }
        // The memory DC uses the target's coordinate space: a
        // caller painting at rect.left/top must land at bitmap
        // (0,0), so shift the viewport origin by -rect origin.
        w32_SetViewportOrgEx(bp->mem_dc, -rect->left, -rect->top,
                             (void*)0);
        *mem_dc_out = bp->mem_dc;
        return (void*)(unsigned long)(0x38001 + i);
    }
    w32_last_error = 8;
    return (void*)0;
}
static W32_API w32_hresult w32_EndBufferedPaint(void* handle,
                                                int update_target) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    if (!bp) return W32_E_INVALIDARG;
    int w = bp->rect.right - bp->rect.left;
    int h = bp->rect.bottom - bp->rect.top;
    if (update_target) {
        // Undo the target-space viewport shift before blitting
        // the bitmap back, or the source would be offset.
        w32_SetViewportOrgEx(bp->mem_dc, 0, 0, (void*)0);
        if (bp->has_blend) {
            // BP_PAINTPARAMS blend function: composite with
            // per-pixel/constant alpha instead of an opaque
            // copy, so transparent buffer pixels leave the
            // target showing through.
            w32_AlphaBlend(bp->target_dc, bp->rect.left,
                           bp->rect.top, w, h, bp->mem_dc, 0, 0, w,
                           h, bp->blend);
        } else {
            w32_BitBlt(bp->target_dc, bp->rect.left, bp->rect.top,
                       w, h, bp->mem_dc, 0, 0, 0x00CC0020);
        }
    }
    w32_DeleteDC(bp->mem_dc);
    w32_DeleteObject(bp->bitmap);
    bp->used = 0;
    return W32_S_OK;
}
static W32_API void* w32_GetBufferedPaintDC(void* handle) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    return bp ? bp->mem_dc : (void*)0;
}
static W32_API void* w32_GetBufferedPaintTargetDC(void* handle) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    return bp ? bp->target_dc : (void*)0;
}
static W32_API w32_hresult w32_GetBufferedPaintTargetRect(
    void* handle, struct W32Rect* rect) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    if (!bp || !rect) return W32_E_INVALIDARG;
    *rect = bp->rect;
    return W32_S_OK;
}
static W32_API w32_hresult w32_GetBufferedPaintBits(void* handle,
                                                    w32_u32** bits,
                                                    int* row_pitch) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    if (!bp || !bits) return W32_E_INVALIDARG;
    int bi = w32_gdi_index(bp->bitmap, W32_GDI_BITMAP);
    if (bi < 0) return W32_E_INVALIDARG;
    *bits = w32_gdi[bi].pixels;
    if (row_pitch) {
        // Top-down formats report a negative pitch, as Windows.
        int pitch = w32_gdi[bi].width * 4;
        *row_pitch = bp->format == 2 ? pitch : -pitch;
    }
    return W32_S_OK;
}
static W32_API w32_hresult w32_BufferedPaintClear(
    void* handle, const struct W32Rect* rect) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    if (!bp) return W32_E_INVALIDARG;
    int bi = w32_gdi_index(bp->bitmap, W32_GDI_BITMAP);
    if (bi < 0 || !w32_gdi[bi].pixels) return W32_E_INVALIDARG;
    int x0 = 0, y0 = 0;
    int x1 = w32_gdi[bi].width, y1 = w32_gdi[bi].height;
    if (rect) {
        x0 = rect->left - bp->rect.left;
        y0 = rect->top - bp->rect.top;
        x1 = rect->right - bp->rect.left;
        y1 = rect->bottom - bp->rect.top;
    }
    for (int j = y0; j < y1; ++j) {
        if (j < 0 || j >= w32_gdi[bi].height) continue;
        for (int i = x0; i < x1; ++i) {
            if (i < 0 || i >= w32_gdi[bi].width) continue;
            w32_gdi[bi].pixels[j * w32_gdi[bi].width + i] = 0;
        }
    }
    return W32_S_OK;
}
static W32_API w32_hresult w32_BufferedPaintSetAlpha(
    void* handle, const struct W32Rect* rect, unsigned char alpha) {
    struct W32BufferedPaint* bp = w32_ui_buffered_of(handle);
    if (!bp) return W32_E_INVALIDARG;
    int bi = w32_gdi_index(bp->bitmap, W32_GDI_BITMAP);
    if (bi < 0 || !w32_gdi[bi].pixels) return W32_E_INVALIDARG;
    int x0 = 0, y0 = 0;
    int x1 = w32_gdi[bi].width, y1 = w32_gdi[bi].height;
    if (rect) {
        x0 = rect->left - bp->rect.left;
        y0 = rect->top - bp->rect.top;
        x1 = rect->right - bp->rect.left;
        y1 = rect->bottom - bp->rect.top;
    }
    for (int j = y0; j < y1; ++j) {
        if (j < 0 || j >= w32_gdi[bi].height) continue;
        for (int i = x0; i < x1; ++i) {
            if (i < 0 || i >= w32_gdi[bi].width) continue;
            w32_u32* pixel = &w32_gdi[bi].pixels[j * w32_gdi[bi].width + i];
            *pixel = (*pixel & 0x00FFFFFFu) | ((w32_u32)alpha << 24);
        }
    }
    return W32_S_OK;
}

// ---- dwmapi ------------------------------------------------------------
static W32_API w32_hresult w32_DwmIsCompositionEnabled(int* enabled) {
    if (!enabled) return W32_E_INVALIDARG;
    *enabled = 1; // Aero glass frame is composited
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmEnableComposition(w32_u32 action) {
    // DWM_EC_ENABLECOMPOSITION 1 is already the state; disabling
    // composition is not supported by the frame.
    return action == 1 ? W32_S_OK : W32_E_NOTIMPL;
}
static W32_API w32_hresult w32_DwmGetWindowAttribute(void* hwnd,
                                                     w32_u32 attribute,
                                                     void* value,
                                                     w32_u32 size) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win || !value) return W32_E_INVALIDARG;
    switch (attribute) {
    case 1: // DWMWA_NCRENDERING_ENABLED
        if (size < 4) return W32_E_INVALIDARG;
        *(int*)value = 1;
        return W32_S_OK;
    case 5: { // DWMWA_CAPTION_BUTTON_BOUNDS
        if (size < sizeof(struct W32Rect)) return W32_E_INVALIDARG;
        struct W32Rect* r = (struct W32Rect*)value;
        int x, y, w, h;
        w32_caption_button_rect(win, 0, &x, &y, &w, &h);
        r->left = x - win->x;
        r->top = y - win->y;
        r->right = r->left + w * 3 + 6;
        r->bottom = r->top + h;
        return W32_S_OK;
    }
    case 9: // DWMWA_EXTENDED_FRAME_BOUNDS
        if (size < sizeof(struct W32Rect)) return W32_E_INVALIDARG;
        w32_GetWindowRect(hwnd, (struct W32Rect*)value);
        return W32_S_OK;
    case 14: // DWMWA_CLOAKED
        if (size < 4) return W32_E_INVALIDARG;
        *(int*)value = 0;
        return W32_S_OK;
    case 37: // DWMWA_VISIBLE_FRAME_BORDER_THICKNESS
        if (size < 4) return W32_E_INVALIDARG;
        *(int*)value = W32_BORDER;
        return W32_S_OK;
    default:
        if (attribute >= 40) return W32_E_INVALIDARG;
        if (size < 4) return W32_E_INVALIDARG;
        *(int*)value = w32_dwm_attr_set[index][attribute]
                           ? w32_dwm_attrs[index][attribute]
                           : 0;
        return W32_S_OK;
    }
}
static W32_API w32_hresult w32_DwmSetWindowAttribute(
    void* hwnd, w32_u32 attribute, const void* value, w32_u32 size) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || !value) return W32_E_INVALIDARG;
    if (attribute == 5 || attribute == 9 || attribute == 14 ||
        attribute >= 40)
        return W32_E_INVALIDARG; // read-only / unknown attributes
    if (size < 4) return W32_E_INVALIDARG;
    // Stored and readable back; visual effects (dark mode, corner
    // preference, backdrop) are not applied by the frame (limit).
    { static int n; if (n++ < 40) {
        print("win32 trace: DwmSetWindowAttribute class=");
        print(w32_windows[index].class_name);
        print(" attr="); w32_trace_int((int)attribute);
        print(" value="); w32_trace_int(*(const int*)value);
        print("\n"); } }
    w32_dwm_attrs[index][attribute] = *(const int*)value;
    w32_dwm_attr_set[index][attribute] = 1;
    w32_invalidate(index);
    return W32_S_OK;
}
struct W32DwmBlurBehind {
    w32_u32 flags;
    int enable;
    void* region;
    int transition_on_maximized;
};
static W32_API w32_hresult w32_DwmEnableBlurBehindWindow(
    void* hwnd, const struct W32DwmBlurBehind* blur) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || !blur) return W32_E_INVALIDARG;
    if (blur->flags & ~7u) return W32_E_INVALIDARG;
    struct W32LayeredState* st = &w32_layered[index];
    if (blur->flags & 1) st->blur_enabled = blur->enable;
    if (blur->flags & 2) { // DWM_BB_BLURREGION
        int region = w32_gdi_index(blur->region, W32_GDI_REGION);
        if (blur->region && region < 0) return W32_E_INVALIDARG;
        if (region >= 0) {
            st->blur_region_set = 1;
            st->blur_x = w32_gdi[region].x;
            st->blur_y = w32_gdi[region].y;
            st->blur_w = w32_gdi[region].width;
            st->blur_h = w32_gdi[region].height;
        } else {
            st->blur_region_set = 0;
        }
    }
    w32_invalidate(index);
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmExtendFrameIntoClientArea(
    void* hwnd, const struct W32Margins* margins) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || !margins) return W32_E_INVALIDARG;
    struct W32LayeredState* st = &w32_layered[index];
    st->frame_margins[0] = margins->left_width;
    st->frame_margins[1] = margins->right_width;
    st->frame_margins[2] = margins->top_height;
    st->frame_margins[3] = margins->bottom_height;
    st->frame_margins_set = 1;
    w32_invalidate(index);
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmGetColorizationColor(
    w32_u32* color, int* opaque_blend) {
    if (!color) return W32_E_INVALIDARG;
    // .theme ColorizationColor when a theme is loaded, else
    // the frame's Aero blue (ARGB either way).
    *color = w32_ms_colorization ? w32_ms_colorization
                                 : 0xFF3D6E9Eu;
    if (opaque_blend)
        *opaque_blend = w32_ms_transparency ? 0 : 1;
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmRegisterThumbnail(void* destination,
                                                    void* source,
                                                    void** thumbnail) {
    (void)destination; (void)source;
    if (thumbnail) *thumbnail = (void*)0;
    // No live-thumbnail surface in the compositor; refusing beats
    // handing out a handle that never draws.
    return W32_E_NOTIMPL;
}
static W32_API w32_hresult w32_DwmUnregisterThumbnail(void* thumbnail) {
    (void)thumbnail;
    return W32_E_INVALIDARG; // none can be registered (see above)
}
static W32_API w32_hresult w32_DwmUpdateThumbnailProperties(
    void* thumbnail, const void* properties) {
    (void)thumbnail; (void)properties;
    return W32_E_INVALIDARG;
}
static W32_API w32_hresult w32_DwmQueryThumbnailSourceSize(
    void* thumbnail, struct W32Size* size) {
    (void)thumbnail; (void)size;
    return W32_E_INVALIDARG;
}
static W32_API w32_hresult w32_DwmInvalidateIconicBitmaps(void* hwnd) {
    if (!w32_ui_win(hwnd)) return W32_E_INVALIDARG;
    return W32_S_OK; // no iconic bitmap cache to invalidate
}
static W32_API w32_hresult w32_DwmSetIconicThumbnail(
    void* hwnd, void* bitmap, w32_u32 flags) {
    (void)hwnd; (void)bitmap; (void)flags;
    return W32_E_NOTIMPL; // no iconic representation surface
}
static W32_API w32_hresult w32_DwmSetIconicLivePreviewBitmap(
    void* hwnd, void* bitmap, struct W32Point* offset, w32_u32 flags) {
    (void)hwnd; (void)bitmap; (void)offset; (void)flags;
    return W32_E_NOTIMPL;
}
static W32_API w32_hresult w32_DwmFlush(void) {
    w32_present_full();
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmEnableMMCSS(int enable) {
    (void)enable;
    return W32_E_NOTIMPL; // no multimedia scheduling class here
}
static W32_API int w32_DwmDefWindowProc(void* hwnd, w32_u32 message,
                                        w32_u64 wparam, w32_i64 lparam,
                                        w32_i64* result) {
    (void)hwnd; (void)message; (void)wparam; (void)lparam;
    if (result) *result = 0;
    return 0; // not handled; caller falls through to DefWindowProc
}
struct W32DwmTimingInfo {
    w32_u32 size;
    w32_u32 rate_refresh_numerator, rate_refresh_denominator;
    w32_u64 qpc_refresh_period;
    w32_u32 rate_compose_numerator, rate_compose_denominator;
    w32_u64 qpc_vblank;
    w32_u64 refresh_count;
    w32_u32 dx_refresh_count;
    w32_u64 qpc_compose;
    w32_u64 frame_count;
    w32_u32 dx_present_count;
    w32_u64 refresh_frame;
    w32_u64 frame_submitted;
    w32_u32 dx_present_submitted;
    w32_u64 frame_confirmed;
    w32_u32 dx_present_confirmed;
    w32_u64 refresh_confirmed;
    w32_u32 dx_refresh_confirmed;
    w32_u64 frames_late;
    w32_u32 frames_outstanding;
    w32_u64 frame_displayed;
    w32_u64 qpc_frame_displayed;
    w32_u64 refresh_frame_displayed;
    w32_u64 frame_complete;
    w32_u64 qpc_frame_complete;
    w32_u64 frame_pending;
    w32_u64 qpc_frame_pending;
    w32_u64 frames_displayed, frames_complete, frames_pending;
    w32_u64 frames_available, frames_dropped, frames_missed;
    w32_u64 refresh_next_displayed, refresh_next_presented;
    w32_u64 refreshes_displayed, refreshes_presented, refresh_started;
    w32_u64 pixels_received, pixels_drawn, buffers_empty;
};
static W32_API w32_hresult w32_DwmGetCompositionTimingInfo(
    void* hwnd, struct W32DwmTimingInfo* info) {
    (void)hwnd;
    if (!info || info->size < sizeof(*info)) return W32_E_INVALIDARG;
    unsigned char* p = (unsigned char*)info;
    for (unsigned int i = 0; i < sizeof(*info); ++i) p[i] = 0;
    info->size = sizeof(*info);
    // Nominal 60 Hz presentation; counters track elapsed time.
    info->rate_refresh_numerator = 60;
    info->rate_refresh_denominator = 1;
    info->qpc_refresh_period = 166667; // 100 ns units
    info->rate_compose_numerator = 60;
    info->rate_compose_denominator = 1;
    w32_u64 frames = (w32_u64)(w32_now_ms() - w32_start_ms) * 60 / 1000;
    info->refresh_count = frames;
    info->frame_count = frames;
    info->frames_displayed = frames;
    info->frames_complete = frames;
    return W32_S_OK;
}
static W32_API w32_hresult w32_DwmSetPresentParameters(
    void* hwnd, const void* params) {
    (void)hwnd; (void)params;
    return W32_E_NOTIMPL;
}

// ---- reset -------------------------------------------------------------
static int w32_ui_draw_hicon(void* handle, struct W32Canvas* c,
                             int x, int y, int w, int h) {
    int stock_id;
    struct W32Icon* icon = w32_ui_icon_of(handle, &stock_id);
    if (!icon && stock_id < 0) return 0;
    if (icon && icon->color_bitmap) {
        int bi = w32_gdi_index(icon->color_bitmap, W32_GDI_BITMAP);
        if (bi >= 0 && w32_gdi[bi].pixels) {
            int sw = w32_gdi[bi].width, sh = w32_gdi[bi].height;
            for (int j = 0; j < h; ++j)
                for (int i = 0; i < w; ++i) {
                    w32_u32 pixel =
                        w32_gdi[bi].pixels[(j * sh / h) * sw +
                                           i * sw / w];
                    if ((pixel >> 24) == 0 && pixel != 0) {
                        // 24bpp-style pixel: opaque.
                        pixel |= 0xFF000000u;
                    }
                    if (pixel == 0) continue;
                    w32_canvas_put(c, x + i, y + j, pixel);
                }
            return 1;
        }
    }
    w32_ui_draw_generic_icon(c, x, y, w, h);
    return 1;
}
// ImageList icon entry points (the image-list table lives in
// win32_explorer_user.h; icons live here).
static W32_API int w32_ImageList_AddIcon(void* list, void* icon) {
    struct W32ImageList* il = w32_image_list_of(list);
    if (!il) return -1;
    void* color = (void*)0;
    struct W32IconInfo info;
    if (w32_GetIconInfo(icon, &info)) color = info.color_bitmap;
    int at = w32_ImageList_Add(list, color,
                               info.mask_bitmap);
    if (info.color_bitmap) w32_DeleteObject(info.color_bitmap);
    if (info.mask_bitmap) w32_DeleteObject(info.mask_bitmap);
    return at;
}
static W32_API int w32_ImageList_ReplaceIcon(void* list, int index,
                                             void* icon) {
    struct W32ImageList* il = w32_image_list_of(list);
    if (!il || index < 0 || index >= il->count) return -1;
    struct W32IconInfo info;
    if (!w32_GetIconInfo(icon, &info)) return -1;
    int ok = w32_ImageList_Replace(list, index, info.color_bitmap,
                                   info.mask_bitmap);
    if (info.color_bitmap) w32_DeleteObject(info.color_bitmap);
    if (info.mask_bitmap) w32_DeleteObject(info.mask_bitmap);
    return ok ? index : -1;
}
static W32_API void* w32_ImageList_GetIcon(void* list, int index,
                                           w32_u32 flags) {
    (void)flags;
    struct W32ImageList* il = w32_image_list_of(list);
    if (!il || index < 0 || index >= il->count) return (void*)0;
    struct W32IconInfo info;
    info.is_icon = 1;
    info.hotspot_x = 0;
    info.hotspot_y = 0;
    info.mask_bitmap = il->masks[index];
    info.color_bitmap = il->images[index];
    return w32_CreateIconIndirect(&info);
}
static void w32_explorer_ui_reset(void) {
    w32_toolbar_hicon_hook = w32_ui_draw_hicon;
    w32_compositor_reset();
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        w32_display_affinity[i] = 0;
        w32_context_help_id[i] = 0;
        w32_window_rgn[i] = (void*)0;
        w32_window_theme_app[i][0] = '\0';
        w32_window_theme_sub[i][0] = '\0';
        for (int a = 0; a < 40; ++a) {
            w32_dwm_attrs[i][a] = 0;
            w32_dwm_attr_set[i][a] = 0;
        }
    }
    for (int i = 0; i < W32_MAX_DC; ++i) {
        w32_dc_text_align[i] = 0;
        w32_dc_stretch_mode[i] = 0;
    }
    for (int i = 0; i < W32_MAX_HOTKEYS; ++i) w32_hotkeys[i].used = 0;
    for (int i = 0; i < W32_MAX_PROPS; ++i) w32_props[i].used = 0;
    for (int i = 0; i < W32_MAX_ICONS; ++i) {
        w32_icons[i].used = 0;
        w32_icons[i].color_bitmap = (void*)0;
        w32_icons[i].mask_bitmap = (void*)0;
    }
    for (int i = 0; i < W32_MAX_THEMES; ++i) w32_themes[i].used = 0;
    for (int i = 0; i < W32_MAX_BUFFERED_PAINTS; ++i)
        w32_buffered[i].used = 0;
    w32_buffered_paint_refs = 0;
    w32_track_mouse.size = sizeof(w32_track_mouse);
    w32_track_mouse.flags = 0;
    w32_track_mouse.hwnd = (void*)0;
    w32_track_mouse.hover_time = 0;
    w32_process_dpi_aware = 1;
    w32_thread_dpi_context = (void*)(unsigned long)-4;
    w32_theme_active = 1;
    w32_theme_app_props = 7;
    w32_last_input_ms = 0;
}

// ---- comctl32 dynamic arrays (DSA / DPA) ---------------------------
// DSA stores fixed-size items by value; DPA stores pointers. Both
// are the same growable array here (DPA item size is one pointer).
// Programs reach these by ordinal through GetProcAddress on
// comctl32 (DSA_Create is ordinal 320, DPA_Create 328), so the
// symbol table registers the ordinal names too.
// Layout matches comctl32's DSA/DPA handle, which Explorer
// reads directly: cItem first, then capacity, item size and
// grow count, then the item buffer.
struct W32DynArray {
    int count;
    int capacity;
    int item_size;
    int grow;
    unsigned char* items;
};
static int w32_dyn_reserve(struct W32DynArray* array, int capacity) {
    if (!array) return 0;
    if (capacity <= array->capacity) return 1;
    int next = array->capacity > 0 ? array->capacity : 4;
    int grow = array->grow > 0 ? array->grow : 4;
    while (next < capacity) next += grow;
    unsigned char* items =
        (unsigned char*)w32_alloc(next * array->item_size, 1);
    if (!items) return 0;
    for (int i = 0; i < array->count * array->item_size; ++i)
        items[i] = array->items[i];
    array->items = items;
    array->capacity = next;
    return 1;
}
static struct W32DynArray* w32_dyn_create(int item_size, int grow) {
    if (item_size <= 0) {
        w32_last_error = 87;
        return (struct W32DynArray*)0;
    }
    struct W32DynArray* array =
        (struct W32DynArray*)w32_alloc(sizeof(*array), 1);
    if (!array) {
        w32_last_error = 8;
        return (struct W32DynArray*)0;
    }
    array->item_size = item_size;
    array->grow = grow;
    return array;
}
static int w32_dyn_insert(struct W32DynArray* array, int index,
                          const void* item) {
    if (!array || !item) return -1;
    if (index < 0 || index > array->count) index = array->count;
    if (!w32_dyn_reserve(array, array->count + 1)) return -1;
    for (int i = array->count; i > index; --i)
        for (int j = 0; j < array->item_size; ++j)
            array->items[i * array->item_size + j] =
                array->items[(i - 1) * array->item_size + j];
    const unsigned char* src = (const unsigned char*)item;
    for (int j = 0; j < array->item_size; ++j)
        array->items[index * array->item_size + j] = src[j];
    ++array->count;
    return index;
}
static int w32_dyn_delete(struct W32DynArray* array, int index) {
    if (!array || index < 0 || index >= array->count) return 0;
    for (int i = index; i + 1 < array->count; ++i)
        for (int j = 0; j < array->item_size; ++j)
            array->items[i * array->item_size + j] =
                array->items[(i + 1) * array->item_size + j];
    --array->count;
    return 1;
}
static W32_API void* w32_DSA_Create(int item_size, int grow) {
    void* array = w32_dyn_create(item_size, grow);
    print("win32 trace: DSA_Create item=");
    w32_trace_int(item_size);
    print(" grow="); w32_trace_int(grow);
    print(" result="); w32_trace_int(array != (void*)0);
    print("\n");
    return array;
}
static W32_API int w32_DSA_Destroy(void* handle) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array) return 0;
    array->count = 0;
    array->capacity = 0;
    array->items = (unsigned char*)0;
    return 1;
}
static W32_API int w32_DSA_DeleteAllItems(void* handle) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array) return 0;
    array->count = 0;
    return 1;
}
static W32_API void* w32_DSA_GetItemPtr(void* handle, int index) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array || index < 0 || index >= array->count)
        return (void*)0;
    return array->items + index * array->item_size;
}
static W32_API int w32_DSA_GetItem(void* handle, int index,
                                   void* item) {
    void* src = w32_DSA_GetItemPtr(handle, index);
    if (!src || !item) return 0;
    struct W32DynArray* array = (struct W32DynArray*)handle;
    unsigned char* dst = (unsigned char*)item;
    unsigned char* from = (unsigned char*)src;
    for (int j = 0; j < array->item_size; ++j) dst[j] = from[j];
    return 1;
}
static W32_API int w32_DSA_InsertItem(void* handle, int index,
                                      void* item) {
    return w32_dyn_insert((struct W32DynArray*)handle, index, item);
}
static W32_API int w32_DSA_SetItem(void* handle, int index,
                                   void* item) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array || !item) return 0;
    if (index < 0 || index >= array->count)
        return w32_dyn_insert(array, index, item) >= 0;
    unsigned char* dst = array->items + index * array->item_size;
    unsigned char* src = (unsigned char*)item;
    for (int j = 0; j < array->item_size; ++j) dst[j] = src[j];
    return 1;
}
static W32_API int w32_DSA_DeleteItem(void* handle, int index) {
    return w32_dyn_delete((struct W32DynArray*)handle, index);
}
static W32_API void* w32_DPA_Create(int grow) {
    return w32_dyn_create(8, grow);
}
static W32_API void* w32_DPA_CreateEx(int grow, void* heap) {
    (void)heap;
    return w32_dyn_create(8, grow);
}
static W32_API int w32_DPA_Destroy(void* handle) {
    return w32_DSA_Destroy(handle);
}
static W32_API int w32_DPA_Grow(void* handle, int capacity) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    return array && w32_dyn_reserve(array, capacity);
}
static W32_API void* w32_DPA_Clone(void* handle, void* clone) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array) return (void*)0;
    struct W32DynArray* copy = (struct W32DynArray*)clone;
    if (!copy) copy = w32_dyn_create(8, array->grow);
    if (!copy) return (void*)0;
    copy->count = 0;
    if (!w32_dyn_reserve(copy, array->count)) return (void*)0;
    for (int i = 0; i < array->count * 8; ++i)
        copy->items[i] = array->items[i];
    copy->count = array->count;
    return copy;
}
static W32_API void* w32_DPA_GetPtr(void* handle, int index) {
    void** slot = (void**)w32_DSA_GetItemPtr(handle, index);
    return slot ? *slot : (void*)0;
}
static W32_API int w32_DPA_GetPtrIndex(void* handle, void* ptr) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array) return -1;
    for (int i = 0; i < array->count; ++i)
        if (((void**)array->items)[i] == ptr) return i;
    return -1;
}
static W32_API int w32_DPA_InsertPtr(void* handle, int index,
                                     void* ptr) {
    return w32_dyn_insert((struct W32DynArray*)handle, index, &ptr);
}
static W32_API int w32_DPA_SetPtr(void* handle, int index,
                                  void* ptr) {
    return w32_DSA_SetItem(handle, index, &ptr);
}
static W32_API void* w32_DPA_DeletePtr(void* handle, int index) {
    void* ptr = w32_DPA_GetPtr(handle, index);
    return w32_dyn_delete((struct W32DynArray*)handle, index)
               ? ptr
               : (void*)0;
}
static W32_API int w32_DPA_DeleteAllPtrs(void* handle) {
    return w32_DSA_DeleteAllItems(handle);
}
typedef int (*W32DpaCompare)(void*, void*, w32_i64)
    __attribute__((ms_abi));
typedef int (*W32DpaCallback)(void*, void*) __attribute__((ms_abi));
static W32_API int w32_DPA_Sort(void* handle,
                                W32DpaCompare compare,
                                w32_i64 param) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array || !compare) return 0;
    void** items = (void**)array->items;
    for (int i = 1; i < array->count; ++i) {
        void* value = items[i];
        int j = i - 1;
        while (j >= 0 && compare(items[j], value, param) > 0) {
            items[j + 1] = items[j];
            --j;
        }
        items[j + 1] = value;
    }
    return 1;
}
static W32_API int w32_DPA_Search(void* handle, void* find,
                                  int start,
                                  W32DpaCompare compare,
                                  w32_i64 param, w32_u32 options) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array || !compare) return -1;
    if (start < 0) start = 0;
    int insertion = array->count;
    for (int i = start; i < array->count; ++i) {
        int order = compare(((void**)array->items)[i], find, param);
        if (order == 0) return i;
        if (order > 0) {
            insertion = i;
            break;
        }
    }
    // DPAS_INSERTBEFORE (2) / DPAS_INSERTAFTER (4): report where
    // the item would go in a sorted array.
    if (options & 2) return insertion;
    if (options & 4)
        return insertion > 0 ? insertion - 1 : 0;
    return -1;
}
static W32_API int w32_DPA_EnumCallback(void* handle,
                                        W32DpaCallback callback,
                                        void* data) {
    struct W32DynArray* array = (struct W32DynArray*)handle;
    if (!array || !callback) return 0;
    for (int i = 0; i < array->count; ++i)
        if (!callback(((void**)array->items)[i], data)) return 0;
    return 1;
}
static W32_API int w32_DPA_DestroyCallback(
    void* handle, W32DpaCallback callback, void* data) {
    int ok = w32_DPA_EnumCallback(handle, callback, data);
    w32_DPA_Destroy(handle);
    return ok;
}

// ---- oleacc role/state text ----------------------------------------
// GetRoleTextW(role, buffer, cch): localized role name for MSAA
// ROLE_SYSTEM_* values; returns characters copied excluding the
// terminator, or the required length when buffer is NULL.
static const char* w32_role_name(w32_u32 role) {
    // oleacc resolves the text as string id 1100 + (int)role in
    // oleaccrc, so a negative role reaches the strings below the
    // role block. Shell code relies on that: role -829 is id 271,
    // "Start", the Start button's accessible name.
    if ((int)role < 0) {
        switch (1100 + (int)role) {
        case 271: return "Start";
        default: return (const char*)0;
        }
    }
    switch (role) {
    case 0x00: return "unknown object";
    case 0x01: return "title bar";
    case 0x02: return "menu bar";
    case 0x03: return "scroll bar";
    case 0x04: return "grip";
    case 0x05: return "sound";
    case 0x06: return "cursor";
    case 0x07: return "caret";
    case 0x08: return "alert";
    case 0x09: return "window";
    case 0x0A: return "client";
    case 0x0B: return "popup menu";
    case 0x0C: return "menu item";
    case 0x0D: return "tooltip";
    case 0x0E: return "application";
    case 0x0F: return "document";
    case 0x10: return "pane";
    case 0x11: return "chart";
    case 0x12: return "dialog";
    case 0x13: return "border";
    case 0x14: return "grouping";
    case 0x15: return "separator";
    case 0x16: return "toolbar";
    case 0x17: return "status bar";
    case 0x18: return "table";
    case 0x19: return "column header";
    case 0x1A: return "row header";
    case 0x1B: return "column";
    case 0x1C: return "row";
    case 0x1D: return "cell";
    case 0x1E: return "link";
    case 0x1F: return "help balloon";
    case 0x20: return "character";
    case 0x21: return "list";
    case 0x22: return "list item";
    case 0x23: return "outline";
    case 0x24: return "outline item";
    case 0x25: return "page tab";
    case 0x26: return "property page";
    case 0x27: return "indicator";
    case 0x28: return "graphic";
    case 0x29: return "text";
    case 0x2A: return "editable text";
    case 0x2B: return "push button";
    case 0x2C: return "check box";
    case 0x2D: return "radio button";
    case 0x2E: return "combo box";
    case 0x2F: return "drop down";
    case 0x30: return "progress bar";
    case 0x31: return "dial";
    case 0x32: return "hotkey field";
    case 0x33: return "slider";
    case 0x34: return "spin box";
    case 0x35: return "diagram";
    case 0x36: return "animation";
    case 0x37: return "equation";
    case 0x38: return "drop down button";
    case 0x39: return "menu button";
    case 0x3A: return "grid drop down button";
    case 0x3B: return "white space";
    case 0x3C: return "page tab list";
    case 0x3D: return "clock";
    case 0x3E: return "split button";
    case 0x3F: return "ip address";
    case 0x40: return "outline button";
    default: return (const char*)0;
    }
}
static W32_API w32_u32 w32_GetRoleTextW(w32_u32 role,
                                        unsigned short* buffer,
                                        w32_u32 capacity) {
    const char* name = w32_role_name(role);
    print("win32 trace: GetRoleTextW role=");
    w32_trace_int((int)role);
    print(" name="); print(name ? name : "(unknown)"); print("\n");
    if (!name) {
        if (buffer && capacity) buffer[0] = 0;
        w32_last_error = 87;
        return 0;
    }
    w32_u32 length = (w32_u32)w32_strlen(name);
    if (!buffer) return length;
    if (capacity == 0) return 0;
    w32_u32 copy = length < capacity - 1 ? length : capacity - 1;
    for (w32_u32 i = 0; i < copy; ++i) buffer[i] = (unsigned char)name[i];
    buffer[copy] = 0;
    return copy;
}
static W32_API w32_u32 w32_GetRoleTextA(w32_u32 role, char* buffer,
                                        w32_u32 capacity) {
    const char* name = w32_role_name(role);
    print("win32 trace: GetRoleTextA role=");
    w32_trace_int((int)role);
    print(" name="); print(name ? name : "(unknown)"); print("\n");
    if (!name) {
        if (buffer && capacity) buffer[0] = '\0';
        w32_last_error = 87;
        return 0;
    }
    w32_u32 length = (w32_u32)w32_strlen(name);
    if (!buffer) return length;
    if (capacity == 0) return 0;
    w32_u32 copy = length < capacity - 1 ? length : capacity - 1;
    for (w32_u32 i = 0; i < copy; ++i) buffer[i] = name[i];
    buffer[copy] = '\0';
    return copy;
}
