// Native MSStyles theme test.
//
// Run after selecting a real theme in the shell, for example:
//   theme /disk/themes/aero.theme
//   win32 verify msstyles_theme_test
// (or the built .exe path). Without a loaded theme the checks
// fail honestly: GetCurrentThemeName must name a .msstyles
// file, Button part properties must come from its records,
// and DrawThemeBackground must draw real parts. The window
// itself also shows the themed frame and built-in controls.
// Exit code 0 = PASS once painted and closed.
#include "test_ext.h"

typedef void* HTHEME;
typedef long HRESULT;
typedef struct {
    int cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight;
} MARGINS;
typedef struct { long cx, cy; } THEME_SIZE;

__declspec(dllimport) HTHEME __stdcall OpenThemeData(
    HWND hwnd, const unsigned short* class_list);
__declspec(dllimport) HRESULT __stdcall CloseThemeData(HTHEME theme);
__declspec(dllimport) HRESULT __stdcall DrawThemeBackground(
    HTHEME theme, HDC hdc, int part, int state, const RECT* rect,
    const RECT* clip);
__declspec(dllimport) HRESULT __stdcall GetThemeMargins(
    HTHEME theme, HDC hdc, int part, int state, int property,
    const RECT* rect, MARGINS* margins);
__declspec(dllimport) HRESULT __stdcall GetThemePartSize(
    HTHEME theme, HDC hdc, int part, int state, const RECT* rect,
    int size_type, THEME_SIZE* size);
__declspec(dllimport) HRESULT __stdcall GetThemeInt(
    HTHEME theme, int part, int state, int property, int* value);
__declspec(dllimport) HRESULT __stdcall GetCurrentThemeName(
    unsigned short* theme_file, int theme_chars,
    unsigned short* color, int color_chars, unsigned short* size,
    int size_chars);
__declspec(dllimport) int __stdcall IsThemePartDefined(
    HTHEME theme, int part, int state);
__declspec(dllimport) HRESULT __stdcall SetWindowTheme(
    HWND hwnd, const unsigned short* app_name,
    const unsigned short* sub_id_list);
__declspec(dllimport) HRESULT __stdcall DwmGetColorizationColor(
    unsigned long* color, int* opaque_blend);

#define WM_THEMECHANGED 0x031A
#define TMT_IMAGECOUNT 2401
#define TMT_SIZINGMARGINS 3601

static int g_painted;
static int g_failures;
static int g_theme_changed;
static int g_moved;

static int wide_contains(const unsigned short* text,
                         const char* needle) {
    int n = test_len(needle);
    for (int i = 0; text[i]; ++i) {
        int j = 0;
        while (j < n && text[i + j] &&
               (text[i + j] | 32) == (needle[j] | 32))
            ++j;
        if (j == n) return 1;
    }
    return 0;
}

static void check_theme(HWND hwnd, HDC hdc) {
    unsigned short theme_file[260];
    unsigned short color[64];
    unsigned short size[64];
    if (GetCurrentThemeName(theme_file, 260, color, 64, size,
                            64) != 0)
        ++g_failures;
    else if (!wide_contains(theme_file, ".msstyles"))
        ++g_failures;

    static const unsigned short button_class[] = {
        'B', 'u', 't', 't', 'o', 'n', 0};
    HTHEME theme = OpenThemeData(hwnd, button_class);
    if (!theme) {
        ++g_failures;
        return;
    }
    if (!IsThemePartDefined(theme, 1, 1)) ++g_failures;
    int image_count = 0;
    if (GetThemeInt(theme, 1, 0, TMT_IMAGECOUNT,
                    &image_count) != 0 ||
        image_count < 4)
        ++g_failures;
    MARGINS margins;
    if (GetThemeMargins(theme, hdc, 1, 0, TMT_SIZINGMARGINS,
                        NULL, &margins) != 0 ||
        margins.cxLeftWidth <= 0 || margins.cyTopHeight <= 0)
        ++g_failures;
    THEME_SIZE part_size;
    if (GetThemePartSize(theme, hdc, 1, 1, NULL, 0,
                         &part_size) != 0 ||
        part_size.cx <= 0 || part_size.cy <= 0)
        ++g_failures;
    (void)hdc;
    CloseThemeData(theme);
    unsigned long colorization = 0;
    int opaque = 0;
    if (DwmGetColorizationColor(&colorization, &opaque) != 0 ||
        colorization == 0)
        ++g_failures;
}

static void draw_parts(HWND hwnd, HDC hdc) {
    static const unsigned short button_class[] = {
        'B', 'u', 't', 't', 'o', 'n', 0};
    HTHEME theme = OpenThemeData(hwnd, button_class);
    if (!theme) return;
    // Real parts in all four button states.
    for (int state = 1; state <= 4; ++state) {
        RECT rect = {24 + (state - 1) * 130, 120,
                     24 + (state - 1) * 130 + 120, 152};
        if (DrawThemeBackground(theme, hdc, 1, state, &rect,
                                NULL) != 0)
            ++g_failures;
    }
    CloseThemeData(theme);

    static const unsigned short taskbar_class[] = {
        'T', 'a', 's', 'k', 'B', 'a', 'r', 0};
    HTHEME taskbar = OpenThemeData(hwnd, taskbar_class);
    if (taskbar) {
        RECT rect = {24, 170, 564, 206};
        DrawThemeBackground(taskbar, hdc, 1, 1, &rect, NULL);
        CloseThemeData(taskbar);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        CreateWindowExA(0, "BUTTON", "Themed button",
                        WS_CHILD | WS_VISIBLE, 24, 24, 150, 32,
                        hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        CreateWindowExA(0, "BUTTON", "Checked",
                        WS_CHILD | WS_VISIBLE | 3 /*BS_AUTOCHECKBOX*/,
                        200, 28, 130, 24, hwnd, (HMENU)0,
                        (HINSTANCE)0, NULL);
        CreateWindowExA(0, "EDIT", "Themed edit",
                        WS_CHILD | WS_VISIBLE, 350, 24, 200, 32,
                        hwnd, (HMENU)0, (HINSTANCE)0, NULL);
        // Ask for a theme-change notification like a real app.
        SetWindowTheme(hwnd, NULL, NULL);
        SetTimer(hwnd, 1, 1500, NULL);
        return 0;
    case WM_TIMER:
        // Move + resize the themed window; the frame, caption
        // buttons and controls must redraw at the new rect.
        KillTimer(hwnd, 1);
        if (MoveWindow(hwnd, 120, 90, 660, 320, 1)) g_moved = 1;
        else ++g_failures;
        return 0;
    case WM_THEMECHANGED:
        ++g_theme_changed;
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            ++g_failures;
            EndPaint(hwnd, &ps);
            return 0;
        }
        if (!g_painted) check_theme(hwnd, hdc);
        draw_parts(hwnd, hdc);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(0, 0, 0));
        const char* status =
            g_failures ? "FAIL: theme checks failed (is a theme "
                         "selected with the theme command?)"
                       : "PASS: real .msstyles parts drawn";
        TextOutA(hdc, 24, 76, status, test_len(status));
        const char* note = g_theme_changed
                               ? "WM_THEMECHANGED received"
                               : "WM_THEMECHANGED not yet received";
        TextOutA(hdc, 24, 220, note, test_len(note));
        EndPaint(hwnd, &ps);
        g_painted = 1;
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_painted && g_moved && !g_failures ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev,
                   LPSTR cmdLine, int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc,
                                 "SagamiTestMsStyles",
                                 "MSStyles Theme Test", 620, 300);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
