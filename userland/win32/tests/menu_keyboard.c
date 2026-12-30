// Menu test: keyboard operation.
// The bar has mnemonics (&File, &Edit, &Help). Drive it with the
// keyboard only: Alt or F10 to enter the menu bar, arrow keys to
// move, Enter to choose (or Alt+F, then N). The window proc only
// observes: WM_INITMENU / WM_INITMENUPOPUP / WM_MENUSELECT are
// counted for display, and PASS needs one menu WM_COMMAND that
// arrived this way. Setup also round-trips the default item of
// the File popup (SetMenuDefaultItem / GetMenuDefaultItem).
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_NEW 4501
#define IDM_OPEN 4502
#define IDM_EXIT 4503
#define IDM_COPY 4511
#define IDM_ABOUT 4521

static int g_api_ok;
static int g_got_command;
static int g_initmenu_seen;
static int g_popup_seen;
static int g_select_seen;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_command;
}

static void refresh(const char* last) {
    char buf[128];
    int i = 0;
    for (int j = 0; last[j] && i < 80; ++j) buf[i++] = last[j];
    const char* mid = "  (init/popup/select: ";
    for (int j = 0; mid[j]; ++j) buf[i++] = mid[j];
    buf[i++] = (char)('0' + (g_initmenu_seen > 9 ? 9 : g_initmenu_seen));
    buf[i++] = '/';
    buf[i++] = (char)('0' + (g_popup_seen > 9 ? 9 : g_popup_seen));
    buf[i++] = '/';
    buf[i++] = (char)('0' + (g_select_seen > 9 ? 9 : g_select_seen));
    buf[i++] = ')';
    buf[i] = '\0';
    mt_show(passed(), buf);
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
    ok = ok && AppendMenuA(edit, MF_STRING, IDM_COPY, "&Copy");
    ok = ok && AppendMenuA(help, MF_STRING, IDM_ABOUT, "&About");
    ok = ok && mt_add_popup(bar, file, "&File");
    ok = ok && mt_add_popup(bar, edit, "&Edit");
    ok = ok && mt_add_popup(bar, help, "&Help");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    char text[64];
    ok = 1;
    // Mnemonics are part of the stored text.
    ok = ok && mt_check(mt_item_text(file, IDM_NEW, text, sizeof(text)) > 0 &&
                        mt_streq(text, "&New"));
    // Default item: none at first, then Open, then cleared again.
    ok = ok && mt_check(GetMenuDefaultItem(file, FALSE, 0) == (UINT)-1);
    ok = ok && mt_check(SetMenuDefaultItem(file, IDM_OPEN, FALSE));
    ok = ok && mt_check(GetMenuDefaultItem(file, FALSE, 0) == IDM_OPEN);
    ok = ok && mt_check(GetMenuDefaultItem(file, TRUE, 0) == 1);
    ok = ok && mt_check((mt_item_state(file, IDM_OPEN) & MFS_DEFAULT) != 0);
    ok = ok && mt_check(SetMenuDefaultItem(file, (UINT)-1, FALSE));
    ok = ok && mt_check(GetMenuDefaultItem(file, FALSE, 0) == (UINT)-1);
    DrawMenuBar(hwnd);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Keyboard only: press Alt or F10, move");
        mt_label(hwnd, 44, "with the arrow keys, choose with Enter.");
        mt_label(hwnd, 68, "Alt+F then N also works. Esc cancels.");
        mt_status_at(hwnd, 108);
        refresh(g_api_ok ? "Waiting for a keyboard menu choice."
                         : "Menu setup check failed.");
        SetFocus(hwnd);
        return 0;
    case WM_INITMENU:
        ++g_initmenu_seen;
        refresh("Menu bar entered.");
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    case WM_INITMENUPOPUP:
        ++g_popup_seen;
        refresh("Popup opened.");
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    case WM_MENUSELECT:
        ++g_select_seen;
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_NEW:
        case IDM_OPEN:
        case IDM_COPY:
        case IDM_ABOUT:
            g_got_command = 1;
            refresh("Menu command received.");
            break;
        case IDM_EXIT:
            g_got_command = 1;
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

MT_MAIN("SagamiTestMenuKeyboard", "Menu Test: Keyboard", 560, 260)
