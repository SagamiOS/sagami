// Menu test 2: owner-drawn menu items.
// The Draw popup has two MF_OWNERDRAW items (Red item, Blue
// item) whose dwItemData carries a tag, plus a normal item for
// contrast. Setup reads the items back: fType must contain
// MFT_OWNERDRAW and dwItemData must round-trip.
// When the popup is shown the owner must receive:
//   WM_MEASUREITEM for each owner-drawn item (CtlType=ODT_MENU,
//   CtlID=0, itemID = command id, itemData = tag). The handler
//   answers itemWidth=190, itemHeight=30 (Red) / 22 (Blue).
//   WM_DRAWITEM to paint each item (CtlType=ODT_MENU, hDC set,
//   hwndItem = the popup menu, rcItem height matching the
//   measured height). The handler fills the rectangle with the
//   item color (inverted while ODS_SELECTED) and writes the
//   label with TextOutA.
// PASS needs both items measured, both drawn, and both chosen.
// Choosing both without any measure/draw message is reported as
// FAIL (owner-draw unsupported), not as a pass.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_RED 5401
#define IDM_BLUE 5402
#define IDM_PLAIN 5403
#define IDM_EXIT 5404
#define TAG_RED 0x0D1A
#define TAG_BLUE 0x0D1B

static HMENU g_draw;
static int g_api_ok;
static int g_measured_red;
static int g_measured_blue;
static int g_drawn_red;
static int g_drawn_blue;
static int g_draw_selected;
static int g_chose_red;
static int g_chose_blue;
static int g_unsupported_reported;

static int passed(void) {
    return g_api_ok && !mt_failures && g_measured_red &&
           g_measured_blue && g_drawn_red && g_drawn_blue &&
           g_chose_red && g_chose_blue;
}

static void refresh(const char* last) {
    char buf[160];
    int i = 0;
    for (int j = 0; last[j] && i < 90; ++j) buf[i++] = last[j];
    const char* mid = "  (measure/draw R:";
    for (int j = 0; mid[j]; ++j) buf[i++] = mid[j];
    buf[i++] = (char)('0' + (g_measured_red > 9 ? 9 : g_measured_red));
    buf[i++] = '/';
    buf[i++] = (char)('0' + (g_drawn_red > 9 ? 9 : g_drawn_red));
    const char* mid2 = " B:";
    for (int j = 0; mid2[j]; ++j) buf[i++] = mid2[j];
    buf[i++] = (char)('0' + (g_measured_blue > 9 ? 9 : g_measured_blue));
    buf[i++] = '/';
    buf[i++] = (char)('0' + (g_drawn_blue > 9 ? 9 : g_drawn_blue));
    const char* mid3 = " sel:";
    for (int j = 0; mid3[j]; ++j) buf[i++] = mid3[j];
    buf[i++] = (char)('0' + (g_draw_selected > 9 ? 9 : g_draw_selected));
    buf[i++] = ')';
    buf[i] = '\0';
    mt_show(passed(), buf);
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_draw = CreatePopupMenu();
    if (!mt_check(bar && g_draw)) return 0;
    int ok = 1;
    // For MF_OWNERDRAW, lpNewItem is the application-defined
    // value that arrives as itemData in MEASURE/DRAWITEM.
    ok = ok && AppendMenuA(g_draw, MF_OWNERDRAW, IDM_RED,
                           (LPCSTR)(UINT_PTR)TAG_RED);
    ok = ok && AppendMenuA(g_draw, MF_OWNERDRAW, IDM_BLUE,
                           (LPCSTR)(UINT_PTR)TAG_BLUE);
    ok = ok && AppendMenuA(g_draw, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_draw, MF_STRING, IDM_PLAIN, "&Plain item");
    ok = ok && AppendMenuA(g_draw, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_draw, "&Draw");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    MENUITEMINFOA info;
    ok = 1;
    ok = ok && mt_check(mt_item_info(g_draw, IDM_RED,
                                     MIIM_FTYPE | MIIM_DATA | MIIM_ID,
                                     &info, NULL, 0));
    ok = ok && mt_check((info.fType & MFT_OWNERDRAW) != 0);
    ok = ok && mt_check(info.wID == IDM_RED);
    ok = ok && mt_check(info.dwItemData == TAG_RED);
    ok = ok && mt_check(mt_item_info(g_draw, IDM_BLUE,
                                     MIIM_FTYPE | MIIM_DATA, &info,
                                     NULL, 0));
    ok = ok && mt_check((info.fType & MFT_OWNERDRAW) != 0);
    ok = ok && mt_check(info.dwItemData == TAG_BLUE);
    ok = ok && mt_check(mt_item_info(g_draw, IDM_PLAIN, MIIM_FTYPE,
                                     &info, NULL, 0));
    ok = ok && mt_check((info.fType & MFT_OWNERDRAW) == 0);
    return ok;
}

static LRESULT on_measure(WPARAM wParam, LPARAM lParam) {
    MEASUREITEMSTRUCT* mis = (MEASUREITEMSTRUCT*)lParam;
    if (!mt_check(mis != NULL)) return FALSE;
    mt_check(wParam == 0); // menu items use CtlID 0
    mt_check(mis->CtlType == ODT_MENU);
    mt_check(mis->CtlID == 0);
    if (mis->itemID == IDM_RED) {
        mt_check(mis->itemData == TAG_RED);
        mis->itemWidth = 190;
        mis->itemHeight = 30;
        ++g_measured_red;
    } else if (mis->itemID == IDM_BLUE) {
        mt_check(mis->itemData == TAG_BLUE);
        mis->itemWidth = 190;
        mis->itemHeight = 22;
        ++g_measured_blue;
    } else {
        mt_check(0); // measure for an item we did not make owner-drawn
        return FALSE;
    }
    refresh("WM_MEASUREITEM answered.");
    return TRUE;
}

static LRESULT on_draw(WPARAM wParam, LPARAM lParam) {
    DRAWITEMSTRUCT* dis = (DRAWITEMSTRUCT*)lParam;
    if (!mt_check(dis != NULL)) return FALSE;
    mt_check(wParam == 0);
    mt_check(dis->CtlType == ODT_MENU);
    mt_check(dis->CtlID == 0);
    mt_check(dis->hDC != NULL);
    mt_check((HMENU)dis->hwndItem == g_draw);
    int is_red = dis->itemID == IDM_RED;
    if (!is_red && dis->itemID != IDM_BLUE) {
        mt_check(0);
        return FALSE;
    }
    mt_check(dis->itemData == (is_red ? TAG_RED : TAG_BLUE));
    int want_height = is_red ? 30 : 22;
    int height = (int)(dis->rcItem.bottom - dis->rcItem.top);
    int width = (int)(dis->rcItem.right - dis->rcItem.left);
    mt_check(height == want_height);
    mt_check(width >= 100);
    int selected = (dis->itemState & ODS_SELECTED) != 0;
    if (selected) ++g_draw_selected;
    COLORREF fill = is_red ? RGB(220, 48, 48) : RGB(48, 96, 220);
    if (selected) fill = is_red ? RGB(120, 16, 16) : RGB(16, 32, 120);
    if (dis->hDC) {
        HBRUSH brush = CreateSolidBrush(fill);
        if (brush) {
            FillRect(dis->hDC, &dis->rcItem, brush);
            DeleteObject(brush);
        }
        SetBkMode(dis->hDC, TRANSPARENT);
        SetTextColor(dis->hDC, RGB(255, 255, 255));
        const char* label = is_red ? "Red owner item" : "Blue owner item";
        TextOutA(dis->hDC, (int)dis->rcItem.left + 10,
                 (int)dis->rcItem.top + 4, label, test_len(label));
    }
    if (is_red)
        ++g_drawn_red;
    else
        ++g_drawn_blue;
    return TRUE;
}

static void chosen(int is_red) {
    if (is_red)
        g_chose_red = 1;
    else
        g_chose_blue = 1;
    if (g_chose_red && g_chose_blue &&
        (!g_measured_red || !g_measured_blue || !g_drawn_red ||
         !g_drawn_blue) &&
        !g_unsupported_reported) {
        // Both items were clickable but never measured/drawn:
        // owner-draw is not implemented. Say so as FAIL.
        g_unsupported_reported = 1;
        mt_check(0);
        refresh("FAIL detail: no MEASURE/DRAWITEM delivered.");
        return;
    }
    refresh(is_red ? "Red owner item chosen."
                   : "Blue owner item chosen.");
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Open the Draw menu: Red and Blue items");
        mt_label(hwnd, 44, "are painted by this program through");
        mt_label(hwnd, 68, "WM_MEASUREITEM / WM_DRAWITEM.");
        mt_label(hwnd, 92, "Choose Red, then Blue.");
        mt_status_at(hwnd, 132);
        refresh(g_api_ok ? "Owner-draw items read back OK."
                         : "Menu setup check failed.");
        return 0;
    case WM_MEASUREITEM:
        return on_measure(wParam, lParam);
    case WM_DRAWITEM:
        return on_draw(wParam, lParam);
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_RED:
            chosen(1);
            break;
        case IDM_BLUE:
            chosen(0);
            break;
        case IDM_PLAIN:
            refresh("Plain item chosen (contrast).");
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            break;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenu2OwnerDraw", "Menu Test 2: Owner Draw", 560, 280)
