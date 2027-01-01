// Aero Glass / layered-window test.
//
// A real opaque backdrop window (a painted landscape, like a
// photo viewer), two overlapping Aero Glass windows over it
// (one frame-glass with an opaque client, one layered at 50%
// with DWM blur-behind), and a per-pixel-alpha glass lens from
// UpdateLayeredWindow. The harness screenshots the initial
// composite, then a timer moves/resizes the main glass window
// (the blurred backdrop must follow), raises the layered
// window's alpha and moves the lens through
// UpdateLayeredWindowIndirect for a second screenshot.
// A timer then walks the dynamic-composition phases, one per
// tick, so the harness can screenshot each: (1) only the
// backdrop moves and recolours (sunset), (2) only the glass
// window moves/resizes, (3) the glass window minimises while
// the layered alpha rises and the lens moves, (4) the glass
// window restores. The blurred backdrop must follow every
// step with no stale image left behind.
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
#define SW_MINIMIZE 6
#define SW_RESTORE 9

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
__declspec(dllimport) BOOL InvalidateRect(HWND, const RECT*, BOOL);

static HWND g_backdrop;
static HWND g_glass;
static HWND g_glass2;
static HWND g_layered;
static int g_failures;
static int g_phase;
static int g_backdrop_sunset;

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
        // Landscape: sky gradient, sun, mountains, meadow.
        // Real window content for the glass to blur, not a
        // fixed test pattern.
        for (int y = 0; y < 250; ++y) {
            // Phase 1 recolours the backdrop (sunset): the glass
            // above must pick the new colours up, proving the
            // backdrop is re-acquired, not cached.
            int r = g_backdrop_sunset ? 200 + y * 55 / 250
                                      : 70 + y * 90 / 250;
            int g = g_backdrop_sunset ? 90 + y * 60 / 250
                                      : 140 + y * 70 / 250;
            int b = g_backdrop_sunset ? 70 + y * 40 / 250
                                      : 225 - y * 30 / 250;
            fill(hdc, 0, y, 640, 1, RGB(r, g, b));
        }
        for (int y = 0; y < 90; ++y) { // sun disc
            int dy = y - 45;
            int half = 45 - (dy * dy) / 45;
            if (half < 0) half = 0;
            fill(hdc, 500 - half, 30 + y, half * 2, 1,
                 RGB(255, 214, 90));
        }
        for (int y = 0; y < 150; ++y) { // far mountains
            int w = 40 + y * 3;
            fill(hdc, 60 - w / 3, 110 + y, w, 1, RGB(96, 116, 160));
            fill(hdc, 330 - w / 4, 130 + y, w, 1, RGB(80, 104, 148));
        }
        for (int y = 250; y < 420; ++y) { // meadow
            int g = 150 - (y - 250) * 50 / 170;
            fill(hdc, 0, y, 640, 1, RGB(70, g, 70));
        }
        static const unsigned long flowers[] = {
            RGB(240, 90, 90), RGB(250, 220, 80), RGB(240, 240, 240),
            RGB(200, 120, 230),
        };
        for (int i = 0; i < 90; ++i) {
            int x = (i * 67) % 620 + 8;
            int y = 265 + (i * 37) % 140;
            fill(hdc, x, y, 5, 5, flowers[i % 4]);
        }
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 255, 255));
        const char* label = g_backdrop_sunset
                                ? "Pictures - sunset.jpg"
                                : "Pictures - landscape.jpg";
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
        fill(hdc, 0, 0, 520, 340, RGB(248, 250, 252));
        fill(hdc, 0, 0, 520, 34, RGB(232, 240, 248));
        fill(hdc, 16, 92, 360, 10, RGB(190, 205, 225));
        fill(hdc, 16, 116, 420, 10, RGB(205, 218, 235));
        fill(hdc, 16, 140, 300, 10, RGB(190, 205, 225));
        fill(hdc, 16, 176, 150, 90, RGB(120, 175, 225));
        fill(hdc, 182, 176, 150, 90, RGB(150, 200, 150));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(10, 40, 90));
        const char* label = g_phase >= 4 ? "Aero Glass - restored"
                            : g_phase >= 2 ? "Aero Glass - moved"
                                           : "Aero Glass";
        TextOutA(hdc, 24, 24, label, test_len(label));
        const char* sub = "The landscape shows through the glass frame, blurred.";
        TextOutA(hdc, 24, 52, sub, test_len(sub));
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(g_layered);
        DestroyWindow(g_glass2);
        DestroyWindow(g_backdrop); // posts the quit message
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_TIMER) {
        ++g_phase;
        if (g_phase == 1) {
            // Only the backdrop moves and recolours; the glass
            // windows stay put and must re-acquire the new
            // background (no stale blurred image).
            g_backdrop_sunset = 1;
            if (!SetWindowPos(g_backdrop, NULL, 90, 70, 640, 440,
                              SWP_NOZORDER | SWP_NOACTIVATE))
                ++g_failures;
            InvalidateRect(g_backdrop, NULL, TRUE);
        } else if (g_phase == 2) {
            // Only the glass window moves/resizes; its frame
            // blur must sample the backdrop at the new rect.
            if (!SetWindowPos(hwnd, NULL, 280, 190, 500, 320,
                              SWP_NOZORDER | SWP_NOACTIVATE))
                ++g_failures;
            InvalidateRect(hwnd, NULL, TRUE);
        } else if (g_phase == 3) {
            // Minimise the glass window: the windows below must
            // show through where it was, with no ghost frame.
            // Meanwhile the layered alpha rises and the lens
            // moves through the indirect API.
            if (!SetLayeredWindowAttributes(g_glass2, 0, 180,
                                            LWA_ALPHA))
                ++g_failures;
            POINT dst = {110, 380};
            UPDATELAYEREDWINDOWINFO info = {0};
            info.cbSize = sizeof(info);
            info.pptDst = &dst;
            if (!UpdateLayeredWindowIndirect(g_layered, &info))
                ++g_failures;
            ShowWindow(hwnd, SW_MINIMIZE);
        } else if (g_phase == 4) {
            // Restore: the glass window must repaint over the
            // current backdrop, not resurrect its old pixels.
            KillTimer(hwnd, 1);
            ShowWindow(hwnd, SW_RESTORE);
            // Restoring activates the glass window, which would
            // bury the layered window under its client area;
            // slide the layered window out so both glass
            // windows are visible overlapping again.
            if (!SetWindowPos(g_glass2, NULL, 430, 300, 340, 230,
                              SWP_NOACTIVATE)) // HWND_TOP: front
                ++g_failures;
            InvalidateRect(hwnd, NULL, TRUE);
            InvalidateRect(g_backdrop, NULL, TRUE);
        }
        UpdateWindow(hwnd);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK Glass2Proc(HWND hwnd, UINT msg, WPARAM wp,
                                   LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        fill(hdc, 0, 0, 340, 240, RGB(238, 246, 252));
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(10, 40, 90));
        const char* label = g_phase ? "Layered glass - alpha 180"
                                    : "Layered glass - 50%";
        TextOutA(hdc, 20, 20, label, test_len(label));
        const char* sub = "Blur-behind over both windows below.";
        TextOutA(hdc, 20, 46, sub, test_len(sub));
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(g_glass);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK LayeredProc(HWND hwnd, UINT msg, WPARAM wp,
                                    LPARAM lp) {
    if (msg == WM_CLOSE) {
        DestroyWindow(g_glass2);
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
                             "Pictures", 0, WS_OVERLAPPEDWINDOW, 30, 30,
                             640, 440);
    g_glass = make_window(inst, GlassProc, "SagamiGlassWindow",
                          "Aero Glass", 0, WS_OVERLAPPEDWINDOW,
                          190, 140, 460, 300);
    g_glass2 = make_window(inst, Glass2Proc, "SagamiGlassWindow2",
                           "Layered Glass", WS_EX_LAYERED,
                           WS_OVERLAPPEDWINDOW, 360, 250, 340, 230);
    g_layered = make_window(inst, LayeredProc, "SagamiLayeredPopup",
                            "Layered", WS_EX_LAYERED, WS_POPUP, 90, 330,
                            150, 150);
    if (!g_backdrop || !g_glass || !g_glass2 || !g_layered) return 1;

    // Non-layered windows must refuse layered attributes.
    if (SetLayeredWindowAttributes(g_backdrop, 0, 128, LWA_ALPHA))
        ++g_failures;
    if (!SetLayeredWindowAttributes(g_glass2, 0, 128, LWA_ALPHA))
        ++g_failures;
    unsigned long key = 0;
    unsigned char alpha = 0;
    DWORD flags = 0;
    if (!GetLayeredWindowAttributes(g_glass2, &key, &alpha, &flags) ||
        alpha != 128 || flags != LWA_ALPHA)
        ++g_failures;
    DWM_BLURBEHIND blur = {DWM_BB_ENABLE, TRUE, NULL, FALSE};
    if (DwmEnableBlurBehindWindow(g_glass2, &blur) != 0)
        ++g_failures;

    // Per-pixel alpha surface: a round glass lens, premultiplied,
    // alpha feathering to zero at the rim with a specular spot.
    HDC screen = GetDC(NULL);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bmi = {0};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = 150;
    bmi.bmiHeader.biHeight = -150; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    unsigned int* bits = NULL;
    void* dib = CreateDIBSection(mem, &bmi, 0, (void**)&bits, NULL, 0);
    if (!dib || !bits) return 1;
    for (int y = 0; y < 150; ++y) {
        for (int x = 0; x < 150; ++x) {
            int dx = x - 75, dy = y - 75;
            int d2 = dx * dx + dy * dy;
            int a = 0;
            if (d2 < 72 * 72) {
                a = 150 - d2 * 110 / (72 * 72);
                int hx = x - 48, hy = y - 42;
                int h2 = hx * hx + hy * hy;
                if (h2 < 30 * 30) a += (30 * 30 - h2) * 90 / (30 * 30);
                if (a > 240) a = 240;
            }
            int r = 210 * a / 255;
            int g = 232 * a / 255;
            int b = 250 * a / 255;
            bits[y * 150 + x] = ((unsigned int)a << 24) |
                                ((unsigned int)r << 16) |
                                ((unsigned int)g << 8) | (unsigned int)b;
        }
    }
    SelectObject(mem, dib);
    POINT dst = {90, 330};
    SIZE size = {150, 150};
    POINT src = {0, 0};
    BLENDFUNCTION blend = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    if (!UpdateLayeredWindow(g_layered, screen, &dst, &size, mem, &src, 0,
                             &blend, ULW_ALPHA))
        ++g_failures;
    DeleteDC(mem);
    ReleaseDC(NULL, screen);

    ShowWindow(g_backdrop, SW_SHOW);
    ShowWindow(g_glass, SW_SHOW);
    ShowWindow(g_glass2, SW_SHOW);
    ShowWindow(g_layered, SW_SHOW);
    UpdateWindow(g_backdrop);
    UpdateWindow(g_glass);
    UpdateWindow(g_glass2);
    SetTimer(g_glass, 1, 6000, NULL);
    return test_message_loop();
}
