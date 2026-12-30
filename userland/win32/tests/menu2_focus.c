// Menu test 2: keyboard focus around menus.
// Two custom child windows (A and B) can hold the keyboard
// focus; clicking one calls SetFocus on it, and each child
// records WM_SETFOCUS / WM_KILLFOCUS with the other window in
// wParam. Guided sequence:
//   1. Click child A. GetFocus() must be A.
//   2. Choose File > Mark from the menu bar. When the command
//      arrives, focus must be back on (still on) A: opening and
//      closing a menu does not steal the focus permanently.
//      GetFocus() is also sampled inside WM_INITMENUPOPUP and
//      shown for diagnosis, but its value while the menu is
//      open is not part of PASS (the menu window itself may
//      hold focus then).
//   3. Click child B. A must get WM_KILLFOCUS(wParam=B) and B
//      WM_SETFOCUS(wParam=A); GetFocus() must be B.
//   4. Right-click and choose Mark from the context popup.
//      Focus must be B again when the command arrives.
//   5. Open File and press Esc to cancel; then click child A
//      once more and focus must return to A cleanly.
// PASS needs all five steps. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_MARK 5301
#define IDM_EXIT 5302
#define IDC_CHILD_A 2001
#define IDC_CHILD_B 2002

static HWND g_main;
static HWND g_child_a;
static HWND g_child_b;
static HMENU g_context;
static int g_api_ok;
static int g_step; // 0 click A, 1 bar Mark, 2 click B,
                   // 3 context Mark, 4 Esc+click A, 5 done
static int g_esc_cancelled;
static int g_menu_open;
static HWND g_focus_in_popup;
static int g_setfocus_a;
static int g_killfocus_a_to_b;
static int g_setfocus_b_from_a;

static int passed(void) {
    return g_api_ok && !mt_failures && g_step >= 5;
}

static void refresh(const char* last) { mt_show(passed(), last); }

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    g_context = CreatePopupMenu();
    if (!mt_check(bar && file && g_context)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(file, MF_STRING, IDM_MARK, "&Mark");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && AppendMenuA(g_context, MF_STRING, IDM_MARK, "&Mark");
    ok = ok && mt_add_popup(bar, file, "&File");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;
    ok = 1;
    ok = ok && mt_check(GetMenu(hwnd) == bar);
    ok = ok && mt_check(GetMenuItemCount(g_context) == 1);
    return ok;
}

// Child window: click to take focus, paints green while focused.
static LRESULT CALLBACK ChildProc(HWND hwnd, UINT msg, WPARAM wParam,
                                  LPARAM lParam) {
    switch (msg) {
    case WM_LBUTTONDOWN: {
        HWND previous = SetFocus(hwnd);
        (void)previous;
        InvalidateRect(hwnd, NULL, TRUE);
        // Tell the parent which child was clicked.
        char label[4] = {0, 0, 0, 0};
        GetWindowTextA(hwnd, label, sizeof(label));
        SendMessageA(g_main, WM_COMMAND,
                     (WPARAM)(label[0] == 'A' ? IDC_CHILD_A : IDC_CHILD_B),
                     (LPARAM)hwnd);
        return 0;
    }
    case WM_SETFOCUS:
        if (hwnd == g_child_a) ++g_setfocus_a;
        if (hwnd == g_child_b && (HWND)wParam == g_child_a)
            g_setfocus_b_from_a = 1;
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_KILLFOCUS:
        if (hwnd == g_child_a && (HWND)wParam == g_child_b)
            g_killfocus_a_to_b = 1;
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) {
            char label[4] = {0, 0, 0, 0};
            GetWindowTextA(hwnd, label, sizeof(label));
            int focused = GetFocus() == hwnd;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH brush = CreateSolidBrush(
                focused ? RGB(96, 192, 96) : RGB(200, 200, 200));
            if (brush) {
                FillRect(hdc, &rc, brush);
                DeleteObject(brush);
            }
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(0, 0, 0));
            char text[32] = "Child ";
            text[6] = label[0] ? label[0] : '?';
            text[7] = '\0';
            TextOutA(hdc, 12, 12, text, test_len(text));
            const char* hint = focused ? "focused" : "click to focus";
            TextOutA(hdc, 12, 36, hint, test_len(hint));
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

static void child_clicked(int is_a) {
    HWND want = is_a ? g_child_a : g_child_b;
    int ok = mt_check(GetFocus() == want);
    if (g_step == 0 && is_a && ok) {
        g_step = 1;
        refresh("Step 2: choose File > Mark.");
    } else if (g_step == 2 && !is_a) {
        ok = ok && mt_check(g_killfocus_a_to_b);
        ok = ok && mt_check(g_setfocus_b_from_a);
        ok = ok && mt_check(g_setfocus_a > 0);
        if (ok) {
            g_step = 3;
            refresh("Step 4: right-click, choose Mark.");
        } else {
            refresh("Focus change A->B not reported correctly.");
        }
    } else if (g_step == 4 && is_a && g_esc_cancelled && ok) {
        g_step = 5;
        refresh("Focus survived menus and returned to A.");
    } else if (ok) {
        refresh(is_a ? "Child A focused." : "Child B focused.");
    } else {
        refresh("GetFocus does not match the clicked child.");
    }
    InvalidateRect(g_child_a, NULL, TRUE);
    InvalidateRect(g_child_b, NULL, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_main = hwnd;
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "1. Click child A.  2. File > Mark.");
        mt_label(hwnd, 44, "3. Click child B.  4. Right-click > Mark.");
        mt_label(hwnd, 68, "5. Open File, press Esc, click A again.");
        g_child_a = CreateWindowExA(
            0, "SagamiTestMenu2FocusChild", "A",
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP, 24, 100, 200,
            80, hwnd, (HMENU)IDC_CHILD_A, (HINSTANCE)0, NULL);
        g_child_b = CreateWindowExA(
            0, "SagamiTestMenu2FocusChild", "B",
            WS_CHILD | WS_VISIBLE | WS_BORDER | WS_TABSTOP, 248, 100, 200,
            80, hwnd, (HMENU)IDC_CHILD_B, (HINSTANCE)0, NULL);
        if (!mt_check(g_child_a && g_child_b)) g_api_ok = 0;
        mt_status_at(hwnd, 196);
        refresh(g_api_ok ? "Step 1: click child A."
                         : "Menu/focus setup check failed.");
        return 0;
    case WM_INITMENUPOPUP:
        g_menu_open = 1;
        g_focus_in_popup = GetFocus(); // diagnosis only
        return 0;
    case WM_ENTERMENULOOP:
        g_menu_open = 1;
        return 0;
    case WM_EXITMENULOOP:
        if (g_menu_open && g_step == 4 && !g_esc_cancelled) {
            // The File menu was opened and closed without a
            // command in step 5: that is the Esc cancel (clicking
            // away also counts as cancelling the menu).
            g_esc_cancelled = 1;
            refresh("Menu cancelled. Now click child A.");
        }
        g_menu_open = 0;
        return 0;
    case WM_CONTEXTMENU: {
        if (g_step != 3) {
            refresh("Finish the earlier step first.");
            return 0;
        }
        int x = (short)(lParam & 0xFFFF);
        int y = (short)((lParam >> 16) & 0xFFFF);
        if (x == -1 && y == -1) {
            POINT pt = {260, 140};
            ClientToScreen(hwnd, &pt);
            x = (int)pt.x;
            y = (int)pt.y;
        }
        SetForegroundWindow(hwnd);
        int result = TrackPopupMenu(g_context,
                                    TPM_LEFTALIGN | TPM_TOPALIGN |
                                        TPM_RIGHTBUTTON,
                                    x, y, 0, hwnd, NULL);
        PostMessageA(hwnd, WM_NULL, 0, 0);
        if (!mt_check(result != 0))
            refresh("TrackPopupMenu failed.");
        return 0;
    }
    case WM_COMMAND: {
        UINT id = (UINT)(wParam & 0xFFFF);
        if (id == IDC_CHILD_A) {
            child_clicked(1);
        } else if (id == IDC_CHILD_B) {
            child_clicked(0);
        } else if (id == IDM_MARK) {
            if (g_step == 1) {
                int ok = mt_check(GetFocus() == g_child_a);
                (void)g_focus_in_popup;
                if (ok) {
                    g_step = 2;
                    refresh("Step 3: click child B.");
                } else {
                    refresh("Focus was not restored to A.");
                }
            } else if (g_step == 3) {
                int ok = mt_check(GetFocus() == g_child_b);
                if (ok) {
                    g_step = 4;
                    refresh("Step 5: open File, press Esc.");
                } else {
                    refresh("Focus was not restored to B.");
                }
            } else {
                if (g_step == 4) g_esc_cancelled = 0; // chose, not Esc
                refresh("Mark chosen.");
            }
            InvalidateRect(g_child_a, NULL, TRUE);
            InvalidateRect(g_child_b, NULL, TRUE);
        } else if (id == IDM_EXIT) {
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    WNDCLASSA child = {0};
    child.lpfnWndProc = ChildProc;
    child.hInstance = hInstance;
    child.hCursor = LoadCursorA(NULL, IDC_ARROW);
    child.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    child.lpszClassName = "SagamiTestMenu2FocusChild";
    if (!RegisterClassA(&child)) return 1;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestMenu2Focus",
                                 "Menu Test 2: Focus", 560, 300);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
