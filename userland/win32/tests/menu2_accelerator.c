// Menu test 2: keyboard accelerators.
// An accelerator table is created at run time with
// CreateAcceleratorTableA (no resources involved):
//   Ctrl+N -> New, Ctrl+O -> Open, F2 -> Rename,
//   Alt+R -> Refresh, Shift+F3 -> Save.
// The message loop calls TranslateAcceleratorA before
// TranslateMessage/DispatchMessageA, as a real application
// does. A translated keystroke must arrive as WM_COMMAND with
// HIWORD(wParam)=1 and lParam=0 (menu commands have HIWORD=0,
// control notifications carry the control handle in lParam);
// the same ids are also on the File menu, where choosing them
// must show HIWORD=0 instead. That distinction is checked.
// LoadAcceleratorsA with a name that has no resource behind it
// must fail cleanly (NULL + last-error), like LoadMenu.
// PASS needs Ctrl+N, F2 and Alt+R received as accelerator
// commands, plus one of the same ids chosen from the menu.
// If CreateAcceleratorTableA itself fails, setup reports FAIL.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_NEW 5901
#define IDM_OPEN 5902
#define IDM_RENAME 5903
#define IDM_REFRESH 5904
#define IDM_SAVE 5905
#define IDM_EXIT 5906

static HACCEL g_accel;
static int g_api_ok;
static int g_accel_new;
static int g_accel_rename;
static int g_accel_refresh;
static int g_menu_command;

static int passed(void) {
    return g_api_ok && !mt_failures && g_accel_new && g_accel_rename &&
           g_accel_refresh && g_menu_command;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    if (!mt_check(bar && file)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(file, MF_STRING, IDM_NEW, "&New\tCtrl+N");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_OPEN, "&Open\tCtrl+O");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_RENAME, "R&ename\tF2");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_REFRESH,
                           "Ref&resh\tAlt+R");
    ok = ok && AppendMenuA(file, MF_STRING, IDM_SAVE, "&Save\tShift+F3");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, file, "&File");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    ACCEL table[5] = {
        {FVIRTKEY | FCONTROL, 'N', IDM_NEW},
        {FVIRTKEY | FCONTROL, 'O', IDM_OPEN},
        {FVIRTKEY, VK_F2, IDM_RENAME},
        {FVIRTKEY | FALT, 'R', IDM_REFRESH},
        {FVIRTKEY | FSHIFT, VK_F3, IDM_SAVE},
    };
    g_accel = CreateAcceleratorTableA(table, 5);
    ok = 1;
    ok = ok && mt_check(g_accel != NULL);
    // No accelerator resource exists in this .exe.
    SetLastError(0);
    ok = ok && mt_check(LoadAcceleratorsA(NULL, "NoSuchAccel") == NULL);
    ok = ok && mt_check(GetLastError() != 0);
    char text[64];
    ok = ok && mt_check(mt_item_text(file, IDM_NEW, text, sizeof(text)) >
                            0 &&
                        mt_streq(text, "&New\tCtrl+N"));
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Press Ctrl+N, then F2, then Alt+R.");
        mt_label(hwnd, 44, "Then choose any item from the File menu");
        mt_label(hwnd, 68, "(menu and accelerator commands differ in");
        mt_label(hwnd, 92, "HIWORD(wParam): 0 = menu, 1 = accelerator).");
        mt_status_at(hwnd, 132);
        mt_show(passed(), g_api_ok ? "Accelerator table created."
                                   : "Accelerator setup failed.");
        SetFocus(hwnd);
        return 0;
    case WM_COMMAND: {
        UINT id = (UINT)(wParam & 0xFFFF);
        UINT source = (UINT)((wParam >> 16) & 0xFFFF);
        if (id == IDM_EXIT && source == 0) {
            DestroyWindow(hwnd);
            return 0;
        }
        if (source == 1) {
            // Accelerator command: lParam must be 0.
            mt_check(lParam == 0);
            if (id == IDM_NEW) g_accel_new = 1;
            if (id == IDM_RENAME) g_accel_rename = 1;
            if (id == IDM_REFRESH) g_accel_refresh = 1;
            char buf[96];
            test_fmt_int(buf, "Accelerator command id ", (int)id,
                         " (HIWORD=1).");
            mt_show(passed(), buf);
        } else if (source == 0 && id >= IDM_NEW && id <= IDM_SAVE) {
            mt_check(lParam == 0);
            g_menu_command = 1;
            char buf[96];
            test_fmt_int(buf, "Menu command id ", (int)id,
                         " (HIWORD=0).");
            mt_show(passed(), buf);
        } else {
            mt_show(passed(), "Other command received.");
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
    HWND hwnd = test_create_main(hInstance, WndProc,
                                 "SagamiTestMenu2Accelerator",
                                 "Menu Test 2: Accelerators", 560, 280);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    SetFocus(hwnd);
    // Custom loop: TranslateAcceleratorA gets first look at
    // every message, exactly as in a real application. It must
    // only claim the keystrokes in the table; everything else
    // goes through TranslateMessage/DispatchMessageA.
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        if (g_accel && TranslateAcceleratorA(hwnd, g_accel, &msg)) {
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
