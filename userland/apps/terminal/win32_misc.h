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
    return w32_ensure_desktop();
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
// WM_COMMAND with the item id, like Windows. Every mutation goes
// through w32_menu_refresh_open so an open popup, the menu bar
// height and the frame size stay consistent with the item table.
static int w32_menu_new(int is_popup) {
    for (int i = 0; i < W32_MAX_MENUS; ++i) {
        if (!w32_menus[i].used) {
            w32_menus[i].used = 1;
            w32_menus[i].is_popup = is_popup;
            w32_menus[i].style = 0;
            w32_menus[i].bg_brush = (void*)0;
            w32_menus[i].help_id = 0;
            w32_menus[i].menu_data = 0;
            w32_menus[i].max_height = 0;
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
// Is `target` this menu or one of its submenus (cycle guard)?
static int w32_menu_contains(int menu, int target, int depth) {
    if (menu < 0 || depth > W32_MENU_MAX_DEPTH) return 0;
    if (menu == target) return 1;
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at >= 0 && w32_menu_items[at].submenu >= 0 &&
            w32_menu_contains(w32_menu_items[at].submenu, target,
                              depth + 1))
            return 1;
    }
    return 0;
}
// Window that receives owner-draw messages for an item: the open
// menu's owner, else the top-level whose menu tree holds it.
static int w32_menu_owner_for(struct W32MenuItem* item) {
    if (w32_menu_owner >= 0 && w32_win(w32_menu_owner))
        return w32_menu_owner;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->parent >= 0) continue;
        int menu = w32_menu_index_of(win->menu);
        if (menu >= 0 && w32_menu_contains(menu, item->menu, 0))
            return i;
    }
    return -1;
}
// Reconcile the open popup chain and menu bars after a mutation:
// drop levels whose menu vanished or was detached from its
// parent, resize levels to the new contents, clamp hover/bar
// positions, and tell windows whose bar appeared or disappeared
// their new client size.
static void w32_menu_refresh_open(void) {
    for (int level = 0; level < w32_menu_depth; ++level) {
        struct W32MenuLevel* lv = &w32_menu_levels[level];
        int alive = lv->menu >= 0 && w32_menus[lv->menu].used;
        if (alive && level > 0) {
            int parent = w32_menu_levels[level - 1].menu;
            alive = 0;
            int count = w32_menu_item_count(parent);
            for (int i = 0; i < count && !alive; ++i) {
                int at = w32_menu_item_at(parent, i);
                alive = at >= 0 &&
                        w32_menu_items[at].submenu == lv->menu;
            }
        }
        if (alive && level == 0 && !w32_menu_track &&
            w32_menu_bar_pos >= 0) {
            struct W32Window* win = w32_win(w32_menu_owner);
            int menu = win ? w32_menu_index_of(win->menu) : -1;
            int at = menu >= 0
                         ? w32_menu_item_at(menu, w32_menu_bar_pos)
                         : -1;
            alive = at >= 0 && w32_menu_items[at].submenu == lv->menu;
        }
        if (!alive) {
            w32_menu_depth = level;
            if (level == 0) w32_menu_bar_pos = -1;
            break;
        }
        w32_menu_popup_size(lv->menu, &lv->w, &lv->h);
        if (w32_frame_open) {
            if (lv->x + lv->w > (int)w32_frame.width)
                lv->x = (int)w32_frame.width - lv->w;
            if (lv->y + lv->h > (int)w32_frame.height)
                lv->y = (int)w32_frame.height - lv->h;
        }
        if (lv->x < 0) lv->x = 0;
        if (lv->y < 0) lv->y = 0;
        int count = w32_menu_item_count(lv->menu);
        if (lv->hover >= count) lv->hover = count - 1;
        if (lv->hover >= 0) {
            int at = w32_menu_item_at(lv->menu, lv->hover);
            if (at < 0 ||
                !w32_menu_item_visible(&w32_menu_items[at]))
                lv->hover = -1;
        }
    }
    struct W32Window* owner = w32_win(w32_menu_owner);
    if (owner) {
        int menu = w32_menu_index_of(owner->menu);
        int count = menu >= 0 ? w32_menu_item_count(menu) : 0;
        if (w32_menu_bar_pos >= count) w32_menu_bar_pos = -1;
        if (w32_menu_kbd_bar >= count) w32_menu_kbd_bar = -1;
    }
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->parent >= 0) continue;
        int h = w32_menu_bar_height(win);
        if (h == win->menu_bar_h) continue;
        win->menu_bar_h = h;
        if (!win->minimized && win->visible) {
            int cw, ch;
            w32_client_size(win, &cw, &ch);
            w32_send(i, WM_SIZE, win->maximized ? 2 : 0,
                     (w32_i64)(((ch & 0xFFFF) << 16) | (cw & 0xFFFF)));
        }
    }
    w32_refit_frame();
    w32_invalidate_all_tops();
}
static int w32_menu_bg_color(int menu, w32_u32* color) {
    if (menu < 0 || !w32_menus[menu].used ||
        !w32_menus[menu].bg_brush)
        return 0;
    int index = w32_gdi_index(w32_menus[menu].bg_brush, W32_GDI_BRUSH);
    if (index < 0) return 0;
    *color = w32_colorref(w32_gdi[index].color);
    return 1;
}
// ---- owner-draw ----------------------------------------------------
// WM_MEASUREITEM / WM_DRAWITEM (ODT_MENU) delivered synchronously
// to the owner window. Drawing goes into a reused scratch bitmap
// with rcItem in frame coordinates (the DC origin is offset so
// drawing at rcItem lands in the bitmap), then blits to the
// frame: a window DC
// would clip to the client area, which a popup routinely leaves.
// The scratch is reused because the heap is a bump allocator;
// a nested owner-draw (handler triggering a repaint) falls back
// to the plain highlight instead of corrupting the outer draw.
#define W32_WM_MEASUREITEM 0x002Cu
#define W32_WM_DRAWITEM 0x002Bu
struct W32MeasureItem {
    w32_u32 ctl_type, ctl_id, item_id, item_width, item_height;
    w32_u32 pad;
    w32_u64 item_data;
};
struct W32DrawItem {
    w32_u32 ctl_type, ctl_id, item_id, item_action, item_state;
    w32_u32 pad;
    void* hwnd_item; // the HMENU for menu items
    void* hdc;
    struct W32Rect rc_item;
    w32_u64 item_data;
};
static void w32_menu_measure_item(struct W32MenuItem* item) {
    if (!(item->flags & W32_MF_OWNERDRAW) || item->measure_valid)
        return;
    item->measure_w = w32_menu_label_width(item->text, '\t') + 24;
    if (item->measure_w < 92) item->measure_w = 92;
    item->measure_h = (item->flags & W32_MF_SEPARATOR)
                          ? W32_MENU_SEP_H
                          : W32_MENU_ITEM_H;
    int owner = w32_menu_owner_for(item);
    if (owner < 0) return; // measured again once an owner exists
    item->measure_valid = 1; // before sending: no re-entrant measure
    struct W32MeasureItem measure;
    measure.ctl_type = 1; // ODT_MENU
    measure.ctl_id = 0;
    measure.item_id = (w32_u32)item->id;
    measure.item_width = (w32_u32)item->measure_w;
    measure.item_height = (w32_u32)item->measure_h;
    measure.pad = 0;
    measure.item_data = item->data;
    w32_send(owner, W32_WM_MEASUREITEM, 0,
             (w32_i64)(unsigned long)&measure);
    if (measure.item_width >= 8 && measure.item_width <= 1024)
        item->measure_w = (int)measure.item_width;
    if (measure.item_height >= 8 && measure.item_height <= 256)
        item->measure_h = (int)measure.item_height;
}
static void* w32_menu_scratch_dc;
static void* w32_menu_scratch_bmp;
static int w32_menu_scratch_w, w32_menu_scratch_h;
static int w32_menu_drawing_ownerdraw;
static void w32_menu_draw_ownerdraw(struct W32Canvas* c,
                                    struct W32MenuItem* item, int x,
                                    int y, int w, int h,
                                    int selected) {
    w32_menu_measure_item(item);
    w32_u32 bg = selected ? w32_rgb(204, 232, 255)
                          : w32_rgb(255, 255, 255);
    int owner = w32_menu_owner_for(item);
    if (owner < 0 || w32_menu_drawing_ownerdraw || w <= 0 || h <= 0) {
        w32_fill_rect(c, x, y, w, h, bg);
        return;
    }
    if (w > 1280) w = 1280;
    if (h > 256) h = 256;
    if (!w32_menu_scratch_dc)
        w32_menu_scratch_dc = w32_CreateCompatibleDC((void*)0);
    struct W32DC* dc = w32_dc_of(w32_menu_scratch_dc);
    if (!dc) {
        w32_fill_rect(c, x, y, w, h, bg);
        return;
    }
    if (w > w32_menu_scratch_w || h > w32_menu_scratch_h) {
        int nw = w > w32_menu_scratch_w ? w : w32_menu_scratch_w;
        int nh = h > w32_menu_scratch_h ? h : w32_menu_scratch_h;
        void* bmp = w32_CreateBitmap(nw, nh, 1, 32, (const void*)0);
        if (!bmp) {
            w32_fill_rect(c, x, y, w, h, bg);
            return;
        }
        w32_SelectObject(w32_menu_scratch_dc, bmp);
        if (w32_menu_scratch_bmp)
            w32_DeleteObject(w32_menu_scratch_bmp);
        w32_menu_scratch_bmp = bmp;
        w32_menu_scratch_w = nw;
        w32_menu_scratch_h = nh;
    }
    int bmp_index = w32_gdi_index(w32_menu_scratch_bmp, W32_GDI_BITMAP);
    if (bmp_index < 0 || !w32_gdi[bmp_index].pixels) return;
    // Reset the DC to menu defaults each time; whatever the
    // handler selects into it does not leak into the next item.
    dc->window_index = -1;
    dc->origin_x = -x;
    dc->origin_y = -y;
    dc->text_color = 0;
    dc->bk_color = 0x00FFFFFF;
    dc->bk_mode = 1; // TRANSPARENT: text over the highlight
    dc->brush = -1;
    dc->pen = -1;
    dc->font = -1;
    dc->bitmap = bmp_index;
    dc->cur_x = 0;
    dc->cur_y = 0;
    dc->clip_x0 = -10000;
    dc->clip_y0 = -10000;
    dc->clip_x1 = 10000;
    dc->clip_y1 = 10000;
    w32_u32* pixels = w32_gdi[bmp_index].pixels;
    int stride = w32_gdi[bmp_index].width;
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) pixels[j * stride + i] = bg;
    struct W32DrawItem draw;
    draw.ctl_type = 1; // ODT_MENU
    draw.ctl_id = 0;
    draw.item_id = (w32_u32)item->id;
    draw.item_action = 1; // ODA_DRAWENTIRE (every repaint is entire)
    draw.item_state = 0;
    if (selected) draw.item_state |= 0x0001 | 0x0040; // SELECTED|HOTLIGHT
    if (item->flags & W32_MF_GRAYED) draw.item_state |= 0x0002;
    if (item->flags & W32_MF_DISABLED) draw.item_state |= 0x0004;
    if (item->flags & W32_MF_CHECKED) draw.item_state |= 0x0008;
    if (selected) draw.item_state |= 0x0010; // ODS_FOCUS
    if (item->flags & W32_MFS_DEFAULT) draw.item_state |= 0x0020;
    draw.pad = 0;
    draw.hwnd_item = w32_hmenu_of(item->menu);
    draw.hdc = w32_menu_scratch_dc;
    draw.rc_item.left = x;
    draw.rc_item.top = y;
    draw.rc_item.right = x + w;
    draw.rc_item.bottom = y + h;
    draw.item_data = item->data;
    w32_menu_drawing_ownerdraw = 1;
    w32_send(owner, W32_WM_DRAWITEM, 0,
             (w32_i64)(unsigned long)&draw);
    w32_menu_drawing_ownerdraw = 0;
    // The handler may have selected another bitmap; the pixels it
    // was given are still the scratch ones.
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i)
            w32_canvas_put(c, x + i, y + j, pixels[j * stride + i]);
}
// Copy a GDI bitmap into a 16x16 menu icon (nearest-neighbour),
// so rendering never dereferences a possibly-deleted bitmap.
// GDI bitmap pixels and frame pixels share the 0xAARRGGBB
// format, so the copy is verbatim, alpha included.
static void w32_menu_copy_bitmap(void* bitmap, w32_u32* dst, int* has,
                                 int* orig_w, int* orig_h) {
    *has = 0;
    if (orig_w) *orig_w = 0;
    if (orig_h) *orig_h = 0;
    int index = w32_gdi_index(bitmap, W32_GDI_BITMAP);
    if (index < 0) return;
    struct W32GdiObject* bmp = &w32_gdi[index];
    if (!bmp->pixels || bmp->width <= 0 || bmp->height <= 0) return;
    if (orig_w) *orig_w = bmp->width;
    if (orig_h) *orig_h = bmp->height;
    for (int y = 0; y < W32_MENU_ICON; ++y)
        for (int x = 0; x < W32_MENU_ICON; ++x) {
            int sx = x * bmp->width / W32_MENU_ICON;
            int sy = y * bmp->height / W32_MENU_ICON;
            dst[y * W32_MENU_ICON + x] =
                bmp->pixels[sy * bmp->width + sx];
        }
    *has = 1;
}
static void w32_menu_set_icon(struct W32MenuItem* item, void* bitmap) {
    item->bitmap = bitmap;
    w32_menu_copy_bitmap(bitmap, item->icon, &item->has_icon,
                         &item->icon_w, &item->icon_h);
}
static void w32_menu_set_check_icons(struct W32MenuItem* item,
                                     void* checked, void* unchecked) {
    item->bmp_checked = checked;
    item->bmp_unchecked = unchecked;
    w32_menu_copy_bitmap(checked, item->check_icon,
                         &item->has_check_icon, (int*)0, (int*)0);
    w32_menu_copy_bitmap(unchecked, item->uncheck_icon,
                         &item->has_uncheck_icon, (int*)0, (int*)0);
}
static void w32_menu_clear_item(struct W32MenuItem* item) {
    item->used = 0;
    item->menu = -1;
    item->seq = 0;
    item->submenu = -1;
    item->flags = 0;
    item->id = 0;
    item->data = 0;
    item->bitmap = (void*)0;
    item->bmp_checked = (void*)0;
    item->bmp_unchecked = (void*)0;
    item->has_icon = 0;
    item->has_check_icon = 0;
    item->has_uncheck_icon = 0;
    item->icon_w = 0;
    item->icon_h = 0;
    item->measure_w = 0;
    item->measure_h = 0;
    item->measure_valid = 0;
    item->text[0] = '\0';
}
// Insert at position `pos` (-1 = append). For MF_BITMAP the id
// argument is the HBITMAP; for MF_OWNERDRAW the text argument is
// the item data value, not a string pointer.
static int w32_menu_insert(int menu, int pos, w32_u32 flags,
                           w32_u64 id, const char* text) {
    if (menu < 0) return 0;
    flags &= ~W32_MF_BYPOSITION;
    int submenu = -1;
    if (flags & W32_MF_POPUP) {
        submenu = w32_menu_index_of((void*)(unsigned long)id);
        if (submenu < 0 || w32_menu_contains(submenu, menu, 0))
            return 0; // bad handle, or the menu would contain itself
    }
    int count = w32_menu_item_count(menu);
    if (pos < 0 || pos > count) pos = count;
    int slot = -1;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i)
        if (!w32_menu_items[i].used) {
            slot = i;
            break;
        }
    if (slot < 0) return 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* item = &w32_menu_items[i];
        if (item->used && item->menu == menu && item->seq >= pos)
            ++item->seq;
    }
    struct W32MenuItem* item = &w32_menu_items[slot];
    w32_menu_clear_item(item);
    item->used = 1;
    item->menu = menu;
    item->seq = pos;
    item->flags = flags;
    item->submenu = submenu;
    item->id = submenu >= 0 ? 0 : id;
    if (flags & W32_MF_BITMAP) {
        w32_menu_set_icon(item, (void*)(unsigned long)id);
        item->id = 0;
    } else if (flags & W32_MF_OWNERDRAW) {
        item->data = (w32_u64)(unsigned long)text;
    } else if (!(flags & W32_MF_SEPARATOR)) {
        w32_copy_str(item->text, sizeof(item->text), text ? text : "");
    }
    w32_menu_refresh_open();
    return 1;
}
static W32_API int w32_AppendMenuA(void* menu, w32_u32 flags,
                                   w32_u64 id, const char* text) {
    return w32_menu_insert(w32_menu_index_of(menu), -1, flags, id, text);
}
static W32_API int w32_AppendMenuW(void* menu, w32_u32 flags,
                                   w32_u64 id,
                                   const unsigned short* text) {
    if (flags & (W32_MF_BITMAP | W32_MF_OWNERDRAW))
        return w32_AppendMenuA(menu, flags, id, (const char*)text);
    char narrow[W32_MENU_TEXT_CAP];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_AppendMenuA(menu, flags, id, narrow);
}
static W32_API int w32_InsertMenuA(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const char* text) {
    int index = w32_menu_index_of(menu);
    int pos = (flags & W32_MF_BYPOSITION) ? (int)position : -1;
    if (!(flags & W32_MF_BYPOSITION) && index >= 0) {
        // Insert before the first item with this command id;
        // append when there is none, as Windows does.
        int count = w32_menu_item_count(index);
        for (int i = 0; i < count; ++i) {
            int at = w32_menu_item_at(index, i);
            if (at >= 0 && w32_menu_items[at].submenu < 0 &&
                w32_menu_items[at].id == position) {
                pos = i;
                break;
            }
        }
    }
    return w32_menu_insert(index, pos, flags, id, text);
}
static W32_API int w32_InsertMenuW(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const unsigned short* text) {
    if (flags & (W32_MF_BITMAP | W32_MF_OWNERDRAW))
        return w32_InsertMenuA(menu, position, flags, id,
                               (const char*)text);
    char narrow[W32_MENU_TEXT_CAP];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_InsertMenuA(menu, position, flags, id, narrow);
}
// Find an item by position (MF_BYPOSITION) or command id, searching
// submenus for the latter. Returns the item table index or -1.
static int w32_menu_find_in(int menu, w32_u32 id, int depth) {
    if (menu < 0 || depth > W32_MENU_MAX_DEPTH) return -1;
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (item->submenu < 0 && item->id == id) return at;
        if (item->submenu >= 0) {
            int found = w32_menu_find_in(item->submenu, id, depth + 1);
            if (found >= 0) return found;
        }
    }
    return -1;
}
static int w32_menu_find(int menu, w32_u32 id, w32_u32 flags) {
    if (menu < 0) return -1;
    if (flags & W32_MF_BYPOSITION) return w32_menu_item_at(menu, (int)id);
    return w32_menu_find_in(menu, id, 0);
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
    flags &= ~W32_MF_BYPOSITION;
    int submenu = -1;
    if (flags & W32_MF_POPUP) {
        submenu = w32_menu_index_of((void*)(unsigned long)id);
        if (submenu < 0 ||
            w32_menu_contains(submenu, item->menu, 0))
            return 0; // validate before changing anything
    }
    // The hidden extension flag is not part of ModifyMenu flags.
    item->flags = flags | (item->flags & W32_MENU_HIDDEN);
    item->submenu = submenu;
    item->id = submenu >= 0 ? 0 : id;
    item->measure_valid = 0;
    if (flags & W32_MF_BITMAP) {
        w32_menu_set_icon(item, (void*)(unsigned long)id);
        item->id = 0;
        item->text[0] = '\0';
    } else if (flags & W32_MF_OWNERDRAW) {
        item->data = (w32_u64)(unsigned long)text;
        item->bitmap = (void*)0;
        item->has_icon = 0;
        item->text[0] = '\0';
    } else {
        item->bitmap = (void*)0;
        item->has_icon = 0;
        item->icon_w = 0;
        item->icon_h = 0;
        w32_copy_str(item->text, sizeof(item->text),
                     (flags & W32_MF_SEPARATOR) || !text ? "" : text);
    }
    w32_menu_refresh_open();
    return 1;
}
static W32_API int w32_ModifyMenuW(void* menu, w32_u32 position,
                                   w32_u32 flags, w32_u64 id,
                                   const unsigned short* text) {
    if (flags & (W32_MF_BITMAP | W32_MF_OWNERDRAW))
        return w32_ModifyMenuA(menu, position, flags, id,
                               (const char*)text);
    char narrow[W32_MENU_TEXT_CAP];
    w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_ModifyMenuA(menu, position, flags, id, narrow);
}
static void w32_menu_destroy(int menu) {
    if (menu < 0 || !w32_menus[menu].used) return;
    w32_menus[menu].used = 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* item = &w32_menu_items[i];
        if (!item->used) continue;
        if (item->menu == menu) {
            int submenu = item->submenu;
            item->used = 0;
            if (submenu >= 0) w32_menu_destroy(submenu);
        } else if (item->submenu == menu) {
            // A shared submenu is gone; do not leave a dangling
            // index that a future menu could reuse.
            item->submenu = -1;
            item->flags &= ~W32_MF_POPUP;
        }
    }
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        if (w32_windows[i].used &&
            w32_windows[i].menu == w32_hmenu_of(menu))
            w32_windows[i].menu = (void*)0;
    }
    for (int i = 0; i < w32_menu_depth; ++i)
        if (w32_menu_levels[i].menu == menu) w32_menu_close();
}
static int w32_menu_remove_at(int at, int destroy_submenu) {
    struct W32MenuItem* item = &w32_menu_items[at];
    int menu = item->menu, seq = item->seq;
    int submenu = item->submenu;
    item->used = 0;
    if (destroy_submenu && submenu >= 0) w32_menu_destroy(submenu);
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* other = &w32_menu_items[i];
        if (other->used && other->menu == menu && other->seq > seq)
            --other->seq;
    }
    w32_menu_refresh_open();
    return 1;
}
static W32_API int w32_DestroyMenu(void* menu) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0;
    w32_menu_destroy(index);
    w32_menu_refresh_open();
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
    win->menu_bar_h = w32_menu_bar_height(win);
    if (win->menu_bar_h != old_h && !win->minimized) {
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
    w32_menu_refresh_open();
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
    if (item->submenu >= 0) {
        // Popup: low byte is the flags, high byte the item count.
        return (item->flags & 0xFFu) |
               ((w32_u32)w32_menu_item_count(item->submenu) << 8);
    }
    return item->flags & ~W32_MENU_HIDDEN;
}
static W32_API int w32_GetMenuStringA(void* menu, w32_u32 id,
                                      char* text, int max, w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, flags);
    if (at < 0) return 0;
    const char* src = w32_menu_items[at].text;
    if (!text || max <= 0) return w32_strlen(src);
    w32_copy_str(text, max, src);
    return w32_strlen(text); // characters actually copied
}
static W32_API int w32_GetMenuStringW(void* menu, w32_u32 id,
                                      unsigned short* text, int max,
                                      w32_u32 flags) {
    int at = w32_menu_find(w32_menu_index_of(menu), id, flags);
    if (at < 0) return 0;
    const char* src = w32_menu_items[at].text;
    if (!text || max <= 0) return w32_copy_to_wstr((unsigned short*)0, 0,
                                                   src);
    w32_copy_to_wstr(text, max, src);
    return w32_wstrlen(text);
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
    w32_menu_refresh_open();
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
    w32_menu_refresh_open();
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
        // The handlers may have rebuilt the popup (the usual
        // WM_INITMENUPOPUP pattern); size it to what they left.
        w32_menu_refresh_open();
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
// dwTypeData encoding. Validation happens before any field is
// changed, so a failed call leaves the item untouched.
static int w32_menu_apply_info(struct W32MenuItem* item,
                               const struct W32MenuItemInfo* info,
                               int wide) {
    int submenu = item->submenu;
    if (info->mask & W32_MIIM_SUBMENU) {
        if (info->submenu) {
            submenu = w32_menu_index_of(info->submenu);
            if (submenu < 0 ||
                w32_menu_contains(submenu, item->menu, 0))
                return 0;
        } else {
            submenu = -1;
        }
    }
    if (info->mask & (W32_MIIM_TYPE | W32_MIIM_FTYPE)) {
        // fType carries MFT_* type bits only; state, popup and
        // the hidden extension survive a type change.
        item->flags = (item->flags & ~W32_MFT_MASK) |
                      (info->type & W32_MFT_MASK);
        item->measure_valid = 0;
    }
    if (info->mask & W32_MIIM_STATE) {
        item->flags = (item->flags & ~W32_MFS_MASK) |
                      (info->state & W32_MFS_MASK);
    }
    if (info->mask & W32_MIIM_SUBMENU) {
        item->submenu = submenu;
        if (submenu >= 0)
            item->flags |= W32_MF_POPUP;
        else
            item->flags &= ~W32_MF_POPUP;
    }
    if (info->mask & W32_MIIM_ID) {
        item->id = info->id;
        item->measure_valid = 0;
    }
    if (info->mask & W32_MIIM_DATA) {
        item->data = info->item_data;
        item->measure_valid = 0;
    }
    if (info->mask & W32_MIIM_BITMAP)
        w32_menu_set_icon(item, info->bmp_item);
    if (info->mask & W32_MIIM_CHECKMARKS)
        w32_menu_set_check_icons(item, info->bmp_checked,
                                 info->bmp_unchecked);
    if ((info->mask & (W32_MIIM_STRING | W32_MIIM_TYPE)) &&
        info->type_data &&
        !(item->flags & (W32_MF_BITMAP | W32_MF_OWNERDRAW |
                         W32_MF_SEPARATOR))) {
        if (wide)
            w32_copy_wstr(item->text, sizeof(item->text),
                          (const unsigned short*)info->type_data);
        else
            w32_copy_str(item->text, sizeof(item->text),
                         (const char*)info->type_data);
        item->measure_valid = 0;
    }
    return 1;
}
static int w32_menu_insert_info(void* menu, w32_u32 item_pos,
                                int by_position,
                                const struct W32MenuItemInfo* info,
                                int wide) {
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
    int at = w32_menu_item_at(index, pos < 0 || pos >= count
                                         ? count - 1
                                         : pos);
    if (at < 0) return 0;
    if (!w32_menu_apply_info(&w32_menu_items[at], info, wide)) {
        w32_menu_remove_at(at, 0);
        w32_last_error = 87;
        return 0;
    }
    w32_menu_refresh_open();
    return 1;
}
static W32_API int w32_InsertMenuItemA(void* menu, w32_u32 item_pos,
                                       int by_position,
                                       const struct W32MenuItemInfo* info) {
    return w32_menu_insert_info(menu, item_pos, by_position, info, 0);
}
static W32_API int w32_InsertMenuItemW(void* menu, w32_u32 item_pos,
                                       int by_position,
                                       const struct W32MenuItemInfo* info) {
    return w32_menu_insert_info(menu, item_pos, by_position, info, 1);
}
static int w32_menu_set_info(void* menu, w32_u32 item_pos,
                             int by_position,
                             const struct W32MenuItemInfo* info,
                             int wide) {
    int at = w32_menu_find(w32_menu_index_of(menu), item_pos,
                           by_position ? W32_MF_BYPOSITION : 0);
    if (at < 0 || !w32_menu_info_ok(info)) {
        w32_last_error = 87;
        return 0;
    }
    if (!w32_menu_apply_info(&w32_menu_items[at], info, wide)) {
        w32_last_error = 87;
        return 0;
    }
    w32_menu_refresh_open();
    return 1;
}
static W32_API int w32_SetMenuItemInfoA(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        const struct W32MenuItemInfo* info) {
    return w32_menu_set_info(menu, item_pos, by_position, info, 0);
}
static W32_API int w32_SetMenuItemInfoW(void* menu, w32_u32 item_pos,
                                        int by_position,
                                        const struct W32MenuItemInfo* info) {
    return w32_menu_set_info(menu, item_pos, by_position, info, 1);
}
static int w32_menu_read_info(struct W32MenuItem* item,
                              struct W32MenuItemInfo* info, int wide) {
    if (info->mask & (W32_MIIM_TYPE | W32_MIIM_FTYPE))
        info->type = item->flags & W32_MFT_MASK;
    if (info->mask & W32_MIIM_STATE)
        info->state = item->flags & W32_MFS_MASK;
    if (info->mask & W32_MIIM_ID) info->id = (w32_u32)item->id;
    if (info->mask & W32_MIIM_SUBMENU)
        info->submenu =
            item->submenu >= 0 ? w32_hmenu_of(item->submenu) : (void*)0;
    if (info->mask & W32_MIIM_DATA) info->item_data = item->data;
    if (info->mask & W32_MIIM_BITMAP) info->bmp_item = item->bitmap;
    if (info->mask & W32_MIIM_CHECKMARKS) {
        info->bmp_checked = item->bmp_checked;
        info->bmp_unchecked = item->bmp_unchecked;
    }
    if (info->mask & (W32_MIIM_STRING | W32_MIIM_TYPE)) {
        // cch comes back as the full string length (code units
        // for W, bytes for A) even when the buffer truncated it,
        // so a caller can size a second call from it.
        if (wide) {
            int len = w32_copy_to_wstr(
                (unsigned short*)info->type_data,
                info->type_data ? (int)info->cch : 0, item->text);
            info->cch = (w32_u32)len;
        } else {
            if (info->type_data && info->cch > 0)
                w32_copy_str((char*)info->type_data, (int)info->cch,
                             item->text);
            info->cch = (w32_u32)w32_strlen(item->text);
        }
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
// The target is validated before anything changes.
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
            if (at < 0 || w32_menu_items[at].submenu >= 0) continue;
            if (lo < 0 && w32_menu_items[at].id == first) lo = i;
            if (w32_menu_items[at].id == last) hi = i;
        }
    }
    if (lo < 0 || hi < lo || hi >= count) return 0;
    int target = -1;
    for (int i = lo; i <= hi; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (item->flags & W32_MF_SEPARATOR) continue;
        if (by_pos ? (i == (int)check) : (item->id == check))
            target = i;
    }
    if (target < 0) return 0;
    for (int i = lo; i <= hi; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (item->flags & W32_MF_SEPARATOR) continue;
        item->flags |= W32_MFT_RADIOCHECK;
        if (i == target)
            item->flags |= W32_MF_CHECKED;
        else
            item->flags &= ~W32_MF_CHECKED;
    }
    w32_menu_refresh_open();
    return 1;
}
#define W32_GMDI_GOINTOPOPUPS 0x0001u
#define W32_GMDI_USEDISABLED 0x0002u
static W32_API w32_u32 w32_GetMenuDefaultItem(void* menu, w32_u32 by_pos,
                                              w32_u32 flags) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0xFFFFFFFFu;
    int count = w32_menu_item_count(index);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (!(item->flags & W32_MFS_DEFAULT)) continue;
        if (!w32_menu_item_enabled(item) &&
            !(flags & W32_GMDI_USEDISABLED))
            return 0xFFFFFFFFu;
        if (item->submenu >= 0 && (flags & W32_GMDI_GOINTOPOPUPS))
            return w32_GetMenuDefaultItem(
                w32_hmenu_of(item->submenu), by_pos, flags);
        return by_pos ? (w32_u32)i : (w32_u32)item->id;
    }
    return 0xFFFFFFFFu;
}
static W32_API int w32_SetMenuDefaultItem(void* menu, w32_u32 item_pos,
                                          w32_u32 by_pos) {
    int index = w32_menu_index_of(menu);
    if (index < 0) return 0;
    int count = w32_menu_item_count(index);
    int target = -1;
    if (item_pos != 0xFFFFFFFFu) {
        for (int i = 0; i < count; ++i) {
            int at = w32_menu_item_at(index, i);
            if (at < 0) continue;
            if (by_pos ? (i == (int)item_pos)
                       : (w32_menu_items[at].submenu < 0 &&
                          w32_menu_items[at].id == item_pos))
                target = at;
        }
        if (target < 0) return 0; // nothing changed
    }
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at >= 0) w32_menu_items[at].flags &= ~W32_MFS_DEFAULT;
    }
    if (target >= 0) w32_menu_items[target].flags |= W32_MFS_DEFAULT;
    w32_menu_refresh_open();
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
#define W32_MIM_APPLYTOSUBMENUS 0x80000000u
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
    if (info->mask & W32_MIM_MAXHEIGHT)
        info->max_height = w32_menus[index].max_height;
    return 1;
}
static void w32_menu_apply_menu_info(int index,
                                     const struct W32MenuInfo* info,
                                     int depth) {
    if (index < 0 || !w32_menus[index].used ||
        depth > W32_MENU_MAX_DEPTH)
        return;
    if (info->mask & W32_MIM_STYLE) w32_menus[index].style = info->style;
    if (info->mask & W32_MIM_BACKGROUND)
        w32_menus[index].bg_brush = info->bg_brush;
    if (info->mask & W32_MIM_HELPID)
        w32_menus[index].help_id = info->help_id;
    if (info->mask & W32_MIM_MENUDATA)
        w32_menus[index].menu_data = info->menu_data;
    if (info->mask & W32_MIM_MAXHEIGHT)
        w32_menus[index].max_height = info->max_height;
    if (!(info->mask & W32_MIM_APPLYTOSUBMENUS)) return;
    int count = w32_menu_item_count(index);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(index, i);
        if (at >= 0 && w32_menu_items[at].submenu >= 0)
            w32_menu_apply_menu_info(w32_menu_items[at].submenu, info,
                                     depth + 1);
    }
}
static W32_API int w32_SetMenuInfo(void* menu,
                                   const struct W32MenuInfo* info) {
    int index = w32_menu_index_of(menu);
    if (index < 0 || !info ||
        info->cb_size != sizeof(struct W32MenuInfo)) {
        w32_last_error = 87;
        return 0;
    }
    w32_menu_apply_menu_info(index, info, 0);
    w32_menu_refresh_open();
    return 1;
}
// Resource menus are parsed in win32_notepad.h (RT_MENU), with a
// built-in fallback menu for MUI-only programs.
static W32_API void* w32_LoadMenuW(void* instance,
                                   const unsigned short* name);
static W32_API void* w32_LoadMenuA(void* instance, const char* name) {
    if ((unsigned long)name < 0x10000)
        return w32_LoadMenuW(instance, (const unsigned short*)name);
    unsigned short wide[64];
    w32_copy_to_wstr(wide, 64, name);
    return w32_LoadMenuW(instance, wide);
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
// Dialog template parsing lives in win32_notepad.h.
static int w32_end_dialog_impl(void* hwnd, long result);
static W32_API void* w32_CreateDialogParamW(void* instance,
                                    const unsigned short* name,
                                    void* parent, void* proc,
                                    long init_param);
static W32_API long w32_DialogBoxParamW(void* instance,
                                const unsigned short* name, void* parent,
                                void* proc, long init_param);
static W32_API int w32_EndDialog(void* hwnd, w32_i64 result) {
    return w32_end_dialog_impl(hwnd, (long)result);
}
static W32_API void* w32_CreateDialogParamA(void* instance,
                                            const char* templ, void* parent,
                                            void* proc, w32_i64 param) {
    if ((unsigned long)templ < 0x10000)
        return w32_CreateDialogParamW(
            instance, (const unsigned short*)templ, parent, proc,
            (long)param);
    unsigned short wide[64];
    w32_copy_to_wstr(wide, 64, templ);
    return w32_CreateDialogParamW(instance, wide, parent, proc,
                                  (long)param);
}
static W32_API w32_i64 w32_DialogBoxParamA(void* instance,
                                           const char* templ, void* parent,
                                           void* proc, w32_i64 param) {
    if ((unsigned long)templ < 0x10000)
        return w32_DialogBoxParamW(instance,
                                   (const unsigned short*)templ, parent,
                                   proc, (long)param);
    unsigned short wide[64];
    w32_copy_to_wstr(wide, 64, templ);
    return w32_DialogBoxParamW(instance, wide, parent, proc,
                               (long)param);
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
// Clipboard: CF_TEXT (1) and CF_UNICODETEXT (13) share the UTF-8
// store in win32_render.h; handles are the allocation itself, as
// with GlobalAlloc in this runtime. Returned buffers are owned by
// the clipboard and stay valid until the next set/empty.
static char w32_clipboard_out[8192];
static unsigned short w32_clipboard_out_w[8192];
static W32_API void* w32_GetClipboardData(w32_u32 format) {
    if (!w32_clipboard_has_text) return (void*)0;
    if (format == 13) { // CF_UNICODETEXT
        w32_copy_to_wstr(w32_clipboard_out_w,
                         (int)(sizeof(w32_clipboard_out_w) / 2),
                         w32_clipboard_text);
        return w32_clipboard_out_w;
    }
    if (format == 1 || format == 7) { // CF_TEXT / CF_OEMTEXT
        w32_copy_str(w32_clipboard_out, sizeof(w32_clipboard_out),
                     w32_clipboard_text);
        return w32_clipboard_out;
    }
    return (void*)0;
}
static W32_API int w32_OpenClipboard(void* hwnd) {
    (void)hwnd;
    w32_clipboard_open = 1;
    return 1;
}
static W32_API int w32_CloseClipboard(void) {
    w32_clipboard_open = 0;
    return 1;
}
static W32_API int w32_EmptyClipboard(void) {
    w32_clipboard_set((const char*)0, 0);
    return 1;
}
static W32_API void* w32_SetClipboardData(w32_u32 format, void* data) {
    if (!data) return (void*)0;
    if (format == 13) {
        char buf[8192];
        w32_copy_wstr(buf, (int)sizeof(buf),
                      (const unsigned short*)data);
        w32_clipboard_set(buf, -1);
        return data;
    }
    if (format == 1 || format == 7) {
        w32_clipboard_set((const char*)data, -1);
        return data;
    }
    return (void*)0;
}
static W32_API w32_u32 w32_GetDoubleClickTime(void) { return 500; }
static W32_API int w32_SystemParametersInfoW(w32_u32 action, w32_u32 param,
                                     void* value, w32_u32 ini);
static W32_API int w32_SystemParametersInfoA(w32_u32 action, w32_u32 param,
                                             void* value, w32_u32 ini) {
    // Same answers as the W form. The old A form returned success
    // without writing anything for most actions, leaving callers
    // reading uninitialised buffers.
    if (action == 0x0073) { // SPI_GETDESKWALLPAPER (ANSI string)
        if (!value || param == 0) {
            w32_last_error = 87;
            return 0;
        }
        ((char*)value)[0] = '\0'; // no wallpaper file; see W form
        return 1;
    }
    return w32_SystemParametersInfoW(action, param, value, ini);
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
        char tmp[512];
        int tlen = 0;
        unsigned long value = argi < arg_count ? args[argi] : 0;
        if (conv == 's') {
            const char* s = (const char*)value;
            if (!s) s = "(null)";
            while (s[tlen] && tlen < 510 &&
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
    // The format is UTF-8 between the conversions, so Japanese
    // text survives instead of becoming one '?' per code unit.
    // In wsprintfW (and MSVC wide printf) %s/%ls take a wide
    // string and %S/%hs a narrow one; reading %s as narrow
    // truncated "TaskBar" to "T", which broke Explorer's theme
    // class names ("TaskBar::TaskBar" became "T::T"). Convert
    // wide string arguments to UTF-8 first and normalise the
    // specifiers for the narrow formatter. '*' widths are
    // folded into the format so argument slots stay aligned.
    w32_copy_wstr(narrow_fmt, sizeof(narrow_fmt), fmt);
    static char converted[8][512];
    unsigned long new_args[16];
    char fixed_fmt[512];
    int fi = 0, argi = 0, new_argc = 0, conv_used = 0;
    for (int i = 0; narrow_fmt[i] && fi + 1 < (int)sizeof(fixed_fmt);
         ++i) {
        if (narrow_fmt[i] != '%') {
            fixed_fmt[fi++] = narrow_fmt[i];
            continue;
        }
        int spec_start = i;
        ++i;
        if (narrow_fmt[i] == '%') {
            fixed_fmt[fi++] = '%';
            fixed_fmt[fi++] = '%';
            continue;
        }
        // flags
        while (narrow_fmt[i] == '0' || narrow_fmt[i] == '-' ||
               narrow_fmt[i] == '+' || narrow_fmt[i] == ' ' ||
               narrow_fmt[i] == '#')
            ++i;
        int star_width = 0, star_precision = 0;
        if (narrow_fmt[i] == '*') { star_width = 1; ++i; }
        while (narrow_fmt[i] >= '0' && narrow_fmt[i] <= '9') ++i;
        if (narrow_fmt[i] == '.') {
            ++i;
            if (narrow_fmt[i] == '*') { star_precision = 1; ++i; }
            while (narrow_fmt[i] >= '0' && narrow_fmt[i] <= '9') ++i;
        }
        int length_l = 0, length_h = 0;
        while (narrow_fmt[i] == 'l' || narrow_fmt[i] == 'h' ||
               narrow_fmt[i] == 'I' || narrow_fmt[i] == '6' ||
               narrow_fmt[i] == '4' || narrow_fmt[i] == '3' ||
               narrow_fmt[i] == '2' || narrow_fmt[i] == 'w') {
            if (narrow_fmt[i] == 'l' || narrow_fmt[i] == 'w')
                length_l = 1;
            if (narrow_fmt[i] == 'h') length_h = 1;
            ++i;
        }
        char conv = narrow_fmt[i];
        if (!conv) break;
        // Copy the spec, folding '*' values in as numbers.
        int stars = star_width + star_precision;
        for (int k = spec_start; k <= i && fi + 1 < (int)sizeof(fixed_fmt);
             ++k) {
            if (narrow_fmt[k] == '*') {
                int v = argi < arg_count ? (int)args[argi] : 0;
                ++argi;
                if (v < 0) v = 0;
                char num[12];
                int n = 0;
                if (v == 0) num[n++] = '0';
                char rev[12];
                int r = 0;
                while (v > 0) { rev[r++] = (char)('0' + v % 10); v /= 10; }
                while (r > 0) num[n++] = rev[--r];
                for (int m = 0; m < n && fi + 1 < (int)sizeof(fixed_fmt);
                     ++m)
                    fixed_fmt[fi++] = num[m];
            } else if (k == i && (conv == 'S' ||
                                  (conv == 's' && length_h))) {
                fixed_fmt[fi++] = 's'; // narrow string for formatter
            } else if (k == i && conv == 'C') {
                fixed_fmt[fi++] = 'c';
            } else {
                fixed_fmt[fi++] = narrow_fmt[k];
            }
        }
        (void)stars;
        unsigned long value = argi < arg_count ? args[argi] : 0;
        ++argi;
        int wide_string =
            (conv == 's' && !length_h) || (conv == 'S' && length_l);
        if (wide_string && value && conv_used < 8) {
            w32_copy_wstr(converted[conv_used],
                          sizeof(converted[conv_used]),
                          (const unsigned short*)value);
            value = (unsigned long)converted[conv_used++];
        } else if ((conv == 'c' && !length_h) ||
                   (conv == 'C' && length_l)) {
            // Wide character: encode as UTF-8 and print as %s
            // when it does not fit in one byte.
            if (value > 127 && conv_used < 8) {
                unsigned short one[2] = {(unsigned short)value, 0};
                w32_copy_wstr(converted[conv_used],
                              sizeof(converted[conv_used]), one);
                value = (unsigned long)converted[conv_used++];
                fixed_fmt[fi - 1] = 's';
            }
        }
        if (new_argc < 16) new_args[new_argc++] = value;
    }
    fixed_fmt[fi] = '\0';
    w32_format_into(narrow_out, sizeof(narrow_out), fixed_fmt,
                    new_args, new_argc);
    return w32_copy_to_wstr(dst, 1024, narrow_out);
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
