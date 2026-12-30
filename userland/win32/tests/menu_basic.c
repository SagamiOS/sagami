// Menu test: basic menu bar.
// Builds File / Edit / Help popups with CreateMenu, CreatePopupMenu
// and AppendMenuA, inserts one item with InsertMenuItemA, attaches
// the bar with SetMenu and verifies the result by reading it back
// (GetMenu, GetMenuItemCount, GetSubMenu, GetMenuItemID,
// GetMenuStringA, GetMenuState, IsMenu). LoadMenuA/W with no
// resources must fail with NULL and a last-error code.
// PASS needs the self-checks plus File > New and Help > About
// chosen from the bar. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_NEW 4101
#define IDM_OPEN 4102
#define IDM_SAVE 4103
#define IDM_EXIT 4104
#define IDM_COPY 4111
#define IDM_PASTE 4112
#define IDM_ABOUT 4121

static int g_api_ok;
static int g_got_new;
static int g_got_about;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_new && g_got_about;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU edit = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    if (!mt_check(bar && file && edit && help)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(file, MF_STRING, IDM_NEW, "&New");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_OPEN, "&Open");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_EXIT, "E&xit");
    // Insert Save before the separator (position 2).
    ok = ok && mt_insert_item(file, 2, TRUE, IDM_SAVE, "&Save");
    ok = ok && AppendMenuA(edit, MF_STRING, IDM_COPY, "&Copy");
    ok = ok && AppendMenuA(edit, MF_STRING, IDM_PASTE, "&Paste");
    ok = ok && AppendMenuA(help, MF_STRING, IDM_ABOUT, "&About");
    ok = ok && mt_add_popup(bar, file, "&File");
    ok = ok && mt_add_popup(bar, edit, "&Edit");
    ok = ok && mt_add_popup(bar, help, "&Help");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    char text[64];
    ok = 1;
    ok = ok && mt_check(IsMenu(bar) && IsMenu(file));
    ok = ok && mt_check(GetMenu(hwnd) == bar);
    ok = ok && mt_check(GetMenuItemCount(bar) == 3);
    ok = ok && mt_check(GetSubMenu(bar, 0) == file);
    ok = ok && mt_check(GetSubMenu(bar, 2) == help);
    ok = ok && mt_check(GetMenuItemCount(file) == 5);
    ok = ok && mt_check(GetMenuItemID(file, 0) == IDM_NEW);
    ok = ok && mt_check(GetMenuItemID(file, 2) == IDM_SAVE);
    ok = ok && mt_check(GetMenuItemID(file, 3) == 0); // separator
    ok = ok && mt_check(mt_item_text(file, IDM_SAVE, text, sizeof(text)) > 0 &&
                        mt_streq(text, "&Save"));
    ok = ok && mt_check(GetMenuState(file, IDM_NEW, MF_BYCOMMAND) !=
                        (UINT)-1);
    ok = ok && mt_check(GetMenuState(file, 9999, MF_BYCOMMAND) == (UINT)-1);

    // No resources are linked into this .exe, so LoadMenu must
    // fail cleanly instead of returning a bogus handle.
    SetLastError(0);
    ok = ok && mt_check(LoadMenuA(NULL, "NoSuchMenu") == NULL);
    ok = ok && mt_check(GetLastError() != 0);
    WCHAR wide_name[16];
    mt_widen(wide_name, "NoSuchMenu");
    SetLastError(0);
    ok = ok && mt_check(LoadMenuW(NULL, wide_name) == NULL);
    ok = ok && mt_check(GetLastError() != 0);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Use the menu bar above: File > New,");
        mt_label(hwnd, 44, "then Help > About. File > Exit closes.");
        mt_status_at(hwnd, 84);
        mt_show(passed(), g_api_ok ? "Menu built and read back OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_NEW:
            g_got_new = 1;
            mt_show(passed(), "File > New chosen.");
            break;
        case IDM_ABOUT:
            g_got_about = 1;
            mt_show(passed(), "Help > About chosen.");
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

MT_MAIN("SagamiTestMenuBasic", "Menu Test: Basic", 560, 240)
