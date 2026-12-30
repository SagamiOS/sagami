// Menu test: context menu.
// Right-clicking the client area (or Shift+F10) sends
// WM_CONTEXTMENU; the handler shows a popup with TrackPopupMenu
// at the reported screen position and the choice arrives as
// WM_COMMAND. A button shows the same popup with TPM_RETURNCMD,
// where the chosen id is the return value instead. Setup verifies
// the popup by reading it back and round-trips its default item.
// PASS needs a choice from the right-click menu and one from the
// TPM_RETURNCMD menu. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_REFRESH 4601
#define IDM_PROPERTIES 4602
#define IDM_CLOSE 4603
#define IDC_RETURNCMD 1001

static HMENU g_popup;
static int g_api_ok;
static int g_context_seen;
static int g_got_context_choice;
static int g_got_returncmd_choice;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_context_choice &&
           g_got_returncmd_choice;
}

static int build_popup(void) {
    g_popup = CreatePopupMenu();
    if (!mt_check(g_popup != NULL)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_popup, MF_STRING, IDM_REFRESH, "&Refresh");
    ok = ok && AppendMenuA(g_popup, MF_SEPARATOR, 0, NULL);
    ok = ok && mt_insert_item(g_popup, 2, TRUE, IDM_PROPERTIES,
                              "&Properties");
    ok = ok && AppendMenuA(g_popup, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_popup, MF_STRING, IDM_CLOSE, "&Close");
    if (!mt_check(ok)) return 0;

    char text[64];
    ok = 1;
    ok = ok && mt_check(GetMenuItemCount(g_popup) == 5);
    ok = ok && mt_check(GetMenuItemID(g_popup, 2) == IDM_PROPERTIES);
    ok = ok && mt_check(
                   mt_item_text(g_popup, IDM_REFRESH, text, sizeof(text)) > 0 &&
                   mt_streq(text, "&Refresh"));
    ok = ok && mt_check(SetMenuDefaultItem(g_popup, IDM_REFRESH, FALSE));
    ok = ok && mt_check(GetMenuDefaultItem(g_popup, FALSE,
                                           GMDI_USEDISABLED) == IDM_REFRESH);
    return ok;
}

// Shows the popup at screen coordinates (x, y). With return_cmd
// the chosen id comes back as the return value; without it the
// choice is posted as WM_COMMAND.
static int show_popup(HWND hwnd, int x, int y, int return_cmd) {
    UINT flags = TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON;
    if (return_cmd) flags |= TPM_RETURNCMD;
    SetForegroundWindow(hwnd);
    int result = TrackPopupMenu(g_popup, flags, x, y, 0, hwnd, NULL);
    // Classic pairing so the menu dismisses cleanly on Windows.
    PostMessageA(hwnd, WM_NULL, 0, 0);
    return result;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_popup();
        mt_label(hwnd, 20, "1. Right-click this window (or Shift+F10)");
        mt_label(hwnd, 44, "and choose Refresh or Properties.");
        mt_label(hwnd, 68, "2. Click the button and choose an item");
        mt_label(hwnd, 92, "from the TPM_RETURNCMD menu.");
        mt_button(hwnd, IDC_RETURNCMD, 24, 124, 220, "Show return-cmd menu");
        mt_status_at(hwnd, 172);
        mt_show(passed(), g_api_ok ? "Popup built and read back OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_CONTEXTMENU: {
        int x = (short)(lParam & 0xFFFF);
        int y = (short)((lParam >> 16) & 0xFFFF);
        if (x == -1 && y == -1) {
            // Keyboard invocation: use the client-area center.
            RECT rc;
            POINT pt = {0, 0};
            if (GetClientRect(hwnd, &rc)) {
                pt.x = (rc.left + rc.right) / 2;
                pt.y = (rc.top + rc.bottom) / 2;
            }
            ClientToScreen(hwnd, &pt);
            x = (int)pt.x;
            y = (int)pt.y;
        }
        g_context_seen = 1;
        int ok = mt_check(show_popup(hwnd, x, y, 0) != 0);
        mt_show(passed(), ok ? "Context menu closed."
                              : "TrackPopupMenu failed.");
        return 0;
    }
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDC_RETURNCMD: {
            POINT pt = {24, 160};
            ClientToScreen(hwnd, &pt);
            int chosen = show_popup(hwnd, (int)pt.x, (int)pt.y, 1);
            if (chosen == IDM_REFRESH || chosen == IDM_PROPERTIES) {
                g_got_returncmd_choice = 1;
                mt_show(passed(), "TPM_RETURNCMD returned the item id.");
            } else if (chosen == IDM_CLOSE) {
                mt_show(passed(), "TPM_RETURNCMD returned Close.");
            } else {
                mt_show(passed(), "Return-cmd menu cancelled.");
            }
            break;
        }
        case IDM_REFRESH:
        case IDM_PROPERTIES:
            if (g_context_seen) g_got_context_choice = 1;
            mt_show(passed(), "Context menu item chosen.");
            break;
        case IDM_CLOSE:
            mt_show(passed(), "Close chosen (window stays open).");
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

MT_MAIN("SagamiTestMenuContext", "Menu Test: Context Menu", 560, 280)
