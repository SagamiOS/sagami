// Sample Win32 program: a real PE32+ executable using only the
// classic RegisterClass / CreateWindow / message-loop API. Built by
// build-sample.sh and embedded into the shell as `win32` with no
// arguments; the same file also runs on Windows.
#include "win32.h"

static int g_clicks;

static int text_len(const char* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "STATIC", "This window is a real PE32+ program.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 420, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "STATIC",
                        "It was loaded from an .exe and calls user32/gdi32.",
                        WS_CHILD | WS_VISIBLE, 24, 44, 420, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "Click me",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        24, 84, 120, 32, hwnd, (HMENU)1001, (HINSTANCE)0,
                        NULL);
        CreateWindowExA(0, "BUTTON", "About",
                        WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                        156, 84, 120, 32, hwnd, (HMENU)1002, (HINSTANCE)0,
                        NULL);
        return 0;
    case WM_COMMAND:
        if (wParam == 1001) {
            ++g_clicks;
            char buf[64] = "Button clicked: ";
            int i = text_len(buf);
            int v = g_clicks;
            char digits[12];
            int d = 0;
            if (v == 0) digits[d++] = '0';
            while (v > 0) {
                digits[d++] = (char)('0' + v % 10);
                v /= 10;
            }
            while (d > 0) buf[i++] = digits[--d];
            buf[i++] = ' ';
            buf[i++] = 't';
            buf[i++] = 'i';
            buf[i++] = 'm';
            buf[i++] = 'e';
            buf[i++] = 's';
            buf[i] = '\0';
            MessageBoxA(hwnd, buf, "Win32 sample", MB_OK);
        } else if (wParam == 1002) {
            MessageBoxA(hwnd,
                        "SagamiOS Win32 runtime\n"
                        "PE loader + user32/gdi32/kernel32 compatibility.",
                        "About", MB_OK | MB_ICONINFORMATION);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(32, 64, 128));
        const char* line = "WM_PAINT / TextOutA from the .exe:";
        TextOutA(hdc, 24, 140, line, text_len(line));
        HBRUSH brush = CreateSolidBrush(RGB(64, 144, 224));
        HGDIOBJ old = SelectObject(hdc, brush);
        Rectangle(hdc, 24, 168, 184, 208);
        SelectObject(hdc, old);
        DeleteObject(brush);
        HBRUSH brush2 = CreateSolidBrush(RGB(96, 192, 96));
        old = SelectObject(hdc, brush2);
        Rectangle(hdc, 196, 168, 356, 208);
        SelectObject(hdc, old);
        DeleteObject(brush2);
        SetTextColor(hdc, RGB(0, 0, 0));
        RECT rc = {24, 224, 460, 280};
        DrawTextA(hdc,
                  "DrawTextA wraps this paragraph inside a rectangle. "
                  "Close the window with the red button, or press "
                  "Escape, to return to the shell.",
                  -1, &rc, DT_LEFT | DT_WORDBREAK);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = "SagamiWin32Sample";
    if (!RegisterClassA(&wc)) return 1;
    HWND hwnd = CreateWindowExA(
        0, "SagamiWin32Sample", "Win32 Sample", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 520, 360, NULL, NULL, hInstance, NULL);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
