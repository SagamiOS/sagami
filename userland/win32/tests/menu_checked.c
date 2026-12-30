// Menu test: checked items.
// View > Toolbar starts checked (MF_CHECKED), Status Bar starts
// unchecked, Word Wrap is checked at setup through
// SetMenuItemInfoA (MIIM_STATE). Clicking an item toggles it with
// CheckMenuItem (Word Wrap via SetMenuItemInfoA); the previous
// state each call returns and the state read back with
// GetMenuState / GetMenuItemInfoA must agree.
// PASS needs all three items toggled once. Exit 0 after PASS.
#include "menu_test.h"

#define IDM_TOOLBAR 4301
#define IDM_STATUSBAR 4302
#define IDM_WORDWRAP 4303
#define IDM_EXIT 4304

static HMENU g_view;
static int g_api_ok;
static int g_toggled_toolbar;
static int g_toggled_statusbar;
static int g_toggled_wordwrap;

static int passed(void) {
    return g_api_ok && !mt_failures && g_toggled_toolbar &&
           g_toggled_statusbar && g_toggled_wordwrap;
}

static int is_checked(UINT id) {
    return (mt_item_state(g_view, id) & MFS_CHECKED) != 0;
}

// Toggles one item with CheckMenuItem and verifies both the
// previous state it returns and the state read back afterwards.
static int toggle_with_check_menu_item(HWND hwnd, UINT id) {
    int before = is_checked(id);
    DWORD previous = CheckMenuItem(
        g_view, id, MF_BYCOMMAND | (before ? MF_UNCHECKED : MF_CHECKED));
    int ok = mt_check(previous != (DWORD)-1);
    ok = ok && mt_check(((previous & MF_CHECKED) != 0) == before);
    ok = ok && mt_check(is_checked(id) == !before);
    ok = ok && mt_check((GetMenuState(g_view, id, MF_BYCOMMAND) &
                         MF_CHECKED) == (before ? 0u : (UINT)MF_CHECKED));
    DrawMenuBar(hwnd);
    return ok;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_view = CreatePopupMenu();
    if (!mt_check(bar && g_view)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_view, MF_STRING | MF_CHECKED, IDM_TOOLBAR,
                           "&Toolbar");
    ok = ok && AppendMenuA(g_view, MF_STRING | MF_UNCHECKED, IDM_STATUSBAR,
                           "&Status Bar");
    ok = ok && AppendMenuA(g_view, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_WORDWRAP, "&Word Wrap");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_view, "&View");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    // Check Word Wrap through SetMenuItemInfoA instead of flags.
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STATE;
    info.fState = MFS_CHECKED;
    ok = 1;
    ok = ok && mt_check(SetMenuItemInfoA(g_view, IDM_WORDWRAP, FALSE, &info));
    ok = ok && mt_check(is_checked(IDM_TOOLBAR));
    ok = ok && mt_check(!is_checked(IDM_STATUSBAR));
    ok = ok && mt_check(is_checked(IDM_WORDWRAP));
    ok = ok && mt_check((GetMenuState(g_view, IDM_TOOLBAR, MF_BYCOMMAND) &
                         MF_CHECKED) != 0);
    DrawMenuBar(hwnd);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "In the View menu, click Toolbar,");
        mt_label(hwnd, 44, "Status Bar and Word Wrap once each.");
        mt_label(hwnd, 68, "Each click toggles its check mark.");
        mt_status_at(hwnd, 108);
        mt_show(passed(), g_api_ok ? "Initial check states OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_TOOLBAR:
            if (toggle_with_check_menu_item(hwnd, IDM_TOOLBAR))
                g_toggled_toolbar = 1;
            mt_show(passed(), "Toolbar toggled.");
            break;
        case IDM_STATUSBAR:
            if (toggle_with_check_menu_item(hwnd, IDM_STATUSBAR))
                g_toggled_statusbar = 1;
            mt_show(passed(), "Status Bar toggled.");
            break;
        case IDM_WORDWRAP: {
            int before = is_checked(IDM_WORDWRAP);
            MENUITEMINFOA info = {0};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_STATE;
            info.fState = before ? MFS_UNCHECKED : MFS_CHECKED;
            int ok = mt_check(
                SetMenuItemInfoA(g_view, IDM_WORDWRAP, FALSE, &info));
            ok = ok && mt_check(is_checked(IDM_WORDWRAP) == !before);
            DrawMenuBar(hwnd);
            if (ok) g_toggled_wordwrap = 1;
            mt_show(passed(), "Word Wrap toggled.");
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

MT_MAIN("SagamiTestMenuChecked", "Menu Test: Checked", 560, 260)
