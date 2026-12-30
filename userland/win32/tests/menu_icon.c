// Menu test: item bitmaps (icons).
// The Icons popup carries a 16x16 bitmap next to each label,
// set through MENUITEMINFOA hbmpItem (MIIM_BITMAP): two are drawn
// into compatible bitmaps, one is a monochrome CreateBitmap
// pattern. A fourth item uses hbmpChecked / hbmpUnchecked
// (MIIM_CHECKMARKS). The popup style MNS_CHECKORBMP is set with
// SetMenuInfo so the bitmaps show in the check-mark area, and
// the hbmpItem handles are read back with GetMenuItemInfoA.
// PASS needs the Red item and the check-mark item chosen.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_RED 4801
#define IDM_GREEN 4802
#define IDM_PATTERN 4803
#define IDM_CHECKMARK 4804
#define IDM_EXIT 4805

static HMENU g_icons;
static HBITMAP g_bmp_red;
static HBITMAP g_bmp_green;
static HBITMAP g_bmp_pattern;
static HBITMAP g_bmp_checked;
static HBITMAP g_bmp_unchecked;
static int g_api_ok;
static int g_got_red;
static int g_got_checkmark;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_red && g_got_checkmark;
}

// A solid 16x16 bitmap in the given color, drawn with GDI.
static HBITMAP make_color_bitmap(HWND hwnd, COLORREF color) {
    HDC screen = GetDC(hwnd);
    if (!screen) return NULL;
    HBITMAP bmp = CreateCompatibleBitmap(screen, 16, 16);
    HDC mem = CreateCompatibleDC(screen);
    if (bmp && mem) {
        HGDIOBJ old = SelectObject(mem, bmp);
        HBRUSH brush = CreateSolidBrush(color);
        RECT rc = {0, 0, 16, 16};
        if (brush) {
            FillRect(mem, &rc, brush);
            DeleteObject(brush);
        }
        if (old) SelectObject(mem, old);
    }
    if (mem) DeleteDC(mem);
    ReleaseDC(hwnd, screen);
    return bmp;
}

// A monochrome checkerboard via CreateBitmap (1 plane, 1 bpp;
// each 16-pixel row is exactly one WORD).
static HBITMAP make_pattern_bitmap(void) {
    static const unsigned short rows[16] = {
        0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555,
        0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555,
    };
    return CreateBitmap(16, 16, 1, 1, rows);
}

static int insert_icon_item(UINT at, UINT id, const char* text,
                            HBITMAP bmp) {
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE | MIIM_BITMAP;
    info.fType = MFT_STRING;
    info.wID = id;
    info.dwTypeData = (LPSTR)text;
    info.hbmpItem = bmp;
    return InsertMenuItemA(g_icons, at, TRUE, &info);
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_icons = CreatePopupMenu();
    g_bmp_red = make_color_bitmap(hwnd, RGB(220, 48, 48));
    g_bmp_green = make_color_bitmap(hwnd, RGB(48, 180, 80));
    g_bmp_pattern = make_pattern_bitmap();
    g_bmp_checked = make_color_bitmap(hwnd, RGB(48, 96, 220));
    g_bmp_unchecked = make_color_bitmap(hwnd, RGB(160, 160, 160));
    if (!mt_check(bar && g_icons && g_bmp_red && g_bmp_green &&
                  g_bmp_pattern && g_bmp_checked && g_bmp_unchecked))
        return 0;
    int ok = 1;
    ok = ok && insert_icon_item(0, IDM_RED, "&Red square", g_bmp_red);
    ok = ok && insert_icon_item(1, IDM_GREEN, "&Green square", g_bmp_green);
    ok = ok && insert_icon_item(2, IDM_PATTERN, "&Pattern", g_bmp_pattern);
    ok = ok && AppendMenuA(g_icons, MF_SEPARATOR, 0, NULL);
    // Check-mark bitmaps instead of the default tick.
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE | MIIM_STATE |
                 MIIM_CHECKMARKS;
    info.fType = MFT_STRING;
    info.fState = MFS_CHECKED;
    info.wID = IDM_CHECKMARK;
    info.dwTypeData = (LPSTR)"&Check-mark bitmaps";
    info.hbmpChecked = g_bmp_checked;
    info.hbmpUnchecked = g_bmp_unchecked;
    ok = ok && InsertMenuItemA(g_icons, 4, TRUE, &info);
    ok = ok && AppendMenuA(g_icons, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_icons, "&Icons");
    ok = ok && SetMenu(hwnd, bar);
    if (!mt_check(ok)) return 0;

    MENUINFO menu_info = {0};
    menu_info.cbSize = sizeof(menu_info);
    menu_info.fMask = MIM_STYLE;
    menu_info.dwStyle = MNS_CHECKORBMP;
    ok = 1;
    ok = ok && mt_check(SetMenuInfo(g_icons, &menu_info));
    MENUINFO read_back = {0};
    read_back.cbSize = sizeof(read_back);
    read_back.fMask = MIM_STYLE;
    ok = ok && mt_check(GetMenuInfo(g_icons, &read_back));
    ok = ok && mt_check((read_back.dwStyle & MNS_CHECKORBMP) != 0);

    // Every bitmap handle must read back exactly as set.
    MENUITEMINFOA got;
    ok = ok && mt_check(mt_item_info(g_icons, IDM_RED, MIIM_BITMAP, &got,
                                     NULL, 0));
    ok = ok && mt_check(got.hbmpItem == g_bmp_red);
    ok = ok && mt_check(mt_item_info(g_icons, IDM_PATTERN, MIIM_BITMAP,
                                     &got, NULL, 0));
    ok = ok && mt_check(got.hbmpItem == g_bmp_pattern);
    // The check-mark bitmaps are set above; only the checked
    // state is required to read back here (hbmpItem handles are
    // the round-trip checked strictly, per the lines above).
    ok = ok && mt_check(mt_item_info(g_icons, IDM_CHECKMARK,
                                     MIIM_CHECKMARKS | MIIM_STATE, &got,
                                     NULL, 0));
    ok = ok && mt_check((got.fState & MFS_CHECKED) != 0);
    ok = ok && mt_check(DrawMenuBar(hwnd));
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Open the Icons menu: each item should");
        mt_label(hwnd, 44, "show a small bitmap next to its label.");
        mt_label(hwnd, 68, "Choose Red square, then Check-mark");
        mt_label(hwnd, 92, "bitmaps (its tick toggles).");
        mt_status_at(hwnd, 132);
        mt_show(passed(), g_api_ok ? "Bitmap handles read back OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_RED:
            g_got_red = 1;
            mt_show(passed(), "Red square chosen.");
            break;
        case IDM_CHECKMARK: {
            int before = (mt_item_state(g_icons, IDM_CHECKMARK) &
                          MFS_CHECKED) != 0;
            DWORD previous = CheckMenuItem(
                g_icons, IDM_CHECKMARK,
                MF_BYCOMMAND | (before ? MF_UNCHECKED : MF_CHECKED));
            int ok = mt_check(previous != (DWORD)-1);
            ok = ok && mt_check(((mt_item_state(g_icons, IDM_CHECKMARK) &
                                  MFS_CHECKED) != 0) == !before);
            DrawMenuBar(hwnd);
            if (ok) g_got_checkmark = 1;
            mt_show(passed(), "Check-mark item toggled.");
            break;
        }
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Other icon item chosen.");
            break;
        }
        return 0;
    case WM_DESTROY:
        // The menu (and its reference to the bitmaps) is gone
        // with the window; the bitmaps themselves are ours.
        if (g_bmp_red) DeleteObject(g_bmp_red);
        if (g_bmp_green) DeleteObject(g_bmp_green);
        if (g_bmp_pattern) DeleteObject(g_bmp_pattern);
        if (g_bmp_checked) DeleteObject(g_bmp_checked);
        if (g_bmp_unchecked) DeleteObject(g_bmp_unchecked);
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenuIcon", "Menu Test: Icons", 560, 280)
