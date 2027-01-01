// Text-measure test: the sizing calls shell controls use to
// decide their own width (tray clock, task buttons). DT_CALCRECT
// must report the needed width even from a zero-width rect,
// GetTextExtentPoint32W must agree, GetTextMetricsW must fill the
// wide struct (not the ANSI one), and shlwapi ordinal 197
// (SHFillRectClr, the tray paint background fill) must resolve
// and paint. Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

#define DT_CALCRECT 0x00000400
#define DT_WORDBREAK 0x00000010

typedef struct {
    LONG cx, cy;
} SIZE;

typedef struct {
    LONG tmHeight, tmAscent, tmDescent, tmInternalLeading;
    LONG tmExternalLeading, tmAveCharWidth, tmMaxCharWidth;
    LONG tmWeight, tmOverhang, tmDigitizedAspectX;
    LONG tmDigitizedAspectY;
    WCHAR tmFirstChar, tmLastChar, tmDefaultChar, tmBreakChar;
    unsigned char tmItalic, tmUnderlined, tmStruckOut;
    unsigned char tmPitchAndFamily, tmCharSet;
} TEXTMETRICW;

__declspec(dllimport) BOOL GetTextExtentPoint32W(HDC, LPCWSTR, int,
                                                 SIZE*);
__declspec(dllimport) BOOL GetTextMetricsW(HDC, TEXTMETRICW*);
__declspec(dllimport) HINSTANCE LoadLibraryA(LPCSTR);
__declspec(dllimport) void* GetProcAddress(HINSTANCE, LPCSTR);

typedef int (*SHFillRectClrFn)(HDC, const RECT*, COLORREF);

static int failures;
static void check(int ok, const char* what) {
    (void)what;
    if (!ok) ++failures;
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp,
                             LPARAM lp) {
    if (msg == WM_DESTROY) PostQuitMessage(failures ? 2 : 0);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
            int show) {
    (void)prev; (void)cmd; (void)show;
    HWND hwnd = test_create_main(hInstance, proc, "TextMeasureTest",
                                 "text_measure_test", 320, 200);
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);
    HDC dc = GetDC(hwnd);
    check(dc != NULL, "GetDC");
    if (!dc) return 1;

    // Clock-like text measured from a zero-width rect, the way
    // TrayClockWClass sizes itself.
    RECT rc = {0, 0, 0, 0};
    int h = DrawTextA(dc, "12:34", -1, &rc,
                      DT_CALCRECT | DT_SINGLELINE);
    check(h > 0, "DT_CALCRECT height");
    check(rc.right - rc.left > 0, "DT_CALCRECT width nonzero");
    check(rc.bottom - rc.top == h, "DT_CALCRECT bottom matches");

    SIZE size = {0, 0};
    check(GetTextExtentPoint32W(dc, L"12:34", -1, &size),
          "GetTextExtentPoint32W succeeds");
    check(size.cx > 0 && size.cy > 0, "extent nonzero");
    check(size.cx == rc.right - rc.left,
          "extent agrees with DT_CALCRECT width");

    // Word-break keeps the constraining width.
    RECT wrap = {0, 0, 40, 0};
    DrawTextA(dc, "one two three four", -1, &wrap,
              DT_CALCRECT | DT_WORDBREAK);
    check(wrap.right - wrap.left == 40,
          "DT_WORDBREAK|DT_CALCRECT keeps width");
    check(wrap.bottom > 0, "wrapped height nonzero");

    TEXTMETRICW tm;
    for (unsigned i = 0; i < sizeof(tm); ++i)
        ((unsigned char*)&tm)[i] = 0xEE;
    check(GetTextMetricsW(dc, &tm), "GetTextMetricsW succeeds");
    check(tm.tmHeight > 0 && tm.tmAveCharWidth > 0 &&
              tm.tmMaxCharWidth >= tm.tmAveCharWidth,
          "TEXTMETRICW widths nonzero");
    check(tm.tmFirstChar == 0x20 && tm.tmLastChar > 0x7F,
          "TEXTMETRICW wide char range");
    check(tm.tmDigitizedAspectX == 96, "TEXTMETRICW aspect");

    HINSTANCE shlwapi = LoadLibraryA("shlwapi.dll");
    SHFillRectClrFn fill = shlwapi
        ? (SHFillRectClrFn)GetProcAddress(
              shlwapi, (LPCSTR)(UINT_PTR)197)
        : NULL;
    check(fill != NULL, "shlwapi #197 resolves");
    RECT area = {0, 0, 64, 32};
    check(fill && fill(dc, &area, 0x000000FFL),
          "SHFillRectClr paints");
    check(fill && !fill(dc, NULL, 0), "SHFillRectClr rejects NULL");

    ReleaseDC(hwnd, dc);
    UpdateWindow(hwnd);
    return test_message_loop();
}
