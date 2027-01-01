// Test 2: GDI drawing.
// Exercises the shape calls in WM_PAINT: Rectangle, Ellipse,
// RoundRect, Polygon, a pen with MoveToEx/LineTo, FillRect and
// SetPixel/GetPixel, each with its own brush/pen selected in and
// deleted afterwards. Every call's return value is checked; the
// status line at the bottom shows PASS only if all of them worked,
// and the exit code follows it (0 = PASS, 2 = closed early/failed).
#include "test_ext.h"

static int g_failures;
static int g_painted;

// Selects brush (may be NULL), draws via the caller, restores and
// deletes. Returns 0 and counts a failure if creation failed.
static HGDIOBJ use_brush(HDC hdc, COLORREF color, HBRUSH* brush_out) {
    HBRUSH brush = CreateSolidBrush(color);
    *brush_out = brush;
    if (!brush) {
        ++g_failures;
        return NULL;
    }
    return SelectObject(hdc, brush);
}

static void drop_brush(HDC hdc, HGDIOBJ old, HBRUSH brush) {
    if (old) SelectObject(hdc, old);
    if (brush && !DeleteObject(brush)) ++g_failures;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        g_failures = 0; // recount on every repaint
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            ++g_failures;
            EndPaint(hwnd, &ps);
            return 0;
        }
        SetBkMode(hdc, TRANSPARENT);
        HBRUSH brush;
        HGDIOBJ old;

        old = use_brush(hdc, RGB(64, 144, 224), &brush);
        if (!Rectangle(hdc, 24, 24, 144, 104)) ++g_failures;
        drop_brush(hdc, old, brush);

        old = use_brush(hdc, RGB(224, 96, 64), &brush);
        if (!Ellipse(hdc, 168, 24, 288, 104)) ++g_failures;
        drop_brush(hdc, old, brush);

        old = use_brush(hdc, RGB(96, 192, 96), &brush);
        if (!RoundRect(hdc, 312, 24, 432, 104, 24, 24)) ++g_failures;
        drop_brush(hdc, old, brush);

        static const POINT tri[3] = {{24, 196}, {84, 128}, {144, 196}};
        old = use_brush(hdc, RGB(240, 192, 64), &brush);
        if (!Polygon(hdc, tri, 3)) ++g_failures;
        drop_brush(hdc, old, brush);

        // Pen polyline: a simple zig-zag.
        HPEN pen = CreatePen(PS_SOLID, 3, RGB(128, 64, 192));
        if (!pen) ++g_failures;
        HGDIOBJ old_pen = pen ? SelectObject(hdc, pen) : NULL;
        if (!MoveToEx(hdc, 168, 196, NULL)) ++g_failures;
        if (!LineTo(hdc, 228, 128)) ++g_failures;
        if (!LineTo(hdc, 288, 196)) ++g_failures;
        if (old_pen) SelectObject(hdc, old_pen);
        if (pen && !DeleteObject(pen)) ++g_failures;

        // FillRect with a brush, then a row of SetPixel dots on it.
        RECT band = {312, 128, 432, 160};
        HBRUSH band_brush = CreateSolidBrush(RGB(32, 32, 32));
        if (!band_brush || !FillRect(hdc, &band, band_brush)) ++g_failures;
        if (band_brush) DeleteObject(band_brush);
        for (int x = 320; x < 432; x += 8) {
            if (SetPixel(hdc, x, 144, RGB(255, 255, 0)) == CLR_INVALID)
                ++g_failures;
        }
        if (GetPixel(hdc, 320, 144) == CLR_INVALID) ++g_failures;

        // GetObjectA on a bitmap must report the full BITMAP
        // (32 bytes on x64) including a usable bmBits pointer:
        // shell code tints cached glyph DIBs in place through
        // it and abandons painting when it is NULL.
        HBITMAP dib = CreateBitmap(16, 16, 1, 32, NULL);
        if (!dib) ++g_failures;
        BITMAP bm = {0};
        if (dib && GetObjectA(dib, sizeof(bm), &bm) !=
                       (int)sizeof(bm))
            ++g_failures;
        if (bm.bmWidth != 16 || bm.bmHeight != 16 ||
            bm.bmBitsPixel != 32 || !bm.bmBits)
            ++g_failures;
        if (bm.bmBits) {
            ((unsigned int*)bm.bmBits)[0] = 0xFF112233u;
            BITMAP again = {0};
            if (GetObjectA(dib, sizeof(again), &again) !=
                    (int)sizeof(again) ||
                again.bmBits != bm.bmBits ||
                ((unsigned int*)again.bmBits)[0] != 0xFF112233u)
                ++g_failures;
        }
        if (dib) DeleteObject(dib);

        SetTextColor(hdc, RGB(0, 0, 0));
        char status[96];
        if (g_failures) {
            test_fmt_int(status, "FAIL: ", g_failures,
                         " GDI call(s) failed");
        } else {
            test_fmt_int(status, "PASS: all GDI shapes drew (failures: ",
                         0, ")");
        }
        TextOutA(hdc, 24, 220, status, test_len(status));
        const char* hint = "Close the window to finish (exit 0 = PASS).";
        TextOutA(hdc, 24, 244, hint, test_len(hint));
        EndPaint(hwnd, &ps);
        g_painted = 1;
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_painted && !g_failures ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestGdi",
                                 "Test 2: GDI Drawing", 480, 340);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
