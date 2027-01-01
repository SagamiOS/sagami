#pragma once
// Win32 runtime: window model and rendering.
//
// The desktop gives this client one raw-chrome frame, so the frame
// is a small virtual desktop: every visible top-level window is
// composited into it in Z-order at its screen coordinates, each
// with a Windows 7 Aero style frame (glass caption, caption
// buttons, rounded corners with real alpha). Minimized windows
// leave the composite and appear as buttons in a taskbar strip at
// the bottom of the frame, which is how they are restored. The
// client area and the child controls are drawn from the actual
// window objects the PE program created through CreateWindowEx;
// WM_PAINT drawing by the program itself lands between the
// background and the controls, the same stacking Windows uses.

#include "../../lib/sagami_font.h"
#include "../../lib/sagami_window.h"

typedef unsigned short w32_u16;
typedef unsigned int w32_u32;
typedef unsigned long long w32_u64;
typedef long long w32_i64;

#define W32_MAX_WINDOWS 256
#define W32_MAX_CLASSES 128
#define W32_BORDER 10
#define W32_CAPTION 38
// Frame cap is the desktop client limit, not a screen size: on a
// larger real display a maximized window fills this much, and on a
// smaller one the desktop scales the frame down (pointer input is
// scaled back), so nothing here assumes a particular resolution.
#define W32_FRAME_MAX_W 1280
#define W32_FRAME_MAX_H 800
// Logical screen the top-level windows live on, probed from the
// display mode when available (w32_probe_screen) and falling back
// to a conservative default. The submitted frame is sized to the
// windows on it (see w32_refit_frame), so a single window still
// submits a frame of exactly its own size.
#define W32_SCREEN_DEFAULT_W 1024
#define W32_SCREEN_DEFAULT_H 720
#define W32_TASKBAR_H 36
#define W32_MIN_WINDOW_W 240
#define W32_MIN_WINDOW_H 160
#define W32_MENUBAR_H 24
#define W32_MENU_ITEM_H 24
#define W32_MENU_SEP_H 9
#define W32_MAX_MENUS 64
#define W32_MAX_MENU_ITEMS 256
#define W32_MENU_MAX_DEPTH 8
// MF_* / MFT_* / MFS_* item flags (standard Win32 values).
#define W32_MF_GRAYED 0x0001u
#define W32_MF_DISABLED 0x0002u
#define W32_MF_BITMAP 0x0004u
#define W32_MF_CHECKED 0x0008u
#define W32_MF_POPUP 0x0010u
#define W32_MF_MENUBARBREAK 0x0020u
#define W32_MF_MENUBREAK 0x0040u
#define W32_MF_HILITE 0x0080u
#define W32_MF_OWNERDRAW 0x0100u
#define W32_MFT_RADIOCHECK 0x0200u
#define W32_MF_SEPARATOR 0x0800u
#define W32_MFS_DEFAULT 0x1000u
#define W32_MF_BYPOSITION 0x0400u
#define W32_MFT_RIGHTORDER 0x2000u
#define W32_MFT_RIGHTJUSTIFY 0x4000u
// MFT_* type bits vs MFS_* state bits in MENUITEMINFO. Keeping
// them apart matters: setting the type must not clear the state.
#define W32_MFT_MASK                                                       \
    (W32_MF_BITMAP | W32_MF_MENUBARBREAK | W32_MF_MENUBREAK |              \
     W32_MF_OWNERDRAW | W32_MFT_RADIOCHECK | W32_MF_SEPARATOR |            \
     W32_MFT_RIGHTORDER | W32_MFT_RIGHTJUSTIFY)
#define W32_MFS_MASK                                                       \
    (W32_MF_GRAYED | W32_MF_DISABLED | W32_MF_CHECKED | W32_MF_HILITE |    \
     W32_MFS_DEFAULT)
// MENUINFO dwStyle (MNS_*) bits the renderer honours.
#define W32_MNS_NOCHECK 0x80000000u
#define W32_MNS_CHECKORBMP 0x08000000u
// Menu metrics are fixed at 96 DPI, matching GetDeviceCaps
// (LOGPIXELSX/Y = 96): there is no per-monitor DPI in this
// runtime yet, so nothing is scaled and nothing pretends to be.
#define W32_MENU_DPI 96
// SagamiOS extension (not a Windows flag): item stays in the menu
// but is skipped by layout, hit-testing and keyboard navigation.
#define W32_MENU_HIDDEN 0x00010000u

enum W32ControlKind {
    W32_CTRL_NONE = 0,
    W32_CTRL_BUTTON,
    W32_CTRL_STATIC,
    W32_CTRL_EDIT,
    W32_CTRL_LISTBOX,
    W32_CTRL_COMBOBOX,
    W32_CTRL_SCROLLBAR,
    W32_CTRL_GROUPBOX,
    W32_CTRL_STATUSBAR,
    W32_CTRL_LISTVIEW,
    W32_CTRL_TREEVIEW,
    W32_CTRL_TABCONTROL,
    W32_CTRL_HEADER,
    W32_CTRL_PROGRESS,
    W32_CTRL_TRACKBAR,
    W32_CTRL_TOOLBAR,
    W32_CTRL_REBAR,
    W32_CTRL_TOOLTIP,
    W32_CTRL_PAGER,
};

struct W32Window {
    int used;
    int parent; // window index or -1 (top-level)
    int owner;  // owning top-level index or -1
    int z;      // Z-order among siblings; larger is in front
    int topmost;
    int band; // ZBID_* z-band (1 = ZBID_DESKTOP, the normal band)
    int is_desktop;
    int message_only;
    int minimized;
    int maximized;
    int minimized_from_maximized;
    int restore_x, restore_y, restore_w, restore_h; // normal rect
    int has_painted; // WM_PAINT has been delivered at least once
    char class_name[64];
    char title[128];
    // Control text. Sized for a Notepad-class document, not just a
    // label: EDIT controls hold the whole file text here.
    char text[8192];
    w32_u32 style;
    w32_u32 ex_style;
    int x, y, w, h; // top-level: whole window; child: client coords
    int visible;
    int enabled;
    void* wndproc;
    // comctl32 subclass chain (SetWindowSubclass): most recent
    // entry runs first, DefSubclassProc walks to the next entry
    // and finally to wndproc / the predefined control procedure.
    struct { void* proc; unsigned long id; unsigned long ref; }
        subclass[4];
    int subclass_count;
    int subclass_level; // dispatch depth, -1 outside dispatch
    w32_i64 user_data;
    w32_i64 id;
    void* menu;
    int menu_bar_h; // last bar height the app was told about
    int control_kind;
    int checked;
    int needs_paint;
    int scroll_pos, scroll_min, scroll_max, scroll_page;
    int list_count;
    int list_sel;
    char list_items[24][64];
    int edit_caret;
    int edit_sel_start; // EDIT selection (character offsets)
    int edit_sel_end;
    int edit_modified;  // EM_GETMODIFY / EM_SETMODIFY
    int edit_limit;     // EM_SETLIMITTEXT (0 = capacity)
    int edit_scroll_line; // first visible line (multiline EDIT)
    int edit_scroll_x;    // horizontal scroll px (single-line EDIT)
    // Font set through WM_SETFONT (0 height = system default 15).
    // The handle is kept so WM_GETFONT returns what was set; the
    // metrics are copied so deleting the HFONT cannot dangle.
    void* font_handle;
    int font_height;
    int font_weight;
    int font_italic;
    int font_underline;
    // cbWndExtra bytes: framework window procedures store their
    // object pointer at offset 0 during WM_NCCREATE and read it
    // back on every later message. Zero-initialised at creation,
    // as on Windows. 64 bytes covers DLGWINDOWEXTRA (30) and
    // the usual one/two-pointer classes.
    unsigned char extra[64];
};

struct W32Class {
    int used;
    char name[64];
    void* proc;
    w32_u32 style;
    w32_u64 bg_brush;
    void* icon;
    void* cursor;
    unsigned long menu_name; // lpszMenuName (resource id or name ptr)
    int cls_extra;           // cbClsExtra
    int wnd_extra;           // cbWndExtra
    unsigned char extra[64]; // class extra bytes
};

static struct W32Window w32_windows[W32_MAX_WINDOWS];
// Status bar part right-edges per window (SB_SETPARTS).
static int w32_status_edges[W32_MAX_WINDOWS][8];
// Common-control column titles / tree levels, per window slot.
static char w32_cc_columns[W32_MAX_WINDOWS][8][32];
static int w32_cc_col_count[W32_MAX_WINDOWS];
static int w32_cc_level[W32_MAX_WINDOWS][24];
static int w32_cc_state[W32_MAX_WINDOWS][24];
// ReBar bands: child window index and band width per band slot.
static int w32_rebar_child[W32_MAX_WINDOWS][24];
static int w32_rebar_cx[W32_MAX_WINDOWS][24];
// Toolbar buttons (TBBUTTON state). Strings added with
// TB_ADDSTRING stay in list_items; buttons keep their own copy
// of the resolved label so rendering and TB_GETBUTTON do not
// depend on string-table lifetime.
#define W32_TB_MAX_BUTTONS 24
struct W32ToolbarButton {
    int image;
    int id;
    unsigned char state;
    unsigned char style;
    unsigned long data;
    long string_value;
    void* icon; // notification-area icon handle, if any
    char text[64];
};
static struct W32ToolbarButton
    w32_toolbar_buttons[W32_MAX_WINDOWS][W32_TB_MAX_BUTTONS];
static int w32_toolbar_count[W32_MAX_WINDOWS];
static int w32_toolbar_button_w[W32_MAX_WINDOWS];
static int w32_toolbar_button_h[W32_MAX_WINDOWS];
static int w32_toolbar_bitmap_w[W32_MAX_WINDOWS];
static int w32_toolbar_bitmap_h[W32_MAX_WINDOWS];
static int w32_toolbar_struct_size[W32_MAX_WINDOWS];
static void* w32_toolbar_image_list[W32_MAX_WINDOWS];
static void* w32_toolbar_hot_image_list[W32_MAX_WINDOWS];
static void* w32_toolbar_disabled_image_list[W32_MAX_WINDOWS];
static int w32_toolbar_pad_x[W32_MAX_WINDOWS];
static int w32_toolbar_pad_y[W32_MAX_WINDOWS];
static int w32_toolbar_extended_style[W32_MAX_WINDOWS];
static int w32_toolbar_hot_item[W32_MAX_WINDOWS];
static int w32_toolbar_rows[W32_MAX_WINDOWS];
static int w32_toolbar_indent[W32_MAX_WINDOWS];
static int w32_toolbar_max_text_rows[W32_MAX_WINDOWS];
static int w32_toolbar_list_gap[W32_MAX_WINDOWS];
static int w32_toolbar_min_width[W32_MAX_WINDOWS];
static int w32_toolbar_max_width[W32_MAX_WINDOWS];
static void* w32_toolbar_parent[W32_MAX_WINDOWS];
static void* w32_toolbar_tooltips[W32_MAX_WINDOWS];
static void* w32_toolbar_pressed_image_list[W32_MAX_WINDOWS];
static struct W32Class w32_classes[W32_MAX_CLASSES];

// Menus. HMENU values are 0x6000 + index + 1. Items keep a
// sequence number so display order survives insert/delete; the
// runtime reset clears `used` on the item table (win32_pe.h).
struct W32Menu {
    int used;
    int is_popup;
    w32_u32 style;      // MENUINFO dwStyle (MNS_*)
    void* bg_brush;     // MENUINFO hbrBack (solid brushes painted)
    w32_u32 help_id;    // MENUINFO dwContextHelpID
    w32_u64 menu_data;  // MENUINFO dwMenuData
    w32_u32 max_height; // MENUINFO cyMax (recorded; no scrolling yet)
};
#define W32_MENU_ICON 16
#define W32_MENU_TEXT_CAP 128
struct W32MenuItem {
    int used;
    int menu;    // owning menu index
    int seq;     // position within that menu
    int submenu; // menu index or -1
    w32_u32 flags;
    w32_u64 id;
    w32_u64 data;       // MENUITEMINFO dwItemData
    void* bitmap;       // hbmpItem / MF_BITMAP handle, if any
    void* bmp_checked;  // hbmpChecked handle, if any
    void* bmp_unchecked; // hbmpUnchecked handle, if any
    // 16x16 copies of the bitmaps above, taken when they are set
    // so rendering never dereferences a deleted bitmap. Pixels
    // are frame pixels (0xAARRGGBB), the same format GDI bitmap
    // storage uses; they are NOT COLORREFs (0x00BBGGRR).
    int has_icon;
    int has_check_icon;
    int has_uncheck_icon;
    int icon_w, icon_h; // original bitmap size (MF_BITMAP layout)
    w32_u32 icon[W32_MENU_ICON * W32_MENU_ICON];
    w32_u32 check_icon[W32_MENU_ICON * W32_MENU_ICON];
    w32_u32 uncheck_icon[W32_MENU_ICON * W32_MENU_ICON];
    int measure_w, measure_h; // WM_MEASUREITEM result (owner-draw)
    int measure_valid;
    // Label bytes: W APIs are stored as UTF-8 so Japanese text
    // round-trips through the W getters; A APIs keep the caller's
    // bytes (Shift_JIS on a Japanese system) untouched.
    char text[W32_MENU_TEXT_CAP];
};
static struct W32Menu w32_menus[W32_MAX_MENUS];
static struct W32MenuItem w32_menu_items[W32_MAX_MENU_ITEMS];
// Open popup chain (menu bar popup and its submenus, or a
// TrackPopupMenu popup). One chain at a time, like Windows.
struct W32MenuLevel {
    int menu;
    int x, y, w, h;
    int hover; // item position or -1
};
static struct W32MenuLevel w32_menu_levels[W32_MENU_MAX_DEPTH];
static int w32_menu_depth;        // open levels, 0 = closed
static int w32_menu_owner = -1;   // window index receiving commands
static int w32_menu_bar_pos = -1; // open bar item, -1 = tracked popup
static int w32_menu_hover_bar_window = -1;
static int w32_menu_hover_bar_pos = -1;
static int w32_menu_press = 0;    // button went down inside the menu
static int w32_menu_track = 0;    // TrackPopupMenu modal loop active
static int w32_menu_track_return = 0; // TPM_RETURNCMD
static int w32_menu_track_done = 0;
static int w32_menu_track_result = 0;
static w32_u32 w32_menu_track_flags = 0; // TPM_* of the tracked popup
static int w32_menu_kbd_bar = -1; // keyboard-focused bar item or -1
static int w32_menu_loop_active = 0; // WM_ENTERMENULOOP delivered
struct W32Canvas;
// Owner-draw delivery and the MENUINFO background brush live in
// win32_misc.h (after the message/DC layer); layout and drawing
// here call them through these prototypes.
static void w32_menu_measure_item(struct W32MenuItem* item);
static void w32_menu_draw_ownerdraw(struct W32Canvas* c,
                                    struct W32MenuItem* item, int x,
                                    int y, int w, int h, int selected);
static int w32_menu_bg_color(int menu, w32_u32* color);

static int w32_menu_index_of(void* hmenu) {
    w32_u64 v = (w32_u64)(unsigned long)hmenu;
    if (v <= 0x6000 || v > 0x6000 + W32_MAX_MENUS) return -1;
    int index = (int)v - 0x6001;
    return w32_menus[index].used ? index : -1;
}
static void* w32_hmenu_of(int index) {
    return (void*)(unsigned long)(0x6001 + index);
}
static int w32_menu_item_count(int menu) {
    int count = 0;
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i)
        if (w32_menu_items[i].used && w32_menu_items[i].menu == menu)
            ++count;
    return count;
}
// Item table index at display position `pos`, or -1.
static int w32_menu_item_at(int menu, int pos) {
    for (int i = 0; i < W32_MAX_MENU_ITEMS; ++i) {
        struct W32MenuItem* item = &w32_menu_items[i];
        if (item->used && item->menu == menu && item->seq == pos)
            return i;
    }
    return -1;
}
static int w32_menu_item_enabled(struct W32MenuItem* item) {
    return item && !(item->flags & (W32_MF_GRAYED | W32_MF_DISABLED));
}
static int w32_menu_item_visible(struct W32MenuItem* item) {
    return item && !(item->flags & W32_MENU_HIDDEN);
}
// Height the menu bar takes from the client area (0 = no bar).
static int w32_menu_bar_height(struct W32Window* win) {
    if (!win || win->parent >= 0) return 0;
    int menu = w32_menu_index_of(win->menu);
    if (menu < 0 || w32_menu_item_count(menu) == 0) return 0;
    return W32_MENUBAR_H;
}
static void w32_menu_close(void) {
    w32_menu_depth = 0;
    w32_menu_bar_pos = -1;
    w32_menu_press = 0;
    w32_menu_kbd_bar = -1;
}
static sagami_window_t w32_frame;
static int w32_frame_open;
static int w32_top_index = -1;   // active (foreground) top-level
static int w32_focus_index = -1;
static int w32_z_counter;
static int w32_hover_caption = -1; // 0 min, 1 max, 2 close
static int w32_hover_caption_window = -1;
static int w32_press_caption = -1;
static int w32_press_caption_window = -1;
static int w32_hover_taskbar = -1; // minimized window index
static int w32_press_taskbar = -1;
static int w32_screen_w = W32_SCREEN_DEFAULT_W;
static int w32_screen_h = W32_SCREEN_DEFAULT_H;
static int w32_screen_probed;
static int w32_hover_control = -1;
static int w32_press_control = -1;
static int w32_mouse_x, w32_mouse_y, w32_mouse_buttons;
// Application caret (CreateCaret): one per thread, like Windows.
// EDIT controls draw their own insertion caret; this is for
// windows that manage a caret themselves.
static int w32_caret_window = -1;
static int w32_caret_x, w32_caret_y;
static int w32_caret_w = 1, w32_caret_h = 16;
static int w32_caret_shown;   // ShowCaret/HideCaret nesting count
static int w32_caret_blink_ms = 530; // Windows default
static long w32_caret_epoch_ms;      // last activity: blink phase 0
static int w32_edit_drag_window = -1; // EDIT drag-selection owner
static int w32_edit_drag_anchor;      // selection anchor offset
static void w32_caret_touch(void) {
    w32_caret_epoch_ms = sagami_clock_ms();
}
static int w32_caret_blink_visible(void) {
    if (w32_caret_blink_ms <= 0) return 1;
    long phase = (sagami_clock_ms() - w32_caret_epoch_ms) /
                 w32_caret_blink_ms;
    return (phase & 1) == 0;
}
// Modifier state for GetKeyState: the desktop delivers press-only
// key events, so a Ctrl+letter event marks Control down until the
// next plain key event (enough for TranslateAccelerator, which
// runs right after the WM_KEYDOWN is retrieved).
static int w32_key_control_down, w32_key_shift_down, w32_key_alt_down;
static w32_u32 w32_last_error;
static int w32_quit;
static int w32_quit_code;
static void* w32_image_base;
static w32_u32 w32_image_size; // SizeOfImage of the running PE
// Set by the DXGI/D3D11 layer (win32_dx.h): blits presented
// swap-chain buffers over their windows during compositing, so a
// repaint does not erase DirectX content.
static void (*w32_dx_composite_hook)(void);
// Set by the Windows.UI.Composition layer (win32_winui.h):
// composites visual trees over their target windows.
static void (*w32_winui_composite_hook)(void);
static char w32_cmdline[256];
static char w32_exe_path[128];

// Message queue (ring).
struct W32Msg {
    int hwnd_index;
    w32_u32 message;
    w32_u64 wparam;
    w32_i64 lparam;
    w32_u32 time;
    int pt_x, pt_y;
};
#define W32_MSG_CAP 128
static struct W32Msg w32_queue[W32_MSG_CAP];
static int w32_queue_head, w32_queue_tail;

static int w32_strlen(const char* s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}
static int w32_streq_ci(const char* a, const char* b) {
    if (!a || !b) return 0;
    int i = 0;
    while (a[i] && b[i]) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
        ++i;
    }
    return a[i] == b[i];
}
// Length in bytes of the UTF-8 sequence at `s` (bounded by
// `avail`), or 0 when it is not a valid sequence. Overlong forms
// and surrogates are rejected so stored text stays well-formed.
static int w32_utf8_seq_len(const unsigned char* s, int avail) {
    if (avail <= 0 || s[0] < 0xC2) return 0;
    int len = s[0] < 0xE0 ? 2 : s[0] < 0xF0 ? 3 : s[0] < 0xF5 ? 4 : 0;
    if (!len || len > avail) return 0;
    for (int i = 1; i < len; ++i)
        if ((s[i] & 0xC0) != 0x80) return 0;
    if (len == 3 && s[0] == 0xE0 && s[1] < 0xA0) return 0;
    if (len == 3 && s[0] == 0xED && s[1] >= 0xA0) return 0;
    if (len == 4 && s[0] == 0xF0 && s[1] < 0x90) return 0;
    if (len == 4 && s[0] == 0xF4 && s[1] >= 0x90) return 0;
    return len;
}
static w32_u32 w32_utf8_decode(const unsigned char* s, int len) {
    if (len < 2 || len > 4) return '?';
    w32_u32 cp = s[0] & (0x7F >> len);
    for (int i = 1; i < len; ++i) cp = (cp << 6) | (s[i] & 0x3F);
    return cp;
}
// Bytes of one display character at text[i]: a UTF-8 sequence, a
// Shift_JIS double-byte character, or a single byte. Kana and
// fullwidth forms have real glyphs; other non-ASCII characters
// draw as one '?' (not one per byte) while the stored bytes stay
// intact.
static int w32_text_char_len(const char* text, int i, int avail) {
    unsigned char c = (unsigned char)text[i];
    if (c < 0x80 || avail <= 1) return 1;
    int len = w32_utf8_seq_len((const unsigned char*)text + i, avail);
    if (len) return len;
    unsigned char trail = (unsigned char)text[i + 1];
    int sjis_lead = (c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC);
    int sjis_trail = (trail >= 0x40 && trail <= 0x7E) ||
                     (trail >= 0x80 && trail <= 0xFC);
    return sjis_lead && sjis_trail ? 2 : 1;
}
static w32_u32 w32_text_codepoint(const char* text, int i, int len) {
    unsigned char c = (unsigned char)text[i];
    if (c < 0x80) return c;
    if (len >= 2 &&
        w32_utf8_seq_len((const unsigned char*)text + i, len) == len)
        return w32_utf8_decode((const unsigned char*)text + i, len);
    return '?'; // Shift_JIS bytes: stored intact, shown as '?'
}
static void w32_copy_str(char* dst, int cap, const char* src) {
    int i = 0;
    if (!src) src = "";
    if (cap <= 0) return;
    while (i + 1 < cap && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    // Do not leave half a UTF-8 sequence at the truncation point.
    if (src[i]) {
        int j = i;
        while (j > 0 && ((unsigned char)dst[j - 1] & 0xC0) == 0x80) --j;
        if (j > 0 && (unsigned char)dst[j - 1] >= 0xC2 &&
            !w32_utf8_seq_len((const unsigned char*)dst + j - 1,
                              i - (j - 1)))
            i = j - 1;
    }
    dst[i] = '\0';
}
// UTF-16 to UTF-8. Non-ASCII text is preserved (Japanese labels
// round-trip through the W getters) even though the frame font
// can only show '?' for it. Surrogate pairs are combined; a lone
// surrogate becomes '?'. Truncation never splits a sequence.
static void w32_copy_wstr(char* dst, int cap,
                          const unsigned short* src) {
    int out = 0;
    if (cap <= 0) return;
    if (!src || (unsigned long)src < 0x10000) {
        // NULL or an atom (MAKEINTRESOURCE) where a string was
        // expected: not a readable wide string.
        dst[0] = '\0';
        return;
    }
    for (int i = 0; src[i]; ++i) {
        w32_u32 cp = src[i];
        if (cp >= 0xD800 && cp <= 0xDBFF && src[i + 1] >= 0xDC00 &&
            src[i + 1] <= 0xDFFF) {
            cp = 0x10000 + ((cp - 0xD800) << 10) + (src[i + 1] - 0xDC00);
            ++i;
        } else if (cp >= 0xD800 && cp <= 0xDFFF) {
            cp = '?';
        }
        char enc[4];
        int len;
        if (cp < 0x80) {
            enc[0] = (char)cp;
            len = 1;
        } else if (cp < 0x800) {
            enc[0] = (char)(0xC0 | (cp >> 6));
            enc[1] = (char)(0x80 | (cp & 0x3F));
            len = 2;
        } else if (cp < 0x10000) {
            enc[0] = (char)(0xE0 | (cp >> 12));
            enc[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            enc[2] = (char)(0x80 | (cp & 0x3F));
            len = 3;
        } else {
            enc[0] = (char)(0xF0 | (cp >> 18));
            enc[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            enc[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            enc[3] = (char)(0x80 | (cp & 0x3F));
            len = 4;
        }
        if (out + len + 1 > cap) break;
        for (int k = 0; k < len; ++k) dst[out++] = enc[k];
    }
    dst[out] = '\0';
}
// UTF-8 (or plain ASCII) to UTF-16. Returns the full length in
// code units, copying what fits without splitting a surrogate
// pair. Bytes that are not valid UTF-8 (e.g. Shift_JIS stored
// through an A API) become '?' per byte: there is no code-page
// table in this runtime, and inventing one would be worse.
static int w32_copy_to_wstr(unsigned short* dst, int cap,
                            const char* src) {
    int total = 0, out = 0;
    if (!src) src = "";
    int avail = w32_strlen(src);
    for (int i = 0; src[i];) {
        unsigned char c = (unsigned char)src[i];
        w32_u32 cp;
        int len = c < 0x80 ? 1
                           : w32_utf8_seq_len(
                                 (const unsigned char*)src + i,
                                 avail - i);
        if (c < 0x80) {
            cp = c;
        } else if (len) {
            cp = w32_utf8_decode((const unsigned char*)src + i, len);
        } else {
            cp = '?';
            len = 1;
        }
        i += len;
        int units = cp >= 0x10000 ? 2 : 1;
        if (dst && out + units + 1 <= cap) {
            if (units == 2) {
                cp -= 0x10000;
                dst[out++] = (unsigned short)(0xD800 + (cp >> 10));
                dst[out++] = (unsigned short)(0xDC00 + (cp & 0x3FF));
            } else {
                dst[out++] = (unsigned short)cp;
            }
        }
        total += units;
    }
    if (dst && cap > 0) dst[out] = 0;
    return total;
}
static int w32_wstrlen(const unsigned short* s) {
    int n = 0;
    if (!s) return 0;
    while (s[n]) ++n;
    return n;
}

static struct W32Window* w32_win(int index) {
    if (index < 0 || index >= W32_MAX_WINDOWS) return (struct W32Window*)0;
    if (!w32_windows[index].used) return (struct W32Window*)0;
    return &w32_windows[index];
}
// HWND values are index+1 so NULL stays invalid.
static int w32_index_of(void* hwnd) {
    w32_u64 v = (w32_u64)(unsigned long)hwnd;
    if (v == 0 || v > W32_MAX_WINDOWS) return -1;
    return (int)v - 1;
}
static void* w32_hwnd_of(int index) {
    return (void*)(unsigned long)(index + 1);
}
// Top-level window an index belongs to (itself for top-levels).
static int w32_top_ancestor(int index) {
    struct W32Window* win = w32_win(index);
    if (!win) return -1;
    while (win->parent >= 0) {
        index = win->parent;
        win = w32_win(index);
        if (!win) return -1;
    }
    return index;
}
// Shown on the virtual desktop (not hidden, not minimized).
static int w32_window_shown(struct W32Window* win) {
    return win && win->parent < 0 && win->visible && !win->minimized;
}
// A top-level window only gets the Aero caption frame when its
// style asks for one (WS_CAPTION = WS_BORDER | WS_DLGFRAME).
// Popup windows without it -- taskbars, tool windows, splash
// screens, tooltips -- are client area edge to edge (plus a
// one-pixel border when WS_BORDER / WS_DLGFRAME / an edge
// ex-style asks for it), exactly as on Windows. Drawing a
// caption over them both hides their content and reports a
// client rect smaller than the window they created.
static int w32_window_has_caption(struct W32Window* win) {
    return win && win->parent < 0 &&
           (win->style & 0x00C00000u) == 0x00C00000u;
}
static void w32_frame_insets(struct W32Window* win, int* left,
                             int* top, int* right, int* bottom) {
    if (w32_window_has_caption(win)) {
        *left = *right = *bottom = W32_BORDER;
        *top = W32_CAPTION;
    } else if (win && win->parent < 0 &&
               ((win->style & 0x00C00000u) != 0 ||
                (win->ex_style & 0x00000200u) != 0 || // CLIENTEDGE
                (win->ex_style & 0x00020000u) != 0 || // STATICEDGE
                (win->ex_style & 0x00000100u) != 0)) { // WINDOWEDGE
        *left = *top = *right = *bottom = 1;
    } else {
        *left = *top = *right = *bottom = 0;
    }
}
static int w32_any_minimized(void) {
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (win && win->parent < 0 && win->visible && win->minimized)
            return 1;
    }
    return 0;
}
// Effective stacking key: topmost windows form a band above the rest.
static int w32_z_key(struct W32Window* win) {
    return win->z + (win->topmost ? 1000000 : 0) +
           (win->parent < 0 ? win->band * 2000000 : 0);
}
// Largest a maximized window gets: the screen minus the desktop
// top bar and taskbar, capped by the client frame limit.
static int w32_work_width(void) {
    int w = w32_screen_w;
    if (w > W32_FRAME_MAX_W) w = W32_FRAME_MAX_W;
    return w < W32_MIN_WINDOW_W ? W32_MIN_WINDOW_W : w;
}
static int w32_work_height(void) {
    int h = w32_screen_h - 28 - 44; // desktop top bar + taskbar
    if (h > W32_FRAME_MAX_H) h = W32_FRAME_MAX_H;
    return h < W32_MIN_WINDOW_H ? W32_MIN_WINDOW_H : h;
}
// Indices of the children of `parent` (-1 = top-levels), sorted
// back to front. Returns the count written to `out`.
static int w32_sorted_siblings(int parent, int* out) {
    int count = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (win && win->parent == parent) out[count++] = i;
    }
    for (int i = 1; i < count; ++i) { // insertion sort, few windows
        int index = out[i];
        int key = w32_z_key(&w32_windows[index]);
        int j = i - 1;
        while (j >= 0 && w32_z_key(&w32_windows[out[j]]) > key) {
            out[j + 1] = out[j];
            --j;
        }
        out[j + 1] = index;
    }
    return count;
}

// ---- frame drawing primitives -------------------------------------

static w32_u32 w32_rgba(int r, int g, int b, int a) {
    return ((w32_u32)a << 24) | ((w32_u32)r << 16) | ((w32_u32)g << 8) |
           (w32_u32)b;
}
static w32_u32 w32_rgb(int r, int g, int b) { return w32_rgba(r, g, b, 255); }
// COLORREF (0x00BBGGRR) to frame pixel.
static w32_u32 w32_colorref(w32_u32 c) {
    return w32_rgb((int)(c & 0xFF), (int)((c >> 8) & 0xFF),
                   (int)((c >> 16) & 0xFF));
}

struct W32Canvas {
    w32_u32* pixels;
    int width, height, stride;
    int origin_x, origin_y;
    int clip_x0, clip_y0, clip_x1, clip_y1;
};

static void w32_canvas_put(struct W32Canvas* c, int x, int y, w32_u32 color) {
    x += c->origin_x;
    y += c->origin_y;
    if (x < c->clip_x0 || y < c->clip_y0 || x >= c->clip_x1 ||
        y >= c->clip_y1 || x < 0 || y < 0 || x >= c->width ||
        y >= c->height) {
        return;
    }
    int a = (int)(color >> 24);
    w32_u32* dst = &c->pixels[y * c->stride + x];
    if (a >= 255) {
        *dst = color;
        return;
    }
    if (a <= 0) return;
    // Straight-alpha source-over. The destination may itself be
    // translucent (a compositor surface), so its colour is
    // weighted by its own alpha; over an opaque destination this
    // reduces to the usual lerp.
    int inv = 255 - a;
    int da = (int)(*dst >> 24);
    // Rounded division throughout: plain truncation darkened
    // every translucent layer a little, which stacked up over
    // glass, glow and shadow into a visibly dirty frame.
    int out_a = a + (da * inv + 127) / 255;
    if (out_a <= 0) { *dst = 0; return; }
    int r = ((int)((color >> 16) & 0xFF) * a +
             ((int)((*dst >> 16) & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    int g = ((int)((color >> 8) & 0xFF) * a +
             ((int)((*dst >> 8) & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    int b = ((int)(color & 0xFF) * a +
             ((int)(*dst & 0xFF) * da * inv + 127) / 255 +
             out_a / 2) / out_a;
    *dst = w32_rgba(r, g, b, out_a);
}

// Set by the comctl32 image-list layer (included later) so the
// toolbar renderer can draw real image-list pixels with alpha.
static int (*w32_toolbar_icon_hook)(void* image_list, int index,
                                    struct W32Canvas* canvas, int x,
                                    int y, int w, int h);
// Set by the icon layer (win32_explorer_ui.h): draws an HICON.
// Set by the shell layer: tray toolbar button click delivery.
static int (*w32_toolbar_notify_click_hook)(int toolbar, int button,
                                            w32_u32 mouse_message,
                                            int x, int y);
static int (*w32_toolbar_hicon_hook)(void* icon,
                                     struct W32Canvas* canvas, int x,
                                     int y, int w, int h);
static void w32_fill_rect(struct W32Canvas* c, int x, int y, int w, int h,
                          w32_u32 color) {
    for (int j = 0; j < h; ++j)
        for (int i = 0; i < w; ++i) w32_canvas_put(c, x + i, y + j, color);
}
static void w32_gradient_v(struct W32Canvas* c, int x, int y, int w, int h,
                           w32_u32 top, w32_u32 bottom) {
    if (h <= 0) return;
    for (int j = 0; j < h; ++j) {
        int t = h == 1 ? 0 : j * 255 / (h - 1);
        int r = (int)((top >> 16) & 0xFF) +
                ((int)((bottom >> 16) & 0xFF) - (int)((top >> 16) & 0xFF)) * t / 255;
        int g = (int)((top >> 8) & 0xFF) +
                ((int)((bottom >> 8) & 0xFF) - (int)((top >> 8) & 0xFF)) * t / 255;
        int b = (int)(top & 0xFF) +
                ((int)(bottom & 0xFF) - (int)(top & 0xFF)) * t / 255;
        int a = (int)(top >> 24) +
                ((int)(bottom >> 24) - (int)(top >> 24)) * t / 255;
        w32_fill_rect(c, x, y + j, w, 1, w32_rgba(r, g, b, a));
    }
}
static void w32_frame_rect(struct W32Canvas* c, int x, int y, int w, int h,
                           w32_u32 color) {
    if (w <= 0 || h <= 0) return;
    w32_fill_rect(c, x, y, w, 1, color);
    w32_fill_rect(c, x, y + h - 1, w, 1, color);
    w32_fill_rect(c, x, y, 1, h, color);
    w32_fill_rect(c, x + w - 1, y, 1, h, color);
}
// Native MSStyles theme engine: real .msstyles parts drawn
// into the same canvas as the standard Aero frame.
#include "win32_msstyles.h"

// Rounded rect with 4x supersampled corners.
static int w32_rounded_inside(int px, int py, int w, int h, int radius) {
    int cx = px < radius ? radius : (px >= w - radius ? w - radius - 1 : px);
    int cy = py < radius ? radius : (py >= h - radius ? h - radius - 1 : py);
    int dx = px - cx, dy = py - cy;
    return dx * dx + dy * dy <= radius * radius;
}
static void w32_rounded_fill(struct W32Canvas* c, int x, int y, int w, int h,
                             int radius, w32_u32 color) {
    if (radius > w / 2) radius = w / 2;
    if (radius > h / 2) radius = h / 2;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            int cover = 0;
            for (int sy = 0; sy < 2; ++sy)
                for (int sx = 0; sx < 2; ++sx) {
                    int px = i * 2 + sx, py = j * 2 + sy;
                    if (w32_rounded_inside(px, py, w * 2, h * 2, radius * 2))
                        ++cover;
                }
            if (!cover) continue;
            w32_u32 col = color;
            if (cover < 4) {
                int a = (int)(color >> 24) * cover / 4;
                col = (color & 0x00FFFFFFu) | ((w32_u32)a << 24);
            }
            w32_canvas_put(c, x + i, y + j, col);
        }
    }
}
static void w32_rounded_border(struct W32Canvas* c, int x, int y, int w,
                               int h, int radius, w32_u32 color) {
    // Border = rounded fill minus inset rounded fill, drawn as edge
    // pixels whose neighbour is outside.
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            if (!w32_rounded_inside(i, j, w, h, radius)) continue;
            if (w32_rounded_inside(i - 1, j, w, h, radius) &&
                w32_rounded_inside(i + 1, j, w, h, radius) &&
                w32_rounded_inside(i, j - 1, w, h, radius) &&
                w32_rounded_inside(i, j + 1, w, h, radius)) {
                continue;
            }
            w32_canvas_put(c, x + i, y + j, color);
        }
    }
}
static void w32_line(struct W32Canvas* c, int x0, int y0, int x1, int y1,
                     w32_u32 color, int width) {
    int dx = x1 - x0, dy = y1 - y0;
    int steps = dx < 0 ? -dx : dx;
    if ((dy < 0 ? -dy : dy) > steps) steps = dy < 0 ? -dy : dy;
    if (steps == 0) steps = 1;
    for (int i = 0; i <= steps; ++i) {
        int x = x0 + dx * i / steps;
        int y = y0 + dy * i / steps;
        w32_fill_rect(c, x, y, width, width, color);
    }
}
static void w32_ellipse(struct W32Canvas* c, int x, int y, int w, int h,
                        w32_u32 fill, w32_u32 border, int has_fill) {
    if (w <= 0 || h <= 0) return;
    for (int j = 0; j < h; ++j) {
        for (int i = 0; i < w; ++i) {
            // normalized ellipse equation in fixed point
            int nx = (i * 2 - (w - 1)) * 256 / w;
            int ny = (j * 2 - (h - 1)) * 256 / h;
            int v = nx * nx + ny * ny;
            if (v > 256 * 256) continue;
            int edge = v > 220 * 220;
            if (edge) w32_canvas_put(c, x + i, y + j, border);
            else if (has_fill) w32_canvas_put(c, x + i, y + j, fill);
        }
    }
}
// Area-averaged glyph alpha for one destination pixel. The baked
// glyphs are 17 px tall but most Win32 text is drawn at 15 px;
// nearest-neighbour sampling dropped whole source rows/columns and
// made stems look thin and broken. Averaging the covered source
// area keeps every stem, and the gamma lift below restores the
// contrast the 4-bit packed alpha loses.
static int w32_glyph_alpha(w32_u32 ch, int row, int col,
                           int font_height, int gw) {
    // Source rectangle in 1/256 px units.
    int sy0 = row * SAGAMI_FONT_HEIGHT * 256 / font_height;
    int sy1 = (row + 1) * SAGAMI_FONT_HEIGHT * 256 / font_height;
    int sx0 = col * SAGAMI_FONT_WIDTH * 256 / gw;
    int sx1 = (col + 1) * SAGAMI_FONT_WIDTH * 256 / gw;
    long sum = 0;
    long area = 0;
    for (int sy = sy0 / 256; sy * 256 < sy1; ++sy) {
        int wy = (sy1 < (sy + 1) * 256 ? sy1 : (sy + 1) * 256) -
                 (sy0 > sy * 256 ? sy0 : sy * 256);
        if (wy <= 0 || sy < 0 || sy >= SAGAMI_FONT_HEIGHT) continue;
        for (int sx = sx0 / 256; sx * 256 < sx1; ++sx) {
            int wx = (sx1 < (sx + 1) * 256 ? sx1 : (sx + 1) * 256) -
                     (sx0 > sx * 256 ? sx0 : sx * 256);
            if (wx <= 0 || sx < 0 || sx >= SAGAMI_FONT_WIDTH) continue;
            sum += (long)sagami_font_codepoint_pixel(ch, sy, sx) * wx * wy;
            area += (long)wx * wy;
        }
    }
    if (!area) return 0;
    int alpha = (int)(sum / area);
    // Mild gamma lift: mid-tones move toward full coverage
    // without turning stems blobby.
    int lifted = 255 - (255 - alpha) * (255 - alpha) / 255;
    return (alpha + lifted) / 2;
}
// Font height in px, clamped to what the baked glyphs can be
// scaled to without turning into mush or eating the frame.
static int w32_font_height_clamp(int font_height) {
    if (font_height <= 0) return 15;
    if (font_height < 6) return 6;
    if (font_height > 96) return 96;
    return font_height;
}
// Advance of one character at a font height. Width measurement
// and drawing share this exact rounding, so caret and selection
// positions land on the glyphs that were actually drawn at any
// scale (the old whole-string rounding drifted by a pixel or
// two on long lines).
static int w32_char_advance_scaled(w32_u32 ch, int font_height) {
    int adv = (sagami_font_codepoint_advance(ch) * font_height + 8) / 17;
    return adv < 1 ? 1 : adv;
}
// Draw text; scale is font height in px (17 = native). Bold is a
// second strike one pixel right (the same trick the menu default
// item uses), italic shears each row, underline/strikeout draw
// rules under/through the text.
static void w32_draw_text_ex(struct W32Canvas* c, int x, int y,
                             const char* text, int length,
                             w32_u32 color, int font_height, int bold,
                             int italic, int underline) {
    if (length < 0) length = w32_strlen(text);
    font_height = w32_font_height_clamp(font_height);
    int cx = x;
    for (int i = 0; i < length;) {
        int len = w32_text_char_len(text, i, length - i);
        w32_u32 ch = w32_text_codepoint(text, i, len);
        i += len;
        int adv = w32_char_advance_scaled(ch, font_height);
        int gw = (SAGAMI_FONT_WIDTH * font_height + 8) / 17;
        if (gw < 1) gw = 1;
        for (int strike = 0; strike < (bold ? 2 : 1); ++strike) {
            for (int row = 0; row < font_height; ++row) {
                int shear = italic
                                ? (font_height - row) * font_height / 68
                                : 0;
                for (int col = 0; col < gw; ++col) {
                    int alpha =
                        w32_glyph_alpha(ch, row, col, font_height, gw);
                    if (!alpha) continue;
                    w32_u32 colr =
                        (color & 0x00FFFFFFu) |
                        ((w32_u32)(alpha * (int)(color >> 24) / 255)
                         << 24);
                    w32_canvas_put(c, cx + strike + shear + col,
                                   y + row, colr);
                }
            }
        }
        cx += adv;
    }
    if (underline && cx > x) {
        int uy = y + font_height - 1;
        w32_fill_rect(c, x, uy, cx - x, font_height >= 24 ? 2 : 1,
                      color);
    }
}
static void w32_draw_text(struct W32Canvas* c, int x, int y, const char* text,
                          int length, w32_u32 color, int font_height) {
    w32_draw_text_ex(c, x, y, text, length, color, font_height, 0, 0, 0);
}
static int w32_text_width_scaled(const char* text, int length,
                                 int font_height) {
    if (length < 0) length = w32_strlen(text);
    font_height = w32_font_height_clamp(font_height);
    int width = 0;
    for (int i = 0; i < length;) {
        int len = w32_text_char_len(text, i, length - i);
        width += w32_char_advance_scaled(
            w32_text_codepoint(text, i, len), font_height);
        i += len;
    }
    return width;
}
// EDIT metrics from the window's WM_SETFONT font.
static int w32_edit_font_height(struct W32Window* win) {
    return w32_font_height_clamp(win ? win->font_height : 0);
}
static int w32_edit_line_height(struct W32Window* win) {
    return w32_edit_font_height(win) + 2;
}
// Client coordinates of a character index in a multiline EDIT
// (x/y relative to the control, honouring the scroll line).
static void w32_edit_pos_from_char(struct W32Window* win, int index,
                                   int* out_x, int* out_y) {
    int fh = w32_edit_font_height(win);
    int length = w32_strlen(win->text);
    if (index < 0) index = 0;
    if (index > length) index = length;
    int line = 0, line_start = 0;
    for (int i = 0; i < index; ++i) {
        if (win->text[i] == '\n') {
            ++line;
            line_start = i + 1;
        }
    }
    *out_x = 4 + w32_text_width_scaled(win->text + line_start,
                                       index - line_start, fh);
    *out_y = 3 + (line - win->edit_scroll_line) *
                     w32_edit_line_height(win);
}
// Character index nearest to a point in an EDIT control, the
// inverse of the layout above: the line is chosen by y, then
// the character whose midpoint the x has passed (so clicking
// the right half of a glyph places the caret after it, like
// Windows). Returns a byte offset into the stored text.
static int w32_edit_char_from_point(struct W32Window* win, int px,
                                    int py) {
    int fh = w32_edit_font_height(win);
    int length = w32_strlen(win->text);
    if (!(win->style & 0x0004u)) { // single-line
        int target = px - 4 + win->edit_scroll_x;
        int x = 0;
        for (int i = 0; i < length;) {
            int len = w32_text_char_len(win->text, i, length - i);
            int adv = w32_char_advance_scaled(
                w32_text_codepoint(win->text, i, len), fh);
            if (target < x + adv / 2) return i;
            x += adv;
            i += len;
        }
        return length;
    }
    int want_line = win->edit_scroll_line +
                    (py - 3) / w32_edit_line_height(win);
    if (py < 3) want_line = win->edit_scroll_line;
    if (want_line < 0) want_line = 0;
    int line = 0, start = 0;
    while (line < want_line) {
        int i = start;
        while (win->text[i] && win->text[i] != '\n') ++i;
        if (!win->text[i]) {
            start = i;
            break;
        }
        start = i + 1;
        ++line;
    }
    int target = px - 4;
    int x = 0;
    for (int i = start; win->text[i] && win->text[i] != '\n';) {
        if (win->text[i] == '\r' && win->text[i + 1] == '\n') break;
        int len = w32_text_char_len(win->text, i, length - i);
        int adv = w32_char_advance_scaled(
            w32_text_codepoint(win->text, i, len), fh);
        if (target < x + adv / 2) return i;
        x += adv;
        i += len;
    }
    int end = start;
    while (win->text[end] && win->text[end] != '\n') ++end;
    if (end > start && win->text[end - 1] == '\r') --end;
    return end;
}

// Clipboard text (CF_TEXT / CF_UNICODETEXT share one UTF-8 store,
// converted at the API boundary). Real data, not a stub: EDIT
// copy/cut/paste and the clipboard APIs all use this.
static char w32_clipboard_text[8192];
static int w32_clipboard_has_text;
static int w32_clipboard_open;
static void w32_clipboard_set(const char* text, int length) {
    if (!text) {
        w32_clipboard_text[0] = '\0';
        w32_clipboard_has_text = 0;
        return;
    }
    if (length < 0) length = w32_strlen(text);
    if (length > (int)sizeof(w32_clipboard_text) - 1)
        length = (int)sizeof(w32_clipboard_text) - 1;
    for (int i = 0; i < length; ++i) w32_clipboard_text[i] = text[i];
    w32_clipboard_text[length] = '\0';
    w32_clipboard_has_text = 1;
}

// Sagami Compositor state and surface blending. Included here so
// the frame canvas below can redirect into a window surface.
#include "win32_compositor.h"

static struct W32Canvas w32_frame_canvas(void) {
    struct W32Canvas c;
    // While a top-level renders into its compositor surface, every
    // frame canvas (background, GDI DCs, controls) lands there at
    // the same frame coordinates; the surface is blended over the
    // real frame afterwards.
    // Only while a top-level is actually rendering into its
    // surface: the buffer stays allocated between frames, and
    // direct BeginPaint/GetDC drawing outside a composite must
    // land on the real frame, not in the stale surface.
    if (w32_surface_pixels && w32_surface_window >= 0) {
        // Independent window-sized surface: frame-coordinate
        // drawing is shifted window-local by the origin, and
        // clipped to the window rect (visible-region clipping).
        c.pixels = w32_surface_pixels;
        c.width = w32_surface_win_w;
        c.height = w32_surface_win_h;
        c.stride = w32_surface_win_w;
        c.origin_x = -w32_surface_win_x;
        c.origin_y = -w32_surface_win_y;
        c.clip_x0 = 0;
        c.clip_y0 = 0;
        c.clip_x1 = c.width;
        c.clip_y1 = c.height;
        return c;
    }
    c.pixels = w32_compositor_frame_pixels();
    c.width = (int)w32_frame.width;
    c.height = (int)w32_frame.height;
    c.stride = (int)w32_frame.width;
    c.origin_x = 0;
    c.origin_y = 0;
    c.clip_x0 = 0;
    c.clip_y0 = 0;
    c.clip_x1 = c.width;
    c.clip_y1 = c.height;
    return c;
}

// Client-area origin inside the frame for a top-level window.
static void w32_client_origin_for(struct W32Window* win, int* ox,
                                  int* oy) {
    int left, top, right, bottom;
    w32_frame_insets(win, &left, &top, &right, &bottom);
    *ox = win->x + left;
    *oy = win->y + top + w32_menu_bar_height(win);
}
// Client origin of the active window (GDI's default DC origin).
static void w32_client_origin(int* ox, int* oy) {
    struct W32Window* top = w32_win(w32_top_index);
    if (top) {
        w32_client_origin_for(top, ox, oy);
    } else {
        *ox = W32_BORDER;
        *oy = W32_CAPTION;
    }
}
static void w32_client_size(struct W32Window* win, int* cw, int* ch) {
    int left, top, right, bottom;
    w32_frame_insets(win, &left, &top, &right, &bottom);
    *cw = win->w - left - right;
    *ch = win->h - top - bottom - w32_menu_bar_height(win);
    if (*cw < 0) *cw = 0;
    if (*ch < 0) *ch = 0;
}

static w32_u32 w32_sys_color(int index) {
    switch (index) {
    case 0: return 0x00D8E4EC;  // COLOR_SCROLLBAR
    case 1: return 0x003D6E9E;  // COLOR_BACKGROUND
    case 2: return 0x00994D00;  // COLOR_ACTIVECAPTION
    case 3: return 0x00BFC9D9;  // COLOR_INACTIVECAPTION
    case 4: return 0x00F0F0F0;  // COLOR_MENU
    case 5: return 0x00FFFFFF;  // COLOR_WINDOW
    case 6: return 0x00000000;  // COLOR_WINDOWFRAME
    case 7: return 0x00000000;  // COLOR_MENUTEXT
    case 8: return 0x00000000;  // COLOR_WINDOWTEXT
    case 9: return 0x00000000;  // COLOR_CAPTIONTEXT
    case 10: return 0x00F0F0F0; // COLOR_ACTIVEBORDER
    case 11: return 0x00F4F7FC; // COLOR_INACTIVEBORDER
    case 12: return 0x00ABABAB; // COLOR_APPWORKSPACE
    case 13: return 0x00D77800; // COLOR_HIGHLIGHT (BGR of 0,120,215)
    case 14: return 0x00FFFFFF; // COLOR_HIGHLIGHTTEXT
    case 15: return 0x00F0F0F0; // COLOR_BTNFACE
    case 16: return 0x00A0A0A0; // COLOR_BTNSHADOW
    case 17: return 0x006D6D6D; // COLOR_GRAYTEXT
    case 18: return 0x00000000; // COLOR_BTNTEXT
    case 19: return 0x00F5F5F5; // COLOR_INACTIVECAPTIONTEXT
    case 20: return 0x00FFFFFF; // COLOR_BTNHIGHLIGHT
    case 21: return 0x00696969; // COLOR_3DDKSHADOW
    case 22: return 0x00E3E3E3; // COLOR_3DLIGHT
    case 23: return 0x00000000; // COLOR_INFOTEXT
    case 24: return 0x00E1FFFF; // COLOR_INFOBK
    case 26: return 0x00E5F3FF; // COLOR_HOTLIGHT-ish
    case 27: return 0x00D77800; // COLOR_GRADIENTACTIVECAPTION
    case 28: return 0x00DBEAF9; // COLOR_GRADIENTINACTIVECAPTION
    case 29: return 0x00E5F3FF; // COLOR_MENUHILIGHT
    case 30: return 0x00F0F0F0; // COLOR_MENUBAR
    default: return 0x00F0F0F0;
    }
}

// ---- Windows 7 Aero frame ------------------------------------------

// Caption button rects in frame coords: 0 min, 1 max, 2 close.
static void w32_caption_button_rect(struct W32Window* win, int which,
                                    int* x, int* y, int* w, int* h) {
    // Measured from the supplied Windows 7 Aero references: the
    // close button is wider than minimise/maximise (45 vs 28 px
    // at 96 DPI), all three are 19 px tall, sit 2 px below the
    // top glass edge and 8 px in from the right edge, with a
    // 1 px seam between them.
    int widths[3] = {28, 28, 45};
    int gap = 1;
    *y = win->y + 2;
    *h = 19;
    *w = widths[which];
    int right = win->x + win->w - 8;
    for (int i = 2; i > which; --i) right -= widths[i] + gap;
    *x = right - widths[which];
}

// One row of a caption button: Aero buttons are not a plain
// two-stop gradient. They have a light top band, a darker glass
// band across the middle, and a light bottom edge (the close
// button is the same shape in red). Colours below are sampled
// from a Windows 7 Aero reference window.
static w32_u32 w32_caption_button_row(int which, int hover, int pressed,
                                      int enabled, int j, int h) {
    // Stops as {position 0..255, r, g, b}.
    // Measured from the Windows 7 Calculator reference: pale,
    // desaturated blue-grey buttons with a darker waist, and a
    // close button that is pale at the top and saturated red
    // (about RGB 205,75,50) through its lower half.
    static const int normal_stops[5][4] = {
        {0, 212, 224, 238}, {90, 198, 212, 230}, {140, 152, 177, 207},
        {190, 177, 197, 222}, {255, 207, 222, 237}};
    static const int close_stops[5][4] = {
        {0, 242, 192, 177}, {90, 234, 142, 117}, {140, 205, 75, 50},
        {190, 216, 96, 71}, {255, 236, 162, 142}};
    const int (*stops)[4] = which == 2 ? close_stops : normal_stops;
    int t = h <= 1 ? 0 : j * 255 / (h - 1);
    int seg = 0;
    while (seg < 3 && t > stops[seg + 1][0]) ++seg;
    int span = stops[seg + 1][0] - stops[seg][0];
    int f = span <= 0 ? 0 : (t - stops[seg][0]) * 255 / span;
    int r = stops[seg][1] + (stops[seg + 1][1] - stops[seg][1]) * f / 255;
    int g = stops[seg][2] + (stops[seg + 1][2] - stops[seg][2]) * f / 255;
    int b = stops[seg][3] + (stops[seg + 1][3] - stops[seg][3]) * f / 255;
    if (!enabled) {
        r = (r + 205) / 2;
        g = (g + 215) / 2;
        b = (b + 228) / 2;
    } else if (pressed) {
        r = r * 72 / 100;
        g = g * 78 / 100;
        b = b * 88 / 100;
    } else if (hover) {
        r += (255 - r) * 28 / 100;
        g += (255 - g) * 28 / 100;
        b += (255 - b) * 28 / 100;
    }
    return w32_rgba(r, g, b, 255);
}

static void w32_draw_caption_button(struct W32Canvas* c, int index,
                                    int which, int enabled) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    int x, y, w, h;
    w32_caption_button_rect(win, which, &x, &y, &w, &h);
    int hover = w32_hover_caption == which &&
                w32_hover_caption_window == index;
    int pressed = w32_press_caption == which &&
                  w32_press_caption_window == index;
    // Loaded .msstyles: Window min/max/close parts (15/17/18,
    // restore 19) with their glyph images. State order in the
    // 8-frame strip is normal/hot/pressed/disabled, then the
    // same four for an inactive window. Geometry and hit
    // testing stay the measured Aero rects either way.
    if (w32_ms_loaded) {
        int part = which == 0 ? 15
                   : which == 2 ? 18
                   : win->maximized ? 19 : 17;
        int state = !enabled ? 4 : pressed ? 3 : hover ? 2 : 1;
        if (index != w32_top_index) state += 4;
        if (w32_ms_draw_class(c, "Window", part, state, x, y, w,
                              h))
            return;
    }
    w32_u32 border = which == 2 ? w32_rgba(110, 60, 52, 255)
                                : w32_rgba(106, 125, 150, 255);
    if (!enabled) border = w32_rgba(140, 155, 175, 255);
    // Rounded on all four corners (radius 3), gradient per row.
    for (int j = 0; j < h; ++j) {
        w32_u32 col = w32_caption_button_row(which, hover, pressed,
                                             enabled, j, h);
        for (int i = 0; i < w; ++i) {
            if (!w32_rounded_inside(i, j, w, h, 3)) continue;
            int edge = !w32_rounded_inside(i - 1, j, w, h, 3) ||
                       !w32_rounded_inside(i + 1, j, w, h, 3) ||
                       !w32_rounded_inside(i, j - 1, w, h, 3) ||
                       !w32_rounded_inside(i, j + 1, w, h, 3);
            w32_canvas_put(c, x + i, y + j, edge ? border : col);
        }
    }
    // Inner top highlight, just inside the border.
    w32_fill_rect(c, x + 3, y + 1, w - 6, 1, w32_rgba(255, 255, 255, 64));
    // Glyph: white with a dark outline on every side, as in Aero.
    int cx = x + w / 2, cy = y + h / 2;
    w32_u32 glyph = w32_rgba(255, 255, 255, enabled ? 255 : 170);
    w32_u32 outline = w32_rgba(52, 64, 80, 150);
    static const int offsets[5][2] = {
        {-1, 0}, {1, 0}, {0, -1}, {0, 1}, {0, 0}};
    for (int pass = 0; pass < 5; ++pass) {
        w32_u32 col = pass == 4 ? glyph : outline;
        int ox = offsets[pass][0], oy = offsets[pass][1];
        if (which == 0) { // minimize: bar below centre
            w32_fill_rect(c, cx - 5 + ox, cy + 2 + oy, 10, 2, col);
        } else if (which == 1 && win->maximized) { // restore: two squares
            w32_frame_rect(c, cx - 2 + ox, cy - 5 + oy, 8, 8, col);
            w32_fill_rect(c, cx - 2 + ox, cy - 5 + oy, 8, 2, col);
            w32_frame_rect(c, cx - 6 + ox, cy - 2 + oy, 8, 8, col);
            w32_fill_rect(c, cx - 6 + ox, cy - 2 + oy, 8, 2, col);
        } else if (which == 1) { // maximize: thick square
            w32_frame_rect(c, cx - 5 + ox, cy - 5 + oy, 10, 10, col);
            w32_fill_rect(c, cx - 5 + ox, cy - 5 + oy, 10, 2, col);
            w32_fill_rect(c, cx - 5 + ox, cy + 4 + oy, 10, 2, col);
            w32_fill_rect(c, cx - 5 + ox, cy - 5 + oy, 2, 10, col);
            w32_fill_rect(c, cx + 4 + ox, cy - 5 + oy, 2, 10, col);
        } else { // close: bold X
            w32_line(c, cx - 4 + ox, cy - 4 + oy, cx + 4 + ox,
                     cy + 4 + oy, col, 2);
            w32_line(c, cx + 4 + ox, cy - 4 + oy, cx - 4 + ox,
                     cy + 4 + oy, col, 2);
        }
    }
}

// Draw the Aero glass frame + caption for a top-level window.
// The client area is left for the caller (background + WM_PAINT).
static void w32_draw_aero_frame(struct W32Canvas* c, int index,
                                int active) {
    struct W32Window* win = w32_win(index);
    if (!win) return;
    int fw = win->w;
    int fh = win->h;
    int x0 = win->x, y0 = win->y;
    // Drop shadow over whatever is below (not when maximized).
    // On the compositor surface path the shadow is drawn by the
    // compositor itself, outside the window rect, so skip the
    // in-frame approximation there.
    if (!win->maximized && w32_surface_window != index) {
        w32_rounded_fill(c, x0 + 5, y0 + 7, fw, fh, 6,
                         w32_rgba(0, 0, 0, 52));
    }
    // Glass colours sampled from a Windows 7 Aero reference window.
    // The caption is a pale blue that lightens towards the client
    // area; the side and bottom frame below it is paler still.
    // (An earlier, much more saturated blue did not match.)
    // Measured from the Windows 7 Calculator reference over a
    // white backdrop: the caption is near-white pale blue-grey
    // (about RGB 245,246,251 in the middle), and the side frame
    // band is a much greyer RGB 180,180,182 with a light outer
    // edge. Saturated blue stops read as plastic, not glass.
    static const int caption_stops[4][4] = {
        {0, 190, 204, 222}, {110, 200, 214, 230},
        {190, 214, 226, 239}, {255, 228, 237, 245}};
    static const int frame_stops[2][4] = {
        {0, 200, 212, 226}, {255, 190, 202, 216}};
    for (int j = 0; j < fh; ++j) {
        const int (*stops)[4];
        int count, t;
        if (j < W32_CAPTION) {
            stops = caption_stops;
            count = 4;
            t = j * 255 / W32_CAPTION;
        } else {
            stops = frame_stops;
            count = 2;
            int span = fh - W32_CAPTION;
            t = span <= 0 ? 255 : (j - W32_CAPTION) * 255 / span;
        }
        int seg = 0;
        while (seg < count - 2 && t > stops[seg + 1][0]) ++seg;
        int span = stops[seg + 1][0] - stops[seg][0];
        int f = span <= 0 ? 0 : (t - stops[seg][0]) * 255 / span;
        int r = stops[seg][1] + (stops[seg + 1][1] - stops[seg][1]) * f / 255;
        int g = stops[seg][2] + (stops[seg + 1][2] - stops[seg][2]) * f / 255;
        int b = stops[seg][3] + (stops[seg + 1][3] - stops[seg][3]) * f / 255;
        if (!active) {
            r = (r + 228) / 2;
            g = (g + 234) / 2;
            b = (b + 240) / 2;
        }
        // Aero glass: on the surface path the caption/frame is
        // translucent so the blurred backdrop shows through, as
        // on Windows 7. The client area is painted opaque over
        // the frame interior afterwards.
        int glass_alpha = 255;
        if (w32_surface_window == index)
            // Translucent enough that the blurred backdrop
            // pattern stays visible through the frame: at the
            // old 132/172 the near-white stops stacked with the
            // blur colourisation into a milky white overlay.
            glass_alpha = j < W32_CAPTION ? (active ? 108 : 140) : 148;
        for (int i = 0; i < fw; ++i) {
            if (!w32_rounded_inside(i, j, fw, fh, 6)) continue;
            int pr = r, pg = g, pb = b;
            // Frame edge shading, as measured: a light outer
            // edge, then the greyer side/bottom band, so the
            // frame reads as thick glass rather than flat fill.
            int edge = i;
            if (fw - 1 - i < edge) edge = fw - 1 - i;
            if (j < edge) edge = j;
            if (fh - 1 - j < edge) edge = fh - 1 - j;
            if (edge == 0) {
                pr += (255 - pr) * 22 / 100;
                pg += (255 - pg) * 22 / 100;
                pb += (255 - pb) * 22 / 100;
            } else if (edge == 1) {
                pr += (255 - pr) * 10 / 100;
                pg += (255 - pg) * 10 / 100;
                pb += (255 - pb) * 10 / 100;
            } else if (j >= W32_CAPTION &&
                       (i < W32_BORDER || i >= fw - W32_BORDER ||
                        j >= fh - W32_BORDER)) {
                pr = (pr * 60 + 155 * 40) / 100;
                pg = (pg * 60 + 168 * 40) / 100;
                pb = (pb * 60 + 186 * 40) / 100;
            }
            if (j == W32_CAPTION - 1) { // caption/client boundary
                // A whisper of shading, not a ruled line: the
                // old 12% darkening drew a hard stripe across
                // every glass window.
                pr = pr * 96 / 100;
                pg = pg * 96 / 100;
                pb = pb * 97 / 100;
            }
            w32_canvas_put(c, x0 + i, y0 + j,
                           w32_rgba(pr, pg, pb, glass_alpha));
        }
    }
    if (w32_surface_window == index) {
        // Glass reflection: a soft diagonal specular band across
        // the caption (smoothstep falloff, no hard edge), a
        // bright top edge fading down the first rows, and pale
        // side reflections so the frame reads as curved glass.
        for (int j = 0; j < W32_CAPTION && j < fh; ++j) {
            for (int i = 0; i < fw; ++i) {
                if (!w32_rounded_inside(i, j, fw, fh, 6)) continue;
                int d = i - j * 2 - fw / 4;
                int a = 0;
                if (d > -90 && d < 90) {
                    int t = 90 - (d < 0 ? -d : d);
                    a = t * t * 16 / (90 * 90);
                }
                if (j < 10) a += (10 - j) * (active ? 4 : 2);
                if (i < 3) a += (3 - i) * 10;
                if (i >= fw - 3) a += (i - (fw - 4)) * 8;
                if (a > 52) a = 52;
                if (a > 0)
                    w32_canvas_put(c, x0 + i, y0 + j,
                                   w32_rgba(255, 255, 255, a));
            }
        }
        // Side/bottom frame sheen.
        for (int j = W32_CAPTION; j < fh; ++j) {
            for (int i = 0; i < fw; ++i) {
                if (!w32_rounded_inside(i, j, fw, fh, 6)) continue;
                int a = 0;
                if (i < 3) a += (3 - i) * 9;
                if (i >= fw - 3) a += (i - (fw - 4)) * 7;
                if (j >= fh - 3) a += (j - (fh - 4)) * 6;
                if (a > 0)
                    w32_canvas_put(c, x0 + i, y0 + j,
                                   w32_rgba(255, 255, 255, a));
            }
        }
    }
    // Loaded .msstyles: colorization tint from the .theme file
    // over the glass, then the Window caption/frame parts
    // (caption 1, frame left/right/bottom 7/8/9; frame 0 of
    // each 2-frame strip is active, frame 1 inactive). The
    // blurred backdrop still shows through translucent pixels.
    if (w32_ms_loaded) {
        if (w32_ms_colorization && w32_ms_transparency) {
            int a = (int)(w32_ms_colorization >> 24);
            if (a > 0) {
                w32_u32 tint = w32_rgba(
                    (int)((w32_ms_colorization >> 16) & 0xFF),
                    (int)((w32_ms_colorization >> 8) & 0xFF),
                    (int)(w32_ms_colorization & 0xFF), a / 2);
                w32_fill_rect(c, x0, y0, fw, W32_CAPTION, tint);
                w32_fill_rect(c, x0, y0 + W32_CAPTION, W32_BORDER,
                              fh - W32_CAPTION, tint);
                w32_fill_rect(c, x0 + fw - W32_BORDER,
                              y0 + W32_CAPTION, W32_BORDER,
                              fh - W32_CAPTION, tint);
                w32_fill_rect(c, x0, y0 + fh - W32_BORDER, fw,
                              W32_BORDER, tint);
            }
        }
        int state = active ? 1 : 2;
        w32_ms_draw_class(c, "Window", 1, state, x0, y0, fw,
                          W32_CAPTION);
        w32_ms_draw_class(c, "Window", 7, state, x0,
                          y0 + W32_CAPTION, W32_BORDER,
                          fh - W32_CAPTION - W32_BORDER);
        w32_ms_draw_class(c, "Window", 8, state,
                          x0 + fw - W32_BORDER, y0 + W32_CAPTION,
                          W32_BORDER,
                          fh - W32_CAPTION - W32_BORDER);
        w32_ms_draw_class(c, "Window", 9, state, x0,
                          y0 + fh - W32_BORDER, fw, W32_BORDER);
    }
    // Outer border (near-black thin line) + inner highlight.
    // Reference outer edge is light grey, not near-black.
    w32_rounded_border(c, x0, y0, fw, fh, 6,
                       active ? w32_rgba(96, 112, 132, 220)
                              : w32_rgba(130, 142, 160, 190));
    w32_rounded_border(c, x0 + 1, y0 + 1, fw - 2, fh - 2, 5,
                       w32_rgba(255, 255, 255, 80));
    // Icon placeholder: pale generic application icon, like the
    // reference (white page, grey border, small coloured panes).
    int ix = x0 + 10, iy = y0 + 11;
    w32_rounded_fill(c, ix, iy, 16, 16, 2, w32_rgba(246, 248, 250, 255));
    w32_rounded_border(c, ix, iy, 16, 16, 2, w32_rgba(120, 135, 155, 255));
    w32_fill_rect(c, ix + 2, iy + 2, 5, 5, w32_rgba(120, 175, 165, 255));
    w32_fill_rect(c, ix + 8, iy + 2, 4, 5, w32_rgba(205, 220, 235, 255));
    w32_fill_rect(c, ix + 2, iy + 10, 12, 3, w32_rgba(220, 228, 238, 255));
    // Title with a faint Aero glow (white halo, black text).
    const char* title = win->title;
    int tx = x0 + 34, ty = y0 + 12;
    // Truncate so the title never runs under the caption buttons.
    int title_len = w32_strlen(title);
    int title_max = fw - 34 - 111;
    while (title_len > 0 &&
           w32_text_width_scaled(title, title_len, 15) > title_max) {
        --title_len;
    }
    // Four-neighbour glow only: eight stacked offsets blobbed
    // the title into a dirty halo.
    static const int glow[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    for (int i = 0; i < 4; ++i)
        w32_draw_text(c, tx + glow[i][0], ty + glow[i][1], title,
                      title_len, w32_rgba(255, 255, 255, 52), 15);
    w32_draw_text(c, tx, ty, title, title_len,
                  active ? w32_rgb(0, 0, 0) : w32_rgb(90, 105, 125), 15);
    // Caption buttons (respect WS_MINIMIZEBOX / WS_MAXIMIZEBOX /
    // WS_SYSMENU roughly: always show close, grey the others when
    // the style bits are absent).
    int has_sysmenu = (win->style & 0x00080000u) != 0;
    w32_draw_caption_button(c, index, 0,
                            (win->style & 0x00020000u) != 0);
    w32_draw_caption_button(c, index, 1,
                            (win->style & 0x00010000u) != 0);
    w32_draw_caption_button(c, index, 2, has_sysmenu);
}

// ---- menus ---------------------------------------------------------
// Windows 7 look: white bar and popups, light-blue hover with a
// blue border, grey disabled text, check mark in the left gutter,
// arrow for submenus, '&' mnemonics underlined, tab-separated
// shortcut text right-aligned.

#define W32_MENU_FONT_H 15
#define W32_MENU_GUTTER 28
#define W32_MENU_PAD 10

// Display width of a label part: '&' is a mnemonic marker (&& is a
// literal &). Stops at `stop` (tab or NUL). A multibyte character
// (UTF-8 from a W API, Shift_JIS from an A API) is one '?' wide.
static int w32_menu_label_width(const char* text, char stop) {
    int width = 0;
    int avail = w32_strlen(text);
    for (int i = 0; text[i] && text[i] != stop;) {
        if (text[i] == '&' && text[i + 1] && text[i + 1] != stop) {
            if (text[i + 1] != '&') { // marker, not drawn
                ++i;
                continue;
            }
            ++i; // && draws one &
        }
        int len = w32_text_char_len(text, i, avail - i);
        w32_u32 ch = w32_text_codepoint(text, i, len);
        width += (sagami_font_codepoint_advance(ch) * W32_MENU_FONT_H + 8) / 17;
        i += len;
    }
    return width;
}
// Draw a label part, underlining the mnemonic character when
// `underline` is set (shortcut text after the tab never is).
// Access keys stay underlined at all times; Windows hides them
// until Alt is pressed, which this runtime does not model.
static void w32_menu_draw_label(struct W32Canvas* c, int x, int y,
                                const char* text, char stop,
                                w32_u32 color, int underline) {
    int cx = x;
    int underline_x = -1, underline_w = 0;
    int avail = w32_strlen(text);
    for (int i = 0; text[i] && text[i] != stop;) {
        int mnemonic = 0;
        if (text[i] == '&' && text[i + 1] && text[i + 1] != stop) {
            ++i;
            mnemonic = text[i] != '&';
        }
        int len = w32_text_char_len(text, i, avail - i);
        w32_u32 ch = w32_text_codepoint(text, i, len);
        int adv = (sagami_font_codepoint_advance(ch) * W32_MENU_FONT_H + 8) / 17;
        if (adv < 1) adv = 1;
        w32_draw_text(c, cx, y, text + i, len, color, W32_MENU_FONT_H);
        if (mnemonic && underline) {
            underline_x = cx;
            underline_w = adv;
        }
        cx += adv;
        i += len;
    }
    if (underline_x >= 0)
        w32_fill_rect(c, underline_x, y + W32_MENU_FONT_H + 1,
                      underline_w, 1, color);
}
// Draw a 16x16 menu bitmap copy scaled into (w, h). Pixels are
// frame pixels (0xAARRGGBB) exactly as GDI stored them, so they
// go to the canvas unchanged: swapping R and B here (treating
// them as COLORREFs) is what turned a red item bitmap blue.
// Alpha is honoured; disabled items are greyed.
static void w32_menu_draw_icon(struct W32Canvas* c,
                               const w32_u32* icon, int x, int y,
                               int w, int h, int enabled) {
    if (w <= 0 || h <= 0) return;
    for (int py = 0; py < h; ++py)
        for (int px = 0; px < w; ++px) {
            int sx = px * W32_MENU_ICON / w;
            int sy = py * W32_MENU_ICON / h;
            w32_u32 p = icon[sy * W32_MENU_ICON + sx];
            if ((p >> 24) == 0) continue;
            if (!enabled) {
                int r = (int)((p >> 16) & 0xFF);
                int g = (int)((p >> 8) & 0xFF);
                int b = (int)(p & 0xFF);
                int grey = (r * 30 + g * 59 + b * 11) / 100;
                grey = (grey + 255) / 2;
                p = w32_rgba(grey, grey, grey, (int)(p >> 24) / 2);
            }
            w32_canvas_put(c, x + px, y + py, p);
        }
}
// HBMMENU_* system bitmaps arrive as small negative handles.
// Draw the obvious glyph for the common ones; the rest (and any
// other non-GDI handle) simply show nothing.
static void w32_menu_draw_system_bitmap(struct W32Canvas* c, void* bmp,
                                        int x, int y, w32_u32 color) {
    long v = (long)(unsigned long)bmp;
    int cx = x + W32_MENU_ICON / 2, cy = y + W32_MENU_ICON / 2;
    if (v == -4 || v == -5 || v == -7) { // close
        w32_line(c, cx - 4, cy - 4, cx + 4, cy + 4, color, 2);
        w32_line(c, cx + 4, cy - 4, cx - 4, cy + 4, color, 2);
    } else if (v == -3 || v == -6 || v == -10) { // minimize
        w32_fill_rect(c, cx - 5, cy + 3, 10, 2, color);
    } else if (v == -2 || v == -8 || v == -9) { // restore/maximize
        w32_frame_rect(c, cx - 5, cy - 5, 10, 10, color);
        w32_fill_rect(c, cx - 5, cy - 5, 10, 2, color);
    }
}
static const char* w32_menu_shortcut(const char* text) {
    for (int i = 0; text[i]; ++i)
        if (text[i] == '\t') return text + i + 1;
    return (const char*)0;
}
// Left gutter width for a popup. MNS_NOCHECK drops the check
// column; without MNS_CHECKORBMP an hbmpItem column sits beside
// the check column instead of sharing it.
static int w32_menu_gutter(int menu) {
    if (menu < 0 || !w32_menus[menu].used) return W32_MENU_GUTTER;
    w32_u32 style = w32_menus[menu].style;
    int has_bmp = 0, has_check = 0;
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (!w32_menu_item_visible(item)) continue;
        if (item->bitmap && !(item->flags & W32_MF_BITMAP)) has_bmp = 1;
        if ((item->flags & W32_MF_CHECKED) || item->bmp_checked ||
            item->bmp_unchecked)
            has_check = 1;
    }
    if (style & W32_MNS_NOCHECK) return has_bmp ? W32_MENU_GUTTER : 10;
    if (has_bmp && has_check && !(style & W32_MNS_CHECKORBMP))
        return W32_MENU_GUTTER + 22;
    return W32_MENU_GUTTER;
}
static int w32_menu_item_height(struct W32MenuItem* item) {
    if (item->flags & W32_MF_OWNERDRAW) {
        w32_menu_measure_item(item);
        if (item->measure_h > 0) return item->measure_h;
    }
    if (item->flags & W32_MF_SEPARATOR) return W32_MENU_SEP_H;
    if ((item->flags & W32_MF_BITMAP) && item->icon_h > 0) {
        int h = item->icon_h + 6;
        return h < W32_MENU_ITEM_H ? W32_MENU_ITEM_H
               : h > 72            ? 72
                                   : h;
    }
    return W32_MENU_ITEM_H;
}
// Bar item rect in frame coords. Returns 0 when there is no item.
static int w32_menu_bar_item_rect(struct W32Window* win, int pos,
                                  int* x, int* y, int* w, int* h) {
    int menu = w32_menu_index_of(win->menu);
    if (menu < 0) return 0;
    int inset_l, inset_t, inset_r, inset_b;
    w32_frame_insets(win, &inset_l, &inset_t, &inset_r, &inset_b);
    int cx = win->x + inset_l + 2;
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) return 0;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (!w32_menu_item_visible(item)) {
            if (i == pos) return 0;
            continue;
        }
        int iw;
        if (item->flags & W32_MF_OWNERDRAW) {
            w32_menu_measure_item(item);
            iw = item->measure_w > 0 ? item->measure_w : 48;
        } else if (item->flags & W32_MF_SEPARATOR) {
            iw = 12;
        } else {
            iw = w32_menu_label_width(item->text, '\t') +
                 W32_MENU_PAD * 2;
            if (item->has_icon || item->bitmap) iw += 20;
        }
        if (i == pos) {
            *x = cx;
            *y = win->y + inset_t;
            *w = iw;
            *h = W32_MENUBAR_H;
            return 1;
        }
        cx += iw;
    }
    return 0;
}
// Bar item position at a frame point, or -1.
static int w32_menu_bar_hit(int window, int fx, int fy) {
    struct W32Window* win = w32_win(window);
    if (!win || !w32_menu_bar_height(win)) return -1;
    int menu = w32_menu_index_of(win->menu);
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int x, y, w, h;
        if (w32_menu_bar_item_rect(win, i, &x, &y, &w, &h) &&
            fx >= x && fx < x + w && fy >= y && fy < y + h)
            return i;
    }
    return -1;
}
static void w32_menu_popup_size(int menu, int* w, int* h) {
    int width = 120, height = 4;
    int gutter = w32_menu_gutter(menu);
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        if (!w32_menu_item_visible(item)) continue;
        height += w32_menu_item_height(item);
        if (item->flags & W32_MF_SEPARATOR) continue;
        int iw;
        if (item->flags & W32_MF_OWNERDRAW) {
            // As in Windows, the measured width excludes the
            // check-mark gutter, which the system adds.
            iw = gutter + (item->measure_w > 0 ? item->measure_w : 92) + 4;
        } else if (item->flags & W32_MF_BITMAP) {
            int bw = item->icon_w > 0 ? item->icon_w : W32_MENU_ICON;
            if (bw > 160) bw = 160;
            iw = gutter + bw + 16;
        } else {
            iw = gutter + w32_menu_label_width(item->text, '\t') + 24;
            const char* shortcut = w32_menu_shortcut(item->text);
            if (shortcut)
                iw += 24 + w32_menu_label_width(shortcut, '\0');
            if (item->submenu >= 0) iw += 12;
        }
        if (iw > width) width = iw;
    }
    // Long labels are ellipsized at draw time instead of letting
    // the popup grow past the frame.
    if (w32_frame_open && width > (int)w32_frame.width - 8)
        width = (int)w32_frame.width - 8;
    if (width < 60) width = 60;
    *w = width;
    *h = height;
}
// Open (or replace) the popup at `level`, clamped into the frame.
static void w32_menu_open_level(int level, int menu, int x, int y) {
    if (level < 0 || level >= W32_MENU_MAX_DEPTH) return;
    int w, h;
    w32_menu_popup_size(menu, &w, &h);
    if (w32_frame_open) {
        if (x + w > (int)w32_frame.width)
            x = (int)w32_frame.width - w;
        if (y + h > (int)w32_frame.height)
            y = (int)w32_frame.height - h;
    }
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    w32_menu_levels[level].menu = menu;
    w32_menu_levels[level].x = x;
    w32_menu_levels[level].y = y;
    w32_menu_levels[level].w = w;
    w32_menu_levels[level].h = h;
    w32_menu_levels[level].hover = -1;
    w32_menu_depth = level + 1;
}
// Popup item rect at a level/position, in frame coords.
static int w32_menu_level_item_rect(int level, int pos, int* x, int* y,
                                    int* w, int* h) {
    if (level < 0 || level >= w32_menu_depth) return 0;
    struct W32MenuLevel* lv = &w32_menu_levels[level];
    int cy = lv->y + 2;
    int count = w32_menu_item_count(lv->menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(lv->menu, i);
        if (at < 0) return 0;
        if (!w32_menu_item_visible(&w32_menu_items[at])) {
            if (i == pos) return 0;
            continue;
        }
        int ih = w32_menu_item_height(&w32_menu_items[at]);
        if (i == pos) {
            *x = lv->x + 2;
            *y = cy;
            *w = lv->w - 4;
            *h = ih;
            return 1;
        }
        cy += ih;
    }
    return 0;
}
// Deepest popup item at a frame point. Returns level or -1;
// *pos is the item position (-1 inside the popup but on no item).
static int w32_menu_popup_hit(int fx, int fy, int* pos) {
    *pos = -1;
    for (int level = w32_menu_depth - 1; level >= 0; --level) {
        struct W32MenuLevel* lv = &w32_menu_levels[level];
        if (fx < lv->x || fx >= lv->x + lv->w || fy < lv->y ||
            fy >= lv->y + lv->h)
            continue;
        int count = w32_menu_item_count(lv->menu);
        for (int i = 0; i < count; ++i) {
            int x, y, w, h;
            if (w32_menu_level_item_rect(level, i, &x, &y, &w, &h) &&
                fy >= y && fy < y + h) {
                *pos = i;
                break;
            }
        }
        return level;
    }
    return -1;
}
static struct W32MenuItem* w32_menu_level_item(int level, int pos) {
    if (level < 0 || level >= w32_menu_depth || pos < 0) return 0;
    int at = w32_menu_item_at(w32_menu_levels[level].menu, pos);
    return at < 0 ? (struct W32MenuItem*)0 : &w32_menu_items[at];
}

static void w32_draw_menu_bar(struct W32Canvas* c, int index) {
    struct W32Window* win = w32_win(index);
    if (!win || !w32_menu_bar_height(win)) return;
    int menu = w32_menu_index_of(win->menu);
    int inset_l, inset_t, inset_r, inset_b;
    w32_frame_insets(win, &inset_l, &inset_t, &inset_r, &inset_b);
    int x0 = win->x + inset_l;
    int y0 = win->y + inset_t;
    int w = win->w - inset_l - inset_r;
    w32_u32 bg = w32_rgb(255, 255, 255);
    w32_menu_bg_color(menu, &bg);
    w32_fill_rect(c, x0, y0, w, W32_MENUBAR_H, bg);
    w32_fill_rect(c, x0, y0 + W32_MENUBAR_H - 1, w, 1,
                  w32_rgb(214, 214, 214));
    // Items past the window edge are clipped, not painted over
    // whatever is beside the window.
    // Clip rects live in canvas (surface) coordinates, so frame
    // coordinates need the canvas origin added -- otherwise a
    // window away from the frame origin clips its own controls.
    struct W32Canvas clipped = *c;
    if (clipped.clip_x0 < x0 + c->origin_x)
        clipped.clip_x0 = x0 + c->origin_x;
    if (clipped.clip_x1 > x0 + w + c->origin_x)
        clipped.clip_x1 = x0 + w + c->origin_x;
    if (clipped.clip_y0 < y0 + c->origin_y)
        clipped.clip_y0 = y0 + c->origin_y;
    if (clipped.clip_y1 > y0 + W32_MENUBAR_H + c->origin_y)
        clipped.clip_y1 = y0 + W32_MENUBAR_H + c->origin_y;
    int count = w32_menu_item_count(menu);
    for (int i = 0; i < count; ++i) {
        int at = w32_menu_item_at(menu, i);
        if (at < 0) continue;
        struct W32MenuItem* item = &w32_menu_items[at];
        int x, y, iw, ih;
        if (!w32_menu_bar_item_rect(win, i, &x, &y, &iw, &ih)) continue;
        if (x >= x0 + w) continue; // past a narrow window's edge
        int enabled = w32_menu_item_enabled(item);
        int open = w32_menu_owner == index && w32_menu_bar_pos == i &&
                   w32_menu_depth > 0;
        int hover = w32_menu_hover_bar_window == index &&
                    w32_menu_hover_bar_pos == i;
        if (w32_menu_owner == index && w32_menu_kbd_bar == i)
            hover = 1;
        int selected = open || hover || (item->flags & W32_MF_HILITE);
        if (selected && !(item->flags & W32_MF_OWNERDRAW)) {
            w32_fill_rect(&clipped, x, y + 1, iw, ih - 2,
                          w32_rgb(204, 232, 255));
            w32_frame_rect(&clipped, x, y + 1, iw, ih - 2,
                           w32_rgb(153, 209, 255));
        }
        w32_u32 color = enabled ? w32_rgb(0, 0, 0)
                                : w32_rgb(141, 141, 141);
        if (item->flags & W32_MF_SEPARATOR) {
            w32_fill_rect(&clipped, x + iw / 2, y + 4, 1, ih - 8,
                          w32_rgb(214, 214, 214));
            continue;
        }
        if (item->flags & W32_MF_OWNERDRAW) {
            w32_menu_draw_ownerdraw(&clipped, item, x, y, iw, ih,
                                    selected);
            continue;
        }
        int tx = x + W32_MENU_PAD;
        if (item->has_icon) {
            w32_menu_draw_icon(&clipped, item->icon, x + 4,
                               y + (ih - W32_MENU_ICON) / 2,
                               W32_MENU_ICON, W32_MENU_ICON, enabled);
            tx += 20;
        } else if (item->bitmap) {
            w32_menu_draw_system_bitmap(&clipped, item->bitmap, x + 4,
                                        y + (ih - W32_MENU_ICON) / 2,
                                        color);
            tx += 20;
        }
        int ty = y + (ih - W32_MENU_FONT_H) / 2 - 1;
        w32_menu_draw_label(&clipped, tx, ty, item->text, '\t', color,
                            1);
        if (item->flags & W32_MFS_DEFAULT)
            w32_menu_draw_label(&clipped, tx + 1, ty, item->text, '\t',
                                color, 1);
    }
}
// Open popups, composited above every window and the taskbar.
static void w32_draw_menu_popups(void) {
    if (!w32_frame_open) return;
    struct W32Canvas c = w32_frame_canvas();
    for (int level = 0; level < w32_menu_depth; ++level) {
        struct W32MenuLevel* lv = &w32_menu_levels[level];
        if (lv->menu < 0 || !w32_menus[lv->menu].used) continue;
        int gutter = w32_menu_gutter(lv->menu);
        w32_u32 bg = w32_rgb(255, 255, 255);
        int has_bg = w32_menu_bg_color(lv->menu, &bg);
        w32_fill_rect(&c, lv->x + 4, lv->y + 4, lv->w, lv->h,
                      w32_rgba(0, 0, 0, 70)); // drop shadow
        w32_fill_rect(&c, lv->x, lv->y, lv->w, lv->h, bg);
        if (!has_bg && gutter > 10) {
            // Left gutter strip, as in Windows 7 menus.
            w32_fill_rect(&c, lv->x + 2, lv->y + 2, gutter - 4,
                          lv->h - 4, w32_rgb(241, 241, 241));
        }
        w32_frame_rect(&c, lv->x, lv->y, lv->w, lv->h,
                       w32_rgb(151, 151, 151));
        int count = w32_menu_item_count(lv->menu);
        for (int i = 0; i < count; ++i) {
            if (level >= w32_menu_depth) break; // closed mid-draw
            int at = w32_menu_item_at(lv->menu, i);
            if (at < 0) continue;
            struct W32MenuItem* item = &w32_menu_items[at];
            int x, y, w, h;
            if (!w32_menu_level_item_rect(level, i, &x, &y, &w, &h))
                continue;
            int enabled = w32_menu_item_enabled(item);
            int hover = lv->hover == i;
            int selected = hover || (item->flags & W32_MF_HILITE);
            if (item->flags & W32_MF_SEPARATOR &&
                !(item->flags & W32_MF_OWNERDRAW)) {
                w32_fill_rect(&c, x + gutter, y + h / 2,
                              w - gutter - 4, 1,
                              w32_rgb(214, 214, 214));
                continue;
            }
            if (selected && !(item->flags & W32_MF_OWNERDRAW)) {
                // Keyboard selection can land on a disabled item;
                // it still shows the highlight, with grey text.
                w32_fill_rect(&c, x, y, w, h, w32_rgb(204, 232, 255));
                w32_frame_rect(&c, x, y, w, h, w32_rgb(153, 209, 255));
            }
            w32_u32 color = enabled ? w32_rgb(0, 0, 0)
                                    : w32_rgb(141, 141, 141);
            if (item->flags & W32_MF_OWNERDRAW) {
                w32_menu_draw_ownerdraw(&c, item, x, y, w, h,
                                        selected);
                continue;
            }
            // Check column and (without MNS_CHECKORBMP) a separate
            // hbmpItem column beside it.
            int check_x = x + (W32_MENU_GUTTER - W32_MENU_ICON) / 2;
            int icon_x = check_x;
            if (gutter > W32_MENU_GUTTER) icon_x = x + W32_MENU_GUTTER + 3;
            int checked = (item->flags & W32_MF_CHECKED) != 0;
            int no_check =
                (w32_menus[lv->menu].style & W32_MNS_NOCHECK) != 0;
            if (!no_check && checked && !item->bmp_checked &&
                enabled && !selected) {
                // Windows 7 style: highlighted box in the gutter.
                w32_fill_rect(&c, x + 3, y + 2, W32_MENU_GUTTER - 6,
                              h - 4, w32_rgb(204, 232, 255));
                w32_frame_rect(&c, x + 3, y + 2, W32_MENU_GUTTER - 6,
                               h - 4, w32_rgb(153, 209, 255));
            }
            if (!no_check && checked && item->has_check_icon) {
                w32_menu_draw_icon(&c, item->check_icon, check_x,
                                   y + (h - W32_MENU_ICON) / 2,
                                   W32_MENU_ICON, W32_MENU_ICON,
                                   enabled);
            } else if (!no_check && !checked &&
                       item->has_uncheck_icon) {
                w32_menu_draw_icon(&c, item->uncheck_icon, check_x,
                                   y + (h - W32_MENU_ICON) / 2,
                                   W32_MENU_ICON, W32_MENU_ICON,
                                   enabled);
            } else if (!no_check && checked &&
                       !(gutter == W32_MENU_GUTTER && item->bitmap)) {
                if (item->flags & W32_MFT_RADIOCHECK) {
                    int cx = x + W32_MENU_GUTTER / 2, cy = y + h / 2;
                    for (int dy = -4; dy <= 4; ++dy)
                        for (int dx = -4; dx <= 4; ++dx)
                            if (dx * dx + dy * dy <= 16)
                                w32_canvas_put(&c, cx + dx, cy + dy,
                                               color);
                } else {
                    int cx = x + 8, cy = y + h / 2;
                    w32_line(&c, cx, cy, cx + 4, cy + 5, color, 2);
                    w32_line(&c, cx + 4, cy + 5, cx + 11, cy - 6,
                             color, 2);
                }
            }
            if (item->flags & W32_MF_BITMAP) {
                // The bitmap is the item: no label, sized from the
                // original bitmap (the 16x16 copy is scaled up).
                int bw = item->icon_w > 0 ? item->icon_w : W32_MENU_ICON;
                int bh = item->icon_h > 0 ? item->icon_h : W32_MENU_ICON;
                if (bw > w - gutter - 8) bw = w - gutter - 8;
                if (bh > h - 4) bh = h - 4;
                if (item->has_icon)
                    w32_menu_draw_icon(&c, item->icon, x + gutter + 4,
                                       y + (h - bh) / 2, bw, bh,
                                       enabled);
                else if (item->bitmap)
                    w32_menu_draw_system_bitmap(&c, item->bitmap,
                                                x + gutter + 4,
                                                y + (h - W32_MENU_ICON) / 2,
                                                color);
                continue;
            }
            if (item->has_icon) {
                w32_menu_draw_icon(&c, item->icon, icon_x,
                                   y + (h - W32_MENU_ICON) / 2,
                                   W32_MENU_ICON, W32_MENU_ICON,
                                   enabled);
            } else if (item->bitmap) {
                w32_menu_draw_system_bitmap(&c, item->bitmap, icon_x,
                                            y + (h - W32_MENU_ICON) / 2,
                                            color);
            }
            int ty = y + (h - W32_MENU_FONT_H) / 2 - 1;
            const char* shortcut = w32_menu_shortcut(item->text);
            int arrow_w = item->submenu >= 0 ? 16 : 0;
            int shortcut_w =
                shortcut ? w32_menu_label_width(shortcut, '\0') : 0;
            int label_max = w - gutter - 24 - arrow_w;
            if (shortcut) label_max -= 24 + shortcut_w;
            const char* label = item->text;
            char clipped[W32_MENU_TEXT_CAP + 8];
            if (w32_menu_label_width(item->text, '\t') > label_max &&
                label_max > 24) {
                // Ellipsize whole characters, keeping '&' markers
                // with their character and never splitting a
                // multibyte sequence.
                int used = 0, ci = 0;
                int avail = w32_strlen(item->text);
                for (int k = 0; item->text[k] && item->text[k] != '\t';) {
                    int marker = item->text[k] == '&' &&
                                 item->text[k + 1] &&
                                 item->text[k + 1] != '\t';
                    int at_ch = marker ? k + 1 : k;
                    int len = w32_text_char_len(item->text, at_ch,
                                                avail - at_ch);
                    unsigned char ch =
                        len == 1 ? (unsigned char)item->text[at_ch]
                                 : '?';
                    int adv = sagami_font_char_advance(ch) *
                              W32_MENU_FONT_H / 17;
                    if (used + adv > label_max - 18) break;
                    if (ci + (marker ? 1 : 0) + len + 4 >=
                        (int)sizeof(clipped))
                        break;
                    if (marker) clipped[ci++] = '&';
                    for (int m = 0; m < len; ++m)
                        clipped[ci++] = item->text[at_ch + m];
                    used += adv;
                    k = at_ch + len;
                }
                clipped[ci++] = '.';
                clipped[ci++] = '.';
                clipped[ci++] = '.';
                clipped[ci] = '\0';
                label = clipped;
            }
            w32_menu_draw_label(&c, x + gutter + 4, ty, label,
                                label == clipped ? '\0' : '\t', color,
                                1);
            if (item->flags & W32_MFS_DEFAULT) // bold by overdraw
                w32_menu_draw_label(&c, x + gutter + 5, ty, label,
                                    label == clipped ? '\0' : '\t',
                                    color, 1);
            if (shortcut) {
                int sx = x + w - 12 - arrow_w - shortcut_w;
                w32_menu_draw_label(&c, sx, ty, shortcut, '\0', color,
                                    0);
                if (item->flags & W32_MFS_DEFAULT)
                    w32_menu_draw_label(&c, sx + 1, ty, shortcut, '\0',
                                        color, 0);
            }
            if (item->submenu >= 0) {
                int ax = x + w - 12, ay = y + h / 2;
                for (int k = 0; k < 5; ++k)
                    w32_fill_rect(&c, ax + k, ay - 4 + k, 1,
                                  9 - k * 2, color);
            }
        }
    }
}

// ---- controls --------------------------------------------------------

static void w32_draw_button(struct W32Canvas* c, struct W32Window* win,
                            int x, int y, int index) {
    int w = win->w, h = win->h;
    int hover = w32_hover_control == index;
    int pressed = w32_press_control == index || win->checked;
    int is_default = (win->style & 0xF) == 1; // BS_DEFPUSHBUTTON
    // Loaded .msstyles: Button part 1 (BP_PUSHBUTTON), states
    // normal/hot/pressed/disabled/defaulted.
    int themed = 0;
    if (w32_ms_loaded) {
        int state = !win->enabled ? 4
                    : pressed    ? 3
                    : hover      ? 2
                    : is_default ? 5
                                 : 1;
        themed = w32_ms_draw_class(c, "Button", 1, state, x, y, w,
                                   h);
    }
    if (!themed) {
    w32_u32 border = !win->enabled ? w32_rgb(173, 178, 181)
                     : hover       ? w32_rgb(60, 127, 177)
                     : is_default  ? w32_rgb(51, 95, 140)
                                   : w32_rgb(112, 112, 112);
    w32_rounded_fill(c, x, y, w, h, 3, border);
    w32_u32 top = pressed   ? w32_rgb(204, 228, 247)
                  : hover   ? w32_rgb(234, 246, 253)
                            : w32_rgb(242, 242, 242);
    w32_u32 bottom = pressed  ? w32_rgb(166, 208, 240)
                     : hover  ? w32_rgb(217, 240, 252)
                              : w32_rgb(235, 235, 235);
    // Gradient inside the rounded border.
    for (int j = 1; j < h - 1; ++j) {
        int t = h <= 2 ? 0 : j * 255 / (h - 1);
        int r = (int)((top >> 16) & 0xFF) +
                ((int)((bottom >> 16) & 0xFF) - (int)((top >> 16) & 0xFF)) * t / 255;
        int g = (int)((top >> 8) & 0xFF) +
                ((int)((bottom >> 8) & 0xFF) - (int)((top >> 8) & 0xFF)) * t / 255;
        int b = (int)(top & 0xFF) +
                ((int)(bottom & 0xFF) - (int)(top & 0xFF)) * t / 255;
        int inset = (j < 3 || j >= h - 3) ? 2 : 1;
        w32_fill_rect(c, x + inset, y + j, w - inset * 2, 1,
                      w32_rgb(r, g, b));
    }
    if (is_default && win->enabled && !pressed) {
        w32_rounded_border(c, x + 1, y + 1, w - 2, h - 2, 3,
                           w32_rgba(120, 190, 240, 160));
    }
    }
    const char* label = win->title[0] ? win->title : win->text;
    int tw = w32_text_width_scaled(label, -1, 15);
    int tx = x + (w - tw) / 2 + (pressed ? 1 : 0);
    int ty = y + (h - 15) / 2 + (pressed ? 1 : 0);
    w32_draw_text(c, tx, ty, label, -1,
                  win->enabled ? w32_rgb(0, 0, 0) : w32_rgb(109, 109, 109),
                  15);
    if (w32_focus_index == index && win->enabled) {
        // Focus rectangle (dotted).
        for (int i = x + 3; i < x + w - 3; i += 2) {
            w32_canvas_put(c, i, y + 3, w32_rgb(0, 0, 0));
            w32_canvas_put(c, i, y + h - 4, w32_rgb(0, 0, 0));
        }
        for (int j = y + 3; j < y + h - 3; ++j) {
            if ((j & 1) == 0) {
                w32_canvas_put(c, x + 3, j, w32_rgb(0, 0, 0));
                w32_canvas_put(c, x + w - 4, j, w32_rgb(0, 0, 0));
            }
        }
    }
}

static void w32_draw_checkbox(struct W32Canvas* c, struct W32Window* win,
                              int x, int y, int radio) {
    int box = 13;
    int by = y + (win->h - box) / 2;
    // Loaded .msstyles: Button part 2 (radio) / 3 (checkbox);
    // unchecked states 1-4, checked 5-8.
    int themed = 0;
    if (w32_ms_loaded) {
        int state = (win->checked ? 5 : 1) +
                    (win->enabled ? 0 : 3);
        themed = w32_ms_draw_class(c, "Button", radio ? 2 : 3,
                                   state, x, by, box, box);
    }
    if (themed) {
        // fall through to the label
    } else if (radio) {
        w32_ellipse(c, x, by, box, box, w32_rgb(255, 255, 255),
                    w32_rgb(112, 112, 112), 1);
        if (win->checked)
            w32_ellipse(c, x + 3, by + 3, box - 6, box - 6,
                        w32_rgb(51, 95, 140), w32_rgb(51, 95, 140), 1);
    } else {
        w32_rounded_fill(c, x, by, box, box, 2, w32_rgb(112, 112, 112));
        w32_fill_rect(c, x + 1, by + 1, box - 2, box - 2,
                      w32_rgb(255, 255, 255));
        if (win->checked) {
            w32_line(c, x + 2, by + 7, x + 5, by + 10, w32_rgb(51, 95, 140),
                     2);
            w32_line(c, x + 5, by + 10, x + 11, by + 2,
                     w32_rgb(51, 95, 140), 2);
        }
    }
    const char* label = win->title[0] ? win->title : win->text;
    w32_draw_text(c, x + box + 5, y + (win->h - 15) / 2, label, -1,
                  win->enabled ? w32_rgb(0, 0, 0) : w32_rgb(109, 109, 109),
                  15);
}

static void w32_draw_control(struct W32Canvas* c, int index, int ox, int oy) {
    struct W32Window* win = w32_win(index);
    if (!win || !win->visible) return;
    int x = ox + win->x, y = oy + win->y;
    const char* label = win->title[0] ? win->title : win->text;
    switch (win->control_kind) {
    case W32_CTRL_BUTTON: {
        int type = (int)(win->style & 0xF);
        if (type == 2 || type == 3 || type == 5) { // checkbox family
            w32_draw_checkbox(c, win, x, y, 0);
        } else if (type == 4 || type == 9) { // radio
            w32_draw_checkbox(c, win, x, y, 1);
        } else if (type == 7) { // groupbox
            w32_frame_rect(c, x, y + 7, win->w, win->h - 7,
                           w32_rgb(208, 208, 208));
            w32_fill_rect(c, x + 8, y, w32_text_width_scaled(label, -1, 15) + 6,
                          15, w32_colorref(w32_sys_color(15)));
            w32_draw_text(c, x + 11, y, label, -1, w32_rgb(0, 70, 140), 15);
        } else {
            w32_draw_button(c, win, x, y, index);
        }
        break;
    }
    case W32_CTRL_STATIC: {
        int type = (int)(win->style & 0x1F);
        if (type == 0x10 || type == 0x11) { // SS_ETCHEDHORZ/VERT
            if (type == 0x10) {
                w32_fill_rect(c, x, y, win->w, 1, w32_rgb(160, 160, 160));
                w32_fill_rect(c, x, y + 1, win->w, 1,
                              w32_rgb(255, 255, 255));
            } else {
                w32_fill_rect(c, x, y, 1, win->h, w32_rgb(160, 160, 160));
                w32_fill_rect(c, x + 1, y, 1, win->h,
                              w32_rgb(255, 255, 255));
            }
        } else {
            int align = type & 3;
            int tw = w32_text_width_scaled(label, -1, 15);
            int tx = align == 1 ? x + (win->w - tw) / 2
                     : align == 2 ? x + win->w - tw
                                  : x;
            w32_draw_text(c, tx, y + 1, label, -1,
                          win->enabled ? w32_rgb(0, 0, 0)
                                       : w32_rgb(109, 109, 109),
                          15);
        }
        break;
    }
    case W32_CTRL_EDIT: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        // Loaded .msstyles: Edit part 1 frame (focused state 5,
        // disabled 4, normal 1) over the white interior.
        int themed = 0;
        if (w32_ms_loaded) {
            int state = !win->enabled ? 4
                        : w32_focus_index == index ? 5 : 1;
            themed = w32_ms_draw_class(c, "Edit", 1, state, x, y,
                                       win->w, win->h);
        }
        if (!themed)
            w32_frame_rect(c, x, y, win->w, win->h,
                           w32_focus_index == index
                               ? w32_rgb(51, 95, 140)
                               : w32_rgb(171, 173, 179));
        const char* shown = win->text;
        char masked[128];
        if (win->style & 0x0020u) { // ES_PASSWORD
            int n = w32_strlen(shown);
            if (n > 120) n = 120;
            for (int i = 0; i < n; ++i) masked[i] = '*';
            masked[n] = '\0';
            shown = masked;
        }
        int fh = w32_edit_font_height(win);
        int line_h = w32_edit_line_height(win);
        int bold = win->font_weight >= 600;
        int sel_lo = win->edit_sel_start < win->edit_sel_end
                         ? win->edit_sel_start
                         : win->edit_sel_end;
        int sel_hi = win->edit_sel_start < win->edit_sel_end
                         ? win->edit_sel_end
                         : win->edit_sel_start;
        // SetWindowText can shrink the text under a stale
        // selection; clamp before measuring or drawing.
        {
            int text_len = w32_strlen(shown);
            if (sel_lo < 0) sel_lo = 0;
            if (sel_lo > text_len) sel_lo = text_len;
            if (sel_hi < sel_lo) sel_hi = sel_lo;
            if (sel_hi > text_len) sel_hi = text_len;
            if (win->edit_sel_end > text_len)
                win->edit_sel_end = text_len;
            if (win->edit_sel_start > text_len)
                win->edit_sel_start = text_len;
        }
        int caret_w = fh >= 24 ? 2 : 1;
        int caret_on = w32_focus_index == index && win->enabled &&
                       w32_caret_blink_visible();
        // Clip text to the control interior so a large font or a
        // long line never paints over the frame or neighbours.
        struct W32Canvas inner = *c;
        if (inner.clip_x0 < x + 1 + c->origin_x)
            inner.clip_x0 = x + 1 + c->origin_x;
        if (inner.clip_y0 < y + 1 + c->origin_y)
            inner.clip_y0 = y + 1 + c->origin_y;
        if (inner.clip_x1 > x + win->w - 1 + c->origin_x)
            inner.clip_x1 = x + win->w - 1 + c->origin_x;
        if (inner.clip_y1 > y + win->h - 1 + c->origin_y)
            inner.clip_y1 = y + win->h - 1 + c->origin_y;
        if (win->style & 0x0004u) { // ES_MULTILINE: draw lines
            int ly = y + 3;
            const char* p = shown;
            int line_no = 0;
            while (1) {
                int len = 0;
                while (p[len] && p[len] != '\n') ++len;
                int raw_len = len;
                if (len > 0 && p[len - 1] == '\r') --len;
                int line_start = (int)(p - shown);
                if (line_no >= win->edit_scroll_line &&
                    ly + fh <= y + win->h - 1) {
                    int from = sel_lo > line_start ? sel_lo : line_start;
                    int to = sel_hi < line_start + len
                                 ? sel_hi
                                 : line_start + len;
                    if (to > from || (sel_hi > sel_lo &&
                                      sel_lo <= line_start + len &&
                                      sel_hi > line_start + len)) {
                        int hx = x + 4 + w32_text_width_scaled(
                                             p, from - line_start, fh);
                        int hw = w32_text_width_scaled(
                            p + (from - line_start), to - from, fh);
                        // A selection that includes the newline
                        // highlights a little past the line end,
                        // like Windows.
                        if (sel_hi > line_start + len) hw += fh / 2;
                        w32_fill_rect(&inner, hx, ly - 1, hw, line_h,
                                      w32_colorref(w32_sys_color(13)));
                        w32_draw_text_ex(&inner, x + 4, ly, p, len,
                                         w32_rgb(0, 0, 0), fh, bold,
                                         win->font_italic,
                                         win->font_underline);
                        if (to > from)
                            w32_draw_text_ex(
                                &inner, hx, ly,
                                p + (from - line_start), to - from,
                                w32_rgb(255, 255, 255), fh, bold,
                                win->font_italic, win->font_underline);
                    } else {
                        w32_draw_text_ex(&inner, x + 4, ly, p, len,
                                         w32_rgb(0, 0, 0), fh, bold,
                                         win->font_italic,
                                         win->font_underline);
                    }
                    // Insertion caret at the active end of the
                    // selection (edit_sel_end), blinking.
                    if (caret_on &&
                        win->edit_sel_end >= line_start &&
                        win->edit_sel_end <= line_start + len) {
                        int caret_x =
                            x + 4 +
                            w32_text_width_scaled(
                                p, win->edit_sel_end - line_start, fh);
                        w32_fill_rect(&inner, caret_x, ly, caret_w, fh,
                                      w32_rgb(0, 0, 0));
                    }
                    ly += line_h;
                }
                if (!p[raw_len]) break;
                p += raw_len + 1;
                ++line_no;
            }
        } else {
            int ty = y + (win->h - fh) / 2;
            if (ty < y + 1) ty = y + 1;
            int text_w = w32_text_width_scaled(shown, -1, fh);
            int caret_px = w32_text_width_scaled(
                shown, win->edit_sel_end, fh);
            // Keep the caret in view by scrolling horizontally.
            int avail = win->w - 9;
            if (avail < 1) avail = 1;
            if (caret_px - win->edit_scroll_x > avail)
                win->edit_scroll_x = caret_px - avail;
            if (caret_px - win->edit_scroll_x < 0)
                win->edit_scroll_x = caret_px;
            if (win->edit_scroll_x > text_w) win->edit_scroll_x = text_w;
            if (win->edit_scroll_x < 0) win->edit_scroll_x = 0;
            int tx = x + 4 - win->edit_scroll_x;
            if (sel_hi > sel_lo) {
                int hx = tx + w32_text_width_scaled(shown, sel_lo, fh);
                int hw = w32_text_width_scaled(shown + sel_lo,
                                               sel_hi - sel_lo, fh);
                w32_fill_rect(&inner, hx, ty - 1, hw, line_h,
                              w32_colorref(w32_sys_color(13)));
            }
            w32_draw_text_ex(&inner, tx, ty, shown, -1,
                             win->enabled ? w32_rgb(0, 0, 0)
                                          : w32_rgb(109, 109, 109),
                             fh, bold, win->font_italic,
                             win->font_underline);
            if (sel_hi > sel_lo)
                w32_draw_text_ex(&inner,
                                 tx + w32_text_width_scaled(shown, sel_lo,
                                                            fh),
                                 ty, shown + sel_lo, sel_hi - sel_lo,
                                 w32_rgb(255, 255, 255), fh, bold,
                                 win->font_italic, win->font_underline);
            if (caret_on)
                w32_fill_rect(&inner, tx + caret_px, ty, caret_w, fh,
                              w32_rgb(0, 0, 0));
        }
        break;
    }
    case W32_CTRL_LISTBOX: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(171, 173, 179));
        int item_h = 18;
        for (int i = 0; i < win->list_count; ++i) {
            int iy = y + 1 + i * item_h;
            if (iy + item_h > y + win->h - 1) break;
            if (i == win->list_sel) {
                w32_fill_rect(c, x + 1, iy, win->w - 2, item_h,
                              w32_colorref(w32_sys_color(13)));
                w32_draw_text(c, x + 5, iy + 1, win->list_items[i], -1,
                              w32_rgb(255, 255, 255), 15);
            } else {
                w32_draw_text(c, x + 5, iy + 1, win->list_items[i], -1,
                              w32_rgb(0, 0, 0), 15);
            }
        }
        break;
    }
    case W32_CTRL_COMBOBOX: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(171, 173, 179));
        const char* shown = win->text;
        if (win->list_sel >= 0 && win->list_sel < win->list_count)
            shown = win->list_items[win->list_sel];
        w32_draw_text(c, x + 4, y + (win->h - 15) / 2, shown, -1,
                      w32_rgb(0, 0, 0), 15);
        int bx = x + win->w - 18;
        w32_gradient_v(c, bx, y + 1, 17, win->h - 2, w32_rgb(242, 242, 242),
                       w32_rgb(222, 222, 222));
        w32_frame_rect(c, bx, y, 18, win->h, w32_rgb(171, 173, 179));
        int cx = bx + 9, cy = y + win->h / 2;
        for (int i = 0; i < 4; ++i)
            w32_fill_rect(c, cx - 4 + i, cy - 2 + i, 9 - i * 2, 1,
                          w32_rgb(60, 60, 60));
        break;
    }
    case W32_CTRL_SCROLLBAR: {
        int vertical = (win->style & 1) != 0; // SBS_VERT
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(240, 240, 240));
        int range = win->scroll_max - win->scroll_min;
        if (range < 1) range = 1;
        if (vertical) {
            int track = win->h - 32;
            int thumb_h = track * (win->scroll_page > 0 ? win->scroll_page : 1) /
                          (range + 1);
            if (thumb_h < 12) thumb_h = 12;
            if (thumb_h > track) thumb_h = track;
            int thumb_y = y + 16 +
                          (track - thumb_h) *
                              (win->scroll_pos - win->scroll_min) / range;
            w32_gradient_v(c, x + 1, thumb_y, win->w - 2, thumb_h,
                           w32_rgb(235, 235, 235), w32_rgb(205, 205, 205));
            w32_frame_rect(c, x + 1, thumb_y, win->w - 2, thumb_h,
                           w32_rgb(160, 160, 160));
        } else {
            int track = win->w - 32;
            int thumb_w = track * (win->scroll_page > 0 ? win->scroll_page : 1) /
                          (range + 1);
            if (thumb_w < 12) thumb_w = 12;
            if (thumb_w > track) thumb_w = track;
            int thumb_x = x + 16 +
                          (track - thumb_w) *
                              (win->scroll_pos - win->scroll_min) / range;
            w32_gradient_v(c, thumb_x, y + 1, thumb_w, win->h - 2,
                           w32_rgb(235, 235, 235), w32_rgb(205, 205, 205));
            w32_frame_rect(c, thumb_x, y + 1, thumb_w, win->h - 2,
                           w32_rgb(160, 160, 160));
        }
        break;
    }
    case W32_CTRL_STATUSBAR: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(240, 240, 240));
        w32_fill_rect(c, x, y, win->w, 1, w32_rgb(200, 200, 200));
        int parts = win->list_count > 0 ? win->list_count : 1;
        int left = 0;
        for (int part = 0; part < parts && part < 8; ++part) {
            int edge = w32_status_edges[index][part];
            int right = edge < 0 || part == parts - 1 ? win->w : edge;
            if (right > win->w) right = win->w;
            if (right > left + 2) {
                w32_frame_rect(c, x + left + 1, y + 2, right - left - 2,
                               win->h - 4, w32_rgb(210, 210, 210));
                const char* part_text =
                    win->list_items[part][0] ? win->list_items[part]
                                             : (part == 0 ? label : "");
                w32_draw_text(c, x + left + 6, y + (win->h - 15) / 2,
                              part_text, -1, w32_rgb(0, 0, 0), 15);
            }
            left = right;
        }
        break;
    }
    case W32_CTRL_LISTVIEW:
    case W32_CTRL_TREEVIEW:
    case W32_CTRL_HEADER: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 255));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(171, 173, 179));
        int top = y + 1;
        if (win->control_kind != W32_CTRL_TREEVIEW) {
            int cols = w32_cc_col_count[index];
            if (cols < 1) cols = 1;
            int cx = x + 1;
            w32_gradient_v(c, x + 1, top, win->w - 2, 22,
                           w32_rgb(255, 255, 255), w32_rgb(240, 240, 240));
            for (int col = 0; col < cols && col < 8; ++col) {
                int cw = w32_status_edges[index][col];
                if (cw <= 0) cw = (win->w - 2) / cols;
                if (cx + cw > x + win->w - 1) cw = x + win->w - 1 - cx;
                if (cw > 4) {
                    w32_frame_rect(c, cx, top, cw, 22,
                                   w32_rgb(220, 220, 220));
                    const char* title = w32_cc_columns[index][col];
                    if (win->control_kind == W32_CTRL_HEADER &&
                        col < win->list_count)
                        title = win->list_items[col];
                    w32_draw_text(c, cx + 5, top + 3, title, -1,
                                  w32_rgb(0, 0, 0), 15);
                }
                cx += cw;
                if (cx >= x + win->w - 1) break;
            }
            top += 22;
            if (win->control_kind == W32_CTRL_HEADER) break;
        }
        for (int i = 0; i < win->list_count; ++i) {
            int iy = top + i * 20;
            if (iy + 20 > y + win->h - 1) break;
            int indent = win->control_kind == W32_CTRL_TREEVIEW
                             ? w32_cc_level[index][i] * 18 + 18
                             : 22;
            if (i == win->list_sel) {
                w32_fill_rect(c, x + 1, iy, win->w - 2, 20,
                              w32_rgb(204, 232, 255));
                w32_frame_rect(c, x + 1, iy, win->w - 2, 20,
                               w32_rgb(153, 209, 255));
            }
            // Generic item glyph: folder/file tag square (no pixels
            // are claimed to be a system icon).
            w32_fill_rect(c, x + indent - 16, iy + 3, 14, 12,
                          w32_rgb(255, 213, 79));
            w32_frame_rect(c, x + indent - 16, iy + 3, 14, 12,
                           w32_rgb(190, 150, 40));
            w32_draw_text(c, x + indent + 3, iy + 2, win->list_items[i],
                          -1, w32_rgb(0, 0, 0), 15);
        }
        break;
    }
    case W32_CTRL_TABCONTROL: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(240, 240, 240));
        int tx = x + 2;
        for (int i = 0; i < win->list_count; ++i) {
            int tw = w32_text_width_scaled(win->list_items[i], -1, 15) + 18;
            int ty = y + (i == win->list_sel ? 2 : 5);
            w32_fill_rect(c, tx, ty, tw, 24 - (ty - y),
                          i == win->list_sel ? w32_rgb(255, 255, 255)
                                             : w32_rgb(230, 230, 230));
            w32_frame_rect(c, tx, ty, tw, 24 - (ty - y),
                           w32_rgb(180, 180, 180));
            w32_draw_text(c, tx + 9, ty + 3, win->list_items[i], -1,
                          w32_rgb(0, 0, 0), 15);
            tx += tw + 2;
            if (tx > x + win->w) break;
        }
        w32_fill_rect(c, x + 1, y + 26, win->w - 2, win->h - 27,
                      w32_rgb(255, 255, 255));
        w32_frame_rect(c, x + 1, y + 26, win->w - 2, win->h - 27,
                       w32_rgb(180, 180, 180));
        break;
    }
    case W32_CTRL_PROGRESS: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(230, 230, 230));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(160, 160, 160));
        int range = win->scroll_max - win->scroll_min;
        if (range < 1) range = 1;
        int pos = win->scroll_pos - win->scroll_min;
        if (pos < 0) pos = 0;
        if (pos > range) pos = range;
        int fw = (win->w - 2) * pos / range;
        if (fw > 0)
            w32_gradient_v(c, x + 1, y + 1, fw, win->h - 2,
                           w32_rgb(120, 220, 120), w32_rgb(30, 160, 60));
        break;
    }
    case W32_CTRL_TRACKBAR: {
        int vertical = (win->style & 2) != 0; // TBS_VERT
        int range = win->scroll_max - win->scroll_min;
        if (range < 1) range = 1;
        int pos = win->scroll_pos - win->scroll_min;
        if (pos < 0) pos = 0;
        if (pos > range) pos = range;
        if (vertical) {
            w32_fill_rect(c, x + win->w / 2 - 2, y + 8, 4, win->h - 16,
                          w32_rgb(180, 180, 180));
            int ty = y + 8 + (win->h - 16) * pos / range;
            w32_gradient_v(c, x + win->w / 2 - 6, ty - 5, 12, 10,
                           w32_rgb(245, 245, 245), w32_rgb(210, 210, 210));
            w32_frame_rect(c, x + win->w / 2 - 6, ty - 5, 12, 10,
                           w32_rgb(140, 140, 140));
        } else {
            w32_fill_rect(c, x + 8, y + win->h / 2 - 2, win->w - 16, 4,
                          w32_rgb(180, 180, 180));
            int tx = x + 8 + (win->w - 16) * pos / range;
            w32_gradient_v(c, tx - 5, y + win->h / 2 - 6, 10, 12,
                           w32_rgb(245, 245, 245), w32_rgb(210, 210, 210));
            w32_frame_rect(c, tx - 5, y + win->h / 2 - 6, 10, 12,
                           w32_rgb(140, 140, 140));
        }
        break;
    }
    case W32_CTRL_TOOLBAR:
    case W32_CTRL_REBAR: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(240, 240, 240));
        w32_fill_rect(c, x, y + win->h - 1, win->w, 1,
                      w32_rgb(200, 200, 200));
        int win_index = (int)(win - w32_windows);
        int tx = x + 4;
        if (win->control_kind == W32_CTRL_TOOLBAR &&
            win_index >= 0 && win_index < W32_MAX_WINDOWS &&
            w32_toolbar_count[win_index] > 0) {
            for (int i = 0; i < w32_toolbar_count[win_index]; ++i) {
                struct W32ToolbarButton* btn =
                    &w32_toolbar_buttons[win_index][i];
                int separator = (btn->style & 0x01) != 0; // BTNS_SEP
                int tw = separator ? 8 : w32_toolbar_button_w[win_index];
                if (tw <= 0) {
                    tw = w32_text_width_scaled(btn->text, -1, 15) + 16;
                    if (btn->image >= 0 && tw < 28) tw = 28;
                    if (tw < 24) tw = 24;
                }
                int th = w32_toolbar_button_h[win_index];
                if (th <= 0 || th > win->h - 4) th = win->h - 6;
                if (th < 1) th = win->h;
                int ty = y + (win->h - th) / 2;
                if (tx + tw > x + win->w - 2) break;
                if (!separator) {
                    if (btn->state & 0x01) // TBSTATE_CHECKED
                        w32_fill_rect(c, tx, ty, tw, th,
                                      w32_rgb(204, 232, 255));
                    if (!(btn->state & 0x08)) // not TBSTATE_HIDDEN
                        w32_frame_rect(c, tx, ty, tw, th,
                                       w32_rgb(190, 190, 190));
                    int icon_w = w32_toolbar_bitmap_w[win_index];
                    int icon_h = w32_toolbar_bitmap_h[win_index];
                    if (icon_w <= 0) icon_w = 16;
                    if (icon_h <= 0) icon_h = 16;
                    if (icon_w > tw - 4) icon_w = tw - 4;
                    if (icon_h > th - 4) icon_h = th - 4;
                    int drew_icon = 0;
                    if (btn->icon && w32_toolbar_hicon_hook &&
                        icon_w > 0 && icon_h > 0) {
                        int ix = tx + (tw - icon_w) / 2;
                        int iy = ty + (th - icon_h) / 2;
                        drew_icon = w32_toolbar_hicon_hook(
                            btn->icon, c, ix, iy, icon_w, icon_h);
                    }
                    if (!drew_icon && btn->image >= 0 &&
                        w32_toolbar_icon_hook &&
                        w32_toolbar_image_list[win_index] &&
                        icon_w > 0 && icon_h > 0) {
                        int ix = tx + (tw - icon_w) / 2;
                        int iy = ty + (th - icon_h) / 2;
                        if (btn->text[0]) iy = ty + 2;
                        drew_icon = w32_toolbar_icon_hook(
                            w32_toolbar_image_list[win_index],
                            btn->image, c, ix, iy, icon_w, icon_h);
                    }
                    if (btn->text[0]) {
                        int text_y = drew_icon
                            ? ty + th - 16
                            : y + (win->h - 15) / 2;
                        w32_draw_text(c, tx + 8, text_y, btn->text, -1,
                                      (btn->state & 0x04)
                                          ? w32_rgb(0, 0, 0)
                                          : w32_rgb(120, 120, 120),
                                      15);
                    }
                }
                tx += tw + 3;
            }
            break;
        }
        for (int i = 0; i < win->list_count; ++i) {
            int tw = w32_text_width_scaled(win->list_items[i], -1, 15) + 16;
            if (tw < 28) tw = 28;
            if (tx + tw > x + win->w - 2) break;
            if (i == win->list_sel)
                w32_fill_rect(c, tx, y + 3, tw, win->h - 6,
                              w32_rgb(204, 232, 255));
            w32_frame_rect(c, tx, y + 3, tw, win->h - 6,
                           w32_rgb(190, 190, 190));
            w32_draw_text(c, tx + 8, y + (win->h - 15) / 2,
                          win->list_items[i], -1, w32_rgb(0, 0, 0), 15);
            tx += tw + 3;
        }
        break;
    }
    case W32_CTRL_TOOLTIP: {
        w32_fill_rect(c, x, y, win->w, win->h, w32_rgb(255, 255, 225));
        w32_frame_rect(c, x, y, win->w, win->h, w32_rgb(118, 118, 118));
        w32_draw_text(c, x + 4, y + 2, label, -1, w32_rgb(0, 0, 0), 15);
        break;
    }
    default:
        break;
    }
}

// Canvas clipped to one top-level window's rect.
static struct W32Canvas w32_window_canvas(struct W32Window* win) {
    struct W32Canvas c = w32_frame_canvas();
    c.clip_x0 = win->x + c.origin_x;
    c.clip_y0 = win->y + c.origin_y;
    c.clip_x1 = win->x + win->w + c.origin_x;
    c.clip_y1 = win->y + win->h + c.origin_y;
    return c;
}

// Render one window's chrome + client background (not controls,
// not WM_PAINT). Inactive windows get the paler Aero glass.
static void w32_render_background_for(int index) {
    struct W32Window* top = w32_win(index);
    if (!top || !w32_frame_open) return;
    struct W32Canvas c = w32_window_canvas(top);
    int has_caption = w32_window_has_caption(top);
    if (has_caption)
        w32_draw_aero_frame(&c, index, index == w32_top_index);
    int ox, oy, cw, ch;
    w32_client_origin_for(top, &ox, &oy);
    w32_client_size(top, &cw, &ch);
    // Class background brush. A registered class with a NULL
    // background brush is not erased by Windows: the surface
    // stays transparent so composition (Aero glass behind the
    // taskbar, for example) shows through the theme part's
    // alpha. Filling white here made Explorer's themed taskbar
    // band render as a white strip.
    w32_u32 bg = w32_colorref(w32_sys_color(5));
    int erase_background = 1;
    for (int i = 0; i < W32_MAX_CLASSES; ++i) {
        if (w32_classes[i].used &&
            w32_streq_ci(w32_classes[i].name, top->class_name)) {
            w32_u64 brush = w32_classes[i].bg_brush;
            if (brush == 0) erase_background = 0;
            if (brush >= 1 && brush <= 31) {
                bg = w32_colorref(w32_sys_color((int)brush - 1));
            }
            break;
        }
    }
    if (!has_caption) {
        // No frame: the class background covers the whole window
        // (the program's WM_PAINT draws over it), with the
        // one-pixel border its style asked for, if any.
        if (erase_background)
            w32_fill_rect(&c, top->x, top->y, top->w, top->h, bg);
        int left, top_inset, right, bottom;
        w32_frame_insets(top, &left, &top_inset, &right, &bottom);
        if (left || top_inset || right || bottom)
            w32_frame_rect(&c, top->x, top->y, top->w, top->h,
                           w32_rgba(120, 130, 145, 255));
        return;
    }
    if (erase_background) w32_fill_rect(&c, ox, oy, cw, ch, bg);
    // Client edge.
    w32_frame_rect(&c, ox - 1, oy - 1, cw + 2, ch + 2,
                   w32_rgba(140, 165, 190, 220));
}

// Render a window's descendants in sibling Z-order, recursing
// into grandchildren (tray -> TrayButton -> ToolbarWindow32 ...)
// with accumulated client origins. Custom child windows paint
// themselves through WM_PAINT (delivered by the composite);
// predefined controls are drawn here from their state.
static void w32_render_children(struct W32Canvas* c, int parent,
                                int ox, int oy) {
    int children[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(parent, children);
    for (int i = 0; i < count; ++i) {
        struct W32Window* win = w32_win(children[i]);
        if (!win || !win->visible) continue;
        if (win->control_kind != W32_CTRL_NONE)
            w32_draw_control(c, children[i], ox, oy);
        w32_render_children(c, children[i], ox + win->x, oy + win->y);
    }
}

// Render one window's controls (in sibling Z-order) and its
// caption buttons, above its WM_PAINT drawing.
static void w32_render_controls_for(int index) {
    struct W32Window* top = w32_win(index);
    if (!top || !w32_frame_open) return;
    struct W32Canvas c = w32_window_canvas(top);
    int ox, oy;
    w32_client_origin_for(top, &ox, &oy);
    // Children are clipped to the client area, as on Windows, so
    // a child cannot paint over the Aero caption. The caption
    // buttons themselves are drawn once, with the frame in
    // w32_render_background_for; drawing them again here stacked
    // their translucent highlight and glyph outline twice.
    int cw, ch;
    w32_client_size(top, &cw, &ch);
    struct W32Canvas client = c;
    if (client.clip_x0 < ox + c.origin_x)
        client.clip_x0 = ox + c.origin_x;
    if (client.clip_y0 < oy + c.origin_y)
        client.clip_y0 = oy + c.origin_y;
    if (client.clip_x1 > ox + cw + c.origin_x)
        client.clip_x1 = ox + cw + c.origin_x;
    if (client.clip_y1 > oy + ch + c.origin_y)
        client.clip_y1 = oy + ch + c.origin_y;
    w32_render_children(&client, index, ox, oy);
    w32_draw_menu_bar(&c, index);
    // Application caret (CreateCaret/ShowCaret), in the client
    // coordinates of its window, blinking like the EDIT caret.
    if (w32_caret_window >= 0 && w32_caret_shown > 0 &&
        w32_caret_blink_visible() &&
        w32_top_ancestor(w32_caret_window) == index) {
        struct W32Window* cw = w32_win(w32_caret_window);
        if (cw && cw->control_kind != W32_CTRL_EDIT) {
            int cx = ox + w32_caret_x, cy = oy + w32_caret_y;
            if (cw->parent >= 0) {
                cx += cw->x;
                cy += cw->y;
            }
            w32_fill_rect(&c, cx, cy, w32_caret_w > 0 ? w32_caret_w : 1,
                          w32_caret_h > 0 ? w32_caret_h : 16,
                          w32_rgb(0, 0, 0));
        }
    }
}

// ---- taskbar strip (restore UI for minimized windows) --------------

static int w32_taskbar_top(void) {
    return (int)w32_frame.height - W32_TASKBAR_H;
}
// Minimized top-level indices in Z-order; returns the count.
static int w32_minimized_list(int* out) {
    int tops[W32_MAX_WINDOWS];
    int count = w32_sorted_siblings(-1, tops);
    int found = 0;
    for (int i = 0; i < count; ++i) {
        struct W32Window* win = w32_win(tops[i]);
        if (win && win->visible && win->minimized) out[found++] = tops[i];
    }
    return found;
}
static void w32_taskbar_button_rect(int slot, int count, int* x, int* y,
                                    int* w, int* h) {
    int avail = (int)w32_frame.width - 16;
    int btn_w = count > 0 ? avail / count : avail;
    if (btn_w > 190) btn_w = 190;
    if (btn_w < 72) btn_w = 72;
    *x = 8 + slot * (btn_w + 6);
    *y = w32_taskbar_top() + 5;
    *w = btn_w;
    *h = W32_TASKBAR_H - 10;
}
// Minimized window whose taskbar button contains the point, or -1.
static int w32_taskbar_hit(int fx, int fy) {
    if (!w32_frame_open || fy < w32_taskbar_top()) return -1;
    int list[W32_MAX_WINDOWS];
    int count = w32_minimized_list(list);
    for (int i = 0; i < count; ++i) {
        int x, y, w, h;
        w32_taskbar_button_rect(i, count, &x, &y, &w, &h);
        if (fx >= x && fx < x + w && fy >= y && fy < y + h) return list[i];
    }
    return -1;
}
static void w32_draw_taskbar(void) {
    int list[W32_MAX_WINDOWS];
    int count = w32_minimized_list(list);
    if (!count || !w32_frame_open) return;
    struct W32Canvas c = w32_frame_canvas();
    int top = w32_taskbar_top();
    int fw = (int)w32_frame.width;
    // Win7 taskbar glass: dark blue-grey with a light top edge.
    // With a loaded .msstyles the TaskBar background part (1)
    // and TaskBand2 button part (6) draw instead; Explorer's
    // own taskbar gets the same parts through DrawThemeBackground.
    int themed_bar = 0;
    if (w32_ms_loaded) {
        w32_gradient_v(&c, 0, top, fw, W32_TASKBAR_H,
                       w32_rgba(74, 96, 122, 255),
                       w32_rgba(38, 54, 76, 255));
        themed_bar = w32_ms_draw_class(&c, "TaskBar", 1, 1, 0,
                                       top, fw, W32_TASKBAR_H);
    }
    if (!themed_bar) {
        w32_gradient_v(&c, 0, top, fw, W32_TASKBAR_H,
                       w32_rgba(74, 96, 122, 255),
                       w32_rgba(38, 54, 76, 255));
        w32_fill_rect(&c, 0, top, fw, 1,
                      w32_rgba(190, 210, 232, 255));
    }
    for (int i = 0; i < count; ++i) {
        struct W32Window* win = w32_win(list[i]);
        int x, y, w, h;
        w32_taskbar_button_rect(i, count, &x, &y, &w, &h);
        int hover = w32_hover_taskbar == list[i];
        int pressed = w32_press_taskbar == list[i];
        int themed_btn = 0;
        if (w32_ms_loaded) {
            int state = pressed ? 3 : hover ? 2 : 1;
            themed_btn = w32_ms_draw_class(&c, "TaskBand2", 6,
                                           state, x, y, w, h);
        }
        if (!themed_btn) {
            w32_rounded_fill(&c, x, y, w, h, 4,
                             pressed ? w32_rgba(30, 44, 64, 255)
                             : hover ? w32_rgba(110, 140, 175, 255)
                                     : w32_rgba(86, 112, 144, 255));
            w32_rounded_border(&c, x, y, w, h, 4,
                               w32_rgba(20, 32, 48, 255));
        }
        int len = w32_strlen(win->title);
        while (len > 0 &&
               w32_text_width_scaled(win->title, len, 15) > w - 16) {
            --len;
        }
        w32_draw_text(&c, x + 8, y + (h - 15) / 2, win->title, len,
                      w32_rgb(255, 255, 255), 15);
    }
}
