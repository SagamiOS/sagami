// Menu test: nested submenus.
// File > Recent > More > Deep items (three popup levels) and
// View > Zoom. Verifies the submenu chain by reading it back with
// GetSubMenu / GetMenuItemCount / GetMenuItemID / GetMenuStringA,
// checks that GetMenuState reports MF_POPUP with the item count in
// the high byte, and inserts an item into the deepest popup with
// InsertMenuItemA.
// PASS needs the self-checks plus a Deep item and a Zoom item
// chosen through the nested menus. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_DOC1 4201
#define IDM_DOC2 4202
#define IDM_DEEP1 4203
#define IDM_DEEP2 4204
#define IDM_DEEP3 4205
#define IDM_EXIT 4206
#define IDM_ZOOM50 4211
#define IDM_ZOOM100 4212
#define IDM_ZOOM200 4213

static int g_api_ok;
static int g_got_deep;
static int g_got_zoom;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_deep && g_got_zoom;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU recent = CreatePopupMenu();
    HMENU more = CreatePopupMenu();
    HMENU view = CreatePopupMenu();
    HMENU zoom = CreatePopupMenu();
    if (!mt_check(bar && file && recent && more && view && zoom)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(more, MF_STRING, IDM_DEEP1, "Deep &One");
    ok = ok && AppendMenuA(more, MF_STRING, IDM_DEEP2, "Deep &Two");
    // Insert a third deep item at the front of the deepest popup.
    ok = ok && mt_insert_item(more, 0, TRUE, IDM_DEEP3, "Deep &Zero");
    ok = ok && AppendMenuA(recent, MF_STRING, IDM_DOC1, "Doc &1");
    ok = ok && AppendMenuA(recent, MF_STRING, IDM_DOC2, "Doc &2");
    ok = ok && mt_add_popup(recent, more, "&More");
    ok = ok && mt_add_popup(file, recent, "&Recent");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && AppendMenuA(zoom, MF_STRING, IDM_ZOOM50, "50%");
    ok = ok && AppendMenuA(zoom, MF_STRING, IDM_ZOOM100, "100%");
    ok = ok && AppendMenuA(zoom, MF_STRING, IDM_ZOOM200, "200%");
    ok = ok && mt_add_popup(view, zoom, "&Zoom");
    ok = ok && mt_add_popup(bar, file, "&File");
    ok = ok && mt_add_popup(bar, view, "&View");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    char text[64];
    UINT state;
    ok = 1;
    ok = ok && mt_check(GetMenuItemCount(bar) == 2);
    ok = ok && mt_check(GetSubMenu(bar, 0) == file);
    ok = ok && mt_check(GetSubMenu(file, 0) == recent);
    ok = ok && mt_check(GetSubMenu(recent, 2) == more);
    ok = ok && mt_check(GetSubMenu(bar, 1) == view);
    ok = ok && mt_check(GetSubMenu(view, 0) == zoom);
    ok = ok && mt_check(GetMenuItemCount(more) == 3);
    ok = ok && mt_check(GetMenuItemID(more, 0) == IDM_DEEP3);
    ok = ok && mt_check(GetMenuItemID(more, 1) == IDM_DEEP1);
    ok = ok && mt_check(mt_item_text(more, IDM_DEEP1, text, sizeof(text)) > 0 &&
                        mt_streq(text, "Deep &One"));
    // A popup item reports MF_POPUP and its item count up high.
    state = GetMenuState(file, 0, MF_BYPOSITION);
    ok = ok && mt_check(state != (UINT)-1 && (state & MF_POPUP));
    ok = ok && mt_check((state >> 8) == 3);
    state = GetMenuState(recent, 2, MF_BYPOSITION);
    ok = ok && mt_check(state != (UINT)-1 && (state & MF_POPUP));
    ok = ok && mt_check((state >> 8) == 3);
    // A plain item has no submenu.
    ok = ok && mt_check(GetSubMenu(more, 0) == NULL);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Open File > Recent > More and pick a");
        mt_label(hwnd, 44, "Deep item, then View > Zoom > 100%.");
        mt_status_at(hwnd, 84);
        mt_show(passed(), g_api_ok ? "Nested menus read back OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_DEEP1:
        case IDM_DEEP2:
        case IDM_DEEP3:
            g_got_deep = 1;
            mt_show(passed(), "Deep item chosen.");
            break;
        case IDM_ZOOM50:
        case IDM_ZOOM100:
        case IDM_ZOOM200:
            g_got_zoom = 1;
            mt_show(passed(), "Zoom item chosen.");
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Other menu command received.");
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

MT_MAIN("SagamiTestMenuNested", "Menu Test: Nested", 560, 240)
