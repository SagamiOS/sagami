// Test 6: Timer.
// SetTimer(250 ms) drives WM_TIMER; each tick advances a progress
// bar painted in WM_PAINT (InvalidateRect after every tick). After
// 10 ticks the timer is killed with KillTimer (its return value is
// checked) and the status shows PASS. "Restart" runs it again.
// Exit code 0 when closed after PASS, 2 before.
#include "test_ext.h"

#define IDC_RESTART 1001
#define TIMER_ID 1
#define TICKS_TO_PASS 10
#define TICK_MS 250

static HWND g_status;
static int g_ticks;
static int g_passed;
static int g_failures;

static void refresh_status(void) {
    char buf[96];
    if (g_failures) {
        test_fmt_int(buf, "FAIL: ", g_failures, " timer call(s) failed");
    } else if (g_passed) {
        test_fmt_int(buf, "PASS: ", g_ticks, " WM_TIMER ticks, timer killed");
    } else {
        test_fmt_int(buf, "Ticks: ", g_ticks, " / 10");
    }
    SetWindowTextA(g_status, buf);
}

static void start_timer(HWND hwnd) {
    g_ticks = 0;
    g_passed = 0;
    if (!SetTimer(hwnd, TIMER_ID, TICK_MS, NULL)) ++g_failures;
    refresh_status();
    InvalidateRect(hwnd, NULL, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "STATIC",
                        "A 250 ms timer fills the bar. 10 ticks to pass.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 420, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 104, 420, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "Restart",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        24, 140, 120, 32, hwnd, (HMENU)IDC_RESTART,
                        (HINSTANCE)0, NULL);
        start_timer(hwnd);
        return 0;
    case WM_TIMER:
        if (wParam == TIMER_ID && !g_passed) {
            ++g_ticks;
            if (g_ticks >= TICKS_TO_PASS) {
                if (!KillTimer(hwnd, TIMER_ID)) ++g_failures;
                g_passed = !g_failures;
            }
            refresh_status();
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_COMMAND:
        if ((wParam & 0xFFFF) == IDC_RESTART) start_timer(hwnd);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) {
            // Bar outline, then the filled portion (40 px per tick).
            HBRUSH empty = CreateSolidBrush(RGB(220, 220, 220));
            HGDIOBJ old = empty ? SelectObject(hdc, empty) : NULL;
            Rectangle(hdc, 24, 56, 424, 88);
            if (old) SelectObject(hdc, old);
            if (empty) DeleteObject(empty);
            int filled = g_ticks * 40;
            if (filled > 400) filled = 400;
            if (filled > 0) {
                HBRUSH full = CreateSolidBrush(
                    g_passed ? RGB(96, 192, 96) : RGB(64, 144, 224));
                old = full ? SelectObject(hdc, full) : NULL;
                Rectangle(hdc, 24, 56, 24 + filled, 88);
                if (old) SelectObject(hdc, old);
                if (full) DeleteObject(full);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);
        PostQuitMessage(g_passed ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestTimer",
                                 "Test 6: Timer", 480, 260);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
