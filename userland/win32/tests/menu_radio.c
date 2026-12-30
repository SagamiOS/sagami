// Menu test: radio-check items.
// View > Size is a radio group (Small / Medium / Large) and
// View > Theme is a second one (Light / Dark). Setup selects
// Medium and Light with CheckMenuRadioItem; choosing an item
// re-checks its group, and after every change exactly one item
// per group must be checked with MFT_RADIOCHECK set. The Theme
// group is addressed by position to cover that form too.
// PASS needs Large, then Small, then Dark chosen. Exit 0 after.
#include "menu_test.h"

#define IDM_SMALL 4901
#define IDM_MEDIUM 4902
#define IDM_LARGE 4903
#define IDM_LIGHT 4904
#define IDM_DARK 4905
#define IDM_EXIT 4906

// Positions inside the View popup (separator at 3 and 6).
#define POS_LIGHT 4
#define POS_DARK 5

static HMENU g_view;
static int g_api_ok;
static int g_got_large;
static int g_got_small;
static int g_got_dark;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_large && g_got_small &&
           g_got_dark;
}

// Exactly `expected` is checked in the group, and every item in
// the group carries MFT_RADIOCHECK.
static int group_ok(UINT first, UINT last, UINT expected) {
    int ok = 1;
    for (UINT id = first; id <= last; ++id) {
        MENUITEMINFOA info;
        ok = ok && mt_check(mt_item_info(g_view, id,
                                         MIIM_STATE | MIIM_FTYPE, &info,
                                         NULL, 0));
        ok = ok && mt_check((info.fType & MFT_RADIOCHECK) != 0);
        ok = ok && mt_check(((info.fState & MFS_CHECKED) != 0) ==
                            (id == expected));
    }
    return ok;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_view = CreatePopupMenu();
    if (!mt_check(bar && g_view)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_SMALL, "&Small");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_MEDIUM, "&Medium");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_LARGE, "&Large");
    ok = ok && AppendMenuA(g_view, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_LIGHT, "L&ight");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_DARK, "&Dark");
    ok = ok && AppendMenuA(g_view, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_view, "&View");
    ok = ok && SetMenu(hwnd, bar);
    if (!mt_check(ok)) return 0;

    ok = 1;
    ok = ok && mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE,
                                           IDM_MEDIUM, MF_BYCOMMAND));
    ok = ok && mt_check(CheckMenuRadioItem(g_view, POS_LIGHT, POS_DARK,
                                           POS_LIGHT, MF_BYPOSITION));
    ok = ok && mt_check(group_ok(IDM_SMALL, IDM_LARGE, IDM_MEDIUM));
    ok = ok && mt_check(group_ok(IDM_LIGHT, IDM_DARK, IDM_LIGHT));
    ok = ok && mt_check(DrawMenuBar(hwnd));
    return ok;
}

static void choose_size(HWND hwnd, UINT id, const char* last) {
    int ok = mt_check(
        CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE, id, MF_BYCOMMAND));
    ok = ok && mt_check(group_ok(IDM_SMALL, IDM_LARGE, id));
    DrawMenuBar(hwnd);
    if (ok && id == IDM_LARGE) g_got_large = 1;
    if (ok && id == IDM_SMALL && g_got_large) g_got_small = 1;
    mt_show(passed(), last);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "In the View menu choose, in order:");
        mt_label(hwnd, 44, "1. Large   2. Small   3. Dark");
        mt_label(hwnd, 68, "Only one radio dot per group at a time.");
        mt_status_at(hwnd, 108);
        mt_show(passed(), g_api_ok ? "Radio groups start exclusive."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_SMALL:
            choose_size(hwnd, IDM_SMALL, "Small chosen.");
            break;
        case IDM_MEDIUM:
            choose_size(hwnd, IDM_MEDIUM, "Medium chosen.");
            break;
        case IDM_LARGE:
            choose_size(hwnd, IDM_LARGE, "Large chosen.");
            break;
        case IDM_LIGHT:
        case IDM_DARK: {
            UINT pos = (wParam & 0xFFFF) == IDM_DARK ? POS_DARK : POS_LIGHT;
            UINT id = (wParam & 0xFFFF) == IDM_DARK ? IDM_DARK : IDM_LIGHT;
            int ok = mt_check(CheckMenuRadioItem(g_view, POS_LIGHT, POS_DARK,
                                                 pos, MF_BYPOSITION));
            ok = ok && mt_check(group_ok(IDM_LIGHT, IDM_DARK, id));
            DrawMenuBar(hwnd);
            if (ok && id == IDM_DARK) g_got_dark = 1;
            mt_show(passed(), id == IDM_DARK ? "Dark chosen."
                                             : "Light chosen.");
            break;
        }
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

MT_MAIN("SagamiTestMenuRadio", "Menu Test: Radio Items", 560, 260)
