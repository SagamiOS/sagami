// Shell-identity test: the answers shell code uses to decide it
// is the interactive shell -- module identity, OS version,
// session/window-station/desktop, Winlogon registry seed,
// SystemParametersInfo A/W agreement, deferred timer/APC
// delivery, and the glyph transfer path (BufferedPaint blend,
// AlphaBlend premultiplied math, BitBlt ROPs, TransparentBlt).
// Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

typedef struct {
    DWORD size, major, minor, build, platform;
    char csd[128];
} OSVERSIONINFOA;
typedef struct {
    DWORD size, major, minor, build, platform;
    WCHAR csd[128];
    unsigned short sp_major, sp_minor;
    DWORD suite_mask;
    unsigned char product_type, reserved;
} OSVERSIONINFOEXW;

__declspec(dllimport) DWORD GetVersion(void);
__declspec(dllimport) BOOL GetVersionExA(OSVERSIONINFOA*);
__declspec(dllimport) BOOL VerifyVersionInfoW(OSVERSIONINFOEXW*,
                                              DWORD,
                                              unsigned long long);
__declspec(dllimport) unsigned long long VerSetConditionMask(
    unsigned long long, DWORD, unsigned char);
__declspec(dllimport) BOOL IsOS(DWORD);
__declspec(dllimport) DWORD GetModuleFileNameA(HINSTANCE, char*,
                                               DWORD);
__declspec(dllimport) BOOL QueryFullProcessImageNameW(void*, DWORD,
                                                      WCHAR*,
                                                      DWORD*);
__declspec(dllimport) void* GetCurrentProcess(void);
__declspec(dllimport) void* GetProcessWindowStation(void);
__declspec(dllimport) void* GetThreadDesktop(DWORD);
__declspec(dllimport) DWORD GetCurrentThreadId(void);
__declspec(dllimport) BOOL GetUserObjectInformationW(void*, int,
                                                     void*, DWORD,
                                                     DWORD*);
__declspec(dllimport) DWORD WTSGetActiveConsoleSessionId(void);
__declspec(dllimport) BOOL SystemParametersInfoA(UINT, UINT, void*,
                                                UINT);
__declspec(dllimport) BOOL SystemParametersInfoW(UINT, UINT, void*,
                                                UINT);
__declspec(dllimport) BOOL CreateTimerQueueTimer(void**, void*,
                                                 void*, void*,
                                                 DWORD, DWORD,
                                                 DWORD);
__declspec(dllimport) BOOL QueueUserAPC(void*, void*,
                                        unsigned long long);
__declspec(dllimport) void* GetCurrentThread(void);
__declspec(dllimport) DWORD MsgWaitForMultipleObjects(DWORD, void**,
                                                      BOOL, DWORD,
                                                      DWORD);
__declspec(dllimport) BOOL AlphaBlend(HDC, int, int, int, int, HDC,
                                      int, int, int, int, DWORD);
__declspec(dllimport) BOOL TransparentBlt(HDC, int, int, int, int,
                                          HDC, int, int, int, int,
                                          UINT);
__declspec(dllimport) HINSTANCE LoadLibraryA(const char*);
__declspec(dllimport) void* GetProcAddress(HINSTANCE, const char*);

static int failures;
static void check(int ok, const char* what) {
    (void)what;
    if (!ok) ++failures;
}
static int streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
static int contains(const char* s, const char* needle) {
    for (int i = 0; s[i]; ++i) {
        int j = 0;
        while (needle[j] && s[i + j] == needle[j]) ++j;
        if (!needle[j]) return 1;
    }
    return 0;
}

static int timer_fired;
static void __attribute__((ms_abi)) timer_cb(void* param,
                                             unsigned char wait) {
    (void)param; (void)wait;
    timer_fired = 1;
}
static int apc_fired;
static void __attribute__((ms_abi)) apc_cb(unsigned long long data) {
    apc_fired = data == 42;
}

static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp,
                             LPARAM lp) {
    if (msg == WM_DESTROY) PostQuitMessage(failures ? 2 : 0);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
            int show) {
    (void)prev; (void)cmd; (void)show;
    HWND hwnd = test_create_main(hInstance, proc, "ShellIdentity",
                                 "shell_identity_test", 320, 200);
    if (!hwnd) return 1;
    ShowWindow(hwnd, SW_SHOW);

    // Identity: module name and full image name agree and name
    // this program (the harness runs it as its real file name).
    char module[260];
    DWORD n = GetModuleFileNameA(NULL, module, sizeof(module));
    check(n > 0, "GetModuleFileNameA");
    check(contains(module, "shell_identity_test.exe"),
          "module name is the real program name");
    WCHAR image[260];
    DWORD image_len = 260;
    check(QueryFullProcessImageNameW(GetCurrentProcess(), 0, image,
                                     &image_len),
          "QueryFullProcessImageNameW");
    char image_a[260];
    for (int i = 0; i < 259; ++i) {
        image_a[i] = (char)image[i];
        if (!image[i]) break;
    }
    image_a[259] = 0;
    check(streq(module, image_a), "identity answers agree");

    // Version: 6.1.7601 from every source, comparisons real.
    check((GetVersion() & 0xFF) == 6, "GetVersion major 6");
    OSVERSIONINFOA vi;
    vi.size = sizeof(vi);
    check(GetVersionExA(&vi), "GetVersionExA");
    check(vi.major == 6 && vi.minor == 1 && vi.build == 7601,
          "GetVersionExA 6.1.7601");
    OSVERSIONINFOEXW want;
    for (unsigned i = 0; i < sizeof(want); ++i)
        ((unsigned char*)&want)[i] = 0;
    want.size = sizeof(want);
    want.major = 6;
    want.minor = 1;
    unsigned long long mask = VerSetConditionMask(0, 0x2, 3);
    mask = VerSetConditionMask(mask, 0x1, 3);
    check(VerifyVersionInfoW(&want, 0x3, mask), ">= 6.1 true");
    want.major = 10;
    want.minor = 0;
    check(!VerifyVersionInfoW(&want, 0x3, mask), ">= 10 false");
    check(IsOS(26), "IsOS Win7-or-greater");
    check(!IsOS(31), "IsOS Win10-or-greater false");
    check(IsOS(17), "IsOS XP-or-greater");
    check(!IsOS(3), "IsOS server false");

    // Session / station / desktop: interactive answers.
    void* station = GetProcessWindowStation();
    check(station != NULL, "window station");
    void* desktop = GetThreadDesktop(GetCurrentThreadId());
    check(desktop != NULL, "thread desktop");
    WCHAR name[64];
    DWORD needed = 0;
    check(GetUserObjectInformationW(station, 2, name, sizeof(name),
                                    &needed),
          "station name query");
    check(name[0] == 'W' && name[3] == 'S', "station is WinSta0");
    check(GetUserObjectInformationW(desktop, 2, name, sizeof(name),
                                    &needed),
          "desktop name query");
    check(name[0] == 'D', "desktop is Default");
    check(WTSGetActiveConsoleSessionId() == 1, "console session 1");

    // SPI A/W agree; wallpaper and icon metrics answer for real.
    DWORD spacing_a = 0, spacing_w = 0;
    check(SystemParametersInfoA(0x000D, 0, &spacing_a, 0),
          "SPI A icon spacing");
    check(SystemParametersInfoW(0x000D, 0, &spacing_w, 0),
          "SPI W icon spacing");
    check(spacing_a == spacing_w && spacing_a > 0,
          "SPI A/W agree");
    char wallpaper[260];
    wallpaper[0] = 'x';
    check(SystemParametersInfoA(0x0073, sizeof(wallpaper),
                                wallpaper, 0),
          "SPI wallpaper");
    unsigned char metrics[124];
    for (int i = 0; i < 124; ++i) metrics[i] = 0xEE;
    check(SystemParametersInfoW(0x002D, sizeof(metrics), metrics,
                                0),
          "SPI icon metrics");
    check(*(DWORD*)(metrics + 4) > 0, "icon metrics spacing");

    // Deferred work fires while waiting in MsgWait.
    void* timer = NULL;
    check(CreateTimerQueueTimer(&timer, NULL, (void*)timer_cb,
                                NULL, 50, 0, 0),
          "CreateTimerQueueTimer");
    check(QueueUserAPC((void*)apc_cb, GetCurrentThread(), 42),
          "QueueUserAPC");
    for (int i = 0; i < 50 && (!timer_fired || !apc_fired); ++i)
        MsgWaitForMultipleObjects(0, NULL, 0, 50, 0x04FF);
    check(timer_fired, "timer-queue timer fired in MsgWait");
    check(apc_fired, "APC delivered in MsgWait");

    // Glyph transfer: premultiplied AlphaBlend must not darken,
    // SRCAND/SRCPAINT must combine, TransparentBlt must skip.
    HDC dc = GetDC(hwnd);
    check(dc != NULL, "GetDC");
    if (!dc) return 1;
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateBitmap(4, 4, 1, 32, NULL);
    check(mem && bmp, "memory DC + bitmap");
    SelectObject(mem, bmp);
    // Premultiplied half-alpha white over black: ~128 grey.
    // SetPixel writes opaque, so paint via a DIB-like fill:
    // use BitBlt SRCCOPY from a bitmap whose pixels we set
    // through SetPixel on the memory DC first.
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            SetPixel(mem, x, y, 0x00FFFFFF);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            SetPixel(dc, x, y, 0x00000000);
    // Constant alpha 128, no per-pixel: white -> ~128.
    DWORD blend = (128u << 16);
    check(AlphaBlend(dc, 0, 0, 4, 4, mem, 0, 0, 4, 4, blend),
          "AlphaBlend constant");
    COLORREF px = GetPixel(dc, 1, 1);
    int red = (int)(px & 0xFF);
    check(red > 110 && red < 145, "AlphaBlend midpoint grey");
    // SRCAND with white keeps destination; SRCPAINT adds.
    SetPixel(dc, 0, 0, 0x000000FF); // red (COLORREF BGR)
    check(BitBlt(dc, 0, 0, 1, 1, mem, 0, 0, 0x008800C6),
          "BitBlt SRCAND");
    check((GetPixel(dc, 0, 0) & 0xFF) == 0xFF, "SRCAND keeps red");
    SetPixel(mem, 0, 0, 0x00FF0000); // blue
    check(BitBlt(dc, 0, 0, 1, 1, mem, 0, 0, 0x00EE0086),
          "BitBlt SRCPAINT");
    COLORREF both = GetPixel(dc, 0, 0);
    check((both & 0xFF) == 0xFF && ((both >> 16) & 0xFF) == 0xFF,
          "SRCPAINT ORs channels");
    // TransparentBlt skips the key colour.
    SetPixel(dc, 2, 2, 0x0000FF00); // green destination
    SetPixel(mem, 2, 2, 0x00FF00FF); // magenta key
    check(TransparentBlt(dc, 2, 2, 1, 1, mem, 2, 2, 1, 1,
                         0x00FF00FF),
          "TransparentBlt");
    check(GetPixel(dc, 2, 2) == 0x0000FF00,
          "TransparentBlt skipped key");

    // BufferedPaint with blend params must not paint black over
    // the target where the buffer stayed transparent.
    HINSTANCE uxtheme = LoadLibraryA("uxtheme.dll");
    typedef void* (*BeginFn)(HDC, const RECT*, int, const void*,
                             HDC*);
    typedef long (*EndFn)(void*, int);
    BeginFn begin = uxtheme ? (BeginFn)GetProcAddress(
                                  uxtheme, "BeginBufferedPaint")
                            : NULL;
    EndFn end = uxtheme
                    ? (EndFn)GetProcAddress(uxtheme,
                                            "EndBufferedPaint")
                    : NULL;
    check(begin && end, "BufferedPaint resolves");
    if (begin && end) {
        for (int y = 0; y < 8; ++y)
            for (int x = 0; x < 8; ++x)
                SetPixel(dc, x, y, 0x00FFFFFF);
        RECT area = {0, 0, 8, 8};
        struct {
            DWORD size, flags;
            const RECT* exclude;
            const DWORD* blend;
        } params;
        DWORD bp_blend = (255u << 16) | (1u << 24); // AC_SRC_ALPHA
        params.size = sizeof(params);
        params.flags = 1; // BPPF_ERASE
        params.exclude = NULL;
        params.blend = &bp_blend;
        HDC mem_dc = NULL;
        void* handle = begin(dc, &area, 1, &params, &mem_dc);
        check(handle && mem_dc, "BeginBufferedPaint");
        if (handle) {
            // Paint nothing: transparent buffer over white must
            // leave white, not black.
            end(handle, 1);
            check(GetPixel(dc, 4, 4) == 0x00FFFFFF,
                  "BufferedPaint transparent stays clear");
        }
    }

    ReleaseDC(hwnd, dc);
    UpdateWindow(hwnd);
    return test_message_loop();
}
