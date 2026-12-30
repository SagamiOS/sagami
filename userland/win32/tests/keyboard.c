// Test 8: Keyboard Input.
// The main window takes focus with SetFocus. WM_CHAR appends typed
// characters to a line of text (Backspace deletes), and WM_KEYDOWN
// arrow keys move a small box around the client area. PASS needs
// at least 3 typed characters and at least one arrow key.
// Note: on SagamiOS Escape closes the window (like a dialog), so
// it is not part of the test. Exit 0 after PASS, 2 before.
#include "test_ext.h"

static HWND g_status;
static char g_typed[64];
static int g_typed_len;
static int g_arrow_seen;
static int g_box_x = 24;
static int g_box_y = 120;

static int passed(void) { return g_typed_len >= 3 && g_arrow_seen; }

static void refresh_status(void) {
    char buf[96];
    int i = 0;
    const char* head = passed() ? "PASS. Typed: " : "Pending. Typed: ";
    for (int j = 0; head[j]; ++j) buf[i++] = head[j];
    for (int j = 0; j < g_typed_len && i < 88; ++j) buf[i++] = g_typed[j];
    buf[i] = '\0';
    SetWindowTextA(g_status, buf);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "STATIC",
                        "Type at least 3 characters, then press an arrow key.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 440, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "STATIC",
                        "Backspace deletes. Escape closes the window.",
                        WS_CHILD | WS_VISIBLE, 24, 44, 440, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 76, 440, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        refresh_status();
        SetFocus(hwnd);
        return 0;
    case WM_KEYDOWN:
        switch (wParam) {
        case VK_LEFT:
            if (g_box_x > 8) g_box_x -= 16;
            g_arrow_seen = 1;
            break;
        case VK_RIGHT:
            if (g_box_x < 420) g_box_x += 16;
            g_arrow_seen = 1;
            break;
        case VK_UP:
            if (g_box_y > 104) g_box_y -= 16;
            g_arrow_seen = 1;
            break;
        case VK_DOWN:
            if (g_box_y < 220) g_box_y += 16;
            g_arrow_seen = 1;
            break;
        default:
            return DefWindowProcA(hwnd, msg, wParam, lParam);
        }
        refresh_status();
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_CHAR:
        if (wParam == VK_BACK) {
            if (g_typed_len > 0) g_typed[--g_typed_len] = '\0';
        } else if (wParam >= ' ' && wParam <= '~' &&
                   g_typed_len < (int)sizeof(g_typed) - 1) {
            g_typed[g_typed_len++] = (char)wParam;
            g_typed[g_typed_len] = '\0';
        } else {
            return 0;
        }
        refresh_status();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) {
            HBRUSH brush = CreateSolidBrush(
                passed() ? RGB(96, 192, 96) : RGB(64, 144, 224));
            HGDIOBJ old = brush ? SelectObject(hdc, brush) : NULL;
            Rectangle(hdc, g_box_x, g_box_y, g_box_x + 40, g_box_y + 40);
            if (old) SelectObject(hdc, old);
            if (brush) DeleteObject(brush);
        }
        EndPaint(hwnd, &ps);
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
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestKeyboard",
                                 "Test 8: Keyboard Input", 500, 340);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    SetFocus(hwnd);
    return test_message_loop();
}
