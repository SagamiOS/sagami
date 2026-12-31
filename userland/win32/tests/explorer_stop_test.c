// Explorer stopping-cause test (Phase 4): the entry points whose
// absence or wrong signature stopped the genuine Windows 10
// Explorer.exe during startup, one by one:
//   shcore #162 SHQueueUserWorkItem (callback must run),
//   shcore #123 SHRegGetBoolValueFromHKCUHKLM (default honoured),
//   RtlQueryWnfStateData (5-arg callback form; must not write
//     through a garbage argument),
//   GdiAlphaBlend / GdiGradientFill (dynamic resolution + pixels),
//   GetUserPreferredUILanguages / LCIDToLocaleName,
//   NtQuerySystemInformation (basic class + length mismatch).
// Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

__declspec(dllimport) void* LoadLibraryA(const char*);
__declspec(dllimport) void* GetProcAddress(void*, const char*);

static int failures;
static char report[4096];
static int report_len;
static void check(int ok, const char* name) {
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    for (int i = 0; prefix[i] && report_len < 4000; ++i)
        report[report_len++] = prefix[i];
    for (int i = 0; name[i] && report_len < 4000; ++i)
        report[report_len++] = name[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
    if (!ok) ++failures;
}
static int weq(const WCHAR* a, const WCHAR* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}

static int work_ran;
static DWORD WINAPI work_item(void* context) {
    if (context == (void*)0x1234) work_ran = 1;
    return 0;
}

typedef BOOL (*SHQueueFn)(void*, void*, long, ULONG_PTR, ULONG_PTR*,
                          const char*, DWORD);
typedef BOOL (*SHRegBoolFn)(const WCHAR*, const WCHAR*, BOOL);
typedef long (*RtlQueryWnfFn)(DWORD*, unsigned long long, void*,
                              void*, void*);
typedef BOOL (*AlphaBlendFn)(HDC, int, int, int, int, HDC, int, int,
                             int, int, DWORD);
typedef struct {
    long x, y;
    unsigned short red, green, blue, alpha;
} TriVertex;
typedef BOOL (*GradientFillFn)(HDC, TriVertex*, DWORD, void*, DWORD,
                               DWORD);
typedef BOOL (*PreferredFn)(DWORD, DWORD*, WCHAR*, DWORD*);
typedef int (*LcidFn)(DWORD, WCHAR*, int, DWORD);
typedef long (*NtQueryFn)(DWORD, void*, DWORD, DWORD*);

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp,
                                LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        DrawTextA(dc, report, -1, &rc, 0);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(failures ? 2 : 0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
                   int show) {
    (void)prev;
    (void)cmd;
    void* shcore = LoadLibraryA("shcore.dll");
    void* kernel32 = LoadLibraryA("kernel32.dll");
    void* gdi32 = LoadLibraryA("gdi32.dll");
    void* ntdll = LoadLibraryA("ntdll.dll");
    check(shcore && kernel32 && gdi32 && ntdll, "system DLLs load");

    SHQueueFn queue =
        (SHQueueFn)GetProcAddress(shcore, "SHQueueUserWorkItem");
    check(queue != NULL, "SHQueueUserWorkItem resolves");
    work_ran = 0;
    check(queue && queue((void*)work_item, (void*)0x1234, 0, 0, NULL,
                         NULL, 0) &&
              work_ran,
          "SHQueueUserWorkItem runs the callback");

    SHRegBoolFn reg_bool = (SHRegBoolFn)GetProcAddress(
        shcore, "SHRegGetBoolValueFromHKCUHKLM");
    check(reg_bool != NULL, "SHRegGetBoolValueFromHKCUHKLM resolves");
    check(reg_bool &&
              reg_bool(L"Software\\SagamiNoSuchKey", L"NoValue", TRUE) ==
                  TRUE &&
              reg_bool(L"Software\\SagamiNoSuchKey", L"NoValue",
                       FALSE) == FALSE,
          "SHRegGetBoolValueFromHKCUHKLM honours the default");

    RtlQueryWnfFn query_wnf =
        (RtlQueryWnfFn)GetProcAddress(ntdll, "RtlQueryWnfStateData");
    check(query_wnf != NULL, "RtlQueryWnfStateData resolves");
    DWORD stamp = 0xFFFFFFFF;
    long status = query_wnf ? query_wnf(&stamp, 0, NULL, NULL, NULL)
                            : 0;
    check(status != 0 && stamp == 0,
          "RtlQueryWnfStateData fails honestly, stamp zeroed");

    PreferredFn preferred = (PreferredFn)GetProcAddress(
        kernel32, "GetUserPreferredUILanguages");
    DWORD num = 0, chars = 0;
    check(preferred && preferred(0, &num, NULL, &chars) && num == 1 &&
              chars >= 7,
          "GetUserPreferredUILanguages size query");
    WCHAR languages[16] = {0};
    chars = 16;
    check(preferred && preferred(0, &num, languages, &chars) &&
              weq(languages, L"ja-JP") && languages[5] == 0 &&
              languages[6] == 0,
          "GetUserPreferredUILanguages returns ja-JP");

    LcidFn lcid = (LcidFn)GetProcAddress(kernel32, "LCIDToLocaleName");
    WCHAR locale_name[16] = {0};
    check(lcid && lcid(0x0411, locale_name, 16, 0) == 6 &&
              weq(locale_name, L"ja-JP"),
          "LCIDToLocaleName ja-JP");

    NtQueryFn nt_query =
        (NtQueryFn)GetProcAddress(ntdll, "NtQuerySystemInformation");
    unsigned char basic[64] = {0};
    DWORD returned = 0;
    check(nt_query && nt_query(0, basic, sizeof(basic), &returned) ==
                              0 &&
              returned == 64,
          "NtQuerySystemInformation basic class");
    check(nt_query &&
              nt_query(0, basic, 8, &returned) == (long)0xC0000004L,
          "NtQuerySystemInformation length mismatch");

    // GDI: alpha blend and gradient fill on memory DCs.
    AlphaBlendFn alpha =
        (AlphaBlendFn)GetProcAddress(gdi32, "GdiAlphaBlend");
    GradientFillFn gradient =
        (GradientFillFn)GetProcAddress(gdi32, "GdiGradientFill");
    check(alpha != NULL && gradient != NULL,
          "GdiAlphaBlend/GdiGradientFill resolve");
    HWND hwnd = test_create_main(hInstance, WndProc, "ExplorerStop",
                                 "Explorer stopping-cause test", 640,
                                 480);
    if (!hwnd) return 1;
    HDC window_dc = GetDC(hwnd);
    HDC dst = CreateCompatibleDC(window_dc);
    HDC src = CreateCompatibleDC(window_dc);
    HBITMAP dst_bmp = CreateCompatibleBitmap(window_dc, 16, 16);
    HBITMAP src_bmp = CreateCompatibleBitmap(window_dc, 16, 16);
    SelectObject(dst, dst_bmp);
    SelectObject(src, src_bmp);
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            SetPixel(dst, x, y, RGB(0, 0, 0));
            SetPixel(src, x, y, RGB(255, 255, 255));
        }
    // Constant alpha 128 over black gives mid grey.
    DWORD blend = 128u << 16;
    check(alpha && alpha(dst, 0, 0, 16, 16, src, 0, 0, 16, 16, blend),
          "GdiAlphaBlend runs");
    COLORREF blended = GetPixel(dst, 8, 8);
    int red = (int)(blended & 0xFF);
    check(red > 100 && red < 160, "GdiAlphaBlend blends pixels");
    TriVertex vertices[2] = {
        {0, 0, 0, 0, 0, 0xFFFF},
        {16, 16, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF},
    };
    DWORD mesh[2] = {0, 1};
    check(gradient && gradient(dst, vertices, 2, mesh, 1, 0),
          "GdiGradientFill runs");
    COLORREF left = GetPixel(dst, 0, 8);
    COLORREF right = GetPixel(dst, 15, 8);
    check((left & 0xFF) < 40 && (right & 0xFF) > 200,
          "GdiGradientFill interpolates");

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    return test_message_loop();
}
