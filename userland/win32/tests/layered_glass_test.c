// Aero Glass / layered-window test.
//
// A striped backdrop window, a 50%-transparent captioned window
// with DWM blur-behind over it, and a per-pixel-alpha
// UpdateLayeredWindow popup. The harness screenshots the initial
// composite, then a timer moves/resizes the glass window, raises
// its alpha and moves the layered popup through
// UpdateLayeredWindowIndirect for a second screenshot.
// Exit code 0 = PASS (API checks), 2 = closed before passing.
#include "test_ext.h"

#define WS_POPUP 0x80000000L
#define WS_EX_LAYERED 0x00080000L
#define LWA_COLORKEY 0x00000001L
#define LWA_ALPHA 0x00000002L
#define ULW_COLORKEY 0x00000001L
#define ULW_ALPHA 0x00000002L
#define AC_SRC_OVER 0x00
#define AC_SRC_ALPHA 0x01
#define DWM_BB_ENABLE 0x00000001L
#define SWP_NOZORDER 0x0004
#define SWP_NOACTIVATE 0x0010

typedef struct { LONG cx; LONG cy; } SIZE;
typedef struct {
    unsigned char BlendOp;
    unsigned char BlendFlags;
    unsigned char SourceConstantAlpha;
    unsigned char AlphaFormat;
} BLENDFUNCTION;
typedef struct {
    DWORD cbSize;
    HDC hdcDst;
    POINT* pptDst;
    SIZE* psize;
    HDC hdcSrc;
    POINT* pptSrc;
    unsigned long crKey;
    BLENDFUNCTION* pblend;
    DWORD dwFlags;
    RECT* prcDirty;
} UPDATELAYEREDWINDOWINFO;
typedef struct {
    DWORD dwFlags;
    BOOL fEnable;
    void* hRgnBlur;
    BOOL fTransitionOnMaximized;
} DWM_BLURBEHIND;
typedef struct {
    DWORD biSize;
    LONG biWidth;
    LONG biHeight;
    WORD biPlanes;
    WORD biBitCount;
    DWORD biCompression;
    DWORD biSizeImage;
    LONG biXPelsPerMeter;
    LONG biYPelsPerMeter;
    DWORD biClrUsed;
    DWORD biClrImportant;
} BITMAPINFOHEADER;
typedef struct {
    BITMAPINFOHEADER bmiHeader;
    unsigned long bmiColors[1];
} BITMAPINFO;

__declspec(dllimport) BOOL SetLayeredWindowAttributes(HWND, unsigned long,
                                                      unsigned char, DWORD);
__declspec(dllimport) BOOL GetLayeredWindowAttributes(HWND, unsigned long*,
                                                      unsigned char*, DWORD*);
__declspec(dllimport) BOOL UpdateLayeredWindow(HWND, HDC, POINT*, SIZE*, HDC,
                                               POINT*, unsigned long,
                                               BLENDFUNCTION*, DWORD);
__declspec(dllimport) BOOL UpdateLayeredWindowIndirect(
    HWND, const UPDATELAYEREDWINDOWINFO*);
__declspec(dllimport) long DwmEnableBlurBehindWindow(HWND,
                                                     const DWM_BLURBEHIND*);
__declspec(dllimport) HDC GetDC(HWND);
__declspec(dllimport) int ReleaseDC(HWND, HDC);
__declspec(dllimport) HDC CreateCompatibleDC(HDC);
__declspec(dllimport) BOOL DeleteDC(HDC);
__declspec(dllimport) void* CreateDIBSection(HDC, const BITMAPINFO*, UINT,
                                            void**, void*, DWORD);
__declspec(dllimport) BOOL SetWindowPos(HWND, HWND, int, int, int, int, UINT);
__declspec(dllimport) UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void*);
__declspec(dllimport) BOOL KillTimer(HWND, UINT_PTR);
__declspec(dllimport) BOOL FillRect(HDC, const RECT*, HBRUSH);
__declspec(dllimport) BOOL TextOutA(HDC, int, int, const char*, int);
__declspec(dllimport) BOOL DestroyWindow(HWND);

static HWND g_backdrop;
static HWND g_glass;
static HWND g_layered;
static int g_failures;
static int g_phase;

static void fill(HDC hdc, int x, int y, int w, int h, unsigned long color) {
    RECT rc = {x, y, x + w, y + h};
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(hdc, &rc, brush);
    DeleteObject(brush);
}

static LRESULT CALLBACK BackdropProc(HWND hwnd, UINT msg, WPARAM wp,
                                     LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        static const unsigned long stripes[] = {
            RGB(220, 40, 40),  RGB(240, 140, 20), RGB(240, 210, 30),
            RGB(50, 180, 70),  RGB(30, 120, 220), RGB(120, 60, 200),
        };
        for (int i = 0; i < 16; ++i)
            fill(hdc, i * 40, 0, 40, 420, stripes[i % 6]);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));
        const char* label = "BACKDROP - stripes behind glass";
        TextOutA(hdc, 24, 24, label, test_len(label));
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(g_failures ? 2 : 0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK GlassProc(HWND hwnd, UINT msg, WPARAM wp,
                                  LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        fill(hdc, 0, 0, 520, 340, RGB(210, 232, 250));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(10, 40, 90));
        const char* label = g_phase ? "AERO GLASS - moved, alpha 180"
                                    : "AERO GLASS - 50% transparent";
        TextOutA(hdc, 24, 24, label, test_len(label));
        const char* sub = "stripes show through; caption is blurred";
        TextOutA(hdc, 24, 52, sub, test_len(sub));
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(g_layered);
        DestroyWindow(g_backdrop); // posts the quit message
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_TIMER) {
        KillTimer(hwnd, 1);
        g_phase = 1;
        if (!SetWindowPos(hwnd, NULL, 280, 190, 500, 320,
                          SWP_NOZORDER | SWP_NOACTIVATE))
            ++g_failures;
        if (!SetLayeredWindowAttributes(hwnd, 0, 180, LWA_ALPHA))
            ++g_failures;
        // Move the layered popup through the indirect API.
        POINT dst = {560, 360};
        UPDATELAYEREDWINDOWINFO info = {0};
        info.cbSize = sizeof(info);
        info.pptDst = &dst;
        if (!UpdateLayeredWindowIndirect(g_layered, &info))
            ++g_failures;
        UpdateWindow(hwnd);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK LayeredProc(HWND hwnd, UINT msg, WPARAM wp,
                                    LPARAM lp) {
    if (msg == WM_CLOSE) {
        DestroyWindow(g_glass);
        DestroyWindow(g_backdrop); // posts the quit message
        DestroyWindow(hwnd);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static HWND make_window(HINSTANCE inst, WNDPROC proc, const char* cls,
                        const char* title, DWORD ex_style, DWORD style,
                        int x, int y, int w, int h) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = cls;
    RegisterClassA(&wc);
    return CreateWindowExA(ex_style, cls, title, style, x, y, w, h, NULL,
                           NULL, inst, NULL);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    (void)prev;
    (void)cmd;
    (void)show;
    g_backdrop = make_window(inst, BackdropProc, "SagamiGlassBackdrop",
                             "Backdrop", 0, WS_OVERLAPPEDWINDOW, 40, 40,
                             640, 420);
    g_glass = make_window(inst, GlassProc, "SagamiGlassWindow",
                          "Aero Glass", WS_EX_LAYERED,
                          WS_OVERLAPPEDWINDOW, 220, 150, 460, 300);
    g_layered = make_window(inst, LayeredProc, "SagamiLayeredPopup",
                            "Layered", WS_EX_LAYERED, WS_POPUP, 520, 330,
                            220, 150);
    if (!g_backdrop || !g_glass || !g_layered) return 1;

    // Non-layered windows must refuse layered attributes.
    if (SetLayeredWindowAttributes(g_backdrop, 0, 128, LWA_ALPHA))
        ++g_failures;
    if (!SetLayeredWindowAttributes(g_glass, 0, 128, LWA_ALPHA))
        ++g_failures;
    unsigned long key = 0;
    unsigned char alpha = 0;
    DWORD flags = 0;
    if (!GetLayeredWindowAttributes(g_glass, &key, &alpha, &flags) ||
        alpha != 128 || flags != LWA_ALPHA)
        ++g_failures;
    DWM_BLURBEHIND blur = {DWM_BB_ENABLE, TRUE, NULL, FALSE};
    if (DwmEnableBlurBehindWindow(g_glass, &blur) != 0)
        ++g_failures;

    // Per-pixel alpha surface: premultiplied red gradient whose
    // alpha rises left to right, with an opaque white band.
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 220;
    bmi.bmiHeader.biHeight = -150; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    unsigned int* bits = NULL;
    void* dib = CreateDIBSection(mem, &bmi, 0, (void**)&bits, NULL, 0);
    if (!dib || !bits) return 1;
    for (int y = 0; y < 150; ++y) {
        for (int x = 0; x < 220; ++x) {
            int a = 40 + x * 215 / 219;
            int r = 230 * a / 255;
            int g = 60 * a / 255;
            int b = 160 * a / 255;
            if (y >= 62 && y < 88) { // opaque label band
                a = 255;
                r = g = b = 255;
            }
            if (x == 0 || y == 0 || x == 219 || y == 149) {
                // Crisp border so the popup reads as a deliberate
                // per-pixel-alpha surface, not a stray rectangle.
                a = 255;
                r = 120; g = 20; b = 80;
            }
            bits[y * 220 + x] = ((unsigned int)a << 24) |
                                ((unsigned int)r << 16) |
                                ((unsigned int)g << 8) | (unsigned int)b;
        }
    }
    SelectObject(mem, dib);
    SetBkMode(mem, TRANSPARENT);
    SetTextColor(mem, RGB(120, 20, 80));
    {
        const char* label = "PER-PIXEL ALPHA";
        TextOutA(mem, 48, 67, label, test_len(label));
    }
    POINT dst = {520, 330};
    SIZE size = {220, 150};
    POINT src = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(g_layered, screen, &dst, &size, mem, &src, 0,
                             &blend, ULW_ALPHA))
        ++g_failures;
    DeleteDC(mem);
    ReleaseDC(NULL, screen);

    ShowWindow(g_backdrop, SW_SHOW);
    ShowWindow(g_glass, SW_SHOW);
    ShowWindow(g_layered, SW_SHOW);
    UpdateWindow(g_backdrop);
    UpdateWindow(g_glass);
    SetTimer(g_glass, 1, 3500, NULL);
    return test_message_loop();
}
