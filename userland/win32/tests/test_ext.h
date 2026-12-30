#pragma once
// Extra Win32 declarations for the test programs in this directory.
// ../win32.h only declares what sample.c uses, so the tests declare
// the rest of what they call here instead of widening that header.
// Everything below is a standard Win32 constant or prototype, and
// every function is exported by the SagamiOS Win32 runtime (see the
// .def files one directory up).
#include "../win32.h"

typedef void* HPEN;
typedef unsigned long long UINT_PTR;
typedef unsigned long COLORREF;

#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_TIMER 0x0113
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204

#define VK_BACK 0x08
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28

#define MB_OKCANCEL 0x00000001L
#define MB_YESNO 0x00000004L
#define MB_ICONQUESTION 0x00000020L
#define MB_ICONWARNING 0x00000030L
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7

#define MF_STRING 0x00000000L
#define MF_POPUP 0x00000010L
#define MF_SEPARATOR 0x00000800L

#define PS_SOLID 0
#define CLR_INVALID ((COLORREF)0xFFFFFFFFL)

__declspec(dllimport) BOOL SetWindowTextA(HWND, LPCSTR);
__declspec(dllimport) int GetWindowTextA(HWND, LPSTR, int);
__declspec(dllimport) BOOL GetClientRect(HWND, RECT*);
__declspec(dllimport) BOOL InvalidateRect(HWND, const RECT*, BOOL);
__declspec(dllimport) BOOL DestroyWindow(HWND);
__declspec(dllimport) HWND SetFocus(HWND);
__declspec(dllimport) BOOL PostMessageA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) LRESULT SendMessageA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) BOOL MoveWindow(HWND, int, int, int, int, BOOL);
__declspec(dllimport) int FillRect(HDC, const RECT*, HBRUSH);

__declspec(dllimport) HMENU CreateMenu(void);
__declspec(dllimport) HMENU CreatePopupMenu(void);
__declspec(dllimport) BOOL AppendMenuA(HMENU, UINT, UINT_PTR, LPCSTR);
__declspec(dllimport) BOOL SetMenu(HWND, HMENU);
__declspec(dllimport) HMENU GetMenu(HWND);
__declspec(dllimport) BOOL DrawMenuBar(HWND);
__declspec(dllimport) BOOL DestroyMenu(HMENU);

__declspec(dllimport) UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void*);
__declspec(dllimport) BOOL KillTimer(HWND, UINT_PTR);

__declspec(dllimport) BOOL Ellipse(HDC, int, int, int, int);
__declspec(dllimport) BOOL RoundRect(HDC, int, int, int, int, int, int);
__declspec(dllimport) BOOL Polygon(HDC, const POINT*, int);
__declspec(dllimport) HPEN CreatePen(int, int, COLORREF);
__declspec(dllimport) BOOL MoveToEx(HDC, int, int, POINT*);
__declspec(dllimport) BOOL LineTo(HDC, int, int);
__declspec(dllimport) COLORREF SetPixel(HDC, int, int, COLORREF);
__declspec(dllimport) COLORREF GetPixel(HDC, int, int);

// ---- small shared helpers (no CRT: the tests link /nodefaultlib) ----

static inline int test_len(const char* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

// Writes "<prefix><value><suffix>" into buf (at least 96 bytes).
static inline void test_fmt_int(char* buf, const char* prefix, int value,
                                const char* suffix) {
    int i = 0;
    for (int j = 0; prefix[j]; ++j) buf[i++] = prefix[j];
    if (value < 0) {
        buf[i++] = '-';
        value = -value;
    }
    char digits[12];
    int d = 0;
    if (value == 0) digits[d++] = '0';
    while (value > 0) {
        digits[d++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (d > 0) buf[i++] = digits[--d];
    for (int j = 0; suffix[j]; ++j) buf[i++] = suffix[j];
    buf[i] = '\0';
}

// Registers the class and creates the main window, like sample.c.
// Returns NULL on failure (the caller then exits with code 1).
static inline HWND test_create_main(HINSTANCE hInstance, WNDPROC proc,
                                    const char* class_name,
                                    const char* title, int width,
                                    int height) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = class_name;
    if (!RegisterClassA(&wc)) return NULL;
    return CreateWindowExA(0, class_name, title, WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                           NULL, NULL, hInstance, NULL);
}

// The classic message loop; returns the PostQuitMessage exit code.
// Exit-code convention for every test: 0 = PASS, 1 = setup failure,
// 2 = window closed before the test passed.
static inline int test_message_loop(void) {
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
