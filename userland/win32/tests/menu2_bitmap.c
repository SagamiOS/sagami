// Menu test 2: menu bitmaps, with color verification.
// The Bitmaps popup contains:
//   - a bitmap-only item (MF_BITMAP, a red 32x16 bitmap),
//   - a text item with a green hbmpItem (MIIM_BITMAP),
//   - a text item whose hbmpItem is swapped blue -> magenta at
//     run time with SetMenuItemInfoA and read back,
//   - a checked item with custom hbmpChecked / hbmpUnchecked.
// Colors are verified, not eyeballed: each bitmap is selected
// into a memory DC and GetPixel must return the exact color it
// was filled with, both at setup and again after the items have
// been chosen (the menu must not destroy or corrupt bitmaps it
// does not own). GetObjectA verifies width/height/bit depth,
// and BitBlt copies a bitmap into another memory DC whose pixel
// is checked too. A monochrome CreateBitmap pattern is checked
// the same way (its pixels are black/white).
// Whether the bitmaps are actually painted in the popup is a
// visual check: open the menu and look. PASS needs the color
// checks plus the bitmap-only item and the swapped item chosen.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_BITMAP_ONLY 5801
#define IDM_GREEN 5802
#define IDM_SWAP 5803
#define IDM_CHECKED 5804
#define IDM_EXIT 5805

static HMENU g_bitmaps;
static HBITMAP g_bmp_red;
static HBITMAP g_bmp_green;
static HBITMAP g_bmp_blue;
static HBITMAP g_bmp_magenta;
static HBITMAP g_bmp_checked;
static HBITMAP g_bmp_unchecked;
static HBITMAP g_bmp_pattern;
static int g_api_ok;
static int g_chose_bitmap_only;
static int g_chose_swap;

static int passed(void) {
    return g_api_ok && !mt_failures && g_chose_bitmap_only &&
           g_chose_swap;
}

// Solid bitmap of the given size/color, drawn with GDI.
static HBITMAP make_color_bitmap(HWND hwnd, int width, int height,
                                 COLORREF color) {
    HDC screen = GetDC(hwnd);
    if (!screen) return NULL;
    HBITMAP bmp = CreateCompatibleBitmap(screen, width, height);
    HDC mem = CreateCompatibleDC(screen);
    if (bmp && mem) {
        HGDIOBJ old = SelectObject(mem, bmp);
        HBRUSH brush = CreateSolidBrush(color);
        RECT rc = {0, 0, width, height};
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

// Exact pixel color of a bitmap, read through a memory DC.
static int pixel_is(HWND hwnd, HBITMAP bmp, int x, int y,
                    COLORREF want) {
    HDC screen = GetDC(hwnd);
    if (!screen || !bmp) return 0;
    HDC mem = CreateCompatibleDC(screen);
    int ok = 0;
    if (mem) {
        HGDIOBJ old = SelectObject(mem, bmp);
        COLORREF got = GetPixel(mem, x, y);
        ok = got == want;
        if (old) SelectObject(mem, old);
        DeleteDC(mem);
    }
    ReleaseDC(hwnd, screen);
    return ok;
}

static int verify_colors(HWND hwnd) {
    int ok = 1;
    ok = ok && mt_check(pixel_is(hwnd, g_bmp_red, 16, 8,
                                 RGB(220, 48, 48)));
    ok = ok && mt_check(pixel_is(hwnd, g_bmp_green, 8, 8,
                                 RGB(48, 180, 80)));
    ok = ok && mt_check(pixel_is(hwnd, g_bmp_magenta, 8, 8,
                                 RGB(200, 48, 200)));
    ok = ok && mt_check(pixel_is(hwnd, g_bmp_checked, 8, 8,
                                 RGB(48, 96, 220)));
    ok = ok && mt_check(pixel_is(hwnd, g_bmp_unchecked, 8, 8,
                                 RGB(160, 160, 160)));
    // Monochrome checkerboard: (0,0) is a set bit of 0xAAAA...
    // in a 1bpp bitmap a set bit reads back white, clear black.
    COLORREF p00 = CLR_INVALID;
    COLORREF p10 = CLR_INVALID;
    HDC screen = GetDC(hwnd);
    HDC mem = screen ? CreateCompatibleDC(screen) : NULL;
    if (mem) {
        HGDIOBJ old = SelectObject(mem, g_bmp_pattern);
        p00 = GetPixel(mem, 0, 0);
        p10 = GetPixel(mem, 1, 0);
        if (old) SelectObject(mem, old);
        DeleteDC(mem);
    }
    if (screen) ReleaseDC(hwnd, screen);
    ok = ok && mt_check(p00 != CLR_INVALID && p10 != CLR_INVALID);
    ok = ok && mt_check(p00 != p10);
    return ok;
}

static int insert_text_bitmap(UINT at, UINT id, const char* text,
                              HBITMAP bmp) {
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE | MIIM_BITMAP;
    info.fType = MFT_STRING;
    info.wID = id;
    info.dwTypeData = (LPSTR)text;
    info.hbmpItem = bmp;
    return InsertMenuItemA(g_bitmaps, at, TRUE, &info);
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_bitmaps = CreatePopupMenu();
    g_bmp_red = make_color_bitmap(hwnd, 32, 16, RGB(220, 48, 48));
    g_bmp_green = make_color_bitmap(hwnd, 16, 16, RGB(48, 180, 80));
    g_bmp_blue = make_color_bitmap(hwnd, 16, 16, RGB(48, 96, 220));
    g_bmp_magenta = make_color_bitmap(hwnd, 16, 16, RGB(200, 48, 200));
    g_bmp_checked = make_color_bitmap(hwnd, 16, 16, RGB(48, 96, 220));
    g_bmp_unchecked = make_color_bitmap(hwnd, 16, 16, RGB(160, 160, 160));
    static const unsigned short rows[16] = {
        0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555,
        0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555, 0xAAAA, 0x5555,
    };
    g_bmp_pattern = CreateBitmap(16, 16, 1, 1, rows);
    if (!mt_check(bar && g_bitmaps && g_bmp_red && g_bmp_green &&
                  g_bmp_blue && g_bmp_magenta && g_bmp_checked &&
                  g_bmp_unchecked && g_bmp_pattern))
        return 0;

    int ok = 1;
    // Bitmap-only item: MF_BITMAP, lpNewItem is the bitmap.
    ok = ok && AppendMenuA(g_bitmaps, MF_BITMAP, IDM_BITMAP_ONLY,
                           (LPCSTR)g_bmp_red);
    ok = ok && insert_text_bitmap(1, IDM_GREEN, "&Green square",
                                  g_bmp_green);
    ok = ok && insert_text_bitmap(2, IDM_SWAP, "&Swapped bitmap",
                                  g_bmp_blue);
    ok = ok && AppendMenuA(g_bitmaps, MF_SEPARATOR, 0, NULL);
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE | MIIM_STATE |
                 MIIM_CHECKMARKS;
    info.fType = MFT_STRING;
    info.fState = MFS_CHECKED;
    info.wID = IDM_CHECKED;
    info.dwTypeData = (LPSTR)"&Check-mark bitmaps";
    info.hbmpChecked = g_bmp_checked;
    info.hbmpUnchecked = g_bmp_unchecked;
    ok = ok && InsertMenuItemA(g_bitmaps, 4, TRUE, &info);
    ok = ok && AppendMenuA(g_bitmaps, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_bitmaps, "&Bitmaps");
    ok = ok && SetMenu(hwnd, bar);
    if (!mt_check(ok)) return 0;

    // Swap the third item's bitmap blue -> magenta, read back.
    MENUITEMINFOA swap = {0};
    swap.cbSize = sizeof(swap);
    swap.fMask = MIIM_BITMAP;
    swap.hbmpItem = g_bmp_magenta;
    ok = 1;
    ok = ok && mt_check(SetMenuItemInfoA(g_bitmaps, IDM_SWAP, FALSE,
                                         &swap));
    MENUITEMINFOA got;
    ok = ok && mt_check(mt_item_info(g_bitmaps, IDM_SWAP, MIIM_BITMAP,
                                     &got, NULL, 0));
    ok = ok && mt_check(got.hbmpItem == g_bmp_magenta);
    ok = ok && mt_check(mt_item_info(g_bitmaps, IDM_GREEN, MIIM_BITMAP,
                                     &got, NULL, 0));
    ok = ok && mt_check(got.hbmpItem == g_bmp_green);
    // Bitmap-only item: type and handle read back, no text.
    ok = ok && mt_check(mt_item_info(g_bitmaps, IDM_BITMAP_ONLY,
                                     MIIM_FTYPE | MIIM_BITMAP, &got,
                                     NULL, 0));
    ok = ok && mt_check((got.fType & MFT_BITMAP) != 0);
    ok = ok && mt_check(got.hbmpItem == g_bmp_red);
    char text[64];
    ok = ok && mt_check(mt_item_text(g_bitmaps, IDM_BITMAP_ONLY, text,
                                     sizeof(text)) == 0);
    ok = ok && mt_check(mt_item_info(g_bitmaps, IDM_CHECKED,
                                     MIIM_CHECKMARKS | MIIM_STATE, &got,
                                     NULL, 0));
    ok = ok && mt_check((got.fState & MFS_CHECKED) != 0);
    ok = ok && mt_check(got.hbmpChecked == g_bmp_checked);
    ok = ok && mt_check(got.hbmpUnchecked == g_bmp_unchecked);

    // Bitmap geometry through GetObjectA.
    BITMAP bm = {0};
    ok = ok && mt_check(GetObjectA(g_bmp_red, sizeof(bm), &bm) ==
                        (int)sizeof(bm));
    ok = ok && mt_check(bm.bmWidth == 32 && bm.bmHeight == 16);
    ok = ok && mt_check(bm.bmPlanes == 1);
    ok = ok && mt_check(bm.bmBitsPixel >= 24);
    BITMAP mono = {0};
    ok = ok && mt_check(GetObjectA(g_bmp_pattern, sizeof(mono), &mono) ==
                        (int)sizeof(mono));
    ok = ok && mt_check(mono.bmWidth == 16 && mono.bmHeight == 16);
    ok = ok && mt_check(mono.bmBitsPixel == 1);

    // BitBlt the green bitmap into a fresh bitmap; pixel survives.
    HDC screen = GetDC(hwnd);
    HBITMAP copy = screen ? CreateCompatibleBitmap(screen, 16, 16) : NULL;
    HDC src = screen ? CreateCompatibleDC(screen) : NULL;
    HDC dst = screen ? CreateCompatibleDC(screen) : NULL;
    int blt_ok = 0;
    if (copy && src && dst) {
        HGDIOBJ old_src = SelectObject(src, g_bmp_green);
        HGDIOBJ old_dst = SelectObject(dst, copy);
        blt_ok = BitBlt(dst, 0, 0, 16, 16, src, 0, 0, SRCCOPY);
        if (old_src) SelectObject(src, old_src);
        if (old_dst) SelectObject(dst, old_dst);
    }
    if (src) DeleteDC(src);
    if (dst) DeleteDC(dst);
    if (screen) ReleaseDC(hwnd, screen);
    ok = ok && mt_check(blt_ok);
    ok = ok && mt_check(copy != NULL);
    if (copy) {
        ok = ok && mt_check(pixel_is(hwnd, copy, 8, 8, RGB(48, 180, 80)));
        DeleteObject(copy);
    }

    ok = ok && mt_check(verify_colors(hwnd));
    ok = ok && mt_check(DrawMenuBar(hwnd));
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Open Bitmaps: a red bitmap-only item,");
        mt_label(hwnd, 44, "green/magenta squares, check-mark item.");
        mt_label(hwnd, 68, "Choose the red item, then Swapped bitmap.");
        mt_label(hwnd, 92, "Pixel colors were verified with GetPixel.");
        mt_status_at(hwnd, 132);
        mt_show(passed(), g_api_ok ? "Bitmap colors verified OK."
                                   : "Bitmap setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_BITMAP_ONLY:
            g_chose_bitmap_only = 1;
            mt_check(verify_colors(hwnd));
            mt_show(passed(), "Bitmap-only item chosen, colors intact.");
            break;
        case IDM_SWAP:
            g_chose_swap = 1;
            mt_check(verify_colors(hwnd));
            mt_show(passed(), "Swapped bitmap item chosen.");
            break;
        case IDM_CHECKED: {
            int before = (mt_item_state(g_bitmaps, IDM_CHECKED) &
                          MFS_CHECKED) != 0;
            DWORD previous = CheckMenuItem(
                g_bitmaps, IDM_CHECKED,
                MF_BYCOMMAND | (before ? MF_UNCHECKED : MF_CHECKED));
            int ok = mt_check(previous != (DWORD)-1);
            ok = ok && mt_check(((mt_item_state(g_bitmaps, IDM_CHECKED) &
                                  MFS_CHECKED) != 0) == !before);
            DrawMenuBar(hwnd);
            mt_show(passed(), ok ? "Check-mark item toggled."
                                 : "Check-mark toggle failed.");
            break;
        }
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Other bitmap item chosen.");
            break;
        }
        return 0;
    case WM_DESTROY:
        if (g_bmp_red) DeleteObject(g_bmp_red);
        if (g_bmp_green) DeleteObject(g_bmp_green);
        if (g_bmp_blue) DeleteObject(g_bmp_blue);
        if (g_bmp_magenta) DeleteObject(g_bmp_magenta);
        if (g_bmp_checked) DeleteObject(g_bmp_checked);
        if (g_bmp_unchecked) DeleteObject(g_bmp_unchecked);
        if (g_bmp_pattern) DeleteObject(g_bmp_pattern);
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenu2Bitmap", "Menu Test 2: Bitmaps", 560, 280)
