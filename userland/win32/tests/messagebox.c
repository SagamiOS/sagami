// Test 4: MessageBox.
// Three buttons open the three common MessageBox shapes:
// MB_OK + information icon, MB_YESNO + question icon and
// MB_OKCANCEL + warning icon. Each return value (IDOK / IDYES /
// IDNO / IDCANCEL) is checked and shown; PASS needs all three
// boxes answered with a valid id. Exit code 0 after PASS, else 2.
#include "test_ext.h"

#define IDC_BOX_OK 1001
#define IDC_BOX_YESNO 1002
#define IDC_BOX_OKCANCEL 1003

static HWND g_status;
static int g_done_ok;
static int g_done_yesno;
static int g_done_okcancel;
static int g_failures;

static void refresh_status(const char* last) {
    char buf[128];
    int i = 0;
    const char* parts[3];
    parts[0] = (g_done_ok && g_done_yesno && g_done_okcancel && !g_failures)
                   ? "PASS. "
                   : "Pending. ";
    parts[1] = last;
    parts[2] = "";
    for (int p = 0; p < 3; ++p)
        for (int j = 0; parts[p][j] && i < 120; ++j) buf[i++] = parts[p][j];
    buf[i] = '\0';
    SetWindowTextA(g_status, buf);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "STATIC",
                        "Open all three message boxes and answer each one.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 440, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "MB_OK",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        24, 56, 120, 32, hwnd, (HMENU)IDC_BOX_OK,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "MB_YESNO",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        156, 56, 120, 32, hwnd, (HMENU)IDC_BOX_YESNO,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "MB_OKCANCEL",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        288, 56, 140, 32, hwnd, (HMENU)IDC_BOX_OKCANCEL,
                        (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 104, 440, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        refresh_status("No box answered yet.");
        return 0;
    case WM_COMMAND: {
        int id = (int)(wParam & 0xFFFF);
        if (id == IDC_BOX_OK) {
            int r = MessageBoxA(hwnd, "This is MB_OK with an information icon.",
                                "Test 4: MessageBox",
                                MB_OK | MB_ICONINFORMATION);
            if (r == IDOK) {
                g_done_ok = 1;
                refresh_status("MB_OK returned IDOK.");
            } else {
                ++g_failures;
                refresh_status("FAIL: MB_OK did not return IDOK.");
            }
        } else if (id == IDC_BOX_YESNO) {
            int r = MessageBoxA(hwnd, "This is MB_YESNO. Answer either way.",
                                "Test 4: MessageBox",
                                MB_YESNO | MB_ICONQUESTION);
            if (r == IDYES || r == IDNO) {
                g_done_yesno = 1;
                refresh_status(r == IDYES ? "MB_YESNO returned IDYES."
                                          : "MB_YESNO returned IDNO.");
            } else {
                ++g_failures;
                refresh_status("FAIL: MB_YESNO returned neither IDYES nor IDNO.");
            }
        } else if (id == IDC_BOX_OKCANCEL) {
            int r = MessageBoxA(hwnd, "This is MB_OKCANCEL with a warning icon.",
                                "Test 4: MessageBox",
                                MB_OKCANCEL | MB_ICONWARNING);
            if (r == IDOK || r == IDCANCEL) {
                g_done_okcancel = 1;
                refresh_status(r == IDOK ? "MB_OKCANCEL returned IDOK."
                                         : "MB_OKCANCEL returned IDCANCEL.");
            } else {
                ++g_failures;
                refresh_status("FAIL: MB_OKCANCEL returned an unexpected id.");
            }
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_done_ok && g_done_yesno && g_done_okcancel &&
                                !g_failures
                            ? 0
                            : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestMessageBox",
                                 "Test 4: MessageBox", 500, 220);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
