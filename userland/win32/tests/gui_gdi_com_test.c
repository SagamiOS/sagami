// GUI + GDI + COM integration test.
// One program that walks the whole path a shell program uses:
// CoInitializeEx -> CoCreateInstance(CLSID_ShellDesktop,
// IShellFolder) through the real vtable -> SHGetKnownFolderPath ->
// window + menu + BUTTON child -> WM_TIMER ticks -> BM_CLICK on
// the button (WM_COMMAND) -> WM_PAINT drawing GDI shapes whose
// pixels are read back with GetPixel. PASS needs every stage, so a
// failure says which layer broke instead of only that the window
// did not appear. Checks are written to also pass on real Windows.
// Exit code: 0 = PASS, 1 = setup failure, 2 = closed / failed.
#include "test_ext.h"

typedef long HRESULT;
typedef struct {
    unsigned int Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
} GUID;

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define COINIT_APARTMENTTHREADED 0x2
#define CLSCTX_INPROC_SERVER 0x1
#define KF_FLAG_CREATE 0x00008000
#define BM_CLICK 0x00F5
#define ID_BUTTON 1001
#define ID_MENU_ABOUT 1002
#define TIMER_ID 1

static const GUID IID_IUnknown = {0x00000000, 0x0000, 0x0000,
                                  {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_IShellFolder = {0x000214E6, 0x0000, 0x0000,
                                      {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID CLSID_ShellDesktop = {0x00021400, 0x0000, 0x0000,
                                        {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID FOLDERID_Desktop = {0xB4BFCC3A, 0xDB2C, 0x424C,
                                      {0xB0, 0x29, 0x7F, 0xE9,
                                       0x9A, 0x87, 0xC6, 0x41}};

typedef struct IUnknown IUnknown;
typedef struct {
    HRESULT (*QueryInterface)(IUnknown*, const GUID*, void**);
    unsigned long (*AddRef)(IUnknown*);
    unsigned long (*Release)(IUnknown*);
} IUnknownVtbl;
struct IUnknown {
    IUnknownVtbl* lpVtbl;
};

__declspec(dllimport) HRESULT CoInitializeEx(void*, DWORD);
__declspec(dllimport) void CoUninitialize(void);
__declspec(dllimport) HRESULT CoCreateInstance(const GUID*, void*, DWORD,
                                               const GUID*, void**);
__declspec(dllimport) void CoTaskMemFree(void*);
__declspec(dllimport) HRESULT SHGetKnownFolderPath(const GUID*, DWORD,
                                                   void*, LPWSTR*);
__declspec(dllimport) HRESULT SHGetDesktopFolder(void**);

#define MAX_LINES 12
static char g_lines[MAX_LINES][96];
static int g_line_count;
static int g_failures;
static int g_painted;
static int g_timer_ticks;
static int g_button_clicks;
static int g_menu_ready;
static HWND g_button;

static void add_line(const char* text) {
    if (g_line_count >= MAX_LINES) return;
    int i = 0;
    while (text[i] && i < 95) {
        g_lines[g_line_count][i] = text[i];
        ++i;
    }
    g_lines[g_line_count][i] = '\0';
    ++g_line_count;
}

static void check(int ok, const char* label) {
    char line[96];
    int i = 0;
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    while (prefix[i]) {
        line[i] = prefix[i];
        ++i;
    }
    int j = 0;
    while (label[j] && i < 95) line[i++] = label[j++];
    line[i] = '\0';
    add_line(line);
    if (!ok) ++g_failures;
}

// COM + Shell stage, before any window exists.
static void run_com_shell_checks(void) {
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    check(hr == S_OK || hr == S_FALSE, "CoInitializeEx apartment");

    void* folder = NULL;
    hr = CoCreateInstance(&CLSID_ShellDesktop, NULL,
                          CLSCTX_INPROC_SERVER, &IID_IShellFolder,
                          &folder);
    check(hr == S_OK && folder != NULL,
          "CoCreateInstance ShellDesktop IShellFolder");
    if (folder) {
        IUnknown* unknown = (IUnknown*)folder;
        void* again = NULL;
        hr = unknown->lpVtbl->QueryInterface(unknown, &IID_IUnknown,
                                             &again);
        check(hr == S_OK && again != NULL,
              "IShellFolder QueryInterface IUnknown");
        if (again)
            ((IUnknown*)again)->lpVtbl->Release((IUnknown*)again);
        unknown->lpVtbl->Release(unknown);
    }

    void* desktop = NULL;
    hr = SHGetDesktopFolder(&desktop);
    check(hr == S_OK && desktop != NULL, "SHGetDesktopFolder");
    if (desktop)
        ((IUnknown*)desktop)->lpVtbl->Release((IUnknown*)desktop);

    LPWSTR path = NULL;
    hr = SHGetKnownFolderPath(&FOLDERID_Desktop, KF_FLAG_CREATE, NULL,
                              &path);
    check(hr == S_OK && path != NULL && path[0] != 0,
          "SHGetKnownFolderPath Desktop");
    if (path) CoTaskMemFree(path);
}

static int passed(void) {
    return g_painted && g_timer_ticks >= 4 && g_button_clicks >= 1 &&
           g_menu_ready && !g_failures;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        HMENU bar = CreateMenu();
        HMENU help = CreatePopupMenu();
        if (bar && help &&
            AppendMenuA(help, MF_STRING, ID_MENU_ABOUT, "&About") &&
            AppendMenuA(bar, MF_POPUP, (UINT_PTR)help, "&Help") &&
            SetMenu(hwnd, bar)) {
            g_menu_ready = GetMenuItemCount(bar) == 1 &&
                           GetSubMenu(bar, 0) == help;
        }
        check(g_menu_ready, "menu bar built and read back");
        g_button = CreateWindowExA(
            0, "BUTTON", "Integration", WS_CHILD | WS_VISIBLE, 24, 348,
            160, 32, hwnd, (HMENU)(UINT_PTR)ID_BUTTON,
            GetModuleHandleA(NULL), NULL);
        check(g_button != NULL, "BUTTON child window created");
        check(SetTimer(hwnd, TIMER_ID, 250, NULL) != 0,
              "SetTimer 250ms");
        return 0;
    }
    case WM_TIMER:
        if (wParam == TIMER_ID) {
            ++g_timer_ticks;
            if (g_timer_ticks == 4) {
                // Drive the button through its real message path;
                // the resulting WM_COMMAND is the check below.
                if (g_button)
                    SendMessageA(g_button, BM_CLICK, 0, 0);
                KillTimer(hwnd, TIMER_ID);
                InvalidateRect(hwnd, NULL, TRUE);
            }
        }
        return 0;
    case WM_COMMAND:
        if ((wParam & 0xFFFF) == ID_BUTTON) {
            ++g_button_clicks;
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            EndPaint(hwnd, &ps);
            return 0;
        }
        int paint_failures = 0;
        HBRUSH brush = CreateSolidBrush(RGB(64, 144, 224));
        HGDIOBJ old = brush ? SelectObject(hdc, brush) : NULL;
        if (!brush || !Rectangle(hdc, 24, 24, 144, 84))
            ++paint_failures;
        // The filled interior must read back as the brush colour.
        if (GetPixel(hdc, 84, 54) != RGB(64, 144, 224))
            ++paint_failures;
        if (old) SelectObject(hdc, old);
        if (brush && !DeleteObject(brush)) ++paint_failures;

        brush = CreateSolidBrush(RGB(224, 96, 64));
        old = brush ? SelectObject(hdc, brush) : NULL;
        if (!brush || !Ellipse(hdc, 168, 24, 288, 84))
            ++paint_failures;
        if (old) SelectObject(hdc, old);
        if (brush && !DeleteObject(brush)) ++paint_failures;

        HPEN pen = CreatePen(PS_SOLID, 3, RGB(0, 120, 0));
        HGDIOBJ old_pen = pen ? SelectObject(hdc, pen) : NULL;
        if (!pen || !MoveToEx(hdc, 312, 84, NULL) ||
            !LineTo(hdc, 372, 24) || !LineTo(hdc, 432, 84))
            ++paint_failures;
        if (old_pen) SelectObject(hdc, old_pen);
        if (pen && !DeleteObject(pen)) ++paint_failures;

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(32, 64, 128));
        const char* title = "GUI + GDI + COM integration";
        TextOutA(hdc, 24, 96, title, test_len(title));
        SetTextColor(hdc, passed() || (g_timer_ticks >= 4 &&
                                       g_button_clicks >= 1 &&
                                       !g_failures && !paint_failures)
                              ? RGB(0, 120, 0)
                              : RGB(180, 0, 0));
        const char* status =
            (g_timer_ticks >= 4 && g_button_clicks >= 1 &&
             !g_failures && !paint_failures)
                ? "PASS: COM, Shell, window, GDI, timer, button"
                : "Pending: waiting for timer + button (or FAIL)";
        TextOutA(hdc, 24, 120, status, test_len(status));
        SetTextColor(hdc, RGB(0, 0, 0));
        for (int i = 0; i < g_line_count; ++i) {
            TextOutA(hdc, 24, 144 + i * 18, g_lines[i],
                     test_len(g_lines[i]));
        }
        EndPaint(hwnd, &ps);
        if (paint_failures && g_painted == 0) {
            // Count GDI failures once, not on every repaint.
            g_failures += paint_failures;
            add_line("FAIL: GDI shape / GetPixel read-back");
        } else if (!paint_failures && g_painted == 0) {
            add_line("PASS: GDI shapes + GetPixel read-back");
        }
        g_painted = 1;
        return 0;
    }
    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ID);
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
    run_com_shell_checks();
    HWND hwnd = test_create_main(hInstance, WndProc,
                                 "SagamiTestGuiGdiCom",
                                 "GUI + GDI + COM integration", 480,
                                 430);
    if (!hwnd) {
        CoUninitialize();
        return 1;
    }
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    int code = test_message_loop();
    CoUninitialize();
    return code;
}
