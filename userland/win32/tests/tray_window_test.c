// Tray-window test: the generic window behaviour a shell taskbar
// (or any captionless popup) depends on, with no shell-specific
// assumptions:
//   WM_NCCREATE arrives before WM_CREATE and can attach the
//     object passed as lpCreateParams in the class's cbWndExtra
//     bytes at offset 0 (framework thunk pattern), and later
//     messages read that object back from the extra bytes,
//   a WS_POPUP window without WS_CAPTION keeps its exact rect
//     (full-width 40px strip at the bottom edge) and its client
//     rect is the whole window,
//   child controls are created in WM_CREATE and shown with
//     SW_SHOWNOACTIVATE, WM_PAINT is delivered,
//   SHAppBarMessage ABM_NEW/QUERYPOS/SETPOS docks the strip and
//     SPI_GETWORKAREA excludes it, ABM_GETTASKBARPOS reports it,
//   SetShellWindow/GetShellWindow round-trip.
// The strip paints dark with a Start button and a clock label so
// the screenshot shows a taskbar-shaped window, not a caption
// frame. Exit: 0 PASS, 1 setup, 2 failed. Checks are written to
// also pass on real Windows (work-area check allows a real
// taskbar already occupying the bottom edge).
#include "test_ext.h"

#define WM_NCCREATE 0x0081
#define WM_NCDESTROY 0x0082
#define WS_POPUP 0x80000000L
#define WS_CLIPSIBLINGS 0x04000000L
#define WS_EX_TOOLWINDOW 0x00000080L
#define WS_EX_TOPMOST 0x00000008L
#define SW_SHOWNOACTIVATE 4
#define GWLP_USERDATA (-21)
#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SPI_GETWORKAREA 0x0030
#define ABM_NEW 0
#define ABM_REMOVE 1
#define ABM_QUERYPOS 2
#define ABM_SETPOS 3
#define ABM_GETTASKBARPOS 5
#define ABE_BOTTOM 3

typedef struct {
    DWORD cbSize;
    HWND hWnd;
    UINT uCallbackMessage;
    UINT uEdge;
    RECT rc;
    LPARAM lParam;
} APPBARDATA;
typedef struct {
    void* lpCreateParams;
    HINSTANCE hInstance;
    HMENU hMenu;
    HWND hwndParent;
    int cy, cx, y, x;
    long style;
    const char* lpszName;
    const char* lpszClass;
    DWORD dwExStyle;
} CREATESTRUCTA;

__declspec(dllimport) int GetSystemMetrics(int);
__declspec(dllimport) BOOL IsWindowVisible(HWND);
__declspec(dllimport) BOOL SystemParametersInfoA(UINT, UINT, void*,
                                                 UINT);
__declspec(dllimport) unsigned long SHAppBarMessage(DWORD,
                                                    APPBARDATA*);
__declspec(dllimport) BOOL SetShellWindow(HWND);
__declspec(dllimport) HWND GetShellWindow(void);
__declspec(dllimport) LPARAM GetWindowLongPtrA(HWND, int);
__declspec(dllimport) LPARAM SetWindowLongPtrA(HWND, int, LPARAM);
__declspec(dllimport) HWND CreateWindowExW(DWORD, const unsigned short*,
                                           const unsigned short*, DWORD,
                                           int, int, int, int, HWND, HMENU,
                                           HINSTANCE, void*);
__declspec(dllimport) HWND FindWindowA(const char*, const char*);
__declspec(dllimport) unsigned short GetClassWord(HWND, int);
__declspec(dllimport) void* LoadLibraryA(const char*);
__declspec(dllimport) void* GetProcAddress(void*, const char*);
typedef HWND (*CreateWindowInBandFn)(DWORD, const unsigned short*,
    const unsigned short*, DWORD, int, int, int, int, HWND, HMENU,
    HINSTANCE, void*, DWORD);
typedef BOOL (*GetWindowBandFn)(HWND, DWORD*);

static int failures;
static HWND main_hwnd;
static char report[2048];
static int report_len;
static void check(int ok, const char* name) {
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    for (int i = 0; prefix[i] && report_len < 2000; ++i)
        report[report_len++] = prefix[i];
    for (int i = 0; name[i] && report_len < 2000; ++i)
        report[report_len++] = name[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
    if (!ok) ++failures;
}

struct Tray {
    int nccreate_seen;
    int create_seen;
    int paint_seen;
    int order_ok;
    HWND start_button;
    HWND clock_label;
};

static LRESULT CALLBACK TrayProc(HWND hwnd, UINT msg, WPARAM wp,
                                 LPARAM lp) {
    struct Tray* tray =
        (struct Tray*)GetWindowLongPtrA(hwnd, 0);
    if (msg == WM_NCCREATE) {
        CREATESTRUCTA* cs = (CREATESTRUCTA*)lp;
        tray = (struct Tray*)cs->lpCreateParams;
        if (tray) {
            tray->nccreate_seen = 1;
            tray->order_ok = !tray->create_seen;
            SetWindowLongPtrA(hwnd, 0, (LPARAM)tray);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LPARAM)tray);
        }
        return DefWindowProcA(hwnd, msg, wp, lp);
    }
    if (msg == WM_CREATE) {
        if (tray) {
            tray->create_seen = 1;
            tray->start_button = CreateWindowExA(
                0, "BUTTON", "Start",
                WS_CHILD | WS_VISIBLE | WS_TABSTOP, 4, 4, 72, 32,
                hwnd, (HMENU)1, NULL, NULL);
            RECT rc;
            GetClientRect(hwnd, &rc);
            tray->clock_label = CreateWindowExA(
                0, "STATIC", "12:34", WS_CHILD | WS_VISIBLE,
                (int)rc.right - 64, 10, 56, 20, hwnd, (HMENU)2,
                NULL, NULL);
        }
        return 0;
    }
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH brush = CreateSolidBrush(RGB(32, 40, 56));
        FillRect(dc, &rc, brush);
        DeleteObject(brush);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(255, 255, 255));
        RECT text_rc = {88, 10, 700, 32};
        DrawTextA(dc, report, -1, &text_rc, DT_LEFT);
        EndPaint(hwnd, &ps);
        if (tray) tray->paint_seen = 1;
        return 0;
    }
    if (msg == WM_DESTROY && hwnd == main_hwnd) {
        PostQuitMessage(failures ? 2 : 0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
                   int show) {
    (void)prev;
    (void)cmd;
    (void)show;
    int screen_w = GetSystemMetrics(SM_CXSCREEN);
    int screen_h = GetSystemMetrics(SM_CYSCREEN);
    check(screen_w >= 320 && screen_h >= 240, "screen metrics");

    WNDCLASSA wc = {0};
    wc.cbWndExtra = 16;
    wc.lpfnWndProc = TrayProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "SagamiTrayTestWnd";
    unsigned short tray_atom = RegisterClassA(&wc);
    check(tray_atom != 0, "RegisterClass tray class");

    static struct Tray tray;
    HWND hwnd = CreateWindowExA(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST, "SagamiTrayTestWnd", "",
        WS_POPUP | WS_CLIPSIBLINGS, 0, screen_h - 40, screen_w, 40,
        NULL, NULL, hInstance, &tray);
    main_hwnd = hwnd;
    check(hwnd != NULL, "CreateWindowEx popup strip");
    check(GetClassWord(hwnd, -32) == tray_atom,
          "GCW_ATOM returns the registered class atom");
    check(FindWindowA((const char*)(void*)(unsigned long long)tray_atom, NULL) == hwnd,
          "FindWindowA accepts a class atom");
    static struct Tray atom_tray;
    HWND atom_child = CreateWindowExW(
        0, (const unsigned short*)(void*)(unsigned long long)tray_atom, L"",
        WS_CHILD | WS_VISIBLE, 0, 0, 8, 8, hwnd, (HMENU)3, hInstance,
        &atom_tray);
    check(atom_child != NULL, "CreateWindowExW accepts a class atom");
    if (atom_child) DestroyWindow(atom_child);
    if (!hwnd) return 1;
    check(tray.nccreate_seen && tray.order_ok,
          "WM_NCCREATE before WM_CREATE, cbWndExtra object attached");
    check(tray.create_seen && tray.start_button && tray.clock_label,
          "WM_CREATE made Start button and clock label");

    RECT window_rc = {0}, client_rc = {0};
    GetWindowRect(hwnd, &window_rc);
    GetClientRect(hwnd, &client_rc);
    check(window_rc.left == 0 && window_rc.top == screen_h - 40 &&
              window_rc.right == screen_w &&
              window_rc.bottom == screen_h,
          "popup strip keeps exact bottom-edge rect");
    check(client_rc.left == 0 && client_rc.top == 0 &&
              client_rc.right == screen_w &&
              client_rc.bottom == 40,
          "captionless client rect is the whole window");

    APPBARDATA bar = {0};
    bar.cbSize = sizeof(bar);
    bar.hWnd = hwnd;
    bar.uCallbackMessage = 0x0400 + 1;
    bar.uEdge = ABE_BOTTOM;
    bar.rc = window_rc;
    check(SHAppBarMessage(ABM_NEW, &bar) != 0, "ABM_NEW registers");
    check(SHAppBarMessage(ABM_QUERYPOS, &bar) != 0 &&
              bar.rc.bottom == screen_h &&
              bar.rc.top == screen_h - 40 &&
              bar.rc.left == 0 && bar.rc.right == screen_w,
          "ABM_QUERYPOS docks to bottom edge");
    check(SHAppBarMessage(ABM_SETPOS, &bar) != 0, "ABM_SETPOS");

    RECT work = {0};
    check(SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0) &&
              work.bottom <= screen_h - 40,
          "SPI_GETWORKAREA excludes the strip");
    APPBARDATA taskbar = {0};
    taskbar.cbSize = sizeof(taskbar);
    check(SHAppBarMessage(ABM_GETTASKBARPOS, &taskbar) != 0 &&
              taskbar.uEdge == ABE_BOTTOM &&
              taskbar.rc.bottom == screen_h,
          "ABM_GETTASKBARPOS reports the strip");

    // Shell components create tooltip windows in ZBID_SYSTEM_TOOLS
    // (16); the band must be accepted, stored and reported back,
    // and the predefined tooltip class must exist.
    void* rtcore = LoadLibraryA("api-ms-win-rtcore-ntuser-private-l1-1-0");
    CreateWindowInBandFn create_in_band = rtcore
        ? (CreateWindowInBandFn)GetProcAddress(rtcore,
                                               "CreateWindowInBand")
        : NULL;
    GetWindowBandFn get_band = rtcore
        ? (GetWindowBandFn)GetProcAddress(rtcore, "GetWindowBand")
        : NULL;
    check(create_in_band && get_band, "CreateWindowInBand resolves");
    if (create_in_band && get_band) {
        HWND tip = create_in_band(
            0x00000008L, L"tooltips_class32", L"", 0x80000001L,
            0, 0, 0, 0, hwnd, NULL, hInstance, NULL, 16);
        check(tip != NULL, "tooltip created in band 16 at 0x0");
        DWORD band = 0;
        check(tip && get_band(tip, &band) && band == 16,
              "GetWindowBand round-trips band 16");
        RECT tip_rc = {0};
        check(tip && GetWindowRect(tip, &tip_rc) &&
                  tip_rc.right - tip_rc.left == 0 &&
                  tip_rc.bottom - tip_rc.top == 0,
              "0x0 window keeps its exact size");
        if (tip) DestroyWindow(tip);
        check(create_in_band(0, L"tooltips_class32", L"", WS_POPUP,
                             0, 0, 10, 10, NULL, NULL, hInstance,
                             NULL, 99) == NULL,
              "invalid band is rejected");
    }
    check(!IsWindowVisible(NULL), "IsWindowVisible(NULL) is FALSE");

    check(SetShellWindow(hwnd) && GetShellWindow() == hwnd,
          "SetShellWindow/GetShellWindow round-trip");

    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
    check(IsWindowVisible(hwnd), "strip visible after ShowWindow");
    check(tray.paint_seen, "WM_PAINT delivered to the strip");

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    SHAppBarMessage(ABM_REMOVE, &bar);
    return failures ? 2 : 0;
}
