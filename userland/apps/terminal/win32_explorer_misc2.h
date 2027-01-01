#pragma once
// Explorer bring-up, misc layer 2: user32 composition/ghost/pointer
// leftovers, COM apartment/marshal surface, IUnknown helpers,
// registry and SID/ACL helpers, WinRT strings and restricted
// errors, ETW, and assorted shell/kernel32/package queries.
// Include AFTER win32_explorer_shell.h and BEFORE
// win32_symbols.h; call w32_explorer_misc2_reset() from
// w32_reset_runtime(). Registration list is at the bottom.
//
// Same rule as the other headers: real behaviour within the model
// (one thread/process, in-memory registry, bump heap, no WinRT
// classes, no ETW sessions, no packages, no second process), or
// the documented Windows error. Nothing fakes success: calls that
// need a service this runtime does not have fail with
// ERROR_CALL_NOT_IMPLEMENTED (120), E_NOTIMPL, or the specific
// "not found / no token / no package" code Windows uses.

#define W32_M2_API static W32_API __attribute__((used))
#define W32_M2_HELPER static __attribute__((used))
#define W32_M2_NOTIMPL_WIN32 120 // ERROR_CALL_NOT_IMPLEMENTED

// ---- shared state ------------------------------------------------------
struct W32M2Blob { int used; w32_u32 id; w32_u32 size; unsigned char data[64]; };
static struct W32M2Blob w32_m2_composition[W32_MAX_WINDOWS][4];
static struct W32M2Blob w32_m2_feedback[W32_MAX_WINDOWS][4];
struct W32M2MsgFilter { w32_u32 message; int allowed; };
static struct W32M2MsgFilter w32_m2_msg_filters[W32_MAX_WINDOWS][8];
struct W32M2Gesture { w32_u32 id, want, block; };
static struct W32M2Gesture w32_m2_gestures[W32_MAX_WINDOWS][8];
static int w32_m2_gesture_count[W32_MAX_WINDOWS];
static w32_u32 w32_m2_gdi_peak, w32_m2_user_peak;
static void* w32_m2_message_filter;
static int w32_m2_call_cancel_enabled;
static int w32_m2_security_set;
static int w32_m2_mta_usage;
static w32_hresult w32_m2_restricted_hr;
static unsigned short w32_m2_restricted_msg[256];
static int w32_m2_restricted_set;
struct W32M2HStringBuffer { void* block; w32_u32 length; };
static struct W32M2HStringBuffer w32_m2_hstring_buffers[16];
static W32Guid w32_m2_activity_id;
static w32_u32 w32_m2_activity_counter;
static w32_u32 w32_m2_taskpool_context;
static w32_u32 w32_m2_thread_flags;
static int w32_m2_priority_boost_disabled;
static int w32_m2_mouse_in_pointer;

W32_M2_HELPER void w32_m2_zero(void* ptr, int size) {
    unsigned char* p = (unsigned char*)ptr;
    for (int i = 0; i < size; ++i) p[i] = 0;
}
W32_M2_HELPER void w32_m2_copy(void* dst, const void* src, int size) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (int i = 0; i < size; ++i) d[i] = s[i];
}
W32_M2_HELPER int w32_m2_fail(w32_u32 error) {
    w32_last_error = error;
    return 0;
}
// COM vtable helpers (IUnknown slots 0/1/2). Guarded: a bogus
// object pointer with a null vtable is reported, not dereferenced
// through a null slot.
typedef w32_hresult (*W32M2QiFn)(void*, const W32Guid*, void**)
    __attribute__((ms_abi));
typedef w32_u32 (*W32M2RefFn)(void*) __attribute__((ms_abi));
W32_M2_HELPER void** w32_m2_vtbl_of(void* object) {
    return object ? *(void***)object : (void**)0;
}
W32_M2_HELPER w32_hresult w32_m2_qi(void* object, const W32Guid* iid,
                                     void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!object || !iid) return W32_E_POINTER;
    void** vtbl = w32_m2_vtbl_of(object);
    if (!vtbl || !vtbl[0]) return W32_E_NOINTERFACE;
    return ((W32M2QiFn)vtbl[0])(object, iid, out);
}
W32_M2_HELPER void w32_m2_add_ref(void* object) {
    void** vtbl = w32_m2_vtbl_of(object);
    if (vtbl && vtbl[1]) ((W32M2RefFn)vtbl[1])(object);
}
W32_M2_HELPER void w32_m2_release(void* object) {
    void** vtbl = w32_m2_vtbl_of(object);
    if (vtbl && vtbl[2]) ((W32M2RefFn)vtbl[2])(object);
}
W32_M2_HELPER int w32_m2_window_index(void* hwnd) {
    int index = w32_index_of(hwnd);
    return w32_win(index) ? index : -1;
}

// ---- user32: composition attributes / feedback settings ----------------
// WINDOWCOMPOSITIONATTRIBDATA { DWORD attrib; PVOID pvData; SIZE_T cbData }
struct W32M2CompositionData {
    w32_u32 attrib;
    w32_u32 reserved;
    void* data;
    unsigned long size;
};
W32_M2_HELPER struct W32M2Blob* w32_m2_blob_find(
    struct W32M2Blob* table, w32_u32 id, int create) {
    struct W32M2Blob* free_slot = (struct W32M2Blob*)0;
    for (int i = 0; i < 4; ++i) {
        if (table[i].used && table[i].id == id) return &table[i];
        if (!table[i].used && !free_slot) free_slot = &table[i];
    }
    if (create && free_slot) {
        free_slot->used = 1;
        free_slot->id = id;
        free_slot->size = 0;
        return free_slot;
    }
    return (struct W32M2Blob*)0;
}
W32_M2_API int w32_SetWindowCompositionAttribute(
    void* hwnd, const struct W32M2CompositionData* data) {
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return w32_m2_fail(1400); // ERROR_INVALID_WINDOW_HANDLE
    if (!data || !data->data || data->attrib == 0 || data->attrib > 31)
        return w32_m2_fail(87);
    if (data->size > 64) return w32_m2_fail(122);
    struct W32M2Blob* blob =
        w32_m2_blob_find(w32_m2_composition[index], data->attrib, 1);
    if (!blob) return w32_m2_fail(8);
    blob->size = (w32_u32)data->size;
    w32_m2_copy(blob->data, data->data, (int)data->size);
    return 1;
}
W32_M2_API int w32_GetWindowCompositionAttribute(
    void* hwnd, struct W32M2CompositionData* data) {
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return w32_m2_fail(1400);
    if (!data || !data->data || data->attrib == 0 || data->attrib > 31)
        return w32_m2_fail(87);
    struct W32M2Blob* blob =
        w32_m2_blob_find(w32_m2_composition[index], data->attrib, 0);
    if (blob) {
        if (data->size < blob->size) return w32_m2_fail(122);
        w32_m2_copy(data->data, blob->data, (int)blob->size);
        return 1;
    }
    // Defaults this runtime can answer for real.
    if (data->attrib == 1 && data->size >= 4) { // NCRENDERING_ENABLED
        *(w32_u32*)data->data = 1;
        return 1;
    }
    if (data->attrib == 8 && data->size >= 16) { // EXTENDED_FRAME_BOUNDS
        struct W32Window* win = w32_win(index);
        int* rect = (int*)data->data;
        rect[0] = win->x; rect[1] = win->y;
        rect[2] = win->x + win->w; rect[3] = win->y + win->h;
        return 1;
    }
    return w32_m2_fail(87); // attribute never set / not modelled
}
W32_M2_API int w32_SetWindowFeedbackSetting(void* hwnd, w32_u32 feedback,
                                            w32_u32 flags, w32_u32 size,
                                            const void* config) {
    (void)flags;
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return w32_m2_fail(1400);
    if (feedback == 0 || feedback > 11) return w32_m2_fail(87);
    if (size > 64) return w32_m2_fail(122);
    if (!config) { // reset to default
        struct W32M2Blob* blob =
            w32_m2_blob_find(w32_m2_feedback[index], feedback, 0);
        if (blob) blob->used = 0;
        return 1;
    }
    struct W32M2Blob* blob =
        w32_m2_blob_find(w32_m2_feedback[index], feedback, 1);
    if (!blob) return w32_m2_fail(8);
    blob->size = size;
    w32_m2_copy(blob->data, config, (int)size);
    return 1;
}
W32_M2_API void* w32_GetWindowProcessHandle(void* hwnd, w32_u32 access) {
    if (w32_m2_window_index(hwnd) < 0) {
        w32_last_error = 1400;
        return (void*)0;
    }
    return w32_OpenProcess(access, 0, w32_GetCurrentProcessId());
}
// CHANGEFILTERSTRUCT { DWORD cbSize; DWORD ExtStatus }
W32_M2_API int w32_ChangeWindowMessageFilterEx(void* hwnd, w32_u32 message,
                                               w32_u32 action, void* change) {
    int index = w32_m2_window_index(hwnd);
    { static int n; if (n++ < 40) {
        print("win32 trace: ChangeWindowMessageFilterEx msg=");
        w32_trace_hex32(message);
        print(" action="); w32_trace_int((int)action); print("\n"); } }
    if (index < 0) return w32_m2_fail(1400);
    if (action > 2) return w32_m2_fail(87); // RESET/ALLOW/DISALLOW
    w32_u32* ext_status = (w32_u32*)0;
    if (change) {
        if (*(w32_u32*)change < 8) return w32_m2_fail(87);
        ext_status = (w32_u32*)change + 1;
        *ext_status = 0; // MSGFLTINFO_NONE
    }
    struct W32M2MsgFilter* slot = (struct W32M2MsgFilter*)0;
    for (int i = 0; i < 8; ++i) {
        if (w32_m2_msg_filters[index][i].message == message)
            slot = &w32_m2_msg_filters[index][i];
    }
    if (action == 0) { // MSGFLT_RESET
        if (slot) slot->message = 0;
        return 1;
    }
    int allow = action == 1;
    if (slot && ext_status)
        *ext_status = slot->allowed == allow ? (allow ? 1 : 2) : 0;
    if (!slot) {
        for (int i = 0; i < 8; ++i)
            if (!w32_m2_msg_filters[index][i].message)
                slot = &w32_m2_msg_filters[index][i];
        if (!slot) return w32_m2_fail(8);
        slot->message = message;
    }
    slot->allowed = allow;
    return 1;
}
W32_M2_API w32_u32 w32_GetGuiResources(void* process, w32_u32 flags) {
    if (process != (void*)(unsigned long)-1) {
        w32_last_error = 6;
        return 0;
    }
    w32_u32 gdi = 0, user = 0;
    for (int i = 0; i < W32_MAX_GDI; ++i)
        if (w32_gdi[i].used) ++gdi;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        if (w32_windows[i].used) ++user;
    if (gdi > w32_m2_gdi_peak) w32_m2_gdi_peak = gdi;
    if (user > w32_m2_user_peak) w32_m2_user_peak = user;
    switch (flags) {
    case 0: return gdi;              // GR_GDIOBJECTS
    case 1: return user;             // GR_USEROBJECTS
    case 2: return w32_m2_gdi_peak;  // GR_GDIOBJECTS_PEAK
    case 4: return w32_m2_user_peak; // GR_USEROBJECTS_PEAK
    default: w32_last_error = 87; return 0;
    }
}
W32_M2_API void* w32_GetLastActivePopup(void* hwnd) {
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return (void*)0;
    int best = -1;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->parent >= 0 || win->owner != index) continue;
        if (best < 0 || win->z > w32_windows[best].z) best = i;
    }
    return best >= 0 ? w32_hwnd_of(best) : hwnd;
}
// No hung/ghost windows exist in this runtime: the honest answer
// for every window is "not a ghost / not hung".
W32_M2_API void* w32_HungWindowFromGhostWindow(void* hwnd) {
    (void)hwnd;
    return (void*)0;
}
W32_M2_API void* w32_GhostWindowFromHungWindow(void* hwnd) {
    (void)hwnd;
    return (void*)0;
}
// MOUSEINPUT / KEYBDINPUT (winuser.h layouts).
struct W32M2MouseInput {
    int dx, dy;
    w32_u32 mouse_data, flags, time;
    unsigned long extra;
};
struct W32M2KeyInput {
    unsigned short vk, scan;
    w32_u32 flags, time;
    unsigned long extra;
};
W32_M2_API int w32_InjectMouseInput(const struct W32M2MouseInput* input,
                                    w32_u32 count) {
    if (!input || count == 0 || count > 64) return w32_m2_fail(87);
    for (w32_u32 i = 0; i < count; ++i) {
        const struct W32M2MouseInput* in = &input[i];
        if (in->flags & 0x0001) { // MOUSEEVENTF_MOVE
            if (in->flags & 0x8000) { // ABSOLUTE, 0..65535
                w32_mouse_x = in->dx * w32_screen_w / 65535;
                w32_mouse_y = in->dy * w32_screen_h / 65535;
            } else {
                w32_mouse_x += in->dx;
                w32_mouse_y += in->dy;
            }
            if (w32_mouse_x < 0) w32_mouse_x = 0;
            if (w32_mouse_y < 0) w32_mouse_y = 0;
            if (w32_mouse_x >= w32_screen_w) w32_mouse_x = w32_screen_w - 1;
            if (w32_mouse_y >= w32_screen_h) w32_mouse_y = w32_screen_h - 1;
        }
        static const struct {
            w32_u32 flag; int button; int down; w32_u32 message;
        } buttons[] = {
            {0x0002, 1, 1, 0x0201}, {0x0004, 1, 0, 0x0202}, // LEFT
            {0x0008, 2, 1, 0x0204}, {0x0010, 2, 0, 0x0205}, // RIGHT
            {0x0020, 4, 1, 0x0207}, {0x0040, 4, 0, 0x0208}, // MIDDLE
        };
        int target = w32_focus_index >= 0 ? w32_focus_index : w32_top_index;
        if (in->flags & 0x0001)
            w32_post(target, 0x0200, 0, // WM_MOUSEMOVE
                     (w32_mouse_y << 16) | (w32_mouse_x & 0xFFFF));
        for (unsigned b = 0; b < sizeof(buttons) / sizeof(buttons[0]); ++b) {
            if (!(in->flags & buttons[b].flag)) continue;
            if (buttons[b].down) w32_mouse_buttons |= buttons[b].button;
            else w32_mouse_buttons &= ~buttons[b].button;
            w32_post(target, buttons[b].message, 0,
                     (w32_mouse_y << 16) | (w32_mouse_x & 0xFFFF));
        }
        if (in->flags & 0x0800) // MOUSEEVENTF_WHEEL
            w32_post(target, 0x020A, (w32_u64)in->mouse_data << 16,
                     (w32_mouse_y << 16) | (w32_mouse_x & 0xFFFF));
        if (in->flags & 0x1000) // MOUSEEVENTF_HWHEEL
            w32_post(target, 0x020E, (w32_u64)in->mouse_data << 16,
                     (w32_mouse_y << 16) | (w32_mouse_x & 0xFFFF));
    }
    return 1;
}
W32_M2_API int w32_InjectKeyboardInput(const struct W32M2KeyInput* input,
                                       w32_u32 count) {
    if (!input || count == 0 || count > 64) return w32_m2_fail(87);
    int target = w32_focus_index >= 0 ? w32_focus_index : w32_top_index;
    if (target < 0) return w32_m2_fail(1400);
    for (w32_u32 i = 0; i < count; ++i) {
        const struct W32M2KeyInput* in = &input[i];
        int up = (in->flags & 0x0002) != 0; // KEYEVENTF_KEYUP
        w32_i64 lparam = 1 | ((w32_i64)in->scan << 16) |
                         ((in->flags & 0x0001) ? (1ll << 24) : 0) |
                         (up ? (0xC0ll << 24) : 0);
        w32_post(target, up ? 0x0101 : 0x0100, in->vk, lparam);
    }
    return 1;
}
W32_M2_API void* w32_CopyImage(void* handle, w32_u32 type, int cx, int cy,
                               w32_u32 flags) {
    { static int n; if (n++ < 40) {
        print("win32 trace: CopyImage type="); print_uint(type);
        print(" cx="); print_uint((unsigned int)cx);
        print(" cy="); print_uint((unsigned int)cy);
        print(" flags="); print_uint(flags); print("\n"); } }
    if (!handle || type > 2) {
        w32_last_error = 87;
        return (void*)0;
    }
    if (flags & 0x0004) return handle; // LR_COPYRETURNORG
    void* copy = (void*)0;
    if (type == 0) { // IMAGE_BITMAP
        int src = w32_gdi_index(handle, W32_GDI_BITMAP);
        if (src < 0) { w32_last_error = 1402; return (void*)0; }
        int w = cx > 0 ? cx : w32_gdi[src].width;
        int h = cy > 0 ? cy : w32_gdi[src].height;
        copy = w32_CreateBitmap(w, h, 1, 32, (const void*)0);
        int dst = w32_gdi_index(copy, W32_GDI_BITMAP);
        if (dst < 0 || !w32_gdi[dst].pixels) return (void*)0;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                w32_gdi[dst].pixels[y * w + x] =
                    w32_gdi[src].pixels
                        ? w32_gdi[src].pixels[(y * w32_gdi[src].height / h) *
                                                  w32_gdi[src].width +
                                              x * w32_gdi[src].width / w]
                        : 0;
    } else { // IMAGE_ICON / IMAGE_CURSOR
        copy = w32_ui_copy_icon(handle, type == 2);
        struct W32Icon* icon = w32_ui_icon_of(copy, (int*)0);
        if (icon && cx > 0) icon->width = cx;
        if (icon && cy > 0) icon->height = cy;
    }
    if (copy && (flags & 0x0008)) { // LR_COPYDELETEORG
        if (type == 0) w32_DeleteObject(handle);
        else w32_ui_destroy_icon(handle);
    }
    return copy;
}
W32_M2_API int w32_CalculatePopupWindowPosition(
    const struct W32Point* anchor, const struct W32Point* size,
    w32_u32 flags, const struct W32Rect* exclude, struct W32Rect* out) {
    if (!anchor || !size || !out || size->x <= 0 || size->y <= 0)
        return w32_m2_fail(87);
    int x = anchor->x, y = anchor->y;
    if (flags & 0x0008) x -= size->x;       // TPM_RIGHTALIGN
    else if (flags & 0x0004) x -= size->x / 2; // TPM_CENTERALIGN
    if (flags & 0x0020) y -= size->y;       // TPM_BOTTOMALIGN
    else if (flags & 0x0010) y -= size->y / 2; // TPM_VCENTERALIGN
    // Flip/clamp into the screen (work area == screen here).
    if (x + size->x > w32_screen_w) x = anchor->x - size->x;
    if (y + size->y > w32_screen_h) y = anchor->y - size->y;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (exclude && x < exclude->right && x + size->x > exclude->left &&
        y < exclude->bottom && y + size->y > exclude->top) {
        if (exclude->bottom + size->y <= w32_screen_h) y = exclude->bottom;
        else if (exclude->top - size->y >= 0) y = exclude->top - size->y;
        else if (exclude->right + size->x <= w32_screen_w) x = exclude->right;
        else if (exclude->left - size->x >= 0) x = exclude->left - size->x;
    }
    out->left = x; out->top = y;
    out->right = x + size->x; out->bottom = y + size->y;
    return 1;
}
W32_M2_API int w32_EndTask(void* hwnd, int shutdown, int force) {
    (void)shutdown;
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return w32_m2_fail(1400);
    w32_SendMessageW(hwnd, 0x0010, 0, 0); // WM_CLOSE
    if (w32_win(index) && force) w32_DestroyWindow(hwnd);
    return w32_win(index) ? w32_m2_fail(5) : 1;
}
W32_M2_API int w32_SetGestureConfig(void* hwnd, w32_u32 reserved,
                                    w32_u32 count, const void* config,
                                    w32_u32 size) {
    (void)reserved;
    int index = w32_m2_window_index(hwnd);
    if (index < 0) return w32_m2_fail(1400);
    if (!config || size != 12 || count > 8) return w32_m2_fail(87);
    const struct W32M2Gesture* entries =
        (const struct W32M2Gesture*)config;
    for (w32_u32 i = 0; i < count; ++i)
        w32_m2_gestures[index][i] = entries[i];
    w32_m2_gesture_count[index] = (int)count;
    return 1;
}
W32_M2_API int w32_ReplyMessage(w32_i64 result) {
    (void)result;
    // SendMessage is synchronous here; no sent message is ever
    // awaiting a reply, which is exactly when Windows fails.
    return w32_m2_fail(0);
}
// ICONINFOEXW: cbSize, fIcon, xHotspot, yHotspot, hbmMask,
// hbmColor, wResID, szModName[MAX_PATH], szResName[MAX_PATH].
struct W32M2IconInfoEx {
    w32_u32 size;
    int is_icon;
    w32_u32 hotspot_x, hotspot_y;
    void* mask_bitmap;
    void* color_bitmap;
    unsigned short resource_id;
    unsigned short module_name[260];
    unsigned short resource_name[260];
};
W32_M2_API int w32_GetIconInfoExW(void* handle,
                                  struct W32M2IconInfoEx* info) {
    if (!info || info->size < sizeof(*info)) return w32_m2_fail(87);
    struct W32IconInfo base;
    if (!w32_GetIconInfo(handle, &base)) return 0;
    int stock_id;
    struct W32Icon* icon = w32_ui_icon_of(handle, &stock_id);
    info->is_icon = base.is_icon;
    info->hotspot_x = base.hotspot_x;
    info->hotspot_y = base.hotspot_y;
    info->mask_bitmap = base.mask_bitmap;
    info->color_bitmap = base.color_bitmap;
    info->resource_id = (unsigned short)(icon ? icon->stock_id
                                              : (stock_id > 0 ? stock_id : 0));
    info->module_name[0] = 0;
    info->resource_name[0] = 0;
    return 1;
}
W32_M2_API w32_u32 w32_GetClassLongW(void* hwnd, int index) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) { w32_last_error = 1400; return 0; }
    struct W32Class* cls = w32_find_class(win->class_name);
    if (!cls) { w32_last_error = 1411; return 0; }
    if (index == -8) return (w32_u32)cls->menu_name; // GCLP_MENUNAME
    if (index >= 0) {
        if (index + 4 > 64 || index + 4 > cls->cls_extra) {
            w32_last_error = 87;
            return 0;
        }
        w32_u32 value = 0;
        for (int i = 0; i < 4; ++i)
            value |= (w32_u32)cls->extra[index + i] << (i * 8);
        return value;
    }
    return (w32_u32)w32_GetClassLongPtrA(hwnd, index);
}
W32_M2_API unsigned short w32_GetClassWord(void* hwnd, int index) {
    if (index == -32) { // GCW_ATOM
        struct W32Window* win = w32_win(w32_index_of(hwnd));
        if (!win) { w32_last_error = 1400; return 0; }
        return w32_atom_of_class(win->class_name);
    }
    return (unsigned short)w32_GetClassLongW(hwnd, index);
}

// ---- COM: apartment, cancellation, marshaling, agile reference --------
W32_M2_API w32_hresult w32_CoRegisterMessageFilter(void* filter,
                                                   void** previous) {
    if (previous) {
        *previous = w32_m2_message_filter;
        w32_m2_add_ref(*previous);
    }
    w32_m2_release(w32_m2_message_filter);
    w32_m2_message_filter = filter;
    w32_m2_add_ref(filter);
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoGetStdMarshalEx(void* outer, w32_u32 flags,
                                             void** out) {
    (void)outer; (void)flags;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no standard marshaler / other apartments
}
W32_M2_API w32_hresult w32_CoEnableCallCancellation(void* reserved) {
    (void)reserved;
    w32_m2_call_cancel_enabled = 1;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoDisableCallCancellation(void* reserved) {
    (void)reserved;
    w32_m2_call_cancel_enabled = 0;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoCancelCall(w32_u32 thread_id, w32_u32 timeout) {
    (void)thread_id; (void)timeout;
    // No outgoing call can be in flight on the single thread.
    return W32_E_FAIL;
}
W32_M2_API w32_hresult w32_CoGetApartmentType(int* type, int* qualifier) {
    if (!type || !qualifier) return W32_E_POINTER;
    if (w32_com_ref_count <= 0) return W32_CO_E_NOTINITIALIZED;
    *type = w32_com_mode == 2 ? 0 : 1; // APTTYPE_STA / APTTYPE_MTA
    *qualifier = 0;                    // APTTYPEQUALIFIER_NONE
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoReleaseMarshalData(void* stream) {
    (void)stream;
    return W32_E_NOTIMPL; // no marshaled interface data exists here
}
W32_M2_API w32_hresult w32_CoGetInterfaceAndReleaseStream(
    void* stream, const W32Guid* iid, void** out) {
    (void)iid;
    if (out) *out = (void*)0;
    w32_m2_release(stream); // released even on failure, per contract
    return W32_E_NOTIMPL;
}
W32_M2_API w32_hresult w32_CoMarshalInterThreadInterfaceInStream(
    const W32Guid* iid, void* unknown, void** stream) {
    (void)iid; (void)unknown;
    if (stream) *stream = (void*)0;
    return W32_E_NOTIMPL; // one thread: nothing to marshal across
}
W32_M2_API w32_hresult w32_CoInitializeSecurity(
    void* descriptor, int auth_services, void* auth_list, void* reserved,
    w32_u32 auth_level, w32_u32 impersonation_level, void* auth_info,
    w32_u32 capabilities, void* reserved2) {
    (void)descriptor; (void)auth_list; (void)reserved; (void)auth_info;
    (void)reserved2;
    if (w32_com_ref_count <= 0) return W32_CO_E_NOTINITIALIZED;
    if (auth_services < -1 || auth_level > 6 || impersonation_level > 4)
        return W32_E_INVALIDARG;
    if (capabilities & ~0x7FFFu) return W32_E_INVALIDARG;
    if (w32_m2_security_set)
        return (w32_hresult)0x80010119u; // RPC_E_TOO_LATE
    w32_m2_security_set = 1;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoGetCallContext(const W32Guid* iid, void** out) {
    (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no incoming COM call context
}
W32_M2_API w32_hresult w32_CoSetProxyBlanket(
    void* proxy, w32_u32 auth_service, w32_u32 authz_service,
    unsigned short* server_name, w32_u32 auth_level,
    w32_u32 impersonation_level, void* auth_info, w32_u32 capabilities) {
    (void)proxy; (void)auth_service; (void)authz_service;
    (void)server_name; (void)auth_level; (void)impersonation_level;
    (void)auth_info; (void)capabilities;
    return W32_E_NOTIMPL; // no proxies: every object is in-process
}
W32_M2_API w32_hresult w32_CoIncrementMTAUsage(void** cookie) {
    if (!cookie) return W32_E_POINTER;
    void* token = w32_alloc(16, 1);
    if (!token) return W32_E_OUTOFMEMORY;
    ++w32_m2_mta_usage;
    *cookie = token;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_CoGetObjectContext(const W32Guid* iid, void** out) {
    (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no COM+ object context
}
// IAgileReference: holds the object and resolves by QueryInterface,
// which is exact in a single apartment.
static const W32Guid w32_m2_iid_agile_reference __attribute__((used)) = {
    0xC03F6A43u, 0x65A4, 0x9818,
    {0x98, 0x7E, 0xE0, 0xB8, 0x10, 0xD2, 0xA6, 0xF2}};
struct W32M2Agile { void** vtbl; int refs; void* unknown; W32Guid iid; };
static void* w32_m2_agile_vtbl[4] __attribute__((used));
W32_M2_API w32_hresult w32_m2_agile_query(void* self,
                                             const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_m2_iid_agile_reference)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_M2_API w32_hresult w32_m2_agile_resolve(void* self,
                                               const W32Guid* iid,
                                               void** out) {
    struct W32M2Agile* agile = (struct W32M2Agile*)self;
    return w32_m2_qi(agile->unknown, iid ? iid : &agile->iid, out);
}
W32_M2_API w32_hresult w32_RoGetAgileReference(w32_u32 options,
                                               const W32Guid* iid,
                                               void* unknown, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid || !unknown || options > 1) return W32_E_INVALIDARG;
    if (!w32_m2_agile_vtbl[0]) {
        w32_m2_agile_vtbl[0] = (void*)w32_m2_agile_query;
        w32_m2_agile_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_m2_agile_vtbl[2] = (void*)w32_es_com_release;
        w32_m2_agile_vtbl[3] = (void*)w32_m2_agile_resolve;
    }
    struct W32M2Agile* agile =
        (struct W32M2Agile*)w32_alloc((int)sizeof(*agile), 1);
    if (!agile) return W32_E_OUTOFMEMORY;
    agile->vtbl = w32_m2_agile_vtbl;
    agile->refs = 1;
    agile->unknown = unknown;
    agile->iid = *iid;
    w32_m2_add_ref(unknown);
    *out = agile;
    return W32_S_OK;
}

// ---- shlwapi IUnknown helpers -------------------------------------------
static const W32Guid w32_m2_iid_object_with_site __attribute__((used)) = {
    0xFC4801A3u, 0x2BA9, 0x11CF,
    {0xA2, 0x29, 0x00, 0xAA, 0x00, 0x3D, 0x73, 0x52}}; // IID_IObjectWithSite
static const W32Guid w32_m2_iid_service_provider __attribute__((used)) = {
    0x6D5140C1u, 0x7436, 0x11CE,
    {0x80, 0x34, 0x00, 0xAA, 0x00, 0x60, 0x09, 0xFA}};
static const W32Guid w32_m2_iid_ole_window __attribute__((used)) = {
    0x00000114u, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
W32_M2_API void w32_IUnknown_Set(void** target, void* unknown) {
    if (!target) return;
    w32_m2_add_ref(unknown);
    w32_m2_release(*target);
    *target = unknown;
}
W32_M2_API w32_hresult w32_IUnknown_SetSite(void* unknown, void* site) {
    print("win32 trace: IUnknown_SetSite punk=");
    w32_trace_hex32((w32_u32)(unsigned long)unknown);
    print(" site=");
    w32_trace_hex32((w32_u32)(unsigned long)site);
    print("\n");
    void* with_site = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_object_with_site,
                               &with_site);
    print("win32 trace: IUnknown_SetSite qi hr=");
    w32_trace_hex32(hr);
    print("\n");
    if (hr < 0) return hr;
    typedef w32_hresult (*SetSiteFn)(void*, void*) __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(with_site);
    hr = vtbl && vtbl[3] ? ((SetSiteFn)vtbl[3])(with_site, site)
                         : W32_E_NOTIMPL;
    w32_m2_release(with_site);
    print("win32 trace: IUnknown_SetSite hr=");
    w32_trace_hex32(hr);
    print("\n");
    return hr;
}
W32_M2_API w32_hresult w32_IUnknown_GetSite(void* unknown,
                                            const W32Guid* iid, void** out) {
    if (out) *out = (void*)0;
    void* with_site = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_object_with_site,
                               &with_site);
    if (hr < 0) return hr;
    typedef w32_hresult (*GetSiteFn)(void*, const W32Guid*, void**)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(with_site);
    hr = vtbl && vtbl[4] ? ((GetSiteFn)vtbl[4])(with_site, iid, out)
                         : W32_E_NOTIMPL;
    w32_m2_release(with_site);
    return hr;
}
W32_M2_API w32_hresult w32_IUnknown_QueryService(
    void* unknown, const W32Guid* service, const W32Guid* iid, void** out) {
    if (out) *out = (void*)0;
    print("win32 trace: IUnknown_QueryService service=");
    if (service) w32_print_guid(service);
    print(" iid=");
    if (iid) w32_print_guid(iid);
    print("\n");
    void* provider = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_service_provider,
                               &provider);
    if (hr < 0) return hr;
    typedef w32_hresult (*QueryServiceFn)(void*, const W32Guid*,
                                          const W32Guid*, void**)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(provider);
    hr = vtbl && vtbl[3]
             ? ((QueryServiceFn)vtbl[3])(provider, service, iid, out)
             : W32_E_NOTIMPL;
    w32_m2_release(provider);
    print("win32 trace: IUnknown_QueryService hr=");
    w32_trace_hex32(hr);
    print("\n");
    return hr;
}
W32_M2_API w32_hresult w32_IUnknown_GetWindow(void* unknown, void** hwnd) {
    if (!hwnd) return W32_E_POINTER;
    *hwnd = (void*)0;
    void* ole_window = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_ole_window, &ole_window);
    if (hr < 0) return hr;
    typedef w32_hresult (*GetWindowFn)(void*, void**) __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(ole_window);
    hr = vtbl && vtbl[3] ? ((GetWindowFn)vtbl[3])(ole_window, hwnd)
                         : W32_E_NOTIMPL;
    w32_m2_release(ole_window);
    return hr;
}

// IUnknown_Exec (shlwapi ordinal 164): QI IOleCommandTarget and
// forward Exec. The tray drives the band site this way
// (CGID_DeskBand commands) while loading band state.
W32_M2_API w32_hresult w32_IUnknown_Exec(void* unknown,
                                         const W32Guid* cmd_group,
                                         w32_u32 cmd_id, w32_u32 cmd_opt,
                                         void* in, void* out) {
    static const W32Guid iid_ole_command_target = {
        0xB722BCCBu, 0x4E68, 0x101B,
        {0xA2, 0xBC, 0x00, 0xAA, 0x00, 0x40, 0x47, 0x70}};
    void* target = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &iid_ole_command_target, &target);
    print("win32 trace: IUnknown_Exec cmd=");
    print_uint(cmd_id);
    print(" punk="); w32_trace_hex32((w32_u32)(unsigned long)unknown); print(" group=");
    w32_print_guid(cmd_group);
    print(" qi=");
    w32_trace_hex32(hr);
    print("\n");
    if (hr < 0) return hr;
    typedef w32_hresult (*ExecFn)(void*, const W32Guid*, w32_u32,
                                  w32_u32, void*, void*)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(target);
    // IOleCommandTarget: QueryStatus slot 3, Exec slot 4.
    hr = vtbl && vtbl[4]
             ? ((ExecFn)vtbl[4])(target, cmd_group, cmd_id, cmd_opt, in,
                                 out)
             : W32_E_NOTIMPL;
    print("win32 trace: IUnknown_Exec done hr="); w32_trace_hex32(hr); print("\n");
    w32_m2_release(target);
    return hr;
}

// SHSetWindowBits (shlwapi #165): set/clear masked bits of a
// window long, returning TRUE when the value changed.
W32_M2_API int w32_SHSetWindowBits(void* hwnd, int index,
                                   w32_u32 mask, w32_u32 value) {
    long old = w32_GetWindowLongW(hwnd, index);
    long next = (long)(((w32_u32)old & ~mask) | (value & mask));
    if (next == old) return 0;
    w32_SetWindowLongW(hwnd, index, next);
    return 1;
}
// IUnknown_TranslateAcceleratorIO / UIActivateIO / HasFocusIO
// (shlwapi #478/#479/#481): QI IInputObject and forward.
static const W32Guid w32_m2_iid_input_object = {
    0x68284FAAu, 0x6A48, 0x11D0,
    {0x8C, 0x78, 0x00, 0xC0, 0x4F, 0xD9, 0x18, 0xB4}};
W32_M2_API w32_hresult w32_IUnknown_TranslateAcceleratorIO(
    void* unknown, void* msg) {
    void* io = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_input_object, &io);
    if (hr < 0) return hr;
    typedef w32_hresult (*Fn)(void*, void*) __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(io);
    hr = vtbl && vtbl[3] ? ((Fn)vtbl[3])(io, msg) : W32_E_NOTIMPL;
    w32_m2_release(io);
    return hr;
}
W32_M2_API w32_hresult w32_IUnknown_HasFocusIO(void* unknown) {
    void* io = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_input_object, &io);
    if (hr < 0) return hr;
    typedef w32_hresult (*Fn)(void*) __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(io);
    hr = vtbl && vtbl[4] ? ((Fn)vtbl[4])(io) : W32_E_NOTIMPL;
    w32_m2_release(io);
    return hr;
}
W32_M2_API w32_hresult w32_IUnknown_UIActivateIO(void* unknown,
                                                 int activate,
                                                 void* msg) {
    void* io = (void*)0;
    w32_hresult hr = w32_m2_qi(unknown, &w32_m2_iid_input_object, &io);
    if (hr < 0) return hr;
    typedef w32_hresult (*Fn)(void*, int, void*)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(io);
    hr = vtbl && vtbl[5] ? ((Fn)vtbl[5])(io, activate, msg)
                         : W32_E_NOTIMPL;
    w32_m2_release(io);
    return hr;
}

// ---- registry (advapi32 / shlwapi) ---------------------------------------
W32_M2_API int w32_RegNotifyChangeKeyValue(void* key, int watch_subtree,
                                           w32_u32 filter, void* event,
                                           int async) {
    int index = w32_reg_index_of(key);
    if (index < 0) return 6; // ERROR_INVALID_HANDLE
    // REG_NOTIFY_CHANGE_NAME/ATTRIBUTES/LAST_SET/SECURITY (1/2/4/8)
    // plus REG_NOTIFY_THREAD_AGNOSTIC (0x10000000), which Explorer
    // passes for its Search key watcher. Attribute/security
    // changes never occur in this registry (no ACL model), so a
    // watcher for only those bits simply never fires, as on a
    // Windows key nobody changes.
    if (!filter || (filter & ~0x1000000Fu)) return 87;
    if (async) {
        if (!event) return 87; // ERROR_INVALID_PARAMETER
        return w32_reg_watch(index, watch_subtree, filter, event, 0);
    }
    // Synchronous form: block until a matching change. Only this
    // thread (through message/timer callbacks) can change the
    // registry in the cooperative runtime, so pump while waiting;
    // a change made by a callback completes the wait. There is no
    // timeout in the Windows API, so none is invented here.
    int slot = w32_reg_watch(index, watch_subtree, filter, (void*)0, 1);
    if (slot < 0) return 8; // ERROR_NOT_ENOUGH_MEMORY
    while (!w32_reg_watchers[slot].signaled) {
        struct W32MsgOut msg;
        if (w32_pump_once(&msg)) {
            if (msg.message == 0x0012) break; // WM_QUIT
            w32_DispatchMessageA(&msg);
        } else {
            sagami_sleep(5);
            sagami_yield();
        }
    }
    w32_reg_watchers[slot].used = 0;
    return 0;
}
W32_M2_API int w32_RegSetKeySecurity(void* key, w32_u32 info, void* sd) {
    (void)info; (void)sd;
    if (w32_reg_index_of(key) < 0) return 6;
    return W32_M2_NOTIMPL_WIN32; // no per-key ACL model
}
W32_M2_API int w32_RegGetKeySecurity(void* key, w32_u32 info, void* sd,
                                     w32_u32* size) {
    (void)info; (void)sd;
    if (size) *size = 0;
    if (w32_reg_index_of(key) < 0) return 6;
    return W32_M2_NOTIMPL_WIN32;
}
W32_M2_API int w32_RegDeleteTreeW(void* key,
                                  const unsigned short* sub_key) {
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    if (!sub_key || !sub_key[0]) {
        // Delete every subkey and value of the key itself.
        for (int i = 0; i < W32_REG_MAX_KEYS; ++i)
            if (w32_reg_keys[i].used && w32_reg_keys[i].parent == root)
                w32_reg_delete_tree(i);
        for (int i = 0; i < W32_REG_MAX_VALUES; ++i)
            w32_reg_keys[root].values[i].used = 0;
        return 0;
    }
    return w32_RegDeleteKeyW(key, sub_key);
}
// RRF_RT_* restriction bits (winreg.h): ANY 0xFFFF, REG_NONE 1,
// REG_SZ 2, EXPAND_SZ 4, BINARY 8, DWORD 0x10, MULTI_SZ 0x20,
// QWORD 0x40; RRF_NOEXPAND 0x10000000, RRF_ZEROONFAILURE 0x20000000.
W32_M2_HELPER int w32_m2_reg_get_value(void* key,
                                       const unsigned short* sub_key,
                                       const unsigned short* value,
                                       w32_u32 flags, w32_u32* type,
                                       void* data, w32_u32* size) {
    void* opened = key;
    if (sub_key && sub_key[0]) {
        int status = w32_RegOpenKeyExW(key, sub_key, 0, 0, &opened);
        if (status != 0) return status;
    }
    w32_u32 found_type = 0, found_size = 0;
    int status = w32_RegQueryValueExW(opened, value, (w32_u32*)0,
                                      &found_type, (unsigned char*)0,
                                      &found_size);
    if (status != 0) return status;
    if (type) *type = found_type;
    w32_u32 restriction = flags & 0xFFFFu;
    if (restriction && restriction != 0xFFFFu) {
        w32_u32 bit = found_type == 0 ? 1u
                      : found_type == 1 ? 2u
                      : found_type == 2 ? 4u
                      : found_type == 3 ? 8u
                      : found_type == 4 ? 0x10u
                      : found_type == 7 ? 0x20u
                      : found_type == 11 ? 0x40u : 0u;
        if (!bit || !(restriction & bit)) return 1630; // UNSUPPORTED_TYPE
    }
    unsigned char raw[W32_REG_DATA_CAP];
    w32_u32 raw_size = sizeof(raw);
    status = w32_RegQueryValueExW(opened, value, (w32_u32*)0,
                                  (w32_u32*)0, raw, &raw_size);
    if (status != 0) return status;
    // Expand REG_EXPAND_SZ unless RRF_NOEXPAND.
    unsigned short expanded[512];
    const unsigned char* out_data = raw;
    w32_u32 out_size = raw_size;
    if (found_type == 2 && !(flags & 0x10000000u)) {
        w32_u32 needed = w32_ExpandEnvironmentStringsW(
            (const unsigned short*)raw, expanded, 512);
        if (needed > 0 && needed <= 512) {
            out_data = (const unsigned char*)expanded;
            out_size = needed * 2;
        }
    }
    if (!data) {
        if (size) *size = out_size;
        return 0;
    }
    if (!size) return 87;
    if (*size < out_size) {
        *size = out_size;
        return 234; // ERROR_MORE_DATA
    }
    w32_m2_copy(data, out_data, (int)out_size);
    *size = out_size;
    return 0;
}
W32_M2_API int w32_RegGetValueW(void* key, const unsigned short* sub_key,
                                const unsigned short* value, w32_u32 flags,
                                w32_u32* type, void* data, w32_u32* size) {
    int status = w32_m2_reg_get_value(key, sub_key, value, flags, type,
                                      data, size);
    { static int n; if (n++ < 120) {
        char narrow[128]; narrow[0] = 0;
        if (value) w32_copy_wstr(narrow, sizeof(narrow), value);
        print("win32 trace: RegGetValue name="); print(narrow);
        print(" status="); w32_trace_int(status); print("\n"); } }
    if (status != 0 && data && size && (flags & 0x20000000u))
        w32_m2_zero(data, (int)*size); // RRF_ZEROONFAILURE
    return status;
}
W32_M2_API int w32_RegOpenCurrentUser(w32_u32 access, void** result) {
    (void)access;
    if (!result) return 87;
    int index = w32_reg_index_of(W32_HKEY_CURRENT_USER);
    if (index < 0) return 6;
    *result = w32_reg_handle_of(index);
    return 0;
}
W32_M2_API int w32_RegSetKeyValueW(void* key,
                                   const unsigned short* sub_key,
                                   const unsigned short* value,
                                   w32_u32 type, const void* data,
                                   w32_u32 size) {
    void* opened = key;
    if (sub_key && sub_key[0]) {
        int status = w32_RegCreateKeyExW(key, sub_key, 0, (void*)0, 0, 0,
                                         (void*)0, &opened, (w32_u32*)0);
        if (status != 0) return status;
    }
    return w32_RegSetValueExW(opened, value, 0, type,
                              (const unsigned char*)data, size);
}
W32_M2_API int w32_RegDeleteKeyValueW(void* key,
                                      const unsigned short* sub_key,
                                      const unsigned short* value) {
    void* opened = key;
    if (sub_key && sub_key[0]) {
        int status = w32_RegOpenKeyExW(key, sub_key, 0, 0, &opened);
        if (status != 0) return status;
    }
    return w32_RegDeleteValueW(opened, value);
}
// SHCreateSessionKey (shell32 #723): per-session Explorer key
// HKCU Explorer SessionInfo key (session 1 in this runtime).
W32_M2_API w32_hresult w32_SHCreateSessionKey(w32_u32 access,
                                              void** result) {
    (void)access;
    if (!result) return W32_E_POINTER;
    static const unsigned short path[] = {
        'S','o','f','t','w','a','r','e','\\','M','i','c','r','o','s',
        'o','f','t','\\','W','i','n','d','o','w','s','\\','C','u',
        'r','r','e','n','t','V','e','r','s','i','o','n','\\','E','x',
        'p','l','o','r','e','r','\\','S','e','s','s','i','o','n',
        'I','n','f','o','\\','1',0};
    int status = w32_RegCreateKeyExW(W32_HKEY_CURRENT_USER, path, 0,
                                     (void*)0, 0, 0, (void*)0, result,
                                     (w32_u32*)0);
    return status == 0 ? W32_S_OK : (w32_hresult)(0x80070000u | status);
}
// SHGetShellKeyEx (shlwapi #635) / SHGetShellKey (#491): shell
// registry keys selected by bit masks (root 0xF: 1=HKCU, 2=HKLM;
// key 0xFF0: 0=Explorer, 0x10=Shell, 0x20=ShellNoRoam,
// 0x30=Classes; subkey 0xFF000: 0=none, 0x5000=MUICache,
// 0x6000=FileExts). Unknown mask values fail honestly instead
// of opening a guessed key.
W32_M2_API void* w32_SHGetShellKeyEx(w32_u32 shell_key,
                                      const unsigned short* sub_key,
                                      int create, w32_u32 access) {
    (void)access;
    void* root = (shell_key & 0xFu) == 1 ? W32_HKEY_CURRENT_USER
               : (shell_key & 0xFu) == 2 ? W32_HKEY_LOCAL_MACHINE
                                         : (void*)0;
    const char* key = (void*)0;
    switch (shell_key & 0xFF0u) {
        case 0x00: key = "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer"; break;
        case 0x10: key = "Software\\Microsoft\\Windows\\Shell"; break;
        case 0x20: key = "Software\\Microsoft\\Windows\\ShellNoRoam"; break;
        case 0x30: key = "Software\\Classes"; break;
        default: break;
    }
    const char* named_sub = (void*)0;
    switch (shell_key & 0xFF000u) {
        case 0x0000: named_sub = ""; break;
        case 0x5000: named_sub = "\\MUICache"; break;
        case 0x6000: named_sub = "\\FileExts"; break;
        default: break;
    }
    if (!root || !key || !named_sub) return (void*)0;
    char narrow[512]; int n = 0;
    for (const char* p = key; *p && n < 500; ++p) narrow[n++] = *p;
    for (const char* p = named_sub; *p && n < 500; ++p) narrow[n++] = *p;
    if (sub_key && sub_key[0] && n < 500) {
        narrow[n++] = '\\';
        char sub[256]; w32_copy_wstr(sub, sizeof(sub), sub_key);
        for (const char* p = sub; *p && n < 500; ++p) narrow[n++] = *p;
    }
    narrow[n] = 0;
    unsigned short wide[512];
    for (int i = 0; i <= n; ++i) wide[i] = (unsigned char)narrow[i];
    void* result = (void*)0;
    int status = create
        ? w32_RegCreateKeyExW(root, wide, 0, (void*)0, 0, 0, (void*)0,
                              &result, (w32_u32*)0)
        : w32_RegOpenKeyExW(root, wide, 0, 0, &result);
    return status == 0 ? result : (void*)0;
}
W32_M2_API void* w32_SHGetShellKey(w32_u32 shell_key,
                                   const unsigned short* sub_key,
                                   int create) {
    return w32_SHGetShellKeyEx(shell_key, sub_key, create, 0);
}
W32_M2_API int w32_SHRegGetValueFromHKCUHKLM(
    const unsigned short* sub_key, const unsigned short* value,
    w32_u32 flags, w32_u32* type, void* data, w32_u32* size) {
    int status = w32_RegGetValueW(W32_HKEY_CURRENT_USER, sub_key, value,
                                  flags, type, data, size);
    if (status == 0) return 0;
    w32_u32 saved_size = size ? *size : 0;
    status = w32_RegGetValueW(W32_HKEY_LOCAL_MACHINE, sub_key, value,
                              flags, type, data, size);
    if (status != 0 && size && *size == 0) *size = saved_size;
    return status;
}
// shcore #121 SHRegSetValue (published ordinal list, next to
// #122/#123): same contract as RegSetKeyValueW.
W32_M2_API int w32_SHRegSetValue(void* key,
                                 const unsigned short* sub_key,
                                 const unsigned short* value,
                                 w32_u32 type, const void* data,
                                 w32_u32 size) {
    return w32_RegSetKeyValueW(key, sub_key, value, type, data,
                               size);
}
// shcore #123 SHRegGetBoolValueFromHKCUHKLM (published ordinal list):
// HKCU first, then HKLM; missing/unreadable value yields fDefault.
W32_M2_API int w32_SHRegGetBoolValueFromHKCUHKLM(
    const unsigned short* sub_key, const unsigned short* value,
    int f_default) {
    w32_u32 data = 0;
    w32_u32 size = sizeof(data);
    int status = w32_SHRegGetValueFromHKCUHKLM(
        sub_key, value, 0x10u /* RRF_RT_REG_DWORD */, (w32_u32*)0,
        &data, &size);
    if (status != 0) return f_default ? 1 : 0;
    return data != 0 ? 1 : 0;
}
W32_M2_API void* w32_SHOpenRegStream2W(void* key,
                                       const unsigned short* sub_key,
                                       const unsigned short* value,
                                       w32_u32 mode) {
    (void)mode;
    unsigned char raw[W32_REG_DATA_CAP];
    w32_u32 size = sizeof(raw);
    int status = w32_RegGetValueW(key, sub_key, value, 0xFFFFu,
                                  (w32_u32*)0, raw, &size);
    if (status != 0) {
        // A missing value is an empty stream, not a failure:
        // the tray loads band state from these streams and
        // dereferences the result without a NULL check, exactly
        // as it can on Windows where the stream is created.
        // Writes are not persisted back to the registry yet.
        size = 0;
    }
    struct W32EsStream* stream = w32_es_stream_new(raw, size);
    if (!stream) w32_last_error = 8;
    return stream;
}
// OpenRegStream (shell32 ordinal 85): same stream over a
// registry value. The genuine Explorer passes wide strings
// here (measured in QEMU: narrow reading gave sub="D"
// value="T" from UTF-16 text), so this is the wide form.
W32_M2_API void* w32_SHOpenRegStreamW(void* key,
                                      const unsigned short* sub_key,
                                      const unsigned short* value,
                                      w32_u32 mode) {
    print("win32 trace: OpenRegStream\n");
    return w32_SHOpenRegStream2W(key, sub_key, value, mode);
}

// ---- security: SID / ACL / security descriptors (advapi32) --------------
// SID: BYTE revision, BYTE sub-authority count, 6-byte authority,
// then count DWORD sub-authorities.
W32_M2_HELPER int w32_m2_sid_count(const void* sid) {
    return sid ? ((const unsigned char*)sid)[1] : 0;
}
W32_M2_API int w32_IsValidSid(const void* sid) {
    if (!sid) return 0;
    const unsigned char* bytes = (const unsigned char*)sid;
    return bytes[0] == 1 && bytes[1] <= 15;
}
W32_M2_API w32_u32 w32_GetLengthSid(const void* sid) {
    if (!w32_IsValidSid(sid)) return 0;
    return 8 + (w32_u32)w32_m2_sid_count(sid) * 4;
}
W32_M2_API int w32_CopySid(w32_u32 dest_size, void* dest, const void* src) {
    if (!dest || !w32_IsValidSid(src)) return w32_m2_fail(87);
    w32_u32 length = w32_GetLengthSid(src);
    if (dest_size < length) return w32_m2_fail(122);
    w32_m2_copy(dest, src, (int)length);
    return 1;
}
W32_M2_API int w32_EqualSid(const void* a, const void* b) {
    if (!w32_IsValidSid(a) || !w32_IsValidSid(b)) return 0;
    w32_u32 length = w32_GetLengthSid(a);
    if (length != w32_GetLengthSid(b)) return 0;
    const unsigned char* x = (const unsigned char*)a;
    const unsigned char* y = (const unsigned char*)b;
    for (w32_u32 i = 0; i < length; ++i)
        if (x[i] != y[i]) return 0;
    return 1;
}
W32_M2_HELPER int w32_m2_sid_build(void* sid, w32_u32* size,
                                   unsigned char authority_last,
                                   const w32_u32* sub, int count) {
    w32_u32 needed = 8 + (w32_u32)count * 4;
    if (!size) return w32_m2_fail(87);
    if (!sid || *size < needed) {
        *size = needed;
        return w32_m2_fail(122);
    }
    unsigned char* bytes = (unsigned char*)sid;
    w32_m2_zero(bytes, (int)needed);
    bytes[0] = 1;
    bytes[1] = (unsigned char)count;
    bytes[7] = authority_last;
    for (int i = 0; i < count; ++i) {
        w32_u32 value = sub[i];
        for (int b = 0; b < 4; ++b)
            bytes[8 + i * 4 + b] = (unsigned char)(value >> (b * 8));
    }
    *size = needed;
    return 1;
}
// WELL_KNOWN_SID_TYPE values with a fixed SID in this model.
// Domain-relative account types append their RID to DomainSid.
W32_M2_API int w32_CreateWellKnownSid(int type, const void* domain_sid,
                                      void* sid, w32_u32* size) {
    // {type, authority last byte, sub-authority count, subs...}
    static const struct {
        int type; unsigned char authority; int count; w32_u32 sub[4];
    } known[] = {
        {0, 0, 1, {0, 0, 0, 0}},          // WinNullSid S-1-0-0
        {1, 1, 1, {0, 0, 0, 0}},          // WinWorldSid S-1-1-0
        {2, 2, 1, {0, 0, 0, 0}},          // WinLocalSid S-1-2-0
        {3, 3, 1, {0, 0, 0, 0}},          // CreatorOwner
        {4, 3, 1, {1, 0, 0, 0}},          // CreatorGroup
        {5, 3, 1, {2, 0, 0, 0}},          // CreatorOwnerServer
        {6, 3, 1, {3, 0, 0, 0}},          // CreatorGroupServer
        {7, 5, 0, {0, 0, 0, 0}},          // WinNtAuthoritySid S-1-5
        {8, 5, 1, {1, 0, 0, 0}},          // Dialup
        {9, 5, 1, {2, 0, 0, 0}},          // Network
        {10, 5, 1, {3, 0, 0, 0}},         // Batch
        {11, 5, 1, {4, 0, 0, 0}},         // Interactive
        {12, 5, 1, {6, 0, 0, 0}},         // Service
        {13, 5, 1, {7, 0, 0, 0}},         // Anonymous
        {14, 5, 1, {8, 0, 0, 0}},         // Proxy
        {16, 5, 1, {10, 0, 0, 0}},        // Self
        {17, 5, 1, {11, 0, 0, 0}},        // AuthenticatedUser
        {18, 5, 1, {12, 0, 0, 0}},        // RestrictedCode
        {19, 5, 1, {13, 0, 0, 0}},        // TerminalServer
        {22, 5, 1, {18, 0, 0, 0}},        // LocalSystem
        {23, 5, 1, {19, 0, 0, 0}},        // LocalService
        {24, 5, 1, {20, 0, 0, 0}},        // NetworkService
        {25, 5, 1, {32, 0, 0, 0}},        // BuiltinDomain
        {26, 5, 2, {32, 544, 0, 0}},      // BuiltinAdministrators
        {27, 5, 2, {32, 545, 0, 0}},      // BuiltinUsers
        {28, 5, 2, {32, 546, 0, 0}},      // BuiltinGuests
        {29, 5, 2, {32, 547, 0, 0}},      // BuiltinPowerUsers
        {33, 5, 2, {32, 551, 0, 0}},      // BuiltinBackupOperators
        {36, 5, 2, {32, 555, 0, 0}},      // BuiltinRemoteDesktopUsers
        {51, 5, 2, {64, 10, 0, 0}},       // NTLMAuthentication S-1-5-64-10
        {54, 5, 1, {17, 0, 0, 0}},        // ThisOrganization
        {55, 5, 1, {1000, 0, 0, 0}},      // OtherOrganization
        {65, 16, 1, {0, 0, 0, 0}},        // UntrustedLabel
        {66, 16, 1, {4096, 0, 0, 0}},     // LowLabel
        {67, 16, 1, {8192, 0, 0, 0}},     // MediumLabel
        {68, 16, 1, {12288, 0, 0, 0}},    // HighLabel
        {69, 16, 1, {16384, 0, 0, 0}},    // SystemLabel
        {79, 16, 1, {8448, 0, 0, 0}},     // MediumPlusLabel
        {80, 5, 1, {113, 0, 0, 0}},       // LocalLogon
        {81, 5, 1, {114, 0, 0, 0}},       // ConsoleLogon
        {83, 15, 1, {2, 0, 0, 0}},        // ApplicationPackageAuthority
        {84, 15, 2, {2, 1, 0, 0}},        // BuiltinAnyPackage
        {85, 15, 3, {3, 1, 0, 0}},        // CapabilityInternetClient
        {86, 15, 3, {3, 2, 0, 0}},        // CapabilityInternetClientServer
        {87, 15, 3, {3, 3, 0, 0}},        // CapabilityPrivateNetworkClientServer
        {105, 5, 1, {113, 0, 0, 0}},      // LocalAccount S-1-5-113
        {106, 5, 1, {114, 0, 0, 0}},      // LocalAccountAndAdministrator
    };
    for (unsigned i = 0; i < sizeof(known) / sizeof(known[0]); ++i) {
        if (known[i].type != type) continue;
        return w32_m2_sid_build(sid, size, known[i].authority,
                                known[i].sub, known[i].count);
    }
    // Domain-relative RIDs: Administrator 500, Guest 501,
    // DomainAdmins 512, DomainUsers 513, DomainGuests 514,
    // DomainComputers 515, DomainControllers 516, CertAdmins 517,
    // SchemaAdmins 518, EnterpriseAdmins 519, PolicyAdmins 520.
    static const struct { int type; w32_u32 rid; } domain_types[] = {
        {38, 500}, {39, 501}, {41, 512}, {42, 513}, {43, 514},
        {44, 515}, {45, 516}, {46, 517}, {47, 518}, {48, 519},
        {49, 520}, {50, 553},
    };
    for (unsigned i = 0; i < sizeof(domain_types) / sizeof(domain_types[0]);
         ++i) {
        if (domain_types[i].type != type) continue;
        if (!w32_IsValidSid(domain_sid)) return w32_m2_fail(87);
        int count = w32_m2_sid_count(domain_sid);
        if (count >= 15) return w32_m2_fail(87);
        w32_u32 needed = 8 + (w32_u32)(count + 1) * 4;
        if (!size) return w32_m2_fail(87);
        if (!sid || *size < needed) {
            *size = needed;
            return w32_m2_fail(122);
        }
        w32_m2_copy(sid, domain_sid, (int)w32_GetLengthSid(domain_sid));
        unsigned char* bytes = (unsigned char*)sid;
        bytes[1] = (unsigned char)(count + 1);
        w32_u32 rid = domain_types[i].rid;
        for (int b = 0; b < 4; ++b)
            bytes[8 + count * 4 + b] = (unsigned char)(rid >> (b * 8));
        *size = needed;
        return 1;
    }
    return w32_m2_fail(87); // type not modelled / unknown
}
W32_M2_API void* w32_FreeSid(void* sid) {
    (void)sid; // bump heap / caller buffers: nothing to release
    return (void*)0;
}
W32_M2_API int w32_DuplicateToken(void* existing, int level, void** fresh) {
    (void)existing; (void)level;
    if (fresh) *fresh = (void*)0;
    return w32_m2_fail(W32_M2_NOTIMPL_WIN32); // no token model
}
W32_M2_API int w32_OpenThreadToken(void* thread, w32_u32 access,
                                   int open_as_self, void** token) {
    (void)thread; (void)access; (void)open_as_self;
    if (token) *token = (void*)0;
    return w32_m2_fail(1008); // ERROR_NO_TOKEN: never impersonating
}
W32_M2_API int w32_CheckTokenMembership(void* token, const void* sid,
                                        int* is_member) {
    if (!is_member || !w32_IsValidSid(sid)) return w32_m2_fail(87);
    if (token) return w32_m2_fail(6); // no token handles exist
    // The single user is a member of these well-known groups.
    static const int member_types[] = {1, 2, 11, 17, 27, 80, 81, 105};
    *is_member = 0;
    for (unsigned i = 0; i < sizeof(member_types) / sizeof(member_types[0]);
         ++i) {
        unsigned char known[32];
        w32_u32 size = sizeof(known);
        if (w32_CreateWellKnownSid(member_types[i], (const void*)0, known,
                                   &size) &&
            w32_EqualSid(sid, known)) {
            *is_member = 1;
            break;
        }
    }
    return 1;
}
// ACL: BYTE revision, BYTE sbz1, WORD size, WORD ace count, WORD sbz2.
struct W32M2Acl {
    unsigned char revision, sbz1;
    unsigned short size, ace_count, sbz2;
};
struct W32M2AceHeader {
    unsigned char type, flags;
    unsigned short size;
};
W32_M2_HELPER int w32_m2_acl_used(const struct W32M2Acl* acl) {
    int used = 8;
    const unsigned char* at = (const unsigned char*)acl + 8;
    for (int i = 0; i < acl->ace_count; ++i) {
        const struct W32M2AceHeader* ace =
            (const struct W32M2AceHeader*)at;
        if (ace->size < 4) return -1;
        used += ace->size;
        at += ace->size;
    }
    return used;
}
W32_M2_API int w32_InitializeAcl(void* acl_ptr, w32_u32 size,
                                 w32_u32 revision) {
    if (!acl_ptr || size < 8 || size > 0xFFFF) return w32_m2_fail(87);
    if (revision != 2 && revision != 4) return w32_m2_fail(87);
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_ptr;
    w32_m2_zero(acl, 8);
    acl->revision = (unsigned char)revision;
    acl->size = (unsigned short)size;
    return 1;
}
W32_M2_API int w32_AddAce(void* acl_ptr, w32_u32 revision, w32_u32 index,
                          const void* ace_list, w32_u32 ace_list_size) {
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_ptr;
    if (!acl || !ace_list || ace_list_size < 4) return w32_m2_fail(87);
    if (revision != acl->revision && revision != 2 && revision != 4)
        return w32_m2_fail(87);
    int added = 0;
    const unsigned char* at = (const unsigned char*)ace_list;
    const unsigned char* end = at + ace_list_size;
    while (at + 4 <= end) {
        const struct W32M2AceHeader* ace =
            (const struct W32M2AceHeader*)at;
        if (ace->size < 4 || at + ace->size > end) return w32_m2_fail(87);
        ++added;
        at += ace->size;
    }
    if (at != end) return w32_m2_fail(87);
    int used = w32_m2_acl_used(acl);
    if (used < 0) return w32_m2_fail(87);
    if (used + (int)ace_list_size > acl->size) return w32_m2_fail(122);
    w32_u32 insert_at = index == 0xFFFFFFFFu ? acl->ace_count : index;
    if (insert_at > acl->ace_count) return w32_m2_fail(87);
    unsigned char* base = (unsigned char*)acl;
    int offset = 8;
    for (w32_u32 i = 0; i < insert_at; ++i)
        offset += ((struct W32M2AceHeader*)(base + offset))->size;
    for (int i = used - 1; i >= offset; --i)
        base[i + ace_list_size] = base[i];
    w32_m2_copy(base + offset, ace_list, (int)ace_list_size);
    acl->ace_count = (unsigned short)(acl->ace_count + added);
    return 1;
}
W32_M2_API int w32_GetAce(void* acl_ptr, w32_u32 index, void** ace_out) {
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_ptr;
    if (!acl || !ace_out) return w32_m2_fail(87);
    *ace_out = (void*)0;
    if (index >= acl->ace_count) return w32_m2_fail(87);
    unsigned char* at = (unsigned char*)acl + 8;
    for (w32_u32 i = 0; i < index; ++i)
        at += ((struct W32M2AceHeader*)at)->size;
    *ace_out = at;
    return 1;
}
W32_M2_API int w32_DeleteAce(void* acl_ptr, w32_u32 index) {
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_ptr;
    if (!acl || index >= acl->ace_count) return w32_m2_fail(87);
    int used = w32_m2_acl_used(acl);
    if (used < 0) return w32_m2_fail(87);
    unsigned char* base = (unsigned char*)acl;
    int offset = 8;
    for (w32_u32 i = 0; i < index; ++i)
        offset += ((struct W32M2AceHeader*)(base + offset))->size;
    int ace_size = ((struct W32M2AceHeader*)(base + offset))->size;
    for (int i = offset; i + ace_size < used; ++i)
        base[i] = base[i + ace_size];
    --acl->ace_count;
    return 1;
}
W32_M2_API int w32_GetAclInformation(void* acl_ptr, void* info,
                                     w32_u32 size, int info_class) {
    struct W32M2Acl* acl = (struct W32M2Acl*)acl_ptr;
    if (!acl || !info) return w32_m2_fail(87);
    if (info_class == 1) { // AclRevisionInformation
        if (size < 4) return w32_m2_fail(122);
        *(w32_u32*)info = acl->revision;
        return 1;
    }
    if (info_class == 2) { // AclSizeInformation
        if (size < 12) return w32_m2_fail(122);
        int used = w32_m2_acl_used(acl);
        if (used < 0) return w32_m2_fail(87);
        w32_u32* fields = (w32_u32*)info;
        fields[0] = acl->ace_count;
        fields[1] = (w32_u32)used;
        fields[2] = acl->size > used ? (w32_u32)(acl->size - used) : 0;
        return 1;
    }
    return w32_m2_fail(87);
}
// SECURITY_DESCRIPTOR: BYTE revision, BYTE sbz1, WORD control, then
// owner/group/sacl/dacl (pointers when absolute, DWORD offsets
// from the start when SE_SELF_RELATIVE 0x8000 is set).
struct W32M2SecurityDescriptor {
    unsigned char revision, sbz1;
    unsigned short control;
    void* owner;
    void* group;
    void* sacl;
    void* dacl;
};
W32_M2_HELPER const void* w32_m2_sd_component(
    const struct W32M2SecurityDescriptor* sd, int which) {
    if (sd->control & 0x8000) {
        const w32_u32* offsets = (const w32_u32*)((const unsigned char*)sd + 4);
        w32_u32 offset = offsets[which];
        return offset ? (const unsigned char*)sd + offset : (const void*)0;
    }
    const void* const* pointers = (const void* const*)&sd->owner;
    return pointers[which];
}
W32_M2_HELPER w32_u32 w32_m2_acl_length(const void* acl) {
    return acl ? ((const struct W32M2Acl*)acl)->size : 0;
}
W32_M2_API int w32_GetSecurityDescriptorDacl(const void* sd_ptr,
                                             int* present, void** dacl,
                                             int* defaulted) {
    const struct W32M2SecurityDescriptor* sd =
        (const struct W32M2SecurityDescriptor*)sd_ptr;
    if (!sd || !present || !dacl || !defaulted) return w32_m2_fail(87);
    *present = (sd->control & 0x0004) != 0;   // SE_DACL_PRESENT
    *defaulted = (sd->control & 0x0008) != 0; // SE_DACL_DEFAULTED
    *dacl = *present ? (void*)w32_m2_sd_component(sd, 3) : (void*)0;
    return 1;
}
W32_M2_API int w32_SetSecurityDescriptorDacl(void* sd_ptr, int present,
                                             void* dacl, int defaulted) {
    struct W32M2SecurityDescriptor* sd =
        (struct W32M2SecurityDescriptor*)sd_ptr;
    if (!sd || (sd->control & 0x8000)) return w32_m2_fail(87);
    if (present) sd->control |= 0x0004;
    else sd->control &= (unsigned short)~0x0004;
    if (defaulted) sd->control |= 0x0008;
    else sd->control &= (unsigned short)~0x0008;
    sd->dacl = present ? dacl : (void*)0;
    return 1;
}
W32_M2_API int w32_MakeAbsoluteSD(
    const void* self_relative, void* absolute, w32_u32* absolute_size,
    void* dacl, w32_u32* dacl_size, void* sacl, w32_u32* sacl_size,
    void* owner, w32_u32* owner_size, void* group, w32_u32* group_size) {
    const struct W32M2SecurityDescriptor* sd =
        (const struct W32M2SecurityDescriptor*)self_relative;
    if (!sd || !(sd->control & 0x8000)) return w32_m2_fail(87);
    const void* parts[4];
    w32_u32 needed[4];
    void* dests[4] = {owner, group, sacl, dacl};
    w32_u32* sizes[4] = {owner_size, group_size, sacl_size, dacl_size};
    for (int i = 0; i < 4; ++i) {
        parts[i] = w32_m2_sd_component(sd, i);
        needed[i] = i < 2 ? (parts[i] ? w32_GetLengthSid(parts[i]) : 0)
                          : w32_m2_acl_length(parts[i]);
    }
    int too_small = 0;
    if (!absolute_size || *absolute_size < sizeof(*sd) || !absolute)
        too_small = 1;
    for (int i = 0; i < 4; ++i) {
        if (sizes[i] && *sizes[i] < needed[i]) too_small = 1;
        if (needed[i] && !dests[i]) too_small = 1;
    }
    if (absolute_size) *absolute_size = sizeof(*sd);
    for (int i = 0; i < 4; ++i)
        if (sizes[i]) *sizes[i] = needed[i];
    if (too_small) return w32_m2_fail(122);
    struct W32M2SecurityDescriptor* out =
        (struct W32M2SecurityDescriptor*)absolute;
    w32_m2_zero(out, (int)sizeof(*out));
    out->revision = sd->revision;
    out->control = (unsigned short)(sd->control & ~0x8000);
    void** out_parts[4] = {&out->owner, &out->group, &out->sacl, &out->dacl};
    for (int i = 0; i < 4; ++i) {
        if (needed[i]) w32_m2_copy(dests[i], parts[i], (int)needed[i]);
        *out_parts[i] = needed[i] ? dests[i] : (void*)0;
    }
    return 1;
}
W32_M2_API int w32_SetKernelObjectSecurity(void* handle, w32_u32 info,
                                           void* sd) {
    (void)handle; (void)info; (void)sd;
    return w32_m2_fail(W32_M2_NOTIMPL_WIN32); // no kernel-object ACLs
}
W32_M2_API int w32_LookupAccountNameW(
    const unsigned short* system, const unsigned short* account, void* sid,
    w32_u32* sid_size, unsigned short* domain, w32_u32* domain_size,
    int* use) {
    (void)system;
    if (!account || !sid_size || !domain_size || !use)
        return w32_m2_fail(87);
    char name[128];
    w32_copy_wstr(name, sizeof(name), account);
    // Strip a DOMAIN\ prefix; the only domain here is the machine.
    const char* bare = name;
    for (int i = 0; name[i]; ++i)
        if (name[i] == '\\') bare = name + i + 1;
    unsigned char built[64];
    w32_u32 built_size = sizeof(built);
    int account_use = 1; // SidTypeUser
    const char* domain_name = "SAGAMIOS";
    if (w32_streq_ci(bare, "user")) {
        // Local account SID of the single profile.
        const w32_u32 sub[] = {21, 1000, 1000, 1000, 1001};
        w32_m2_sid_build(built, &built_size, 5, sub, 5);
    } else if (w32_streq_ci(bare, "SYSTEM") ||
               w32_streq_ci(bare, "LocalSystem")) {
        w32_CreateWellKnownSid(22, (const void*)0, built, &built_size);
        account_use = 5; // SidTypeWellKnownGroup
        domain_name = "NT AUTHORITY";
    } else if (w32_streq_ci(bare, "Administrators")) {
        w32_CreateWellKnownSid(26, (const void*)0, built, &built_size);
        account_use = 4; // SidTypeAlias
        domain_name = "BUILTIN";
    } else if (w32_streq_ci(bare, "Users")) {
        w32_CreateWellKnownSid(27, (const void*)0, built, &built_size);
        account_use = 4;
        domain_name = "BUILTIN";
    } else if (w32_streq_ci(bare, "Everyone")) {
        w32_CreateWellKnownSid(1, (const void*)0, built, &built_size);
        account_use = 5;
        domain_name = "";
    } else if (w32_streq_ci(bare, "Authenticated Users")) {
        w32_CreateWellKnownSid(17, (const void*)0, built, &built_size);
        account_use = 5;
        domain_name = "NT AUTHORITY";
    } else {
        return w32_m2_fail(1332); // ERROR_NONE_MAPPED
    }
    w32_u32 domain_needed = (w32_u32)w32_strlen(domain_name) + 1;
    int too_small = !sid || *sid_size < built_size || !domain ||
                    *domain_size < domain_needed;
    *sid_size = built_size;
    *domain_size = domain_needed;
    *use = account_use;
    if (too_small) return w32_m2_fail(122);
    w32_m2_copy(sid, built, (int)built_size);
    w32_copy_to_wstr(domain, (int)domain_needed, domain_name);
    return 1;
}
W32_M2_API int w32_GetUserNameExW(int format, unsigned short* buffer,
                                  w32_u32* size) {
    if (!size) return w32_m2_fail(87);
    const char* text = (const char*)0;
    if (format == 2) text = "SAGAMIOS\\user"; // NameSamCompatible
    else if (format == 3) text = "user";     // NameDisplay
    else if (format == 0) return w32_m2_fail(87); // NameUnknown
    else return w32_m2_fail(W32_M2_NOTIMPL_WIN32); // no domain/DN/UPN
    w32_u32 needed = (w32_u32)w32_strlen(text) + 1;
    if (!buffer || *size < needed) {
        *size = needed;
        return w32_m2_fail(122);
    }
    w32_copy_to_wstr(buffer, (int)needed, text);
    *size = needed;
    return 1;
}
W32_M2_API w32_hresult w32_IsProcessInWDAGContainer(void* process,
                                                    int* is_in) {
    if (!is_in) return W32_E_POINTER;
    if (process && process != (void*)(unsigned long)-1)
        return W32_HRESULT_FROM_WIN32(6);
    *is_in = 0; // no Windows Defender Application Guard container
    return W32_S_OK;
}

// ---- WinRT strings and restricted errors (combase) -----------------------
// HSTRING layout matches win32_notepad.h: {u32 length, u16 text[]}.
W32_M2_API w32_hresult w32_WindowsPreallocateStringBuffer(
    w32_u32 length, unsigned short** char_buffer, void** buffer_handle) {
    if (!char_buffer || !buffer_handle) return W32_E_POINTER;
    *char_buffer = (unsigned short*)0;
    *buffer_handle = (void*)0;
    if (length > 0x3FFFFFFFu) return W32_E_INVALIDARG;
    int slot = -1;
    for (int i = 0; i < 16; ++i)
        if (!w32_m2_hstring_buffers[i].block) slot = i;
    if (slot < 0) return W32_E_OUTOFMEMORY;
    unsigned char* block =
        (unsigned char*)w32_alloc(4 + ((int)length + 1) * 2, 1);
    if (!block) return W32_E_OUTOFMEMORY;
    for (int i = 0; i < 4; ++i)
        block[i] = (unsigned char)(length >> (i * 8));
    w32_m2_hstring_buffers[slot].block = block;
    w32_m2_hstring_buffers[slot].length = length;
    *char_buffer = (unsigned short*)(block + 4);
    *buffer_handle = block;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_WindowsDeleteStringBuffer(void* buffer_handle) {
    for (int i = 0; i < 16; ++i) {
        if (w32_m2_hstring_buffers[i].block == buffer_handle &&
            buffer_handle) {
            w32_m2_hstring_buffers[i].block = (void*)0;
            return W32_S_OK;
        }
    }
    return W32_E_INVALIDARG;
}
W32_M2_API w32_hresult w32_WindowsPromoteStringBuffer(void* buffer_handle,
                                                      void** string) {
    if (!string) return W32_E_POINTER;
    *string = (void*)0;
    for (int i = 0; i < 16; ++i) {
        if (w32_m2_hstring_buffers[i].block != buffer_handle ||
            !buffer_handle)
            continue;
        unsigned short* text =
            (unsigned short*)((unsigned char*)buffer_handle + 4);
        text[w32_m2_hstring_buffers[i].length] = 0;
        w32_m2_hstring_buffers[i].block = (void*)0;
        *string = buffer_handle;
        return W32_S_OK;
    }
    return W32_E_INVALIDARG;
}
W32_M2_API w32_hresult w32_WindowsCompareStringOrdinal(void* a, void* b,
                                                       int* result) {
    if (!result) return W32_E_POINTER;
    w32_u32 len_a = 0, len_b = 0;
    const unsigned short* text_a =
        w32_WindowsGetStringRawBuffer(a, &len_a);
    const unsigned short* text_b =
        w32_WindowsGetStringRawBuffer(b, &len_b);
    w32_u32 common = len_a < len_b ? len_a : len_b;
    *result = 0;
    for (w32_u32 i = 0; i < common; ++i) {
        if (text_a[i] != text_b[i]) {
            *result = text_a[i] < text_b[i] ? -1 : 1;
            return W32_S_OK;
        }
    }
    if (len_a != len_b) *result = len_a < len_b ? -1 : 1;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_WindowsSubstringWithSpecifiedLength(
    void* string, w32_u32 start, w32_u32 length, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    w32_u32 total = 0;
    const unsigned short* text =
        w32_WindowsGetStringRawBuffer(string, &total);
    if (start > total || length > total - start)
        return (w32_hresult)0x8000000Bu; // E_BOUNDS
    return (w32_hresult)w32_WindowsCreateString(text + start, length, out);
}
W32_M2_API w32_hresult w32_RoActivateInstance(void* class_id, void** out) {
    (void)class_id;
    if (out) *out = (void*)0;
    return W32_REGDB_E_CLASSNOTREG; // no WinRT classes
}
W32_M2_HELPER int w32_m2_originate(w32_hresult hr, void* message) {
    if (hr >= 0) return 0;
    w32_m2_restricted_hr = hr;
    w32_m2_restricted_set = 1;
    w32_m2_restricted_msg[0] = 0;
    if (message) {
        w32_u32 length = 0;
        const unsigned short* text =
            w32_WindowsGetStringRawBuffer(message, &length);
        w32_u32 copy = length < 255 ? length : 255;
        for (w32_u32 i = 0; i < copy; ++i)
            w32_m2_restricted_msg[i] = text[i];
        w32_m2_restricted_msg[copy] = 0;
    }
    return 1;
}
W32_M2_API int w32_RoOriginateError(w32_hresult hr, void* message) {
    return w32_m2_originate(hr, message);
}
W32_M2_API int w32_RoTransformError(w32_hresult old_hr, w32_hresult new_hr,
                                    void* message) {
    (void)old_hr;
    return w32_m2_originate(new_hr, message);
}
W32_M2_API int w32_RoOriginateLanguageException(w32_hresult hr,
                                                void* message,
                                                void* language_exception) {
    (void)language_exception;
    return w32_m2_originate(hr, message);
}
W32_M2_API void w32_RoFailFastWithErrorContext(w32_hresult hr) {
    print("win32: RoFailFastWithErrorContext, terminating\n");
    w32_ExitProcess((w32_u32)hr);
}
// IRestrictedErrorInfo over the stored restricted error.
static const W32Guid w32_m2_iid_restricted_error __attribute__((used)) = {
    0x82BA7092u, 0x4C88, 0x427D,
    {0xA7, 0xBC, 0x16, 0xDD, 0x93, 0xFE, 0xB6, 0x7E}};
struct W32M2Restricted { void** vtbl; int refs; };
static void* w32_m2_restricted_vtbl[5] __attribute__((used));
W32_M2_API w32_hresult w32_m2_restricted_query(void* self,
                                                  const W32Guid* iid,
                                                  void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_m2_iid_restricted_error)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_M2_API w32_hresult w32_m2_restricted_details(
    void* self, unsigned short** description, w32_hresult* error,
    unsigned short** restricted_description,
    unsigned short** capability_sid) {
    (void)self;
    if (description)
        *description = w32_SysAllocString(w32_m2_restricted_msg);
    if (error) *error = w32_m2_restricted_hr;
    if (restricted_description)
        *restricted_description = w32_SysAllocString(w32_m2_restricted_msg);
    if (capability_sid) *capability_sid = (unsigned short*)0;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_m2_restricted_reference(
    void* self, unsigned short** reference) {
    (void)self;
    if (!reference) return W32_E_POINTER;
    *reference = (unsigned short*)0;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_GetRestrictedErrorInfo(void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!w32_m2_restricted_set) return W32_S_FALSE;
    if (!w32_m2_restricted_vtbl[0]) {
        w32_m2_restricted_vtbl[0] = (void*)w32_m2_restricted_query;
        w32_m2_restricted_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_m2_restricted_vtbl[2] = (void*)w32_es_com_release;
        w32_m2_restricted_vtbl[3] = (void*)w32_m2_restricted_details;
        w32_m2_restricted_vtbl[4] = (void*)w32_m2_restricted_reference;
    }
    struct W32M2Restricted* info =
        (struct W32M2Restricted*)w32_alloc((int)sizeof(*info), 1);
    if (!info) return W32_E_OUTOFMEMORY;
    info->vtbl = w32_m2_restricted_vtbl;
    info->refs = 1;
    *out = info;
    w32_m2_restricted_set = 0; // retrieved once, like Windows
    return W32_S_OK;
}

// ---- ETW / eventing (advapi32) --------------------------------------------
// No trace sessions or registered providers exist, so enabled
// queries answer "not enabled" and session control fails with the
// documented codes instead of pretending to trace.
W32_M2_API int w32_EventEnabled(unsigned long long reg_handle,
                                const void* descriptor) {
    (void)reg_handle; (void)descriptor;
    return 0; // no provider is registered, so nothing is enabled
}
W32_M2_API w32_u32 w32_EventActivityIdControl(w32_u32 control_code,
                                              W32Guid* activity_id) {
    if (!activity_id) return 87;
    switch (control_code) {
    case 1: // EVENT_ACTIVITY_CTRL_GET_ID
        *activity_id = w32_m2_activity_id;
        return 0;
    case 2: // SET_ID
        w32_m2_activity_id = *activity_id;
        return 0;
    case 3: // CREATE_ID
    case 5: { // CREATE_SET_ID
        W32Guid fresh;
        w32_m2_zero(&fresh, (int)sizeof(fresh));
        fresh.data1 = (w32_u32)w32_now_ms();
        fresh.data2 = (unsigned short)w32_GetCurrentProcessId();
        fresh.data3 = (unsigned short)++w32_m2_activity_counter;
        fresh.data4[0] = 0x40; // version nibble shape only
        if (control_code == 5) w32_m2_activity_id = fresh;
        *activity_id = fresh;
        return 0;
    }
    case 4: { // GET_SET_ID
        W32Guid previous = w32_m2_activity_id;
        w32_m2_activity_id = *activity_id;
        *activity_id = previous;
        return 0;
    }
    default:
        return 87;
    }
}
W32_M2_API w32_u32 w32_RegisterTraceGuidsW(
    void* request_address, void* request_context, const W32Guid* control_guid,
    w32_u32 guid_count, void* trace_guid_reg,
    const unsigned short* mof_image_path,
    const unsigned short* mof_resource_name, unsigned long long* reg_handle) {
    (void)request_address; (void)request_context; (void)control_guid;
    (void)guid_count; (void)trace_guid_reg; (void)mof_image_path;
    (void)mof_resource_name;
    if (reg_handle) *reg_handle = 0;
    return W32_M2_NOTIMPL_WIN32;
}
W32_M2_API w32_u32 w32_UnregisterTraceGuids(unsigned long long reg_handle) {
    (void)reg_handle;
    return 6; // ERROR_INVALID_HANDLE: nothing was ever registered
}
W32_M2_API unsigned char w32_GetTraceEnableLevel(unsigned long long handle) {
    (void)handle;
    return 0; // TRACE_LEVEL_NONE
}
W32_M2_API w32_u32 w32_GetTraceEnableFlags(unsigned long long handle) {
    (void)handle;
    return 0;
}
W32_M2_API unsigned long long w32_GetTraceLoggerHandle(const void* buffer) {
    (void)buffer;
    return (unsigned long long)-1; // INVALID_HANDLE_VALUE
}
W32_M2_API w32_u32 w32_TraceMessage(unsigned long long logger_handle,
                                    w32_u32 message_flags,
                                    const W32Guid* message_guid,
                                    unsigned short message_number, ...) {
    (void)logger_handle; (void)message_flags; (void)message_guid;
    (void)message_number;
    return 6; // no trace session to write to
}
W32_M2_API w32_u32 w32_StartTraceW(unsigned long long* session_handle,
                                   const unsigned short* session_name,
                                   void* properties) {
    (void)session_name; (void)properties;
    if (session_handle) *session_handle = 0;
    return W32_M2_NOTIMPL_WIN32;
}
W32_M2_API w32_u32 w32_StopTraceW(unsigned long long session_handle,
                                  const unsigned short* session_name,
                                  void* properties) {
    (void)session_handle; (void)properties;
    return session_name ? 4201 : 6; // WMI_INSTANCE_NOT_FOUND / INVALID_HANDLE
}
W32_M2_API w32_u32 w32_EnableTraceEx2(
    unsigned long long session_handle, const W32Guid* provider_id,
    w32_u32 control_code, unsigned char level,
    unsigned long long match_any_keyword,
    unsigned long long match_all_keyword, w32_u32 timeout,
    void* enable_parameters) {
    (void)session_handle; (void)provider_id; (void)control_code;
    (void)level; (void)match_any_keyword; (void)match_all_keyword;
    (void)timeout; (void)enable_parameters;
    return 6; // no trace session exists
}

// ---- shlwapi strings / QISearch -------------------------------------------
W32_M2_HELPER int w32_m2_lower(int ch) {
    return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch;
}
W32_M2_API int w32_StrCmpICW(const unsigned short* a,
                             const unsigned short* b) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    for (int i = 0;; ++i) {
        int ca = w32_m2_lower(a[i]), cb = w32_m2_lower(b[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
        if (!ca) return 0;
    }
}
W32_M2_API int w32_StrCmpICA(const char* a, const char* b) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    for (int i = 0;; ++i) {
        int ca = w32_m2_lower((unsigned char)a[i]);
        int cb = w32_m2_lower((unsigned char)b[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
        if (!ca) return 0;
    }
}
W32_M2_API int w32_StrCmpNICW(const unsigned short* a,
                              const unsigned short* b, int count) {
    if (!a || !b || count <= 0) return 0;
    for (int i = 0; i < count; ++i) {
        int ca = w32_m2_lower(a[i]), cb = w32_m2_lower(b[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
        if (!ca) return 0;
    }
    return 0;
}
W32_M2_API int w32_ChrCmpIW(unsigned short a, unsigned short b) {
    return w32_m2_lower(a) == w32_m2_lower(b);
}
struct W32M2Qitab { const W32Guid* iid; int offset; };
W32_M2_API w32_hresult w32_QISearch(void* object,
                                    const struct W32M2Qitab* table,
                                    const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!object || !table || !iid) return W32_E_POINTER;
    for (int i = 0; table[i].iid; ++i) {
        if (!w32_guid_equal(iid, table[i].iid)) continue;
        *out = (unsigned char*)object + table[i].offset;
        w32_m2_add_ref(*out);
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
// IQueryAssociations over the registry association helpers.
static const W32Guid w32_m2_clsid_query_assoc __attribute__((used)) = {
    0xA07034FDu, 0x6C1C, 0x11D0,
    {0x82, 0x7B, 0x00, 0xC0, 0x4F, 0xD5, 0xAE, 0x38}};
static const W32Guid w32_m2_iid_query_assoc __attribute__((used)) = {
    0xC8AEB960u, 0xB9E7, 0x11D1,
    {0x82, 0x7B, 0x00, 0xC0, 0x4F, 0xD5, 0xAE, 0x38}};
struct W32M2Assoc {
    void** vtbl;
    int refs;
    char assoc[260];
    int initialised;
};
static void* w32_m2_assoc_vtbl[8] __attribute__((used));
W32_M2_API w32_hresult w32_m2_assoc_query(void* self,
                                             const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_m2_iid_query_assoc)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_M2_API w32_hresult w32_m2_assoc_init(void* self, w32_u32 flags,
                                            const unsigned short* assoc,
                                            void* progid_key, void* hwnd) {
    (void)flags; (void)progid_key; (void)hwnd;
    struct W32M2Assoc* object = (struct W32M2Assoc*)self;
    if (!assoc) return W32_E_POINTER;
    w32_copy_wstr(object->assoc, sizeof(object->assoc), assoc);
    object->initialised = 1;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_m2_assoc_get_string(
    void* self, w32_u32 flags, int query, const unsigned short* extra,
    unsigned short* out, w32_u32* size) {
    struct W32M2Assoc* object = (struct W32M2Assoc*)self;
    if (!object->initialised) return W32_E_FAIL;
    unsigned short assoc_w[260];
    w32_copy_to_wstr(assoc_w, 260, object->assoc);
    return w32_AssocQueryStringW(flags, query, assoc_w, extra, out, size);
}
W32_M2_API w32_hresult w32_m2_assoc_get_key(void* self, w32_u32 flags,
                                               int query,
                                               const unsigned short* extra,
                                               void** key) {
    struct W32M2Assoc* object = (struct W32M2Assoc*)self;
    if (!object->initialised) return W32_E_FAIL;
    unsigned short assoc_w[260];
    w32_copy_to_wstr(assoc_w, 260, object->assoc);
    return w32_AssocQueryKeyW(flags, query, assoc_w, extra, key);
}
W32_M2_API w32_hresult w32_AssocCreate(const W32Guid* clsid,
                                       const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!clsid || !iid) return W32_E_POINTER;
    if (!w32_guid_equal(clsid, &w32_m2_clsid_query_assoc))
        return W32_REGDB_E_CLASSNOTREG;
    if (!w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_m2_iid_query_assoc))
        return W32_E_NOINTERFACE;
    if (!w32_m2_assoc_vtbl[0]) {
        for (int i = 0; i < 8; ++i)
            w32_m2_assoc_vtbl[i] = (void*)w32_es_notimpl_slot;
        w32_m2_assoc_vtbl[0] = (void*)w32_m2_assoc_query;
        w32_m2_assoc_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_m2_assoc_vtbl[2] = (void*)w32_es_com_release;
        w32_m2_assoc_vtbl[3] = (void*)w32_m2_assoc_init;
        w32_m2_assoc_vtbl[4] = (void*)w32_m2_assoc_get_string;
        w32_m2_assoc_vtbl[5] = (void*)w32_m2_assoc_get_key;
        // GetData / GetEnum stay E_NOTIMPL slots.
    }
    struct W32M2Assoc* object =
        (struct W32M2Assoc*)w32_alloc((int)sizeof(*object), 1);
    if (!object) return W32_E_OUTOFMEMORY;
    object->vtbl = w32_m2_assoc_vtbl;
    object->refs = 1;
    *out = object;
    return W32_S_OK;
}

// ---- kernel32 assorted ------------------------------------------------------
W32_M2_API int w32_GetLogicalProcessorInformation(void* buffer,
                                                  w32_u32* length) {
    // One processor (NUMBER_OF_PROCESSORS=1 in this runtime):
    // core, NUMA node and package entries, 32 bytes each.
    if (!length) return w32_m2_fail(87);
    if (!buffer || *length < 96) {
        *length = 96;
        return w32_m2_fail(122);
    }
    unsigned char* at = (unsigned char*)buffer;
    w32_m2_zero(at, 96);
    for (int entry = 0; entry < 3; ++entry) {
        unsigned char* record = at + entry * 32;
        record[0] = 1; // ProcessorMask: CPU 0
        // Relationship: core 0, NUMA node 1, package 3.
        w32_u32 relationship = entry == 0 ? 0 : entry == 1 ? 1 : 3;
        for (int b = 0; b < 4; ++b)
            record[8 + b] = (unsigned char)(relationship >> (b * 8));
    }
    *length = 96;
    return 1;
}
W32_M2_API w32_u32 w32_SHExpandEnvironmentStringsW(
    const unsigned short* src, unsigned short* dst, w32_u32 size) {
    return w32_ExpandEnvironmentStringsW(src, dst, size);
}
// Task-pool signatures below are not documented well enough to
// dereference their arguments; they fail / count honestly instead
// of guessing at a task-pool ABI this runtime does not have.
// Process reference (SetProcessReference / SHSetInstanceExplorer):
// the shell hands over an IUnknown that keeps the process alive;
// the runtime stores it with a real AddRef and hands it back
// through SHGetInstanceExplorer / GetProcessReference.
static void* w32_m2_process_reference __attribute__((used));
W32_M2_API w32_hresult w32_SetProcessReference(void** reference) {
    if (!reference) return W32_E_POINTER;
    void* next = *reference;
    if (next) {
        void** vtbl = *(void***)next;
        ((w32_u32 (*)(void*))vtbl[1])(next); // AddRef
    }
    void* old = w32_m2_process_reference;
    w32_m2_process_reference = next;
    if (old) {
        void** vtbl = *(void***)old;
        ((w32_u32 (*)(void*))vtbl[2])(old); // Release
    }
    return W32_S_OK;
}
W32_M2_API void w32_SHSetInstanceExplorer(void* unknown) {
    void* reference = unknown;
    w32_SetProcessReference(&reference);
}
W32_M2_API w32_hresult w32_SHGetInstanceExplorer(void** out) {
    if (!out) return W32_E_POINTER;
    *out = w32_m2_process_reference;
    if (!*out) return W32_E_FAIL;
    void** vtbl = *(void***)*out;
    ((w32_u32 (*)(void*))vtbl[1])(*out); // AddRef
    return W32_S_OK;
}
// SHWindowsPolicy (shlwapi #618): BOOL for a policy GUID. No
// Windows policy store exists here, so no policy is in force;
// the GUID is traced so the queried policy stays visible.
W32_M2_API int w32_SHWindowsPolicy(const void* policy_id) {
    print("win32 trace: SHWindowsPolicy id=");
    if (policy_id) w32_print_guid((const W32Guid*)policy_id);
    else print("(null)");
    print(" -> FALSE (no policy store)\n");
    return 0;
}
// FileIconInit (shell32 #660): initialises the shell icon
// cache. Icons are extracted on demand in this runtime, so
// initialisation is recording the restore flag and succeeding.
static int w32_m2_file_icon_init __attribute__((used));
W32_M2_API int w32_FileIconInit(int restore_cache) {
    (void)restore_cache;
    w32_m2_file_icon_init = 1;
    return 1; // TRUE
}
W32_M2_API w32_u32 w32_SHTaskPoolGetUniqueContext(void) {
    return ++w32_m2_taskpool_context;
}
W32_M2_API w32_hresult w32_SHTaskPoolQueueTask(void* a, void* b, void* c,
                                               void* d) {
    (void)a; (void)b; (void)c; (void)d;
    return W32_E_NOTIMPL; // no shell task pool / worker threads
}
// INI profile strings: no .ini files exist in this runtime,
// so the caller's default is the honest result (and the
// documented return when the key/file is absent).
W32_M2_API w32_u32 w32_GetPrivateProfileStringW(
    const unsigned short* app, const unsigned short* key,
    const unsigned short* fallback, unsigned short* out,
    w32_u32 size, const unsigned short* file) {
    (void)app; (void)key; (void)file;
    if (!out || size == 0) return 0;
    w32_u32 i = 0;
    if (fallback) {
        while (fallback[i] && i + 1 < size) {
            out[i] = fallback[i];
            ++i;
        }
    }
    out[i] = 0;
    return i;
}
W32_M2_API w32_u32 w32_GetPrivateProfileStringA(
    const char* app, const char* key, const char* fallback,
    char* out, w32_u32 size, const char* file) {
    (void)app; (void)key; (void)file;
    if (!out || size == 0) return 0;
    w32_u32 i = 0;
    if (fallback) {
        while (fallback[i] && i + 1 < size) {
            out[i] = fallback[i];
            ++i;
        }
    }
    out[i] = 0;
    return i;
}
W32_M2_API int w32_GetProfileType(w32_u32* type) {
    if (!type) return w32_m2_fail(87);
    *type = 1; // PT_WORKSTATION
    return 1;
}
W32_M2_API w32_hresult w32_DeriveAppContainerSidFromAppContainerName(
    const unsigned short* name, void** sid) {
    (void)name;
    if (sid) *sid = (void*)0;
    return W32_E_NOTIMPL; // no app containers (SHA-256 SID derivation)
}
// Calendar conversion: days-from-civil (Howard Hinnant's algorithm,
// public domain), FILETIME is 100 ns ticks since 1601-01-01 UTC.
W32_M2_HELPER w32_i64 w32_m2_days_from_civil(int year, int month, int day) {
    year -= month <= 2;
    int era = (year >= 0 ? year : year - 399) / 400;
    unsigned yoe = (unsigned)(year - era * 400);
    unsigned doy = (153u * (unsigned)(month + (month > 2 ? -3 : 9)) + 2) / 5 +
                   (unsigned)day - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (w32_i64)era * 146097 + (w32_i64)doe - 719468;
}
W32_M2_HELPER void w32_m2_civil_from_days(w32_i64 days, int* year,
                                          int* month, int* day) {
    days += 719468;
    w32_i64 era = (days >= 0 ? days : days - 146096) / 146097;
    unsigned doe = (unsigned)(days - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    w32_i64 y = (w32_i64)yoe + era * 400;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    *day = (int)(doy - (153 * mp + 2) / 5 + 1);
    *month = (int)(mp < 10 ? mp + 3 : mp - 9);
    *year = (int)(y + (*month <= 2));
}
W32_M2_HELPER int w32_m2_days_in_month(int year, int month) {
    static const int days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if (month == 2)
        return 28 + ((year % 4 == 0 && year % 100 != 0) || year % 400 == 0);
    return days[month - 1];
}
W32_M2_API int w32_SystemTimeToFileTime(const struct W32SystemTime* time,
                                        w32_u64* file_time) {
    if (!time || !file_time) return w32_m2_fail(87);
    if (time->year < 1601 || time->month < 1 || time->month > 12 ||
        time->day < 1 ||
        time->day > w32_m2_days_in_month(time->year, time->month) ||
        time->hour > 23 || time->minute > 59 || time->second > 59 ||
        time->milliseconds > 999)
        return w32_m2_fail(87);
    w32_i64 days = w32_m2_days_from_civil(time->year, time->month, time->day) -
                   w32_m2_days_from_civil(1601, 1, 1);
    w32_u64 ticks = (w32_u64)days * 86400ull * 10000000ull;
    ticks += ((w32_u64)time->hour * 3600 + (w32_u64)time->minute * 60 +
              time->second) * 10000000ull;
    ticks += (w32_u64)time->milliseconds * 10000ull;
    *file_time = ticks;
    return 1;
}
W32_M2_API int w32_FileTimeToSystemTime(const w32_u64* file_time,
                                        struct W32SystemTime* time) {
    if (!file_time || !time) return w32_m2_fail(87);
    w32_u64 ticks = *file_time;
    w32_u64 days = ticks / (86400ull * 10000000ull);
    w32_u64 rest = ticks % (86400ull * 10000000ull);
    int year, month, day;
    w32_m2_civil_from_days(
        (w32_i64)days + w32_m2_days_from_civil(1601, 1, 1),
        &year, &month, &day);
    if (year > 30827) return w32_m2_fail(87);
    time->year = (unsigned short)year;
    time->month = (unsigned short)month;
    time->day = (unsigned short)day;
    // 1601-01-01 was a Monday (day_of_week 1, Sunday = 0).
    time->day_of_week = (unsigned short)((days + 1) % 7);
    time->hour = (unsigned short)(rest / (3600ull * 10000000ull));
    rest %= 3600ull * 10000000ull;
    time->minute = (unsigned short)(rest / (60ull * 10000000ull));
    rest %= 60ull * 10000000ull;
    time->second = (unsigned short)(rest / 10000000ull);
    time->milliseconds = (unsigned short)((rest % 10000000ull) / 10000ull);
    return 1;
}
W32_M2_API int w32_GetPersistedRegistryLocationW(void* a, void* b, void* c) {
    (void)a; (void)b; (void)c;
    // No persisted (packaged-app) registry location exists.
    return W32_M2_NOTIMPL_WIN32;
}
W32_M2_API w32_u32 w32_NotifyServiceStatusChangeW(void* service,
                                                  w32_u32 notify_mask,
                                                  void* buffer) {
    (void)service; (void)notify_mask; (void)buffer;
    return 6; // no service control manager / service handle
}
W32_M2_API int w32_GetFileInformationByHandleEx(void* handle, int info_class,
                                                void* info, w32_u32 size) {
    int fd = w32_file_fd_of(handle);
    if (fd < 0 || !info) return w32_m2_fail(6);
    long here = sagami_lseek(fd, 0, 1);
    long end = sagami_lseek(fd, 0, 2);
    if (here >= 0) sagami_lseek(fd, (int)here, 0);
    unsigned long file_size = end > 0 ? (unsigned long)end : 0;
    w32_u64 stamp = 134000000000000000ull + (w32_u64)w32_now_ms() * 10000ull;
    unsigned char* at = (unsigned char*)info;
    switch (info_class) {
    case 0: { // FileBasicInfo: 4 FILETIMEs + attributes
        if (size < 40) return w32_m2_fail(122);
        w32_m2_zero(at, 40);
        for (int field = 0; field < 4; ++field)
            for (int b = 0; b < 8; ++b)
                at[field * 8 + b] = (unsigned char)(stamp >> (b * 8));
        at[32] = 0x80; // FILE_ATTRIBUTE_NORMAL
        return 1;
    }
    case 1: { // FileStandardInfo
        if (size < 24) return w32_m2_fail(122);
        w32_m2_zero(at, 24);
        for (int b = 0; b < 8; ++b) {
            at[b] = (unsigned char)(((w32_u64)file_size) >> (b * 8));
            at[8 + b] = (unsigned char)(((w32_u64)file_size) >> (b * 8));
        }
        at[16] = 1; // NumberOfLinks
        return 1;
    }
    case 8: { // FileCompressionInfo
        if (size < 16) return w32_m2_fail(122);
        w32_m2_zero(at, 16);
        for (int b = 0; b < 8; ++b)
            at[b] = (unsigned char)(((w32_u64)file_size) >> (b * 8));
        return 1; // format 0: not compressed
    }
    case 9: { // FileAttributeTagInfo
        if (size < 8) return w32_m2_fail(122);
        w32_m2_zero(at, 8);
        at[0] = 0x80;
        return 1;
    }
    default:
        return w32_m2_fail(W32_M2_NOTIMPL_WIN32);
    }
}
W32_M2_API w32_hresult w32_GetNetworkConnectivityHint(void* hint) {
    if (!hint) return W32_E_POINTER;
    // NL_NETWORK_CONNECTIVITY_HINT { level, connectivity flags }.
    // Level "unknown" is the documented answer without a network
    // awareness service; it does not claim connectivity.
    w32_u32* fields = (w32_u32*)hint;
    fields[0] = 0; // NetworkConnectivityLevelHintUnknown
    fields[1] = 0;
    return W32_S_OK;
}
W32_M2_API void w32_RaiseFailFastException(void* exception_record,
                                           void* context_record,
                                           w32_u32 flags) {
    (void)context_record; (void)flags;
    w32_u32 code = 0xC0000409u; // STATUS_STACK_BUFFER_OVERRUN / fail-fast
    if (exception_record) code = *(w32_u32*)exception_record;
    print("win32: RaiseFailFastException, terminating\n");
    w32_ExitProcess(code);
}
W32_M2_API int w32_PowerDeterminePlatformRole(void) {
    return 1; // PlatformRoleDesktop
}
// DUI70 DirectUI initialisation: no DirectUI element tree is
// hosted here, but process/thread initialisation state is real
// bookkeeping; element creation APIs still fail honestly.
static int w32_m2_dui_process_init __attribute__((used));
static int w32_m2_dui_thread_init __attribute__((used));
W32_M2_API int w32_DuiInitProcessPriv(void) {
    w32_m2_dui_process_init = 1;
    return 1; // TRUE
}
W32_M2_API int w32_DuiInitThread(void) {
    if (!w32_m2_dui_process_init) return 0;
    w32_m2_dui_thread_init = 1;
    return 1; // TRUE
}
W32_M2_API int w32_PowerDeterminePlatformRoleEx(w32_u32 version) {
    if (version != 1 && version != 2) return 0; // PlatformRoleUnspecified
    return 1; // PlatformRoleDesktop: the model is a desktop window
}

// ---- shell32 / user32 assorted ----------------------------------------------
W32_M2_API int w32_ShellMessageBoxW(void* instance, void* hwnd,
                                    const unsigned short* text,
                                    const unsigned short* caption,
                                    w32_u32 style, const unsigned short* arg1,
                                    const unsigned short* arg2,
                                    const unsigned short* arg3) {
    // Variadic on Windows; the first three inserts arrive in the
    // same argument slots this fixed form reads.
    unsigned short text_buffer[512], caption_buffer[256];
    if ((unsigned long)text < 0x10000) {
        if (!w32_LoadStringW(instance, (w32_u32)(unsigned long)text,
                             text_buffer, 512))
            return 0;
        text = text_buffer;
    }
    if ((unsigned long)caption < 0x10000 && caption) {
        if (!w32_LoadStringW(instance, (w32_u32)(unsigned long)caption,
                             caption_buffer, 256))
            caption = (const unsigned short*)0;
        else
            caption = caption_buffer;
    }
    if (!text) return 0;
    const unsigned short* args[3] = {arg1, arg2, arg3};
    unsigned short expanded[1024];
    int out = 0;
    for (int i = 0; text[i] && out < 1020; ++i) {
        if (text[i] == '%' && text[i + 1] >= '1' && text[i + 1] <= '3') {
            const unsigned short* insert = args[text[i + 1] - '1'];
            for (int j = 0; insert && insert[j] && out < 1020; ++j)
                expanded[out++] = insert[j];
            ++i;
            continue;
        }
        expanded[out++] = text[i];
    }
    expanded[out] = 0;
    return w32_MessageBoxW(hwnd, expanded, caption, style);
}
W32_M2_API w32_hresult w32_SHIsChildOrSelf(const void* parent,
                                           const void* child) {
    char parent_path[260], child_path[260];
    if (!parent || !child) return W32_E_INVALIDARG;
    if (!w32_pidl_to_winpath(parent, parent_path, sizeof(parent_path)) ||
        !w32_pidl_to_winpath(child, child_path, sizeof(child_path)))
        return W32_E_INVALIDARG;
    int length = w32_strlen(parent_path);
    for (int i = 0; i < length; ++i) {
        if (w32_m2_lower((unsigned char)parent_path[i]) !=
            w32_m2_lower((unsigned char)child_path[i]))
            return W32_S_FALSE;
    }
    if (child_path[length] == '\0' || child_path[length] == '\\' ||
        (length > 0 && parent_path[length - 1] == '\\'))
        return W32_S_OK;
    return W32_S_FALSE;
}
W32_M2_API void* w32_SHCreateWorkerWindowW(void* wndproc, void* parent,
                                           w32_u32 ex_style, w32_u32 style,
                                           void* menu, w32_u64 id) {
    if (!wndproc) {
        w32_last_error = 87;
        return (void*)0;
    }
    // Class "WorkerW", as the shell names it; a second worker with
    // a different proc gets a suffixed class so procs stay distinct.
    char class_name[64] = "WorkerW";
    struct W32Class* existing = w32_find_class(class_name);
    if (existing && existing->proc != wndproc) {
        static int worker_counter;
        int n = ++worker_counter;
        class_name[7] = (char)('0' + (n / 10) % 10);
        class_name[8] = (char)('0' + n % 10);
        class_name[9] = '\0';
        existing = w32_find_class(class_name);
    }
    if (!existing) {
        struct W32WndClassA wc;
        w32_m2_zero(&wc, (int)sizeof(wc));
        wc.proc = wndproc;
        wc.class_name = class_name;
        if (!w32_RegisterClassA(&wc)) return (void*)0;
    }
    int parent_index = parent ? w32_index_of(parent) : -1;
    if (parent && parent_index < 0) {
        w32_last_error = 1400;
        return (void*)0;
    }
    int index = w32_create_window(ex_style, class_name, "", style, 0, 0, 0, 0,
                                  parent_index, (w32_i64)id,
                                  (void*)0, (void*)0);
    (void)menu;
    return index < 0 ? (void*)0 : w32_hwnd_of(index);
}
W32_M2_API w32_hresult w32_SHPinDllOfCLSID(const W32Guid* clsid) {
    (void)clsid;
    return W32_E_NOTIMPL; // no loadable DLLs to pin in-process
}
// Display configuration: one internal display at the screen size.
// DISPLAYCONFIG_PATH_INFO is 72 bytes, MODE_INFO 64 bytes
// (wingdi.h layouts, LUID alignment 4).
W32_M2_API int w32_GetDisplayConfigBufferSizes(w32_u32 flags,
                                               w32_u32* path_count,
                                               w32_u32* mode_count) {
    if (!path_count || !mode_count) return 87;
    if (!(flags & 0x2u) && !(flags & 0x4u) && !(flags & 0x1u))
        return 87; // QDC_ALL_PATHS / ONLY_ACTIVE_PATHS / DATABASE_CURRENT
    *path_count = 1;
    *mode_count = 2; // one source mode + one target mode
    return 0;
}
W32_M2_HELPER void w32_m2_put_u32(unsigned char* at, w32_u32 value) {
    for (int b = 0; b < 4; ++b)
        at[b] = (unsigned char)(value >> (b * 8));
}
W32_M2_API int w32_QueryDisplayConfig(w32_u32 flags, w32_u32* path_count,
                                      void* path_array, w32_u32* mode_count,
                                      void* mode_array, void* topology) {
    (void)flags;
    if (!path_count || !mode_count) return 87;
    if (*path_count < 1 || *mode_count < 2 || !path_array || !mode_array) {
        *path_count = 1;
        *mode_count = 2;
        return 122; // ERROR_INSUFFICIENT_BUFFER
    }
    unsigned char* path = (unsigned char*)path_array;
    w32_m2_zero(path, 72);
    // Source info at 0: adapter 0, id 0, modeInfoIdx 0.
    // Target info at 20: adapter 0, id 0, modeInfoIdx 1,
    // outputTechnology internal, rotation/scaling identity,
    // refresh 60/1, scanline progressive, targetAvailable TRUE.
    w32_m2_put_u32(path + 20 + 12, 1);
    w32_m2_put_u32(path + 20 + 16, 0x80000000u);
    w32_m2_put_u32(path + 20 + 20, 1);
    w32_m2_put_u32(path + 20 + 24, 1);
    w32_m2_put_u32(path + 20 + 28, 60);
    w32_m2_put_u32(path + 20 + 32, 1);
    w32_m2_put_u32(path + 20 + 36, 1);
    w32_m2_put_u32(path + 20 + 40, 1);
    w32_m2_put_u32(path + 68, 1); // DISPLAYCONFIG_PATH_ACTIVE
    unsigned char* modes = (unsigned char*)mode_array;
    w32_m2_zero(modes, 128);
    // Source mode (infoType 1) at 0: width/height/pixelFormat/pos.
    w32_m2_put_u32(modes + 0, 1);
    w32_m2_put_u32(modes + 16, (w32_u32)w32_screen_w);
    w32_m2_put_u32(modes + 20, (w32_u32)w32_screen_h);
    w32_m2_put_u32(modes + 24, 4); // DISPLAYCONFIG_PIXELFORMAT_32BPP
    // Target mode (infoType 2) at 64: videoSignalInfo.
    unsigned char* target = modes + 64;
    w32_m2_put_u32(target + 0, 2);
    w32_m2_put_u32(target + 4, 0); // id
    w32_u64 pixel_rate = (w32_u64)w32_screen_w * (w32_u64)w32_screen_h * 60;
    for (int b = 0; b < 8; ++b)
        target[16 + b] = (unsigned char)(pixel_rate >> (b * 8));
    w32_m2_put_u32(target + 24, 60); // hSyncFreq numerator (approx.)
    w32_m2_put_u32(target + 28, 1);
    w32_m2_put_u32(target + 32, 60); // vSyncFreq
    w32_m2_put_u32(target + 36, 1);
    w32_m2_put_u32(target + 40, (w32_u32)w32_screen_w);
    w32_m2_put_u32(target + 44, (w32_u32)w32_screen_h);
    w32_m2_put_u32(target + 48, (w32_u32)w32_screen_w);
    w32_m2_put_u32(target + 52, (w32_u32)w32_screen_h);
    w32_m2_put_u32(target + 60, 1); // progressive scanline ordering
    *path_count = 1;
    *mode_count = 2;
    if (topology) *(w32_u32*)topology = 1; // DISPLAYCONFIG_TOPOLOGY_INTERNAL
    return 0;
}
// SystemParametersInfoW: the subset with a real answer here, plus
// set/get round-trips for scalar settings. Unknown actions fail.
struct W32M2SpiValue { w32_u32 action; w32_u32 value; int used; };
static struct W32M2SpiValue w32_m2_spi_values[16];
W32_M2_HELPER int w32_m2_spi_default(w32_u32 action, w32_u32* value) {
    switch (action) {
    case 0x0001: *value = 1; return 1;    // SPI_GETBEEP
    case 0x000A: *value = 31; return 1;   // SPI_GETKEYBOARDSPEED
    case 0x0016: *value = 1; return 1;    // SPI_GETKEYBOARDDELAY
    case 0x0044: *value = 0; return 1;    // SPI_GETKEYBOARDPREF
    case 0x0046: *value = 0; return 1;    // SPI_GETSCREENREADER
    case 0x004A: *value = 1; return 1;    // SPI_GETFONTSMOOTHING
    case 0x0068: *value = 3; return 1;    // SPI_GETWHEELSCROLLLINES
    case 0x0070: *value = 10; return 1;   // SPI_GETMOUSESPEED
    case 0x1000: *value = 0; return 1;    // SPI_GETACTIVEWNDTRACKING
    case 0x1002: *value = 1; return 1;    // SPI_GETMENUANIMATION
    case 0x1004: *value = 1; return 1;    // SPI_GETCOMBOBOXANIMATION
    case 0x1006: *value = 1; return 1;    // SPI_GETLISTBOXSMOOTHSCROLLING
    case 0x1008: *value = 1; return 1;    // SPI_GETGRADIENTCAPTIONS
    case 0x100A: *value = 0; return 1;    // SPI_GETKEYBOARDCUES
    case 0x1024: *value = 1; return 1;    // SPI_GETDROPSHADOW
    case 0x2006: *value = 1; return 1;    // SPI_GETCARETWIDTH
    case 0x200A: *value = 2; return 1;    // SPI_GETFONTSMOOTHINGTYPE (ClearType)
    case 0x200E: *value = 1; return 1;    // SPI_GETFOCUSBORDERWIDTH
    case 0x2010: *value = 1; return 1;    // SPI_GETFOCUSBORDERHEIGHT
    case 0x2016: *value = 5; return 1;    // SPI_GETMESSAGEDURATION
    default: return 0;
    }
}
W32_M2_API int w32_SystemParametersInfoW(w32_u32 action, w32_u32 param,
                                        void* value, w32_u32 ini) {
    (void)ini; // settings are per-run; nothing persists to a profile
    if (action == 0x0030) { // SPI_GETWORKAREA
        if (!value) return w32_m2_fail(87);
        struct W32Rect* rect = (struct W32Rect*)value;
        w32_appbar_work_area(&rect->left, &rect->top, &rect->right,
                             &rect->bottom);
        return 1;
    }
    if (action == 0x0029) { // SPI_GETNONCLIENTMETRICS (W form)
        // NONCLIENTMETRICSW: the LOGFONTW fields sit between the
        // size fields, so iSmCaptionWidth is at +116, not +24.
        // Writing sizes at the packed offsets (and leaving every
        // LOGFONT zeroed) fed callers height-0 fonts.
        if (!value || param < 40) return w32_m2_fail(87);
        unsigned char* at = (unsigned char*)value;
        w32_u32 size = param < 504 ? param : 504;
        w32_m2_zero(at, (int)size);
        w32_m2_put_u32(at + 0, size);       // cbSize
        w32_m2_put_u32(at + 4, 1);          // iBorderWidth
        w32_m2_put_u32(at + 8, 17);         // iScrollWidth
        w32_m2_put_u32(at + 12, 17);        // iScrollHeight
        w32_m2_put_u32(at + 16, 36);        // iCaptionWidth
        w32_m2_put_u32(at + 20, 23);        // iCaptionHeight
        // lfCaptionFont +24, lfSmCaptionFont +124,
        // lfMenuFont +224, lfStatusFont +316, lfMessageFont +408
        static const int font_offsets[5] = {24, 124, 224, 316, 408};
        for (int f = 0; f < 5; ++f) {
            int off = font_offsets[f];
            if (off + 92 > (int)size) break;
            w32_m2_put_u32(at + off, (w32_u32)-12); // lfHeight 9pt
            w32_m2_put_u32(at + off + 16, 400);     // lfWeight
            at[off + 23] = 1;                       // DEFAULT_CHARSET
            at[off + 26] = 5;                       // CLEARTYPE_QUALITY
            w32_copy_to_wstr((unsigned short*)(at + off + 28), 32,
                             "Segoe UI");
        }
        if (size > 120) {
            w32_m2_put_u32(at + 116, 18);   // iSmCaptionWidth
            w32_m2_put_u32(at + 120, 18);   // iSmCaptionHeight
        }
        if (size > 220) {
            w32_m2_put_u32(at + 216, 19);   // iMenuWidth
            w32_m2_put_u32(at + 220, 19);   // iMenuHeight
        }
        if (size > 500)
            w32_m2_put_u32(at + 500, 4);    // iPaddedBorderWidth
        return 1;
    }
    if (action == 0x0073) { // SPI_GETDESKWALLPAPER
        if (!value || param == 0) return w32_m2_fail(87);
        // No wallpaper file in this runtime: the desktop paints
        // its own background, so the honest answer is empty.
        ((unsigned short*)value)[0] = 0;
        return 1;
    }
    if (action == 0x0014) { // SPI_SETDESKWALLPAPER: accepted, no file
        return 1;
    }
    if (action == 0x002D) { // SPI_GETICONMETRICS (W form)
        if (!value || param < 32) return w32_m2_fail(87);
        unsigned char* at = (unsigned char*)value;
        w32_u32 size = param < 124 ? param : 124;
        w32_m2_zero(at, (int)size);
        w32_m2_put_u32(at + 0, size);   // cbSize
        w32_m2_put_u32(at + 4, 75);     // iHorzSpacing
        w32_m2_put_u32(at + 8, 75);     // iVertSpacing
        w32_m2_put_u32(at + 12, 1);     // iTitleWrap
        if (size >= 124) {              // lfFont at +32, LOGFONTW
            w32_m2_put_u32(at + 32, (w32_u32)-12);
            w32_m2_put_u32(at + 32 + 16, 400);
            at[32 + 23] = 1;
            at[32 + 26] = 5;
            w32_copy_to_wstr((unsigned short*)(at + 32 + 28), 32,
                             "Segoe UI");
        }
        return 1;
    }
    if (action == 0x001F) { // SPI_GETICONTITLELOGFONT (LOGFONTW)
        if (!value || param < 92) return w32_m2_fail(87);
        unsigned char* at = (unsigned char*)value;
        w32_m2_zero(at, 92);
        w32_m2_put_u32(at + 0, (w32_u32)-12);
        w32_m2_put_u32(at + 16, 400);
        at[23] = 1;
        at[26] = 5;
        w32_copy_to_wstr((unsigned short*)(at + 28), 32, "Segoe UI");
        return 1;
    }
    if (action == 0x000D || action == 0x0018) {
        // SPI_GETICONHORIZONTALSPACING / VERTICALSPACING
        if (!value) return w32_m2_fail(87);
        *(w32_u32*)value = 75;
        return 1;
    }
    if (action == 0x0003) { // SPI_GETMOUSE: threshold x/y, acceleration
        if (!value) return w32_m2_fail(87);
        int* fields = (int*)value;
        fields[0] = 6; fields[1] = 10; fields[2] = 1;
        return 1;
    }
    // GET actions are the table entries; each SET is GET + 1
    // (SPI_GETBEEP 1 / SPI_SETBEEP 2 included).
    w32_u32 fallback;
    int is_get = w32_m2_spi_default(action, &fallback);
    w32_u32 get_action = is_get ? action : action - 1;
    if (!is_get && !w32_m2_spi_default(get_action, &fallback))
        return w32_m2_fail(87);
    if (is_get) {
        if (!value) return w32_m2_fail(87);
        w32_u32 result = fallback;
        for (int i = 0; i < 16; ++i)
            if (w32_m2_spi_values[i].used &&
                w32_m2_spi_values[i].action == get_action)
                result = w32_m2_spi_values[i].value;
        *(w32_u32*)value = result;
        return 1;
    }
    // SET form: value is the scalar itself for these actions, or
    // points at it when param says so (SPI_SETFONTSMOOTHINGTYPE).
    w32_u32 stored = value ? (w32_u32)(unsigned long)value : 0;
    if ((action == 0x200B || action == 0x2017) && value)
        stored = *(w32_u32*)value;
    for (int i = 0; i < 16; ++i) {
        if (w32_m2_spi_values[i].used &&
            w32_m2_spi_values[i].action != get_action)
            continue;
        w32_m2_spi_values[i].used = 1;
        w32_m2_spi_values[i].action = get_action;
        w32_m2_spi_values[i].value = stored;
        return 1;
    }
    return w32_m2_fail(8);
}
W32_M2_API void w32_NotifyWinEvent(w32_u32 event, void* hwnd, int id_object,
                                   int id_child) {
    (void)event; (void)hwnd; (void)id_object; (void)id_child;
    // No accessibility clients are listening in this runtime.
}
W32_M2_API void* w32_ILCloneFirst(const void* pidl) {
    if (!pidl) return (void*)0;
    const unsigned char* at = (const unsigned char*)pidl;
    int item = w32_pidl_item_size(at);
    unsigned char* copy = (unsigned char*)w32_alloc(item + 2, 1);
    if (!copy) return (void*)0;
    w32_m2_copy(copy, at, item);
    copy[item] = 0;
    copy[item + 1] = 0;
    return copy;
}
W32_M2_API w32_hresult w32_SHBindToObject(void* folder, const void* pidl,
                                          void* bind_context,
                                          const W32Guid* iid, void** out) {
    (void)bind_context;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!pidl) return W32_E_POINTER;
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_shell_folder))
        return W32_E_NOINTERFACE;
    char rel[260], full[260];
    if (!w32_pidl_to_winpath(pidl, rel, sizeof(rel)))
        return W32_E_INVALIDARG;
    if (folder && !w32_pidl_is_absolute(pidl)) {
        struct W32ShellFolder* root = (struct W32ShellFolder*)folder;
        if (root->vtbl != w32_shell_folder_vtbl) return W32_E_INVALIDARG;
        w32_shell_join(full, sizeof(full), root->winpath, rel);
    } else {
        w32_copy_str(full, sizeof(full), rel);
    }
    w32_shell_normalise(full);
    struct W32ShellFolder* bound = w32_shell_folder_new(full, 0);
    if (!bound) return W32_E_OUTOFMEMORY;
    *out = bound;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_DXGIDeclareAdapterRemovalSupport(void) {
    return W32_S_OK; // declaration only; no adapter is ever removed
}
// Pointer input: the mouse is not promoted to pointer messages.
W32_M2_API int w32_GetPointerInfo(w32_u32 pointer_id, void* info) {
    (void)pointer_id; (void)info;
    return w32_m2_fail(87);
}
W32_M2_API int w32_GetPointerType(w32_u32 pointer_id, int* type) {
    (void)pointer_id;
    if (type) *type = 0; // PT_POINTER
    return w32_m2_fail(87);
}
W32_M2_API int w32_GetPointerDevices(w32_u32* count, void* devices) {
    (void)devices;
    if (count) *count = 0;
    return w32_m2_fail(W32_M2_NOTIMPL_WIN32);
}
W32_M2_API int w32_GetCurrentInputMessageSource(void* source) {
    if (!source) return w32_m2_fail(87);
    w32_u32* fields = (w32_u32*)source;
    fields[0] = 0; // IMDT_UNAVAILABLE
    fields[1] = 0; // IMO_UNAVAILABLE
    return 1;
}
W32_M2_API int w32_EnableMouseInPointer(int enable) {
    if (enable) return w32_m2_fail(W32_M2_NOTIMPL_WIN32);
    w32_m2_mouse_in_pointer = 0;
    return 1;
}
W32_M2_API void* w32_CreateWindowInBand(
    w32_u32 ex_style, const unsigned short* class_name,
    const unsigned short* title, w32_u32 style, int x, int y, int w, int h,
    void* parent, void* menu, void* instance, void* param, w32_u32 band) {
    // ZBID_* bands 0..19 (ZBID_DEFAULT..ZBID_ABOVELOCK_UX).
    // Shell components legitimately create windows in higher
    // bands (the tray search tooltip uses ZBID_SYSTEM_TOOLS=16);
    // refusing them fails shell initialisation. The band is
    // stored on the window and orders top-levels in the
    // composite; GetWindowBand reports it back.
    if (band > 19) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return (void*)0;
    }
    void* hwnd = w32_CreateWindowExW(ex_style, class_name, title, style,
                                     x, y, w, h, parent, menu, instance,
                                     param);
    print("win32 trace: CreateWindowInBand band=");
    w32_trace_int((int)band);
    print(" result="); w32_trace_int(hwnd ? 1 : 0); print("\n");
    if (hwnd) {
        struct W32Window* win = w32_win(w32_index_of(hwnd));
        if (win) win->band = (int)band;
    }
    return hwnd;
}
W32_M2_API int w32_GetWindowBand(void* hwnd, w32_u32* band) {
    int index = w32_m2_window_index(hwnd);
    if (index < 0 || !band) return w32_m2_fail(1400);
    *band = (w32_u32)w32_windows[index].band;
    return 1;
}
W32_M2_API void* w32_RegisterPowerSettingNotification(void* recipient,
                                                      const W32Guid* setting,
                                                      w32_u32 flags) {
    (void)recipient; (void)setting; (void)flags;
    w32_last_error = W32_M2_NOTIMPL_WIN32; // no power-setting events
    return (void*)0;
}
W32_M2_API int w32_UnregisterPowerSettingNotification(void* handle) {
    (void)handle;
    return w32_m2_fail(6);
}

// ---- propsys / variant helpers ----------------------------------------------
W32_M2_API w32_hresult w32_PSGetPropertyFromPropertyStorage(
    void* storage, const struct W32EsPropertyKey* key,
    struct W32EsPropVariant* value) {
    if (!storage || !key || !value) return W32_E_POINTER;
    // IPropertyStorage::ReadMultiple is vtable slot 3; the storage
    // is already opened for the key's format id, so the PROPSPEC
    // carries only the property id (PRSPEC_PROPID = 1).
    struct W32M2PropSpec { w32_u32 kind; w32_u32 reserved; w32_u64 id; };
    struct W32M2PropSpec spec;
    spec.kind = 1;
    spec.reserved = 0;
    spec.id = key->pid;
    typedef w32_hresult (*ReadMultipleFn)(void*, w32_u32,
                                          struct W32M2PropSpec*,
                                          struct W32EsPropVariant*)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(storage);
    if (!vtbl || !vtbl[3]) return W32_E_NOTIMPL;
    return ((ReadMultipleFn)vtbl[3])(storage, 1, &spec, value);
}
W32_M2_API w32_hresult w32_InitVariantFromResource(
    void* instance, w32_u32 resource_id, struct W32EsPropVariant* value) {
    if (!value) return W32_E_POINTER;
    w32_m2_zero(value, (int)sizeof(*value));
    unsigned short text[512];
    int length = w32_LoadStringW(instance, resource_id, text, 512);
    if (length <= 0) return W32_HRESULT_FROM_WIN32(1814);
    char narrow[512];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    value->vt = 31; // VT_LPWSTR
    value->value.pwszval = w32_es_dup_wide(narrow);
    return value->value.pwszval ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_M2_API w32_hresult w32_InitVariantFromGUIDAsString(
    const W32Guid* guid, struct W32EsPropVariant* value) {
    if (!guid || !value) return W32_E_POINTER;
    w32_m2_zero(value, (int)sizeof(*value));
    unsigned short text[40];
    if (!w32_StringFromGUID2(guid, text, 40)) return W32_E_FAIL;
    char narrow[40];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    value->vt = 31; // VT_LPWSTR
    value->value.pwszval = w32_es_dup_wide(narrow);
    return value->value.pwszval ? W32_S_OK : W32_E_OUTOFMEMORY;
}
// IPropertyBag::Write is vtable slot 4 (name, VARIANT*).
W32_M2_HELPER w32_hresult w32_m2_property_bag_write(
    void* bag, const unsigned short* name, struct W32EsVariant* value) {
    if (!bag || !name) return W32_E_POINTER;
    typedef w32_hresult (*WriteFn)(void*, const unsigned short*,
                                   struct W32EsVariant*)
        __attribute__((ms_abi));
    void** vtbl = w32_m2_vtbl_of(bag);
    if (!vtbl || !vtbl[4]) return W32_E_NOTIMPL;
    return ((WriteFn)vtbl[4])(bag, name, value);
}
W32_M2_API w32_hresult w32_PSPropertyBag_WriteDWORD(
    void* bag, const unsigned short* name, w32_u32 value) {
    struct W32EsVariant variant;
    w32_m2_zero(&variant, (int)sizeof(variant));
    variant.vt = 19; // VT_UI4
    variant.value.ulval = value;
    return w32_m2_property_bag_write(bag, name, &variant);
}
W32_M2_API w32_hresult w32_PSPropertyBag_WriteStr(
    void* bag, const unsigned short* name, const unsigned short* value) {
    struct W32EsVariant variant;
    w32_m2_zero(&variant, (int)sizeof(variant));
    variant.vt = 8; // VT_BSTR
    variant.value.bstrval = w32_SysAllocString(value);
    if (value && !variant.value.bstrval) return W32_E_OUTOFMEMORY;
    return w32_m2_property_bag_write(bag, name, &variant);
}
W32_M2_API w32_hresult w32_CreateDispatcherQueueController(
    const void* options, void** controller) {
    (void)options;
    if (controller) *controller = (void*)0;
    return W32_E_NOTIMPL; // no WinRT dispatcher queue
}
W32_M2_API w32_hresult w32_URLOpenBlockingStreamW(
    void* caller, const unsigned short* url, void** stream,
    w32_u32 reserved, void* status_callback) {
    (void)caller; (void)reserved; (void)status_callback;
    if (!stream) return W32_E_POINTER;
    *stream = (void*)0;
    if (!url) return W32_E_POINTER;
    char narrow[512];
    w32_copy_wstr(narrow, sizeof(narrow), url);
    const char* path = narrow;
    char scheme[8];
    for (int i = 0; i < 7; ++i) scheme[i] = narrow[i];
    scheme[7] = '\0';
    if (w32_streq_ci(scheme, "file://") ||
        (narrow[0] == 'f' && narrow[4] == ':')) {
        // file:///C:/path and file:C:/path open the local file;
        // file://host/path names another machine and fails below
        // because the stripped form is not a drive path.
        path = narrow + 5;
        while (*path == '/') ++path;
        if (path[1] != ':') return W32_E_NOTIMPL;
    } else if (narrow[1] != ':' && narrow[0] != '\\' && narrow[0] != '/') {
        return W32_E_NOTIMPL; // http/https/etc: no URL moniker fetch
    }
    unsigned short wide[512];
    w32_copy_to_wstr(wide, 512, path);
    return w32_SHCreateStreamOnFileEx(wide, 0, 0x80, 0, (void*)0, stream);
}
// IDataObject carrying CF_HDROP for a set of PIDLs.
static const W32Guid w32_m2_iid_data_object __attribute__((used)) = {
    0x0000010Eu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
struct W32M2DataObject {
    void** vtbl;
    int refs;
    int count;
    char paths[16][260];
    void* inner;
};
static void* w32_m2_data_object_vtbl[12] __attribute__((used));
struct W32M2FormatEtc {
    unsigned short format;
    unsigned short reserved;
    void* target_device;
    w32_u32 aspect;
    int index;
    w32_u32 tymed;
};
struct W32M2StgMedium {
    w32_u32 tymed;
    w32_u32 reserved;
    void* handle;
    void* unknown_for_release;
};
W32_M2_API w32_hresult w32_m2_data_object_query(void* self,
                                                   const W32Guid* iid,
                                                   void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_m2_iid_data_object)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_M2_HELPER int w32_m2_format_is_hdrop(const struct W32M2FormatEtc* format) {
    return format && format->format == 15 && // CF_HDROP
           (format->aspect & 1) && (format->tymed & 1); // CONTENT/HGLOBAL
}
W32_M2_API w32_hresult w32_m2_data_object_get_data(
    void* self, struct W32M2FormatEtc* format, struct W32M2StgMedium* medium) {
    struct W32M2DataObject* object = (struct W32M2DataObject*)self;
    if (!format || !medium) return W32_E_POINTER;
    medium->tymed = 0;
    medium->handle = (void*)0;
    medium->unknown_for_release = (void*)0;
    if (!w32_m2_format_is_hdrop(format)) {
        if (object->inner) {
            typedef w32_hresult (*GetDataFn)(void*, struct W32M2FormatEtc*,
                                             struct W32M2StgMedium*)
                __attribute__((ms_abi));
            void** vtbl = w32_m2_vtbl_of(object->inner);
            if (vtbl && vtbl[3])
                return ((GetDataFn)vtbl[3])(object->inner, format, medium);
        }
        return (w32_hresult)0x80040064u; // DV_E_FORMATETC
    }
    // DROPFILES { DWORD pFiles; POINT pt; BOOL fNC; BOOL fWide }
    // followed by double-NUL-terminated wide paths.
    int units = 1;
    for (int i = 0; i < object->count; ++i)
        units += w32_copy_to_wstr((unsigned short*)0, 0, object->paths[i]) + 1;
    unsigned char* block =
        (unsigned char*)w32_alloc(20 + units * 2, 1);
    if (!block) return W32_E_OUTOFMEMORY;
    w32_m2_put_u32(block + 0, 20);
    w32_m2_put_u32(block + 16, 1); // fWide
    unsigned short* text = (unsigned short*)(block + 20);
    int at = 0;
    for (int i = 0; i < object->count; ++i) {
        int length = w32_copy_to_wstr(text + at, units - at,
                                      object->paths[i]);
        at += length + 1;
    }
    text[at] = 0;
    medium->tymed = 1; // TYMED_HGLOBAL
    medium->handle = block;
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_m2_data_object_query_get_data(
    void* self, struct W32M2FormatEtc* format) {
    (void)self;
    return w32_m2_format_is_hdrop(format)
               ? W32_S_OK
               : (w32_hresult)0x80040064u; // DV_E_FORMATETC
}
W32_M2_API w32_hresult w32_m2_data_object_advise_unsupported(void* self) {
    (void)self;
    return (w32_hresult)0x80040003u; // OLE_E_ADVISENOTSUPPORTED
}
W32_M2_API w32_hresult w32_SHCreateDataObject(
    const void* parent, w32_u32 count, const void* const* children,
    void* inner, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (count > 16 || (count && !children)) return W32_E_INVALIDARG;
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_m2_iid_data_object))
        return W32_E_NOINTERFACE;
    if (!w32_m2_data_object_vtbl[0]) {
        for (int i = 0; i < 12; ++i)
            w32_m2_data_object_vtbl[i] = (void*)w32_es_notimpl_slot;
        w32_m2_data_object_vtbl[0] = (void*)w32_m2_data_object_query;
        w32_m2_data_object_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_m2_data_object_vtbl[2] = (void*)w32_es_com_release;
        w32_m2_data_object_vtbl[3] = (void*)w32_m2_data_object_get_data;
        w32_m2_data_object_vtbl[5] =
            (void*)w32_m2_data_object_query_get_data;
        w32_m2_data_object_vtbl[9] =
            (void*)w32_m2_data_object_advise_unsupported;
        w32_m2_data_object_vtbl[10] =
            (void*)w32_m2_data_object_advise_unsupported;
        // GetDataHere/GetCanonicalFormatEtc/SetData/EnumFormatEtc/
        // EnumDAdvise stay E_NOTIMPL slots.
    }
    struct W32M2DataObject* object =
        (struct W32M2DataObject*)w32_alloc((int)sizeof(*object), 1);
    if (!object) return W32_E_OUTOFMEMORY;
    object->vtbl = w32_m2_data_object_vtbl;
    object->refs = 1;
    object->inner = inner;
    w32_m2_add_ref(inner);
    char parent_path[260] = "";
    if (parent) w32_pidl_to_winpath(parent, parent_path,
                                    sizeof(parent_path));
    for (w32_u32 i = 0; i < count; ++i) {
        char child[260], full[260];
        if (!children[i] ||
            !w32_pidl_to_winpath(children[i], child, sizeof(child)))
            continue;
        if (parent_path[0] && !w32_pidl_is_absolute(children[i]))
            w32_shell_join(full, sizeof(full), parent_path, child);
        else
            w32_copy_str(full, sizeof(full), child);
        w32_copy_str(object->paths[object->count++], 260, full);
    }
    *out = object;
    return W32_S_OK;
}
// Packages: none are installed and this process is not packaged.
W32_M2_API int w32_FindPackagesByPackageFamily(
    const unsigned short* family, w32_u32 filter, w32_u32* count,
    unsigned short** full_names, w32_u32* buffer_length,
    unsigned short* buffer) {
    (void)family; (void)filter; (void)full_names; (void)buffer;
    if (count) *count = 0;
    if (buffer_length) *buffer_length = 0;
    return 1168; // ERROR_NOT_FOUND
}
W32_M2_API int w32_GetPackagesByPackageFamily(
    const unsigned short* family, w32_u32* count,
    unsigned short** full_names, w32_u32* buffer_length,
    unsigned short* buffer) {
    (void)family; (void)full_names; (void)buffer;
    if (count) *count = 0;
    if (buffer_length) *buffer_length = 0;
    return 1168;
}
W32_M2_HELPER int w32_m2_copy_wide_field(const unsigned short* src, int length,
                                         unsigned short* dst, w32_u32* size) {
    if (!size) return 87;
    w32_u32 needed = (w32_u32)length + 1;
    if (!dst || *size < needed) {
        *size = needed;
        return 122;
    }
    for (int i = 0; i < length; ++i) dst[i] = src[i];
    dst[length] = 0;
    *size = needed;
    return 0;
}
W32_M2_API int w32_ParseApplicationUserModelId(
    const unsigned short* app_user_model_id, w32_u32* family_length,
    unsigned short* family, w32_u32* app_id_length,
    unsigned short* app_id) {
    if (!app_user_model_id || !family_length || !app_id_length) return 87;
    int split = -1;
    for (int i = 0; app_user_model_id[i]; ++i)
        if (app_user_model_id[i] == '!') split = i;
    if (split <= 0 || !app_user_model_id[split + 1]) return 87;
    int status = w32_m2_copy_wide_field(app_user_model_id, split, family,
                                        family_length);
    int app_status = w32_m2_copy_wide_field(
        app_user_model_id + split + 1,
        w32_wstrlen(app_user_model_id + split + 1), app_id, app_id_length);
    return status ? status : app_status;
}
W32_M2_API int w32_WTSRegisterSessionNotification(void* hwnd, w32_u32 flags) {
    (void)hwnd; (void)flags;
    return w32_m2_fail(W32_M2_NOTIMPL_WIN32); // no terminal sessions
}
W32_M2_API int w32_WTSUnRegisterSessionNotification(void* hwnd) {
    (void)hwnd;
    return w32_m2_fail(6);
}
W32_M2_API int w32_IsBadWritePtr(void* ptr, unsigned long size) {
    // Deprecated probe API; this runtime cannot fault-probe safely,
    // so only null / wrapping / low addresses are reported bad.
    unsigned long address = (unsigned long)ptr;
    if (!ptr) return size != 0;
    if (address < 0x10000) return 1;
    if (address + size < address) return 1;
    return 0;
}
// URL_COMPONENTSW (wininet.h layout, x64 offsets in comments).
struct W32M2UrlComponents {
    w32_u32 struct_size;          // 0
    w32_u32 reserved;             // 4
    unsigned short* scheme;       // 8
    w32_u32 scheme_length;        // 16
    int scheme_id;                // 20
    unsigned short* host;         // 24
    w32_u32 host_length;          // 32
    unsigned short port;          // 36
    unsigned short reserved2;     // 38
    unsigned short* user_name;    // 40
    w32_u32 user_name_length;     // 48
    w32_u32 reserved3;           // 52
    unsigned short* password;     // 56
    w32_u32 password_length;     // 64
    w32_u32 reserved4;           // 68
    unsigned short* url_path;     // 72
    w32_u32 url_path_length;      // 80
    w32_u32 reserved5;           // 84
    unsigned short* extra_info;   // 88
    w32_u32 extra_info_length;    // 96
    w32_u32 reserved6;           // 100
};
W32_M2_HELPER int w32_m2_url_field(const unsigned short* src, int length,
                                   unsigned short* dst, w32_u32* dst_length) {
    if (!dst) { // caller wants a pointer into the URL + length
        *dst_length = (w32_u32)length;
        return 0;
    }
    if (*dst_length <= (w32_u32)length) {
        *dst_length = (w32_u32)length + 1;
        return 122;
    }
    for (int i = 0; i < length; ++i) dst[i] = src[i];
    dst[length] = 0;
    *dst_length = (w32_u32)length;
    return 0;
}
W32_M2_API int w32_InternetCrackUrlW(const unsigned short* url,
                                     w32_u32 url_length, w32_u32 flags,
                                     struct W32M2UrlComponents* components) {
    (void)flags;
    if (!url || !components ||
        components->struct_size < sizeof(*components))
        return w32_m2_fail(87);
    int total = url_length ? (int)url_length : w32_wstrlen(url);
    int pos = 0;
    // Scheme: up to ':' when it precedes any '/' '?' '#'.
    int scheme_end = -1;
    for (int i = 0; i < total; ++i) {
        if (url[i] == ':') { scheme_end = i; break; }
        if (url[i] == '/' || url[i] == '?' || url[i] == '#') break;
    }
    struct {
        const unsigned short* at;
        int length;
        unsigned short** dst;
        w32_u32* dst_length;
    } fields[6];
    int field_count = 0;
    components->scheme_id = 0; // INTERNET_SCHEME_UNKNOWN
    components->port = 0;
    if (scheme_end > 0) {
        fields[field_count].at = url;
        fields[field_count].length = scheme_end;
        fields[field_count].dst = &components->scheme;
        fields[field_count].dst_length = &components->scheme_length;
        ++field_count;
        char scheme[16];
        int copy = scheme_end < 15 ? scheme_end : 15;
        for (int i = 0; i < copy; ++i)
            scheme[i] = url[i] < 128 ? (char)url[i] : '?';
        scheme[copy] = '\0';
        if (w32_streq_ci(scheme, "http")) {
            components->scheme_id = 3; components->port = 80;
        } else if (w32_streq_ci(scheme, "https")) {
            components->scheme_id = 4; components->port = 443;
        } else if (w32_streq_ci(scheme, "ftp")) {
            components->scheme_id = 1; components->port = 21;
        } else if (w32_streq_ci(scheme, "file")) {
            components->scheme_id = 5;
        }
        pos = scheme_end + 1;
    }
    // Authority: // [user[:password]@] host [:port]
    const unsigned short* user_at = (const unsigned short*)0;
    int user_length = 0, password_length = 0;
    const unsigned short* password_at = (const unsigned short*)0;
    const unsigned short* host_at = url + pos;
    int host_length = 0;
    if (pos + 1 < total && url[pos] == '/' && url[pos + 1] == '/') {
        pos += 2;
        int authority_end = pos;
        while (authority_end < total && url[authority_end] != '/' &&
               url[authority_end] != '?' && url[authority_end] != '#')
            ++authority_end;
        int at_sign = -1;
        for (int i = pos; i < authority_end; ++i)
            if (url[i] == '@') at_sign = i;
        int host_start = pos;
        if (at_sign >= 0) {
            user_at = url + pos;
            int colon = -1;
            for (int i = pos; i < at_sign; ++i)
                if (url[i] == ':') colon = i;
            if (colon >= 0) {
                user_length = colon - pos;
                password_at = url + colon + 1;
                password_length = at_sign - colon - 1;
            } else {
                user_length = at_sign - pos;
            }
            host_start = at_sign + 1;
        }
        int port_colon = -1;
        for (int i = host_start; i < authority_end; ++i)
            if (url[i] == ':') port_colon = i;
        host_at = url + host_start;
        host_length = (port_colon >= 0 ? port_colon : authority_end) -
                      host_start;
        if (port_colon >= 0) {
            int port = 0;
            for (int i = port_colon + 1; i < authority_end; ++i) {
                if (url[i] < '0' || url[i] > '9') return w32_m2_fail(87);
                port = port * 10 + (url[i] - '0');
            }
            if (port > 65535) return w32_m2_fail(87);
            components->port = (unsigned short)port;
        }
        pos = authority_end;
    }
    fields[field_count].at = host_at;
    fields[field_count].length = host_length;
    fields[field_count].dst = &components->host;
    fields[field_count].dst_length = &components->host_length;
    ++field_count;
    fields[field_count].at = user_at ? user_at : url;
    fields[field_count].length = user_length;
    fields[field_count].dst = &components->user_name;
    fields[field_count].dst_length = &components->user_name_length;
    ++field_count;
    fields[field_count].at = password_at ? password_at : url;
    fields[field_count].length = password_length;
    fields[field_count].dst = &components->password;
    fields[field_count].dst_length = &components->password_length;
    ++field_count;
    int path_end = pos;
    while (path_end < total && url[path_end] != '?' && url[path_end] != '#')
        ++path_end;
    fields[field_count].at = url + pos;
    fields[field_count].length = path_end - pos;
    fields[field_count].dst = &components->url_path;
    fields[field_count].dst_length = &components->url_path_length;
    ++field_count;
    fields[field_count].at = url + path_end;
    fields[field_count].length = total - path_end;
    fields[field_count].dst = &components->extra_info;
    fields[field_count].dst_length = &components->extra_info_length;
    ++field_count;
    int status = 0;
    for (int i = 0; i < field_count; ++i) {
        unsigned short* dst = *fields[i].dst;
        int one = w32_m2_url_field(fields[i].at, fields[i].length, dst,
                                   fields[i].dst_length);
        if (!dst) *fields[i].dst = (unsigned short*)fields[i].at;
        if (one) status = one;
    }
    if (status) return w32_m2_fail((w32_u32)status);
    return 1;
}
W32_M2_API int w32_SetTermsrvAppInstallMode(int enable) {
    (void)enable;
    return w32_m2_fail(W32_M2_NOTIMPL_WIN32); // no terminal services
}
W32_M2_API int w32_SetThreadPriorityBoost(void* thread, int disable) {
    if (thread && thread != (void*)(unsigned long)-2)
        return w32_m2_fail(6);
    w32_m2_priority_boost_disabled = disable != 0;
    return 1;
}
W32_M2_API w32_u32 w32_RemoveVectoredExceptionHandler(void* handle) {
    (void)handle;
    return 0; // no vectored handlers can be registered here
}
// Picture-file info helpers: no picture metadata service exists.
W32_M2_API w32_hresult w32_PicRetrieveFileInfo(void* a, void* b) {
    (void)a; (void)b;
    return W32_E_NOTIMPL;
}
W32_M2_API void w32_PicFreeFileInfo(void* info) {
    (void)info;
}
W32_M2_API int w32_GetPackageFullName(void* process, w32_u32* length,
                                      unsigned short* full_name) {
    (void)process; (void)full_name;
    if (length) *length = 0;
    return 15700; // APPMODEL_ERROR_NO_PACKAGE
}
W32_M2_API int w32_GetStagedPackagePathByFullName2(
    const unsigned short* full_name, w32_u32 options, w32_u32* path_length,
    unsigned short* path) {
    (void)full_name; (void)options; (void)path;
    if (path_length) *path_length = 0;
    return 15700;
}
W32_M2_API w32_u32 w32_GetThreadFlags(void) {
    return w32_m2_thread_flags;
}
W32_M2_API w32_u32 w32_SetThreadFlags(w32_u32 mask, w32_u32 flags) {
    w32_u32 previous = w32_m2_thread_flags;
    w32_m2_thread_flags = (previous & ~mask) | (flags & mask);
    return previous;
}
W32_M2_API w32_hresult w32_SHGetFolderPathEx(const W32Guid* folder_id,
                                             w32_u32 flags, void* token,
                                             unsigned short* path,
                                             w32_u32 path_size) {
    (void)flags; (void)token;
    if (!folder_id || !path) return W32_E_POINTER;
    const char* known = w32_known_folder_path(folder_id);
    if (!known) return W32_E_INVALIDARG;
    int units = w32_copy_to_wstr((unsigned short*)0, 0, known);
    if (path_size <= (w32_u32)units) return W32_HRESULT_FROM_WIN32(122);
    w32_copy_to_wstr(path, (int)path_size, known);
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_SHGetFolderPathAndSubDirW(
    void* hwnd, int csidl, void* token, w32_u32 flags,
    const unsigned short* sub_dir, unsigned short* path) {
    (void)hwnd; (void)token; (void)flags;
    if (!path) return W32_E_POINTER;
    path[0] = 0;
    const char* known = w32_csidl_path(csidl);
    if (!known) return W32_E_INVALIDARG;
    char full[512];
    w32_copy_str(full, sizeof(full), known);
    if (sub_dir && sub_dir[0]) {
        char narrow[256];
        w32_copy_wstr(narrow, sizeof(narrow), sub_dir);
        w32_shell_join(full, sizeof(full), known, narrow);
    }
    if (w32_strlen(full) >= 260) return W32_HRESULT_FROM_WIN32(122);
    if (csidl & 0x8000) w32_shell_create_dirs(full); // CSIDL_FLAG_CREATE
    w32_copy_to_wstr(path, 260, full);
    return W32_S_OK;
}
W32_M2_API w32_hresult w32_SHGetFolderLocation(void* hwnd, int csidl,
                                               void* token, w32_u32 reserved,
                                               void** pidl) {
    (void)reserved;
    (void)token;
    return w32_SHGetSpecialFolderLocation(hwnd, csidl, pidl);
}

// ---- reset ---------------------------------------------------------------
static __attribute__((used)) void w32_explorer_misc2_reset(void) {
    w32_m2_zero(w32_m2_composition, (int)sizeof(w32_m2_composition));
    w32_m2_zero(w32_m2_feedback, (int)sizeof(w32_m2_feedback));
    w32_m2_zero(w32_m2_msg_filters, (int)sizeof(w32_m2_msg_filters));
    w32_m2_zero(w32_m2_gestures, (int)sizeof(w32_m2_gestures));
    w32_m2_zero(w32_m2_gesture_count, (int)sizeof(w32_m2_gesture_count));
    w32_m2_zero(w32_m2_hstring_buffers, (int)sizeof(w32_m2_hstring_buffers));
    w32_m2_zero(w32_m2_spi_values, (int)sizeof(w32_m2_spi_values));
    w32_m2_zero(&w32_m2_activity_id, (int)sizeof(w32_m2_activity_id));
    w32_m2_gdi_peak = 0;
    w32_m2_user_peak = 0;
    w32_m2_message_filter = (void*)0;
    w32_m2_call_cancel_enabled = 0;
    w32_m2_security_set = 0;
    w32_m2_mta_usage = 0;
    w32_m2_restricted_set = 0;
    w32_m2_restricted_hr = 0;
    w32_m2_restricted_msg[0] = 0;
    w32_m2_activity_counter = 0;
    w32_m2_taskpool_context = 0;
    w32_m2_thread_flags = 0;
    w32_m2_priority_boost_disabled = 0;
    w32_m2_mouse_in_pointer = 0;
}

// ---- registration ----------------------------------------------------------
// Include after win32_explorer_shell.h, before win32_symbols.h, and
// call w32_explorer_misc2_reset() from w32_reset_runtime().
// Register every W32_M2_API function above under its export name
// (the w32_ prefix stripped) with these DLL assignments:
//   user32: GetWindowCompositionAttribute,
//     SetWindowCompositionAttribute, GetWindowProcessHandle,
//     ChangeWindowMessageFilterEx, GetGuiResources,
//     GetLastActivePopup, HungWindowFromGhostWindow,
//     GhostWindowFromHungWindow, InjectMouseInput,
//     InjectKeyboardInput, CopyImage, CalculatePopupWindowPosition,
//     EndTask, SetGestureConfig, ReplyMessage, GetIconInfoExW,
//     GetClassWord, GetClassLongW, GetDisplayConfigBufferSizes,
//     QueryDisplayConfig, SystemParametersInfoW, NotifyWinEvent,
//     GetPointerInfo, GetPointerType, GetPointerDevices,
//     GetCurrentInputMessageSource, EnableMouseInPointer,
//     SetWindowFeedbackSetting, CreateWindowInBand, GetWindowBand,
//     RegisterPowerSettingNotification,
//     UnregisterPowerSettingNotification, GetThreadFlags,
//     SetThreadFlags.
//   ole32: CoRegisterMessageFilter, CoGetStdMarshalEx,
//     CoEnableCallCancellation, CoDisableCallCancellation,
//     CoCancelCall, CoGetApartmentType, CoReleaseMarshalData,
//     CoGetInterfaceAndReleaseStream,
//     CoMarshalInterThreadInterfaceInStream, CoInitializeSecurity,
//     CoGetCallContext, CoSetProxyBlanket, CoIncrementMTAUsage,
//     CoGetObjectContext.
//   combase: RoGetAgileReference, WindowsPreallocateStringBuffer,
//     WindowsDeleteStringBuffer, WindowsCompareStringOrdinal,
//     WindowsSubstringWithSpecifiedLength,
//     WindowsPromoteStringBuffer, RoActivateInstance,
//     RoOriginateError, RoTransformError,
//     RoFailFastWithErrorContext, RoOriginateLanguageException,
//     GetRestrictedErrorInfo, DeriveAppContainerSidFromAppContainerName.
//   shlwapi: IUnknown_Set, IUnknown_SetSite, IUnknown_QueryService,
//     IUnknown_GetSite, IUnknown_GetWindow, SHRegGetValueFromHKCUHKLM,
//     SHOpenRegStream2W, StrCmpICW, StrCmpICA, StrCmpNICW, QISearch,
//     ChrCmpIW, SHExpandEnvironmentStringsW, SetProcessReference,
//     SHTaskPoolGetUniqueContext, SHTaskPoolQueueTask, SHIsChildOrSelf,
//     SHCreateWorkerWindowW, SHPinDllOfCLSID, ILCloneFirst.
//   shell32: AssocCreate, ShellMessageBoxW, SHBindToObject,
//     SHCreateDataObject, SHGetFolderPathEx,
//     SHGetFolderPathAndSubDirW, SHGetFolderLocation,
//     PicFreeFileInfo, PicRetrieveFileInfo.
//   advapi32: RegNotifyChangeKeyValue, RegSetKeySecurity,
//     RegGetKeySecurity, RegDeleteTreeW, RegGetValueW,
//     RegOpenCurrentUser, RegSetKeyValueW, RegDeleteKeyValueW,
//     IsValidSid, GetLengthSid, CopySid, EqualSid,
//     CreateWellKnownSid, FreeSid, DuplicateToken, OpenThreadToken,
//     CheckTokenMembership, InitializeAcl, AddAce, DeleteAce, GetAce,
//     GetAclInformation, MakeAbsoluteSD, GetSecurityDescriptorDacl,
//     SetSecurityDescriptorDacl, SetKernelObjectSecurity,
//     LookupAccountNameW, EventEnabled, EventActivityIdControl,
//     UnregisterTraceGuids, RegisterTraceGuidsW,
//     GetTraceEnableLevel, GetTraceEnableFlags, GetTraceLoggerHandle,
//     TraceMessage, StartTraceW, StopTraceW, EnableTraceEx2,
//     NotifyServiceStatusChangeW.
//   secur32: GetUserNameExW.  kernel32: IsProcessInWDAGContainer,
//     GetLogicalProcessorInformation, GetProfileType,
//     SystemTimeToFileTime, FileTimeToSystemTime,
//     GetPersistedRegistryLocationW, GetFileInformationByHandleEx,
//     RaiseFailFastException, PowerDeterminePlatformRoleEx,
//     FindPackagesByPackageFamily, ParseApplicationUserModelId,
//     IsBadWritePtr, SetTermsrvAppInstallMode,
//     SetThreadPriorityBoost, RemoveVectoredExceptionHandler,
//     GetPackageFullName, GetPackagesByPackageFamily,
//     GetStagedPackagePathByFullName2.
//   iphlpapi: GetNetworkConnectivityHint.  dxgi:
//     DXGIDeclareAdapterRemovalSupport.  propsys:
//     PSGetPropertyFromPropertyStorage, InitVariantFromResource,
//     PSPropertyBag_WriteDWORD, PSPropertyBag_WriteStr,
//     InitVariantFromGUIDAsString.  coreMessaging:
//     CreateDispatcherQueueController.  urlmon:
//     URLOpenBlockingStreamW.  wtsapi32:
//     WTSRegisterSessionNotification,
//     WTSUnRegisterSessionNotification.  wininet: InternetCrackUrlW.
