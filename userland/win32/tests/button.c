// Test 3: Button.
// Two BUTTON controls send WM_COMMAND to the parent. Click "Count"
// three times to pass; "Reset" puts the counter back to zero (and
// the test back to not-passed). The status line always shows the
// count and PASS/pending, and the exit code is 0 only if the
// window is closed after passing (2 otherwise).
#include "test_ext.h"

#define IDC_COUNT 1001
#define IDC_RESET 1002
#define CLICKS_TO_PASS 3

static HWND g_status;
static int g_clicks;

static void refresh_status(void) {
    char buf[96];
    if (g_clicks >= CLICKS_TO_PASS) {
        test_fmt_int(buf, "PASS: button clicked ", g_clicks, " times");
    } else {
        test_fmt_int(buf, "Clicks so far: ", g_clicks,
                     "  (3 needed to pass)");
    }
    SetWindowTextA(g_status, buf);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "STATIC",
                        "Click \"Count\" three times. \"Reset\" starts over.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 420, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "Count",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        24, 56, 120, 32, hwnd, (HMENU)IDC_COUNT,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "Reset",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        156, 56, 120, 32, hwnd, (HMENU)IDC_RESET,
                        (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 104, 420, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        refresh_status();
        return 0;
    case WM_COMMAND:
        // The control id is the low word of wParam.
        if ((wParam & 0xFFFF) == IDC_COUNT) {
            ++g_clicks;
            refresh_status();
        } else if ((wParam & 0xFFFF) == IDC_RESET) {
            g_clicks = 0;
            refresh_status();
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(g_clicks >= CLICKS_TO_PASS ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestButton",
                                 "Test 3: Button", 480, 220);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
