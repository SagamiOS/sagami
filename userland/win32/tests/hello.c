// Test 1: Hello Win32.
// The smallest useful program: register a class, create a window,
// paint text in WM_PAINT, quit on WM_DESTROY. PASS is shown on
// screen once the first WM_PAINT has run, and the exit code is 0
// when the window is closed after that (2 if closed before).
#include "test_ext.h"

static int g_painted;
static int g_failures;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        RECT rc;
        if (!GetClientRect(hwnd, &rc)) ++g_failures;
        CreateWindowExA(0, "STATIC",
                        "Close the window to finish. Exit code 0 = PASS.",
                        WS_CHILD | WS_VISIBLE, 24, 96, 420, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            ++g_failures;
            EndPaint(hwnd, &ps);
            return 0;
        }
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(32, 64, 128));
        const char* hello = "Hello, Win32!";
        if (!TextOutA(hdc, 24, 24, hello, test_len(hello))) ++g_failures;
        SetTextColor(hdc, RGB(0, 0, 0));
        const char* status = g_failures ? "FAIL: a setup call failed"
                                        : "PASS: window created and painted";
        TextOutA(hdc, 24, 56, status, test_len(status));
        EndPaint(hwnd, &ps);
        g_painted = 1;
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_painted && !g_failures ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestHello",
                                 "Test 1: Hello Win32", 480, 220);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
