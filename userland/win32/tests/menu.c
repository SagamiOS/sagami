// Test 5: Menu.
// Builds a real menu bar (File / Help, each a popup) with
// CreateMenu + CreatePopupMenu + AppendMenuA, attaches it with
// SetMenu, verifies it with GetMenu and calls DrawMenuBar.
//
// Honest limit: the SagamiOS runtime records menus but does not
// draw a menu bar yet (docs/win32-compatibility.md), so on SagamiOS
// the bar itself is not visible and cannot be clicked. The two
// buttons below therefore post the exact WM_COMMAND messages a
// menu click would send, which exercises the same handler a real
// menu selection uses (and on Windows the bar is clickable too).
// PASS needs the About and Toggle commands handled; the Exit
// command (menu or button) closes the window. Exit 0 after PASS.
#include "test_ext.h"

#define IDM_FILE_ABOUT 4001
#define IDM_FILE_TOGGLE 4002
#define IDM_FILE_EXIT 4003
#define IDM_HELP_ABOUT 4004
#define IDC_SIM_ABOUT 1001
#define IDC_SIM_TOGGLE 1002
#define IDC_SIM_EXIT 1003

static HWND g_status;
static int g_menu_ok;
static int g_got_about;
static int g_got_toggle;
static int g_toggled;

static void refresh_status(const char* last) {
    char buf[128];
    int i = 0;
    const char* head =
        (g_menu_ok && g_got_about && g_got_toggle) ? "PASS. " : "Pending. ";
    for (int j = 0; head[j]; ++j) buf[i++] = head[j];
    for (int j = 0; last[j] && i < 120; ++j) buf[i++] = last[j];
    buf[i] = '\0';
    SetWindowTextA(g_status, buf);
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    if (!bar || !file || !help) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(file, MF_STRING, IDM_FILE_ABOUT, "&About");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_FILE_TOGGLE, "&Toggle");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_FILE_EXIT, "E&xit");
    ok = ok && AppendMenuA(help, MF_STRING, IDM_HELP_ABOUT, "&About");
    ok = ok && AppendMenuA(bar, MF_POPUP, (UINT_PTR)file, "&File");
    ok = ok && AppendMenuA(bar, MF_POPUP, (UINT_PTR)help, "&Help");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && GetMenu(hwnd) == bar;
    ok = ok && DrawMenuBar(hwnd);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_menu_ok = build_menu(hwnd);
        CreateWindowExA(0, "STATIC",
                        "Menu bar: File (About / Toggle / Exit), Help (About).",
                        WS_CHILD | WS_VISIBLE, 24, 20, 460, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "STATIC",
                        "Bar not drawn yet on SagamiOS: use these buttons,",
                        WS_CHILD | WS_VISIBLE, 24, 44, 460, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "STATIC",
                        "they post the same WM_COMMAND a menu click sends.",
                        WS_CHILD | WS_VISIBLE, 24, 66, 460, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "File > About",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        24, 100, 130, 32, hwnd, (HMENU)IDC_SIM_ABOUT,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "File > Toggle",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        166, 100, 130, 32, hwnd, (HMENU)IDC_SIM_TOGGLE,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "File > Exit",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        308, 100, 130, 32, hwnd, (HMENU)IDC_SIM_EXIT,
                        (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 148, 460, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        refresh_status(g_menu_ok ? "Menu built and attached."
                                 : "FAIL: menu setup call failed.");
        return 0;
    case WM_COMMAND: {
        int id = (int)(wParam & 0xFFFF);
        // Buttons only translate into the menu command; the real
        // handling lives in the IDM_* cases below.
        if (id == IDC_SIM_ABOUT) id = IDM_FILE_ABOUT;
        if (id == IDC_SIM_TOGGLE) id = IDM_FILE_TOGGLE;
        if (id == IDC_SIM_EXIT) id = IDM_FILE_EXIT;
        switch (id) {
        case IDM_FILE_ABOUT:
        case IDM_HELP_ABOUT:
            g_got_about = 1;
            MessageBoxA(hwnd, "Menu command: About.", "Test 5: Menu",
                        MB_OK | MB_ICONINFORMATION);
            refresh_status("About command handled.");
            break;
        case IDM_FILE_TOGGLE:
            g_got_toggle = 1;
            g_toggled = !g_toggled;
            refresh_status(g_toggled ? "Toggle command handled (now on)."
                                     : "Toggle command handled (now off).");
            break;
        case IDM_FILE_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            break;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_menu_ok && g_got_about && g_got_toggle ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestMenu",
                                 "Test 5: Menu", 520, 260);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
