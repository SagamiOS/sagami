// Menu test 2: menu message delivery order and parameters.
// Four guided phases, in order:
//   1. File > New from the menu bar. Expected order:
//      WM_ENTERMENULOOP(wParam=FALSE) -> WM_INITMENU(bar) ->
//      WM_INITMENUPOPUP(File, position 0, not system) ->
//      WM_MENUSELECT(New, File) -> WM_UNINITMENUPOPUP(File) ->
//      WM_MENUSELECT(closed: HIWORD=0xFFFF, lParam=NULL) ->
//      WM_EXITMENULOOP(FALSE) -> WM_COMMAND(New).
//   2. Right-click and choose Refresh. WM_CONTEXTMENU comes
//      first, then the same chain with wParam=TRUE for
//      ENTER/EXITMENULOOP, and WM_COMMAND only after
//      TrackPopupMenu has returned to the WM_CONTEXTMENU handler.
//   3. Open File, press Y (no mnemonic: WM_MENUCHAR, answered
//      MNC_IGNORE so the menu stays open), then Z (WM_MENUCHAR
//      again, answered MNC_EXECUTE for item 0, which must choose
//      New). WM_MENUCHAR parameters are checked: character in
//      LOWORD(wParam), MF_POPUP in HIWORD(wParam), the File
//      popup in lParam.
//   4. Click the button: it disables and re-enables the window.
//      EnableWindow must send WM_CANCELMODE (wParam=lParam=0)
//      while disabling.
// Every event is appended to an on-screen log (one letter per
// message) so the observed order can be read directly. Wrong
// parameters or a wrong order record a failure (FAIL), they do
// not pass silently. PASS needs all four phases. Exit 0 after
// PASS, 2 before.
#include "menu_test.h"

#define IDM_NEW 5101
#define IDM_OPEN 5102
#define IDM_ABOUT 5103
#define IDM_EXIT 5104
#define IDM_REFRESH 5111
#define IDM_PROPERTIES 5112
#define IDC_CANCEL 1001

static HMENU g_bar;
static HMENU g_file;
static HMENU g_context;
static HWND g_log_label;
static int g_api_ok;
static int g_phase; // 0 bar, 1 context, 2 menuchar, 3 cancel, 4 done
static int g_stage;
static int g_track_returned;
static int g_in_track;
static int g_menuchar_z_seen;
static char g_log[96];
static int g_log_len;

static int passed(void) {
    return g_api_ok && !mt_failures && g_phase >= 4;
}

static void refresh(const char* last) {
    char buf[128];
    int i = 0;
    const char* head = "Log: ";
    for (int j = 0; head[j]; ++j) buf[i++] = head[j];
    int start = g_log_len > 48 ? g_log_len - 48 : 0;
    for (int j = start; j < g_log_len && i < 120; ++j) {
        buf[i++] = g_log[j];
        buf[i++] = ' ';
    }
    buf[i] = '\0';
    if (g_log_label) SetWindowTextA(g_log_label, buf);
    mt_show(passed(), last);
}

static void record(char code) {
    if (g_log_len < (int)sizeof(g_log) - 1) g_log[g_log_len++] = code;
    g_log[g_log_len] = '\0';
}

static int build_menu(HWND hwnd) {
    g_bar = CreateMenu();
    g_file = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    g_context = CreatePopupMenu();
    if (!mt_check(g_bar && g_file && help && g_context)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_file, MF_STRING, IDM_NEW, "&New");
    ok = ok && AppendMenuA(g_file, MF_STRING, IDM_OPEN, "&Open");
    ok = ok && AppendMenuA(g_file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_file, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && AppendMenuA(help, MF_STRING, IDM_ABOUT, "&About");
    ok = ok && AppendMenuA(g_context, MF_STRING, IDM_REFRESH, "&Refresh");
    ok = ok && AppendMenuA(g_context, MF_STRING, IDM_PROPERTIES,
                           "&Properties");
    ok = ok && mt_add_popup(g_bar, g_file, "&File");
    ok = ok && mt_add_popup(g_bar, help, "&Help");
    ok = ok && SetMenu(hwnd, g_bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;
    ok = 1;
    ok = ok && mt_check(GetMenu(hwnd) == g_bar);
    ok = ok && mt_check(GetSubMenu(g_bar, 0) == g_file);
    ok = ok && mt_check(GetMenuItemCount(g_context) == 2);
    return ok;
}

// Advances the current phase when `stage` is the expected one.
static void advance(int stage) {
    if (g_stage == stage) g_stage = stage + 1;
}

// In phase 1 only events from inside the TrackPopupMenu call
// count; using the menu bar then is a detour, not a failure.
static int detour(void) { return g_phase == 1 && !g_in_track; }

static void phase_done(const char* last) {
    ++g_phase;
    g_stage = 0;
    g_track_returned = 0;
    g_menuchar_z_seen = 0;
    refresh(last);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "1. Choose File > New from the menu bar.");
        mt_label(hwnd, 44, "2. Right-click here, choose Refresh.");
        mt_label(hwnd, 68, "3. Open File, press Y, then press Z.");
        mt_label(hwnd, 92, "4. Click the button (WM_CANCELMODE).");
        mt_button(hwnd, IDC_CANCEL, 24, 124, 240, "Disable / enable window");
        g_log_label = CreateWindowExA(0, "STATIC", "Log:",
                                      WS_CHILD | WS_VISIBLE, 24, 168, 520,
                                      22, hwnd, (HMENU)0, (HINSTANCE)0,
                                      NULL);
        mt_status_at(hwnd, 196);
        refresh(g_api_ok ? "Phase 1: File > New."
                         : "Menu setup check failed.");
        return 0;
    case WM_ENTERMENULOOP: {
        record('E');
        if (detour()) return 0;
        // A fresh opening after a cancelled one restarts the phase.
        if ((g_phase == 0 || g_phase == 2) && g_stage >= 7) g_stage = 0;
        if (g_phase == 2) g_menuchar_z_seen = 0;
        int want_track = (g_phase == 1);
        if (g_phase <= 2) {
            mt_check((int)wParam == want_track);
            mt_check(lParam == 0);
            advance(0);
        }
        refresh("Menu loop entered.");
        return 0;
    }
    case WM_INITMENU:
        record('I');
        if (detour()) return 0;
        if (g_phase <= 2) {
            HMENU want = (g_phase == 1) ? g_context : g_bar;
            mt_check((HMENU)wParam == want);
            mt_check(lParam == 0);
            advance(1);
        }
        refresh("WM_INITMENU.");
        return 0;
    case WM_INITMENUPOPUP:
        record('P');
        if (detour()) return 0;
        if (g_phase <= 2) {
            HMENU want = (g_phase == 1) ? g_context : g_file;
            if ((HMENU)wParam == want) {
                mt_check((lParam & 0xFFFF) == 0); // position
                mt_check(((lParam >> 16) & 0xFFFF) == 0); // not system
                advance(2);
            }
        }
        refresh("Popup opened.");
        return 0;
    case WM_MENUSELECT: {
        int closed = ((wParam >> 16) & 0xFFFF) == 0xFFFF;
        record(closed ? 's' : 'S');
        if (detour()) return 0;
        if (closed) {
            if (g_phase <= 2) {
                mt_check(lParam == 0);
                advance(g_phase == 2 ? 6 : 5);
            }
            refresh("Menu selection closed.");
        } else if (g_phase == 0 || g_phase == 1) {
            UINT want_id = (g_phase == 1) ? IDM_REFRESH : IDM_NEW;
            HMENU want_menu = (g_phase == 1) ? g_context : g_file;
            if ((wParam & 0xFFFF) == want_id) {
                mt_check((HMENU)lParam == want_menu);
                mt_check(((wParam >> 16) & MF_POPUP) == 0);
                advance(3);
            }
            refresh("Item highlighted (WM_MENUSELECT).");
        }
        return 0;
    }
    case WM_UNINITMENUPOPUP:
        record('U');
        if (detour()) return 0;
        if (g_phase <= 2) {
            HMENU want = (g_phase == 1) ? g_context : g_file;
            if ((HMENU)wParam == want) {
                // High word is MF_SYSMENU for the window menu,
                // otherwise 0.
                mt_check(((lParam >> 16) & 0xFFFF) == 0);
                advance(g_phase == 2 ? 5 : 4);
            }
        }
        refresh("Popup closed (WM_UNINITMENUPOPUP).");
        return 0;
    case WM_EXITMENULOOP:
        record('X');
        if (detour()) return 0;
        if (g_phase <= 2) {
            int want_track = (g_phase == 1);
            mt_check((int)wParam == want_track);
            mt_check(lParam == 0);
            advance(g_phase == 2 ? 7 : 6);
            // Cancelled before the expected item: allow a retry.
            if (g_stage < (g_phase == 2 ? 8 : 7)) g_stage = 0;
        }
        refresh("Menu loop exited.");
        return 0;
    case WM_MENUCHAR: {
        record('H');
        int ch = (int)(wParam & 0xFFFF);
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        if (g_phase == 2 && (ch == 'Y' || ch == 'Z')) {
            if (g_stage < 3) {
                // Menu bar active but File popup not open yet.
                refresh("Open the File popup first, then Y, Z.");
                return (LRESULT)(MNC_IGNORE << 16);
            }
            mt_check(((wParam >> 16) & 0xFFFF) == MF_POPUP);
            mt_check((HMENU)lParam == g_file);
            if (ch == 'Y') {
                advance(3);
                refresh("WM_MENUCHAR Y: MNC_IGNORE, menu stays.");
                return (LRESULT)(MNC_IGNORE << 16);
            }
            g_menuchar_z_seen = 1;
            advance(4);
            refresh("WM_MENUCHAR Z: MNC_EXECUTE item 0.");
            return (LRESULT)((MNC_EXECUTE << 16) | 0);
        }
        refresh("WM_MENUCHAR (ignored).");
        return (LRESULT)(MNC_IGNORE << 16);
    }
    case WM_CONTEXTMENU: {
        record('T');
        if (g_phase != 1) {
            refresh("Finish the earlier phase first.");
            return 0;
        }
        mt_check((HWND)wParam == hwnd);
        int x = (short)(lParam & 0xFFFF);
        int y = (short)((lParam >> 16) & 0xFFFF);
        if (x == -1 && y == -1) {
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
        g_stage = 0;
        g_track_returned = 0;
        SetForegroundWindow(hwnd);
        g_in_track = 1;
        int result = TrackPopupMenu(g_context,
                                    TPM_LEFTALIGN | TPM_TOPALIGN |
                                        TPM_RIGHTBUTTON,
                                    x, y, 0, hwnd, NULL);
        g_in_track = 0;
        PostMessageA(hwnd, WM_NULL, 0, 0);
        record('R');
        g_track_returned = 1;
        if (!mt_check(result != 0)) {
            refresh("TrackPopupMenu failed.");
        } else if (g_stage == 7) {
            g_stage = 8; // now WM_COMMAND may arrive
            refresh("TrackPopupMenu returned; waiting command.");
        } else {
            g_stage = 0; // cancelled: right-click again
            refresh("Context menu cancelled; retry phase 2.");
        }
        return 0;
    }
    case WM_CANCELMODE:
        record('N');
        mt_check(wParam == 0 && lParam == 0);
        refresh("WM_CANCELMODE received.");
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    case WM_COMMAND: {
        UINT id = (UINT)(wParam & 0xFFFF);
        UINT source = (UINT)((wParam >> 16) & 0xFFFF);
        if (id == IDC_CANCEL) {
            if (g_phase != 3) {
                refresh("Finish phases 1-3 first.");
                return 0;
            }
            int before = g_log_len;
            EnableWindow(hwnd, FALSE);
            int saw_cancel = 0;
            for (int i = before; i < g_log_len; ++i)
                if (g_log[i] == 'N') saw_cancel = 1;
            int ok = mt_check(saw_cancel);
            ok = ok && mt_check(!IsWindowEnabled(hwnd));
            EnableWindow(hwnd, TRUE);
            ok = ok && mt_check(IsWindowEnabled(hwnd));
            if (ok)
                phase_done("All menu message phases verified.");
            else
                refresh("No WM_CANCELMODE from EnableWindow.");
            return 0;
        }
        record('C');
        // Menu commands: HIWORD(wParam)=0, lParam=0.
        if (id == IDM_NEW || id == IDM_REFRESH) {
            mt_check(source == 0);
            mt_check(lParam == 0);
        }
        if (g_phase == 0 && id == IDM_NEW) {
            if (g_stage == 7)
                phase_done("Phase 2: right-click, choose Refresh.");
            else {
                mt_check(0); // command before EXITMENULOOP
                refresh("WM_COMMAND arrived out of order.");
            }
        } else if (g_phase == 1 && id == IDM_REFRESH) {
            if (g_stage == 8 && g_track_returned)
                phase_done("Phase 3: open File, press Y then Z.");
            else {
                mt_check(0); // command before TrackPopupMenu returned
                refresh("WM_COMMAND arrived out of order.");
            }
        } else if (g_phase == 2 && id == IDM_NEW) {
            if (g_stage == 8 && g_menuchar_z_seen)
                phase_done("Phase 4: click the button.");
            else if (g_menuchar_z_seen) {
                mt_check(0);
                refresh("WM_COMMAND arrived out of order.");
            } else {
                g_stage = 0;
                refresh("Use Y then Z in the File menu.");
            }
        } else if (id == IDM_EXIT) {
            DestroyWindow(hwnd);
        } else {
            refresh("Other command received.");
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

MT_MAIN("SagamiTestMenu2Message", "Menu Test 2: Messages", 560, 300)
