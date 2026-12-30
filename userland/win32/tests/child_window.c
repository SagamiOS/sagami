// Test 7: Child Window.
// A second window class is registered and two WS_CHILD windows of
// that class are created inside the main window. Each child paints
// itself in its own WndProc (grey, then green once clicked) and
// handles WM_LBUTTONDOWN, notifying the parent with WM_COMMAND.
// PASS needs both children clicked at least once. Exit 0 after
// PASS, 2 if closed before.
#include "test_ext.h"

#define IDC_CHILD_A 2001
#define IDC_CHILD_B 2002

static HWND g_parent;
static HWND g_status;
static int g_clicked_a;
static int g_clicked_b;
static int g_child_paints;

static void refresh_status(void) {
    SetWindowTextA(g_status,
                   (g_clicked_a && g_clicked_b)
                       ? "PASS: both child windows were clicked."
                       : "Pending: click both child windows.");
}

// The child class procedure. Which child it is comes from the
// window text ("A" / "B") set at creation.
static LRESULT CALLBACK ChildProc(HWND hwnd, UINT msg, WPARAM wParam,
                                  LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (hdc) {
            char label[4] = {0, 0, 0, 0};
            GetWindowTextA(hwnd, label, sizeof(label));
            int clicked = (label[0] == 'A') ? g_clicked_a : g_clicked_b;
            RECT rc;
            GetClientRect(hwnd, &rc);
            HBRUSH brush = CreateSolidBrush(
                clicked ? RGB(96, 192, 96) : RGB(200, 200, 200));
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
            const char* hint = clicked ? "clicked" : "click me";
            TextOutA(hdc, 12, 36, hint, test_len(hint));
            ++g_child_paints;
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        char label[4] = {0, 0, 0, 0};
        GetWindowTextA(hwnd, label, sizeof(label));
        int id = (label[0] == 'A') ? IDC_CHILD_A : IDC_CHILD_B;
        // Tell the parent, the same way a control would.
        SendMessageA(g_parent, WM_COMMAND, (WPARAM)id, (LPARAM)hwnd);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    }
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_parent = hwnd;
        CreateWindowExA(0, "STATIC",
                        "Two child windows of a custom class. Click both.",
                        WS_CHILD | WS_VISIBLE, 24, 20, 440, 22, hwnd,
                        (HMENU)0, (HINSTANCE)0, NULL);
        HWND a = CreateWindowExA(
            0, "SagamiTestChild", "A",
            WS_CHILD | WS_VISIBLE | WS_BORDER, 24, 56, 200, 110, hwnd,
            (HMENU)IDC_CHILD_A, (HINSTANCE)0, NULL);
        HWND b = CreateWindowExA(
            0, "SagamiTestChild", "B",
            WS_CHILD | WS_VISIBLE | WS_BORDER, 248, 56, 200, 110, hwnd,
            (HMENU)IDC_CHILD_B, (HINSTANCE)0, NULL);
        g_status = CreateWindowExA(0, "STATIC", "",
                                   WS_CHILD | WS_VISIBLE, 24, 182, 440, 22,
                                   hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        if (!a || !b) {
            SetWindowTextA(g_status, "FAIL: a child window was not created.");
        } else {
            refresh_status();
        }
        return 0;
    }
    case WM_COMMAND:
        if ((wParam & 0xFFFF) == IDC_CHILD_A) g_clicked_a = 1;
        if ((wParam & 0xFFFF) == IDC_CHILD_B) g_clicked_b = 1;
        refresh_status();
        return 0;
    case WM_DESTROY:
        PostQuitMessage(g_clicked_a && g_clicked_b && g_child_paints > 0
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
    // Register the child class first, then the main window.
    WNDCLASSA child = {0};
    child.lpfnWndProc = ChildProc;
    child.hInstance = hInstance;
    child.hCursor = LoadCursorA(NULL, IDC_ARROW);
    child.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    child.lpszClassName = "SagamiTestChild";
    if (!RegisterClassA(&child)) return 1;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestChildMain",
                                 "Test 7: Child Window", 500, 300);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
