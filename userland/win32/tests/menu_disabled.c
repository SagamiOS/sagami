// Menu test: disabled / grayed items.
// Edit > Copy starts MF_GRAYED and Paste starts MF_DISABLED;
// neither may send WM_COMMAND while disabled. The enabled items
// unlock them one step at a time with EnableMenuItem, checking the
// previous state it returns and the state read back afterwards.
// Select All disables Delete through SetMenuItemInfoA.
// PASS needs Cut, Copy, Paste and Select All chosen in an order
// that unlocks everything. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_CUT 4401
#define IDM_COPY 4402
#define IDM_PASTE 4403
#define IDM_DELETE 4404
#define IDM_SELECTALL 4405
#define IDM_EXIT 4406

static HMENU g_edit;
static int g_api_ok;
static int g_copy_enabled;
static int g_paste_enabled;
static int g_got_paste;
static int g_delete_disabled;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_paste && g_delete_disabled;
}

static int is_disabled(UINT id) {
    return (mt_item_state(g_edit, id) & MFS_DISABLED) != 0;
}

// Enables an item with EnableMenuItem; the previous state it
// returns must show the item really was grayed/disabled before.
static int enable_item(HWND hwnd, UINT id) {
    BOOL previous = EnableMenuItem(g_edit, id, MF_BYCOMMAND | MF_ENABLED);
    int ok = mt_check(previous != (BOOL)-1);
    ok = ok && mt_check((previous & (MF_GRAYED | MF_DISABLED)) != 0);
    ok = ok && mt_check(!is_disabled(id));
    ok = ok && mt_check((GetMenuState(g_edit, id, MF_BYCOMMAND) &
                         (MF_GRAYED | MF_DISABLED)) == 0);
    DrawMenuBar(hwnd);
    return ok;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_edit = CreatePopupMenu();
    if (!mt_check(bar && g_edit)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_CUT, "Cu&t");
    ok = ok && AppendMenuA(g_edit, MF_STRING | MF_GRAYED, IDM_COPY,
                           "&Copy");
    ok = ok && AppendMenuA(g_edit, MF_STRING | MF_DISABLED, IDM_PASTE,
                           "&Paste");
    ok = ok && AppendMenuA(g_edit, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_DELETE, "&Delete");
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_SELECTALL,
                           "Select &All");
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_edit, "&Edit");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    ok = 1;
    ok = ok && mt_check(!is_disabled(IDM_CUT));
    ok = ok && mt_check(is_disabled(IDM_COPY));
    ok = ok && mt_check(is_disabled(IDM_PASTE));
    ok = ok && mt_check((GetMenuState(g_edit, IDM_COPY, MF_BYCOMMAND) &
                         MF_GRAYED) != 0);
    ok = ok && mt_check((GetMenuState(g_edit, IDM_PASTE, MF_BYCOMMAND) &
                         MF_DISABLED) != 0);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Edit menu: Copy and Paste start disabled.");
        mt_label(hwnd, 44, "1. Cut (enables Copy)  2. Copy (enables");
        mt_label(hwnd, 68, "Paste)  3. Paste  4. Select All.");
        mt_status_at(hwnd, 108);
        mt_show(passed(), g_api_ok ? "Initial disabled states OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_CUT:
            if (!g_copy_enabled && enable_item(hwnd, IDM_COPY))
                g_copy_enabled = 1;
            mt_show(passed(), "Cut chosen; Copy is now enabled.");
            break;
        case IDM_COPY:
            if (!g_copy_enabled) {
                // A disabled item must not send WM_COMMAND.
                mt_check(0);
                mt_show(passed(), "Copy fired while grayed.");
                break;
            }
            if (!g_paste_enabled && enable_item(hwnd, IDM_PASTE))
                g_paste_enabled = 1;
            mt_show(passed(), "Copy chosen; Paste is now enabled.");
            break;
        case IDM_PASTE:
            if (!g_paste_enabled) {
                mt_check(0);
                mt_show(passed(), "Paste fired while disabled.");
                break;
            }
            g_got_paste = 1;
            mt_show(passed(), "Paste chosen.");
            break;
        case IDM_SELECTALL: {
            MENUITEMINFOA info = {0};
            info.cbSize = sizeof(info);
            info.fMask = MIIM_STATE;
            info.fState = MFS_GRAYED;
            int ok = mt_check(
                SetMenuItemInfoA(g_edit, IDM_DELETE, FALSE, &info));
            ok = ok && mt_check(is_disabled(IDM_DELETE));
            DrawMenuBar(hwnd);
            if (ok) g_delete_disabled = 1;
            mt_show(passed(), "Select All chosen; Delete grayed.");
            break;
        }
        case IDM_DELETE:
            mt_show(passed(), "Delete chosen.");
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

MT_MAIN("SagamiTestMenuDisabled", "Menu Test: Disabled", 560, 260)
