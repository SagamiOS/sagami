#pragma once
// Win32 runtime: remaining user32 helpers, menus, dialogs, and
// the small CRT surface that
// /nodefaultlib programs and simple msvcrt imports need.

static W32_API int w32_AdjustWindowRect(struct W32Rect* rect, w32_u32 style,
                                        int menu) {
    if (!rect) return 0;
    if (style & 0x00C00000u) { // WS_CAPTION
        rect->left -= W32_BORDER;
        rect->right += W32_BORDER;
        rect->top -= W32_CAPTION + (menu ? W32_MENUBAR_H : 0);
        rect->bottom += W32_BORDER;
    } else if (style & 0x00800000u) { // WS_BORDER
        rect->left -= 1;
        rect->top -= 1;
        rect->right += 1;
        rect->bottom += 1;
    }
    return 1;
}
static W32_API int w32_AdjustWindowRectEx(struct W32Rect* rect,
                                          w32_u32 style, int menu,
                                          w32_u32 ex_style) {
    (void)ex_style;
    return w32_AdjustWindowRect(rect, style, menu);
}
static W32_API int w32_SetRect(struct W32Rect* rect, int l, int t, int r,
                               int b) {
    if (!rect) return 0;
    rect->left = l;
    rect->top = t;
    rect->right = r;
    rect->bottom = b;
    return 1;
}
static W32_API int w32_OffsetRect(struct W32Rect* rect, int dx, int dy) {
    if (!rect) return 0;
    rect->left += dx;
    rect->right += dx;
    rect->top += dy;
    rect->bottom += dy;
    return 1;
}
static W32_API int w32_InflateRect(struct W32Rect* rect, int dx, int dy) {
    if (!rect) return 0;
    rect->left -= dx;
    rect->right += dx;
    rect->top -= dy;
    rect->bottom += dy;
    return 1;
}
static W32_API int w32_PtInRect(const struct W32Rect* rect,
                                struct W32Point point) {
    if (!rect) return 0;
    return point.x >= rect->left && point.x < rect->right &&
           point.y >= rect->top && point.y < rect->bottom;
}
static W32_API int w32_IsRectEmpty(const struct W32Rect* rect) {
    return !rect || rect->left >= rect->right || rect->top >= rect->bottom;
}
static W32_API int w32_UnionRect(struct W32Rect* dst,
                                 const struct W32Rect* a,
                                 const struct W32Rect* b) {
    if (!dst || !a || !b) return 0;
    dst->left = a->left < b->left ? a->left : b->left;
    dst->top = a->top < b->top ? a->top : b->top;
    dst->right = a->right > b->right ? a->right : b->right;
    dst->bottom = a->bottom > b->bottom ? a->bottom : b->bottom;
    return 1;
}
static W32_API void* w32_GetActiveWindow(void) {
    return w32_top_index >= 0 ? w32_hwnd_of(w32_top_index) : (void*)0;
}
static W32_API void* w32_GetForegroundWindow(void) {
    return w32_GetActiveWindow();
}
static W32_API void* w32_GetDesktopWindow(void) {
    return w32_top_index >= 0 ? w32_hwnd_of(w32_top_index) : (void*)0;
}
static W32_API int w32_CharUpperBuffA(char* s, w32_u32 len) {
    for (w32_u32 i = 0; i < len && s[i]; ++i) {
        if (s[i] >= 'a' && s[i] <= 'z') s[i] = (char)(s[i] - 'a' + 'A');
    }
    return (int)len;
}
static W32_API int w32_CharLowerBuffA(char* s, w32_u32 len) {
    for (w32_u32 i = 0; i < len && s[i]; ++i) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    }
    return (int)len;
}
static W32_API int w32_IsCharAlphaA(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
static W32_API int w32_IsCharAlphaNumericA(char ch) {
    return w32_IsCharAlphaA(ch) || (ch >= '0' && ch <= '9');
}

// Menus: a real menu bar under the caption plus popups, drawn and
// hit-tested in win32_render.h / win32_api.h. Selection posts
// WM_COMMAND with the item id, like Windows.
static int w32_menu_new(int is_popup) {
    for (int i = 0; i < W32_MAX_MENUS; ++i) {
        if (!w32_menus[i].used) {
            w32_menus[i].used = 1;
            w32_menus[i].is_popup = is_popup;
            w32_menus[i].style = 0;
            w32_menus[i].bg_brush = (void*)0;
            w32_menus[i].help_id = 0;
            w32_menus[i].menu_data = 0;
            return i;
        }
    }
    return -1;
}
static W32_API void* w32_CreateMenu(void) {
    int menu = w32_menu_new(0);
    return menu < 0 ? (void*)0 : w32_hmenu_of(menu);
}
static W32_API void* w32_CreatePopupMenu(void) {
    int menu = w32_menu_new(1);
    return menu < 0 ? (void*)0 : w32_hmenu_of(menu);
}
static W32_API int w32_IsMenu(void* menu) {
    return w32_menu_index_of(menu) >= 0;
}
// Copy a GDI bitmap into the item's 16x16 icon (nearest-neighbour),
// so menu rendering never dereferences a possibly-deleted bitmap.
static void w32_menu_set_icon(struct W32MenuItem* item, void* bitmap) {
    item->bitmap = bitmap;
    item->has_icon = 0;
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    if (index < 0) return;
    struct W32GdiObject* bmp = &w32_gdi[index];
    if (!bmp->pixels || bmp->width <= 0 || bmp->height <= 0) return;
    for (int y = 0; y < W32_MENU_ICON; ++y)
        for (int x = 0; x < W32_MENU_ICON; ++x) {
            int sx = x * bmp->width / W32_MENU_ICON;
            int sy = y * bmp->height / W32_MENU_ICON;
            item->icon[y * W32_MENU_ICON + x] =
                bmp->pixels[sy * bmp->width + sx] | 0xFF000000u;
        }
    item->has_icon = 1;
}
// Insert at position `pos` (-1 = append). Bitmap/owner-draw items
// have no text pointer, so they get an empty label.
static int w32_menu_insert(int menu, int pos, w32_u32 flags,
                           w32_u64 id, const char* text) {
    if (menu < 0) return 0;
    int count = w32_menu_item_count(menu);
    if (pos < 0 || pos > count) pos = count;
    int slot = -1;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i)
        if (!w32_menu_items[i].used) slot = i;
    if (slot < 0) return 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* item = &w32_menu_items[i];
        if (item->used && item->menu == menu && item->seq >= pos)
            ++item->seq;
    }
    struct W32MenuItem* item = &w32_menu_items[slot];
    item->used = 1;
    item->menu = menu;
    item->seq = pos;
    item->flags = flags;
    item->submenu = (flags & W32_MF_POPUP)
                        ? w32_menu_index_of((void*)(unsigned long)id)
                        : -1;
    item->id = item->submenu >= 0 ? 0 : id;
    item->data = 0;
    item->bitmap = (void*)0;
    item->has_icon = 0;
    if (flags & W32_MF_BITMAP) {
        // MF_BITMAP: the id argument is the HBITMAP itself.
        w32_menu_set_icon(item, (void*)(unsigned long)id);
        item->id = 0;
    }
    if (flags & 0x0104u) text = ""; // MF_BITMAP | MF_OWNERDRAW
    w32_copy_str(item->text, sizeof(item->text), text ? text : "");
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_AppendMenuA(void* menu, w32_u32 flags,
                                   w32_u64 id, const char* text) {
    return w32_menu_insert(w32_menu_index_of(menu), -1, flags, id, text);
}
static W32_API int w32_AppendMenuW(void* menu, w32_u32 flags,
                                   w32_u64 id,
                                   const unsigned short* text) {
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_AppendMenuA(menu, flags, id, narrow);
}
static W32_API int w32_InsertMenuA(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const char* text) {
    int index = w32_menu_index_of(menu);
    int pos = (flags & W32_MF_BYPOSITION) ? (int)position : -1;
    if (!(flags & W32_MF_BYPOSITION) && index >= 0) {
        // Insert before the item with this command id.
        int count = w32_menu_item_count(index);
        for (int i = 0; i < count; ++i) {
            int at = w32_menu_item_at(index, i);
            if (at >= 0 && w32_menu_items[at].id == position) pos = i;
        }
    }
    return w32_menu_insert(index, pos, flags, id, text);
}
static W32_API int w32_InsertMenuW(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const unsigned short* text) {
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_InsertMenuA(menu, position, flags, id, narrow);
}
// Find an item by position (MF_BYPOSITION) or command id, searching
// submenus for the latter. Returns the item table index or -1.
static int w32_menu_find(int menu, w32_u32 id, w32_u32 flags) {
    if (menu < 0) return -1;
    if (flags & W32_MF_BYPOSITION) return w32_menu_item_at(menu, (int)id);
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (item->submenu < 0 && item->id == id) return at;
        if (item->submenu >= 0) {
            int found = w32_menu_find(item->submenu, id, flags);
            if (found >= 0) return found;
        }
    }
    return -1;
}
static int w32_menu_remove_at(int at, int destroy_submenu);
static W32_API int w32_DeleteMenu(void* menu, w32_u32 position,
                                  w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), position, flags);
    return at < 0 ? 0 : w32_menu_remove_at(at, 1);
}
static W32_API int w32_RemoveMenu(void* menu, w32_u32 position,
                                  w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), position, flags);
    return at < 0 ? 0 : w32_menu_remove_at(at, 0);
}
static W32_API int w32_ModifyMenuA(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const char* text) {
    int index = w32_menu_index_of(menu);
    int at = w32_menu_find(index, position, flags);
    if (at < 0) return 0;
    struct W32MenuItem* item = &w32_menu_items[at];
    item->flags = flags & ~W32_MF_BYPOSITION;
    item->submenu = (flags & W32_MF_POPUP)
                        ? w32_menu_index_of((void*)(unsigned long)id)
                        : -1;
    item->id = item->submenu >= 0 ? 0 : id;
    if (!(flags & 0x0104u))
        w32_copy_str(item->text, sizeof(item->text), text ? text : "");
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_ModifyMenuW(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const unsigned short* text) {
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_ModifyMenuA(menu, position, flags, id, narrow);
}
static void w32_menu_destroy(int menu) {
    if (menu < 0 || !w32_menus[menu].used) return;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* item = &w32_menu_items[i];
        if (item->used && item->menu == menu) {
            if (item->submenu >= 0) w32_menu_destroy(item->submenu);
            item->used = 0;
        }
    }
    w32_menus[menu].used = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used &&
            w32_menu_index_of(w32_windows[i].menu) == menu)
            w32_windows[i].menu = (void*)0;
    }
    for (int i = 0; i < w32_menu_depth; ++i)
        if (w32_menu_levels[i].menu == menu) w32_menu_close();
}
static int w32_menu_remove_at(int at, int destroy_submenu) {
    struct W32MenuItem* item = &w32_menu_items[at];
    int menu = item->menu, seq = item->seq;
    if (destroy_submenu && item->submenu >= 0)
        w32_menu_destroy(item->submenu);
    item->used = 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* other = &w32_menu_items[i];
        if (other->used && other->menu == menu && other->seq > seq)
            --other->seq;
    }
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_DestroyMenu(void* menu) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0;
    w32_menu_destroy(index);
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_SetMenu(void* hwnd, void* menu) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win || win->parent >= 0) return 0;
    if (menu && w32_menu_index_of(menu) < 0) return 0;
    int old_h = w32_menu_bar_height(win);
    if (w32_menu_owner == index) w32_menu_close();
    win->menu = menu;
    if (w32_menu_bar_height(win) != old_h && !win->minimized) {
        int cw, ch;
        w32_client_size(win, &cw, &ch);
        w32_send(index, WM_SIZE, win->maximized ? 2 : 0,
                 (w32_i64)(((ch & 0xFFFF) << 16) | (cw & 0xFFFF)));
    }
    w32_invalidate_all_tops();
    w32_present_full();
    return 1;
}
static W32_API void* w32_GetMenu(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win ? win->menu : (void*)0;
}
static W32_API int w32_DrawMenuBar(void* hwnd) {
    if (!w32_win(w32_index_of(hwnd))) return 0;
    w32_invalidate_all_tops();
    w32_present_full();
    return 1;
}
static W32_API int w32_GetMenuItemCount(void* menu) {
    int index = w32_menu_index_of(menu);
    return index < 0 ? -1 : w32_menu_item_count(index);
}
static W32_API void* w32_GetSubMenu(void* menu, int position) {
    int at = w32_menu_item_at(w32_menu_index_of(menu), position);
    if (at < 0 || w32_menu_items[at].submenu < 0) return (void*)0;
    return w32_hmenu_of(w32_menu_items[at].submenu);
}
static W32_API int w32_GetMenuItemID(void* menu, int position) {
    int at = w32_menu_item_at(w32_menu_index_of(menu), position);
    if (at < 0 || w32_menu_items[at].submenu >= 0) return -1;
    return (int)w32_menu_items[at].id;
}
static W32_API w32_u32 w32_GetMenuState(void* menu, w32_u32 id,
                                        w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, flags);
    if (at < 0) return 0xFFFFFFFFu;
    struct W32MenuItem* item = &w32_menu_items[at];
    w32_u32 state = item->flags;
    if (item->submenu >= 0)
        state |= (w32_u32)w32_menu_item_count(item->submenu) << 8;
    return state;
}
static W32_API int w32_GetMenuStringA(void* menu, w32_u32 id,
                                      char* text, int max, w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, flags);
    if (at < 0) return 0;
    const char* src = w32_menu_items[at].text;
    if (text && max > 0) w32_copy_str(text, max, src);
    return w32_strlen(src);
}
static W32_API int w32_GetMenuStringW(void* menu, w32_u32 id,
                                      unsigned short* text, int max,
                                      w32_u32 flags) {
    char narrow[64];
    int len = w32_GetMenuStringA(menu, id, narrow, sizeof(narrow), flags);
    if (text && max > 0) {
        int i = 0;
        while (i + 1 < max && narrow[i]) {
            text[i] = (unsigned char)narrow[i];
            ++i;
        }
        text[i] = 0;
    }
    return len;
}
static W32_API int w32_EnableMenuItem(void* menu, w32_u32 id,
                                      w32_u32 enable) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, enable);
    if (at < 0) return -1;
    struct W32MenuItem* item = &w32_menu_items[at];
    int previous = (int)(item->flags &
                         (W32_MF_GRAYED | W32_MF_DISABLED));
    item->flags &= ~(W32_MF_GRAYED | W32_MF_DISABLED);
    item->flags |= enable & (W32_MF_GRAYED | W32_MF_DISABLED);
    w32_invalidate_all_tops();
    return previous;
}
static W32_API int w32_CheckMenuItem(void* menu, w32_u32 id,
                                     w32_u32 check) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, check);
    if (at < 0) return -1;
    struct W32MenuItem* item = &w32_menu_items[at];
    int previous = (item->flags & W32_MF_CHECKED) ? (int)W32_MF_CHECKED : 0;
    if (check & W32_MF_CHECKED)
        item->flags |= W32_MF_CHECKED;
    else
        item->flags &= ~W32_MF_CHECKED;
    w32_invalidate_all_tops();
    return previous;
}
// Modal popup at screen (= frame) coordinates. Without
// TPM_RETURNCMD the choice posts WM_COMMAND to the owner window.
static W32_API int w32_TrackPopupMenu(void* menu, w32_u32 flags, int x,
                                      int y, int reserved, void* hwnd,
                                      const struct W32Rect* rect) {
    (void)reserved;
    (void)rect;
    int index = w32_menu_index_of(menu);
    int owner = w32_index_of(hwnd);
    if (owner < 0) owner = w32_top_index;
    if (index < 0 || !w32_frame_open || owner < 0) return 0;
    w32_menu_close();
    w32_menu_owner = owner;
    w32_menu_bar_pos = -1;
    w32_menu_track = 1;
    w32_menu_track_flags = flags;
    w32_menu_track_return = (flags & 0x0100u) != 0; // TPM_RETURNCMD
    w32_menu_track_done = 0;
    w32_menu_track_result = 0;
    // TPM_*ALIGN: (x, y) is the named corner/edge of the popup;
    // w32_menu_open_level then clamps it inside the frame, which
    // is the screen-edge adjustment Windows does.
    {
        int pw, ph;
        w32_menu_popup_size(index, &pw, &ph);
        if (flags & 0x0008u) x -= pw;       // TPM_RIGHTALIGN
        else if (flags & 0x0004u) x -= pw / 2; // TPM_CENTERALIGN
        if (flags & 0x0020u) y -= ph;       // TPM_BOTTOMALIGN
        else if (flags & 0x0010u) y -= ph / 2; // TPM_VCENTERALIGN
    }
    w32_menu_open_level(0, index, x, y);
    if (!(flags & 0x0080u)) { // TPM_NONOTIFY
        w32_menu_loop_begin(1);
        w32_menu_notify_popup(index, 0);
    }
    w32_refit_frame();
    w32_invalidate_all_tops();
    w32_present_full();
    while (!w32_menu_track_done && !w32_quit) {
        if (!w32_poll_input()) {
            sagami_sleep(5);
            sagami_yield();
        } else {
            w32_invalidate_all_tops();
            w32_present_full();
        }
    }
    w32_menu_track = 0;
    w32_menu_close();
    w32_refit_frame();
    w32_invalidate_all_tops();
    w32_present_full();
    return w32_menu_track_return ? w32_menu_track_result : 1;
}
static W32_API int w32_TrackPopupMenuEx(void* menu, w32_u32 flags, int x,
                                        int y, void* hwnd, void* params) {
    (void)params;
    return w32_TrackPopupMenu(menu, flags, x, y, 0, hwnd,
                              (const struct W32Rect*)0);
}
// ---- MENUITEMINFO / MENUINFO ---------------------------------------
// Standard 64-bit layouts. cbSize is validated the way Windows
// does: a wrong size fails instead of reading past the struct.
struct W32MenuItemInfo {
    w32_u32 cb_size;
    w32_u32 mask;
    w32_u32 type;
    w32_u32 state;
    w32_u32 id;
    w32_u32 pad0;
    void* submenu;
    void* bmp_checked;
    void* bmp_unchecked;
    w32_u64 item_data;
    void* type_data;
    w32_u32 cch;
    w32_u32 pad1;
    void* bmp_item;
};
#define W32_MIIM_STATE 0x0001u
#define W32_MIIM_ID 0x0002u
#define W32_MIIM_SUBMENU 0x0004u
#define W32_MIIM_CHECKMARKS 0x0008u
#define W32_MIIM_TYPE 0x0010u
#define W32_MIIM_DATA 0x0020u
#define W32_MIIM_STRING 0x0040u
#define W32_MIIM_BITMAP 0x0080u
#define W32_MIIM_FTYPE 0x0100u
static int w32_menu_info_ok(const struct W32MenuItemInfo* info) {
    return info && info->cb_size == sizeof(struct W32MenuItemInfo);
}
// Apply the masked fields of `info` to `item`. `wide` selects the
// dwTypeData encoding. Returns 0 on a bad submenu handle.
static int w32_menu_apply_info(struct W32MenuItem* item,
                               const struct W32MenuItemInfo* info,
                               int wide) {
    if (info->mask & (W32_MIIM_TYPE | W32_MIIM_FTYPE)) {
        item->flags = (item->flags & ~(0xFFFFu & ~W32_MF_POPUP)) |
                      (info->type & 0xFFFFu & ~W32_MF_POPUP);
    }
    if (info->mask & W32_MIIM_STATE) {
        w32_u32 keep = item->flags & ~(W32_MF_GRAYED | W32_MF_DISABLED |
                                       W32_MF_CHECKED | W32_MF_HILITE |
                                       W32_MFS_DEFAULT);
        item->flags = keep | (info->state &
                              (W32_MF_GRAYED | W32_MF_DISABLED |
                               W32_MF_CHECKED | W32_MF_HILITE |
                               W32_MFS_DEFAULT));
    }
    if (info->mask & W32_MIIM_SUBMENU) {
        if (info->submenu) {
            int sub = w32_menu_index_of(info->submenu);
            if (sub < 0) return 0;
            item->submenu = sub;
            item->flags |= W32_MF_POPUP;
        } else {
            item->submenu = -1;
            item->flags &= ~W32_MF_POPUP;
        }
    }
    if (info->mask & W32_MIIM_ID) item->id = info->id;
    if (info->mask & W32_MIIM_DATA) item->data = info->item_data;
    if (info->mask & W32_MIIM_BITMAP)
        w32_menu_set_icon(item, info->bmp_item);
    if ((info->mask & (W32_MIIM_STRING | W32_MIIM_TYPE)) &&
        info->type_data && !(item->flags & W32_MF_BITMAP)) {
        if (wide)
            w32_copy_wstr(item->text, sizeof(item->text),
                          (const unsigned short*)info->type_data);
        else
            w32_copy_str(item->text, sizeof(item->text),
                         (const char*)info->type_data);
    }
    return 1;
}
static W32_API int w32_InsertMenuItemA(void* menu, w32_u32 item_pos,
                                       int by_position,
                                       const struct W32MenuItemInfo* info) {
    int index = w32_menu_index_of(menu);
    if (index < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    int pos = by_position ? (int)item_pos : -1;
    if (!by_position) {
        int at = w32_menu_find(index, item_pos, 0);
        if (at >= 0) pos = w32_menu_items[at].seq;
    }
    if (!w32_menu_insert(index, pos, 0, 0, "")) return 0;
    int count = w32_menu_item_count(index);
    int at = w32_menu_item_at(index, pos < 0 ? count - 1 : pos);
    if (at < 0) return 0;
    if (!w32_menu_apply_info(&w32_menu_items[at], info, 0)) {
        w32_menu_remove_at(at, 0);
        return 0;
    }
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_InsertMenuItemW(void* menu, w32_u32 item_pos,
                                       int by_position,
                                       const struct W32MenuItemInfo* info) {
    int index = w32_menu_index_of(menu);
    if (index < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    int pos = by_position ? (int)item_pos : -1;
    if (!by_position) {
        int at = w32_menu_find(index, item_pos, 0);
        if (at >= 0) pos = w32_menu_items[at].seq;
    }
    if (!w32_menu_insert(index, pos, 0, 0, "")) return 0;
    int count = w32_menu_item_count(index);
    int at = w32_menu_item_at(index, pos < 0 ? count - 1 : pos);
    if (at < 0) return 0;
    if (!w32_menu_apply_info(&w32_menu_items[at], info, 1)) {
        w32_menu_remove_at(at, 0);
        return 0;
    }
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_SetMenuItemInfoA(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        const struct W32MenuItemInfo* info) {
    int at = w32_menu_find(w32_menu_index_of(menu), item_pos,
                           by_position ? W32_MF_BYPOSITION : 0);
    if (at < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    if (!w32_menu_apply_info(&w32_menu_items[at], info, 0)) return 0;
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_SetMenuItemInfoW(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        const struct W32MenuItemInfo* info) {
    int at = w32_menu_find(w32_menu_index_of(menu), item_pos,
                           by_position ? W32_MF_BYPOSITION : 0);
    if (at < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    if (!w32_menu_apply_info(&w32_menu_items[at], info, 1)) return 0;
    w32_invalidate_all_tops();
    return 1;
}
static int w32_menu_read_info(struct W32MenuItem* item,
                              struct W32MenuItemInfo* info, int wide) {
    if (info->mask & (W32_MIIM_TYPE | W32_MIIM_FTYPE))
        info->type = item->flags & 0xFFFFu;
    if (info->mask & W32_MIIM_STATE)
        info->state = item->flags &
                      (W32_MF_GRAYED | W32_MF_DISABLED | W32_MF_CHECKED |
                       W32_MF_HILITE | W32_MFS_DEFAULT);
    if (info->mask & W32_MIIM_ID) info->id = (w32_u32)item->id;
    if (info->mask & W32_MIIM_SUBMENU)
        info->submenu =
            item->submenu >= 0 ? w32_hmenu_of(item->submenu) : (void*)0;
    if (info->mask & W32_MIIM_DATA) info->item_data = item->data;
    if (info->mask & W32_MIIM_BITMAP) info->bmp_item = item->bitmap;
    if (info->mask & W32_MIIM_CHECKMARKS) {
        info->bmp_checked = (void*)0;
        info->bmp_unchecked = (void*)0;
    }
    if (info->mask & (W32_MIIM_STRING | W32_MIIM_TYPE)) {
        int len = w32_strlen(item->text);
        if (info->type_data && info->cch > 0) {
            if (wide) {
                unsigned short* dst = (unsigned short*)info->type_data;
                int i = 0;
                while (i + 1 < (int)info->cch && item->text[i]) {
                    dst[i] = (unsigned char)item->text[i];
                    ++i;
                }
                dst[i] = 0;
            } else {
                w32_copy_str((char*)info->type_data, (int)info->cch,
                             item->text);
            }
        }
        info->cch = (w32_u32)len;
    }
    return 1;
}
static W32_API int w32_GetMenuItemInfoA(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        struct W32MenuItemInfo* info) {
    int at = w32_menu_find(w32_menu_index_of(menu), item_pos,
                           by_position ? W32_MF_BYPOSITION : 0);
    if (at < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    return w32_menu_read_info(&w32_menu_items[at], info, 0);
}
static W32_API int w32_GetMenuItemInfoW(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        struct W32MenuItemInfo* info) {
    int at = w32_menu_find(w32_menu_index_of(menu), item_pos,
                           by_position ? W32_MF_BYPOSITION : 0);
    if (at < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    return w32_menu_read_info(&w32_menu_items[at], info, 1);
}
// Radio group: check `check` (position or id per flags), uncheck
// the rest of [first, last]; all become MFT_RADIOCHECK items.
static W32_API int w32_CheckMenuRadioItem(void* menu, w32_u32 first,
                                          w32_u32 last, w32_u32 check,
                                          w32_u32 flags) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0;
    int by_pos = (flags & W32_MF_BYPOSITION) != 0;
    int lo = by_pos ? (int)first : -1;
    int hi = by_pos ? (int)last : -1;
    int count = w32_menu_item_count(index);
    if (!by_pos) {
        for (int i = 0; i < count; ++i) {
            int at = w32_menu_item_at(index, i);
            if (at < 0) continue;
            if (w32_menu_items[at].id == first) lo = i;
            if (w32_menu_items[at].id == last) hi = i;
        }
    }
    if (lo < 0 || hi < lo || hi >= count) return 0;
    int found = 0;
    for (int i = lo; i <= hi; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        int is_check = by_pos ? (i == (int)check)
                              : (item->id == check);
        item->flags |= W32_MFT_RADIOCHECK;
        if (is_check) {
            item->flags |= W32_MF_CHECKED;
            found = 1;
        } else {
            item->flags &= ~W32_MF_CHECKED;
        }
    }
    w32_invalidate_all_tops();
    return found;
}
static W32_API w32_u32 w32_GetMenuDefaultItem(void* menu, w32_u32 by_pos,
                                              w32_u32 flags) {
    (void)flags;
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0xFFFFFFFFu;
    int count = w32_menu_item_count(index);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at >= 0 && (w32_menu_items[at].flags & W32_MFS_DEFAULT))
            return by_pos ? (w32_u32)i
                          : (w32_u32)w32_menu_items[at].id;
    }
    return 0xFFFFFFFFu;
}
static W32_API int w32_SetMenuDefaultItem(void* menu, w32_u32 item_pos,
                                          w32_u32 by_pos) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0;
    int count = w32_menu_item_count(index);
    int target = -1;
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at < 0) continue;
        w32_menu_items[at].flags &= ~W32_MFS_DEFAULT;
        if (by_pos ? (i == (int)item_pos)
                   : (w32_menu_items[at].id == item_pos))
            target = at;
    }
    if (item_pos == 0xFFFFFFFFu) { // clear the default item
        w32_invalidate_all_tops();
        return 1;
    }
    if (target < 0) return 0;
    w32_menu_items[target].flags |= W32_MFS_DEFAULT;
    w32_invalidate_all_tops();
    return 1;
}
struct W32MenuInfo {
    w32_u32 cb_size;
    w32_u32 mask;
    w32_u32 style;
    w32_u32 max_height;
    void* bg_brush;
    w32_u32 help_id;
    w32_u32 pad;
    w32_u64 menu_data;
};
#define W32_MIM_MAXHEIGHT 0x0001u
#define W32_MIM_BACKGROUND 0x0002u
#define W32_MIM_HELPID 0x0004u
#define W32_MIM_MENUDATA 0x0008u
#define W32_MIM_STYLE 0x0010u
static W32_API int w32_GetMenuInfo(void* menu,
                                   struct W32MenuInfo* info) {
    int index = w32_menu_index_of(menu);
    if (index < 0 || !info ||
        info->cb_size != sizeof(struct W32MenuInfo)) {
        w32_last_error = 87;
        return 0;
    }
    if (info->mask & W32_MIM_STYLE) info->style = w32_menus[index].style;
    if (info->mask & W32_MIM_BACKGROUND)
        info->bg_brush = w32_menus[index].bg_brush;
    if (info->mask & W32_MIM_HELPID)
        info->help_id = w32_menus[index].help_id;
    if (info->mask & W32_MIM_MENUDATA)
        info->menu_data = w32_menus[index].menu_data;
    if (info->mask & W32_MIM_MAXHEIGHT) info->max_height = 0;
    return 1;
}
static W32_API int w32_SetMenuInfo(void* menu,
                                   const struct W32MenuInfo* info) {
    int index = w32_menu_index_of(menu);
    if (index < 0 || !info ||
        info->cb_size != sizeof(struct W32MenuInfo)) {
        w32_last_error = 87;
        return 0;
    }
    if (info->mask & W32_MIM_STYLE) w32_menus[index].style = info->style;
    if (info->mask & W32_MIM_BACKGROUND)
        w32_menus[index].bg_brush = info->bg_brush;
    if (info->mask & W32_MIM_HELPID)
        w32_menus[index].help_id = info->help_id;
    if (info->mask & W32_MIM_MENUDATA)
        w32_menus[index].menu_data = info->menu_data;
    w32_invalidate_all_tops();
    return 1;
}
// Resource menus need the .rsrc parser, which does not exist yet:
// fail honestly instead of inventing an empty menu.
static W32_API void* w32_LoadMenuA(void* instance, const char* name) {
    (void)instance; (void)name;
    w32_last_error = 1812; // ERROR_RESOURCE_DATA_NOT_FOUND
    return (void*)0;
}
static W32_API void* w32_LoadMenuW(void* instance,
                                   const unsigned short* name) {
    (void)instance; (void)name;
    w32_last_error = 1812;
    return (void*)0;
}
static W32_API int w32_EndMenu(void) {
    if (w32_menu_depth == 0 && !w32_menu_track) return 0;
    w32_menu_loop_end();
    w32_menu_close();
    if (w32_menu_track) {
        w32_menu_track_result = 0;
        w32_menu_track_done = 1;
    }
    w32_refit_frame();
    w32_invalidate_all_tops();
    return 1;
}
static W32_API int w32_EndDialog(void* hwnd, w32_i64 result) {
    (void)result;
    return w32_DestroyWindow(hwnd);
}
static W32_API void* w32_CreateDialogParamA(void* instance,
                                            const char* templ, void* parent,
                                            void* proc, w32_i64 param) {
    (void)instance; (void)templ; (void)parent; (void)proc; (void)param;
    // Resource dialogs need the .rsrc parser (not implemented).
    w32_last_error = 1812; // ERROR_RESOURCE_DATA_NOT_FOUND
    return (void*)0;
}
static W32_API w32_i64 w32_DialogBoxParamA(void* instance,
                                           const char* templ, void* parent,
                                           void* proc, w32_i64 param) {
    (void)instance; (void)templ; (void)parent; (void)proc; (void)param;
    w32_last_error = 1812;
    return -1;
}
static W32_API int w32_MessageBeep(w32_u32 type) {
    (void)type;
    return 1; // no audio route from the runtime yet
}
static W32_API void* w32_LoadBitmapA(void* instance, const char* name) {
    (void)instance; (void)name;
    w32_last_error = 1812;
    return (void*)0;
}
static W32_API void* w32_SetCursor(void* cursor) {
    return cursor;
}
static W32_API void* w32_GetCursor(void) { return (void*)0x7001; }
static W32_API int w32_ShowCursor(int show) { return show ? 0 : -1; }
static W32_API int w32_ClipCursor(const struct W32Rect* rect) {
    (void)rect;
    return 1;
}
static W32_API void* w32_GetClipboardData(w32_u32 format) {
    (void)format;
    return (void*)0;
}
static W32_API int w32_OpenClipboard(void* hwnd) {
    (void)hwnd;
    return 0;
}
static W32_API int w32_CloseClipboard(void) { return 1; }
static W32_API int w32_EmptyClipboard(void) { return 1; }
static W32_API void* w32_SetClipboardData(w32_u32 format, void* data) {
    (void)format;
    return data;
}
static W32_API w32_u32 w32_GetDoubleClickTime(void) { return 500; }
static W32_API int w32_SystemParametersInfoA(w32_u32 action, w32_u32 param,
                                             void* value, w32_u32 ini) {
    (void)param; (void)ini;
    if (!value) return 1;
    if (action == 0x002F) { // SPI_GETWORKAREA
        struct W32Rect* rect = (struct W32Rect*)value;
        rect->left = 0;
        rect->top = 0;
        rect->right = 1024;
        rect->bottom = 720;
    }
    return 1;
}

// ---- wsprintf / CRT ---------------------------------------------------

int w32_format_into(char* dst, int cap, const char* fmt,
                           const unsigned long* args, int arg_count) {
    int out = 0;
    int argi = 0;
    for (int i = 0; fmt[i]; ++i) {
        if (fmt[i] != '%') {
            if (out + 1 < cap) dst[out++] = fmt[i];
            continue;
        }
        ++i;
        if (fmt[i] == '%') {
            if (out + 1 < cap) dst[out++] = '%';
            continue;
        }
        int zero_pad = 0, width = 0, left = 0;
        while (fmt[i] == '0' || fmt[i] == '-' || fmt[i] == '+' ||
               fmt[i] == ' ') {
            if (fmt[i] == '0') zero_pad = 1;
            if (fmt[i] == '-') left = 1;
            ++i;
        }
        while (fmt[i] >= '0' && fmt[i] <= '9') {
            width = width * 10 + (fmt[i] - '0');
            ++i;
        }
        int precision = -1;
        if (fmt[i] == '.') {
            ++i;
            precision = 0;
            while (fmt[i] >= '0' && fmt[i] <= '9') {
                precision = precision * 10 + (fmt[i] - '0');
                ++i;
            }
        }
        int is_long = 0;
        while (fmt[i] == 'l' || fmt[i] == 'h' || fmt[i] == 'I' ||
               fmt[i] == '6' || fmt[i] == '4' || fmt[i] == '3' ||
               fmt[i] == '2') {
            if (fmt[i] == 'l') is_long = 1;
            ++i;
        }
        char conv = fmt[i];
        char tmp[80];
        int tlen = 0;
        unsigned long value = argi < arg_count ? args[argi] : 0;
        if (conv == 's') {
            const char* s = (const char*)value;
            if (!s) s = "(null)";
            while (s[tlen] && tlen < 78 &&
                   (precision < 0 || tlen < precision)) {
                tmp[tlen] = s[tlen];
                ++tlen;
            }
            ++argi;
        } else if (conv == 'c') {
            tmp[tlen++] = (char)value;
            ++argi;
        } else if (conv == 'd' || conv == 'i' || conv == 'u' ||
                   conv == 'x' || conv == 'X' || conv == 'p') {
            unsigned long v = value;
            if (!is_long && conv != 'p') {
                if (conv == 'd' || conv == 'i')
                    v = (unsigned long)(long)(int)value;
                else
                    v = (unsigned int)value;
            }
            int negative = 0;
            if ((conv == 'd' || conv == 'i') && (long)v < 0) {
                negative = 1;
                v = (unsigned long)(-(long)v);
            }
            int base = (conv == 'x' || conv == 'X' || conv == 'p') ? 16 : 10;
            char digits[24];
            int d = 0;
            if (v == 0) digits[d++] = '0';
            while (v > 0) {
                int digit = (int)(v % (unsigned long)base);
                digits[d++] = (char)(digit < 10
                                         ? '0' + digit
                                         : (conv == 'X' ? 'A' : 'a') +
                                               digit - 10);
                v /= (unsigned long)base;
            }
            if (negative) tmp[tlen++] = '-';
            if (conv == 'p') {
                tmp[tlen++] = '0';
                tmp[tlen++] = 'x';
            }
            while (d > 0) tmp[tlen++] = digits[--d];
            ++argi;
        } else if (conv == 'f' || conv == 'g' || conv == 'e') {
            // Floating point is rare in the target programs; print
            // the integer part so the string stays meaningful.
            union { unsigned long u; double d; } cast;
            cast.u = value;
            long whole = (long)cast.d;
            char digits[24];
            int d = 0;
            int negative = whole < 0;
            unsigned long v = negative ? (unsigned long)-whole
                                       : (unsigned long)whole;
            if (v == 0) digits[d++] = '0';
            while (v > 0) {
                digits[d++] = (char)('0' + v % 10);
                v /= 10;
            }
            if (negative) tmp[tlen++] = '-';
            while (d > 0) tmp[tlen++] = digits[--d];
            tmp[tlen++] = '.';
            tmp[tlen++] = '0';
            ++argi;
        } else {
            tmp[tlen++] = '%';
            if (conv) tmp[tlen++] = conv;
        }
        int pad = width - tlen;
        if (pad > 0 && !left) {
            char fill = zero_pad && conv != 's' ? '0' : ' ';
            // Keep the sign in front of zero padding.
            int start = 0;
            if (fill == '0' && tlen > 0 && tmp[0] == '-') {
                if (out + 1 < cap) dst[out++] = '-';
                start = 1;
            }
            for (int k = 0; k < pad && out + 1 < cap; ++k) dst[out++] = fill;
            for (int k = start; k < tlen && out + 1 < cap; ++k)
                dst[out++] = tmp[k];
        } else {
            for (int k = 0; k < tlen && out + 1 < cap; ++k)
                dst[out++] = tmp[k];
            for (int k = 0; k < pad && out + 1 < cap; ++k)
                dst[out++] = ' ';
        }
    }
    if (cap > 0) dst[out < cap ? out : cap - 1] = '\0';
    return out;
}

// Variadic entry points are assembly thunks: they collect the MS
// x64 register + stack arguments into an array and call the SysV
// formatter. At entry rsp % 16 == 8; push rbp makes it 0 and the
// 144-byte frame keeps it 0 for the SysV call.
__asm__(
    ".globl w32_wsprintf_thunk\n"
    "w32_wsprintf_thunk:\n"          // rcx dst, rdx fmt, r8.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov $8192, %esi\n"
    "mov 128(%rsp), %rdx\n"
    "mov %rsp, %rcx\n"
    "mov $16, %r8d\n"
    "call w32_format_into\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_wsprintfw_thunk\n"
    "w32_wsprintfw_thunk:\n"         // rcx dst, rdx fmt(wide), r8..
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov 128(%rsp), %rsi\n"
    "mov %rsp, %rdx\n"
    "mov $16, %ecx\n"
    "call w32_wsprintfw_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_snprintf_thunk\n"
    "w32_snprintf_thunk:\n"          // rcx dst, rdx cap, r8 fmt, r9..
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %r8, 128(%rsp)\n"
    "mov %r9, 0(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 8(%rsp), %r11\n"
    "mov $15, %r10\n"
    "1: mov (%rax), %r8\n"
    "mov %r8, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov %edx, %esi\n"
    "mov 128(%rsp), %rdx\n"
    "mov %rsp, %rcx\n"
    "mov $16, %r8d\n"
    "call w32_format_into\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_printf_thunk\n"
    "w32_printf_thunk:\n"            // rcx fmt, rdx.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rcx, 128(%rsp)\n"
    "mov %rdx, 0(%rsp)\n"
    "mov %r8, 8(%rsp)\n"
    "mov %r9, 16(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 24(%rsp), %r11\n"
    "mov $13, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov 128(%rsp), %rdi\n"
    "mov %rsp, %rsi\n"
    "mov $16, %edx\n"
    "call w32_printf_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_fprintf_thunk\n"
    "w32_fprintf_thunk:\n"           // rcx stream, rdx fmt, r8.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov 128(%rsp), %rdi\n"
    "mov %rsp, %rsi\n"
    "mov $16, %edx\n"
    "call w32_printf_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n");
extern int w32_wsprintf_thunk(void);
extern int w32_wsprintfw_thunk(void);
extern int w32_snprintf_thunk(void);
extern int w32_printf_thunk(void);
extern int w32_fprintf_thunk(void);
int w32_format_into(char* dst, int cap, const char* fmt,
                    const unsigned long* args, int arg_count);
__attribute__((used)) int w32_wsprintfw_impl(unsigned short* dst,
                              const unsigned short* fmt,
                              const unsigned long* args, int arg_count) {
    char narrow_fmt[512];
    char narrow_out[1024];
    w32_copy_wstr(narrow_fmt, sizeof(narrow_fmt), fmt);
    int len = w32_format_into(narrow_out, sizeof(narrow_out), narrow_fmt,
                              args, arg_count);
    for (int i = 0; i < len; ++i) dst[i] = (unsigned char)narrow_out[i];
    dst[len] = 0;
    return len;
}
__attribute__((used)) int w32_printf_impl(const char* fmt, const unsigned long* args,
                           int arg_count) {
    char buffer[1024];
    int len = w32_format_into(buffer, sizeof(buffer), fmt, args, arg_count);
    print(buffer);
    return len;
}

// CRT surface (msvcrt/ucrtbase subset).
static W32_API void* w32_crt_memcpy(void* dst, const void* src,
                                    unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (unsigned long i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}
static W32_API void* w32_crt_memset(void* dst, int value, unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    for (unsigned long i = 0; i < n; ++i) d[i] = (unsigned char)value;
    return dst;
}
static W32_API void* w32_crt_memmove(void* dst, const void* src,
                                     unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    if (d < s) {
        for (unsigned long i = 0; i < n; ++i) d[i] = s[i];
    } else {
        for (unsigned long i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}
static W32_API int w32_crt_memcmp(const void* a, const void* b,
                                  unsigned long n) {
    const unsigned char* x = (const unsigned char*)a;
    const unsigned char* y = (const unsigned char*)b;
    for (unsigned long i = 0; i < n; ++i) {
        if (x[i] != y[i]) return x[i] - y[i];
    }
    return 0;
}
static W32_API unsigned long w32_crt_strlen(const char* s) {
    return (unsigned long)w32_strlen(s);
}
static W32_API char* w32_crt_strcpy(char* dst, const char* src) {
    return w32_lstrcpyA(dst, src);
}
static W32_API char* w32_crt_strncpy(char* dst, const char* src,
                                     unsigned long n) {
    unsigned long i = 0;
    while (i < n && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    while (i < n) dst[i++] = '\0';
    return dst;
}
static W32_API char* w32_crt_strcat(char* dst, const char* src) {
    return w32_lstrcatA(dst, src);
}
static W32_API int w32_crt_strcmp(const char* a, const char* b) {
    return w32_lstrcmpA(a, b);
}
static W32_API int w32_crt_strncmp(const char* a, const char* b,
                                   unsigned long n) {
    for (unsigned long i = 0; i < n; ++i) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static W32_API char* w32_crt_strchr(const char* s, int ch) {
    for (int i = 0;; ++i) {
        if (s[i] == (char)ch) return (char*)s + i;
        if (!s[i]) return (char*)0;
    }
}
static W32_API char* w32_crt_strrchr(const char* s, int ch) {
    const char* found = (const char*)0;
    for (int i = 0;; ++i) {
        if (s[i] == (char)ch) found = s + i;
        if (!s[i]) break;
    }
    return (char*)found;
}
static W32_API void* w32_crt_malloc(unsigned long size) {
    return w32_alloc((int)size, 0);
}
static W32_API void* w32_crt_calloc(unsigned long count, unsigned long size) {
    return w32_alloc((int)(count * size), 1);
}
static W32_API void* w32_crt_realloc(void* ptr, unsigned long size) {
    if (!ptr) return w32_alloc((int)size, 0);
    void* next = w32_alloc((int)size, 0);
    if (!next) return (void*)0;
    int old_size = w32_alloc_size(ptr);
    int copy = old_size < (int)size ? old_size : (int)size;
    unsigned char* dst = (unsigned char*)next;
    unsigned char* src = (unsigned char*)ptr;
    for (int i = 0; i < copy; ++i) dst[i] = src[i];
    return next;
}
static W32_API void w32_crt_free(void* ptr) { (void)ptr; }
static W32_API int w32_crt_atoi(const char* s) {
    int sign = 1, value = 0, i = 0;
    while (s[i] == ' ' || s[i] == '\t') ++i;
    if (s[i] == '-') {
        sign = -1;
        ++i;
    } else if (s[i] == '+') {
        ++i;
    }
    while (s[i] >= '0' && s[i] <= '9') {
        value = value * 10 + (s[i] - '0');
        ++i;
    }
    return sign * value;
}
static W32_API void w32_crt_exit(int code) { w32_ExitProcess((w32_u32)code); }
static W32_API void w32_crt_abort(void) { w32_ExitProcess(3); }
static W32_API int w32_crt_abs(int value) { return value < 0 ? -value : value; }
static W32_API int w32_crt_isdigit(int ch) { return ch >= '0' && ch <= '9'; }
static W32_API int w32_crt_isalpha(int ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
static W32_API int w32_crt_isspace(int ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}
static W32_API int w32_crt_toupper(int ch) {
    return ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch;
}
static W32_API int w32_crt_tolower(int ch) {
    return ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch;
}
