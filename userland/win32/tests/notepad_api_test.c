// Test: Notepad-class API surface.
// Covers the areas the Notepad compatibility phase added, in the
// order a real editor program uses them: DLL loading and dynamic
// resolution, resources, COM initialisation, file read/write, an
// EDIT control driven through EM_* messages, a status bar, font
// drawing, and the message loop. Self-driving: every check runs
// in WM_CREATE / WM_PAINT, PASS is painted, exit code 0 on close
// (2 if closed before passing, 1 on setup failure).
#include "test_ext.h"

typedef void* HANDLE;
typedef void* HFONT;
typedef struct { long cx, cy; } SIZE;
typedef long HRESULT;
typedef unsigned int UINT32;

typedef struct {
    void* lpCreateParams;
    HINSTANCE hInstance;
    HMENU hMenu;
    HWND hwndParent;
    int cy, cx, y, x;
    long style;
    LPCSTR lpszName;
    LPCSTR lpszClass;
    DWORD dwExStyle;
} CREATESTRUCTA;

#define GENERIC_READ 0x80000000u
#define GENERIC_WRITE 0x40000000u
#define CREATE_ALWAYS 2
#define OPEN_EXISTING 3
#define FILE_ATTRIBUTE_NORMAL 0x80
#define INVALID_HANDLE_VALUE ((HANDLE)(long long)-1)
#define EM_GETSEL 0x00B0
#define EM_SETSEL 0x00B1
#define EM_GETLINECOUNT 0x00BA
#define EM_LINEINDEX 0x00BB
#define EM_LINELENGTH 0x00C1
#define EM_REPLACESEL 0x00C5
#define EM_CANUNDO 0x00C6
#define EM_UNDO 0x00C7
#define EM_GETMODIFY 0x00B8
#define EM_SETMODIFY 0x00B9
#define EM_SETLIMITTEXT 0x00D5
#define SB_SETPARTS 0x0404
#define SB_SETTEXTA 0x0401
#define SB_GETTEXTA 0x0402
#define ES_MULTILINE 0x0004
#define ES_AUTOVSCROLL 0x0040
#define WS_VSCROLL 0x00200000L

__declspec(dllimport) HANDLE LoadLibraryA(LPCSTR);
__declspec(dllimport) void* GetProcAddress(HANDLE, LPCSTR);
__declspec(dllimport) BOOL FreeLibrary(HANDLE);
__declspec(dllimport) HANDLE CreateFileA(LPCSTR, DWORD, DWORD, void*,
                                         DWORD, DWORD, HANDLE);
__declspec(dllimport) BOOL WriteFile(HANDLE, const void*, DWORD, DWORD*,
                                     void*);
__declspec(dllimport) BOOL ReadFile(HANDLE, void*, DWORD, DWORD*, void*);
__declspec(dllimport) BOOL CloseHandle(HANDLE);
__declspec(dllimport) BOOL SetEndOfFile(HANDLE);
__declspec(dllimport) DWORD SetFilePointer(HANDLE, long, long*, DWORD);
__declspec(dllimport) UINT GetACP(void);
__declspec(dllimport) DWORD FormatMessageA(DWORD, const void*, DWORD,
                                           DWORD, LPSTR, DWORD, void*);
__declspec(dllimport) HRESULT CoInitializeEx(void*, DWORD);
__declspec(dllimport) void CoUninitialize(void);
__declspec(dllimport) HRESULT CoCreateGuid(void*);
__declspec(dllimport) HWND CreateStatusWindowA(long, LPCSTR, HWND, UINT);
__declspec(dllimport) HFONT CreateFontA(int, int, int, int, int, DWORD,
                                       DWORD, DWORD, DWORD, DWORD, DWORD,
                                       DWORD, DWORD, LPCSTR);
__declspec(dllimport) int GetTextFaceA(HDC, int, LPSTR);
__declspec(dllimport) int SetMapMode(HDC, int);
__declspec(dllimport) BOOL LPtoDP(HDC, POINT*, int);
__declspec(dllimport) HMENU GetSystemMenu(HWND, BOOL);
__declspec(dllimport) int GetDlgCtrlID(HWND);
__declspec(dllimport) BOOL OpenClipboard(HWND);
__declspec(dllimport) BOOL CloseClipboard(void);
__declspec(dllimport) BOOL EmptyClipboard(void);
__declspec(dllimport) void* SetClipboardData(UINT, void*);
__declspec(dllimport) void* GetClipboardData(UINT);
__declspec(dllimport) BOOL IsClipboardFormatAvailable(UINT);
__declspec(dllimport) BOOL SetWindowTextW(HWND, const unsigned short*);
__declspec(dllimport) int GetWindowTextW(HWND, unsigned short*, int);
__declspec(dllimport) BOOL CreateCaret(HWND, void*, int, int);
__declspec(dllimport) BOOL DestroyCaret(void);
__declspec(dllimport) BOOL SetCaretPos(int, int);
__declspec(dllimport) BOOL GetCaretPos(POINT*);
__declspec(dllimport) BOOL ShowCaret(HWND);
__declspec(dllimport) BOOL HideCaret(HWND);
__declspec(dllimport) UINT GetCaretBlinkTime(void);
__declspec(dllimport) BOOL SetCaretBlinkTime(UINT);
__declspec(dllimport) HDC GetDC(HWND);
__declspec(dllimport) int ReleaseDC(HWND, HDC);
__declspec(dllimport) BOOL GetTextExtentPoint32A(HDC, LPCSTR, int, SIZE*);
__declspec(dllimport) BOOL GetTextExtentPoint32W(HDC,
                                                const unsigned short*,
                                                int, SIZE*);
__declspec(dllimport) BOOL DeleteObject(void*);
#define WM_SETFONT 0x0030
#define WM_GETFONT 0x0031
#define EM_POSFROMCHAR 0x00D7
#define EM_CHARFROMPOS 0x00D8
#define EM_GETFIRSTVISIBLELINE 0x00CE
#define WM_CUT 0x0300
#define WM_COPY 0x0301
#define WM_PASTE 0x0302
#define EM_LINESCROLL 0x00B6
#define EM_SCROLLCARET 0x00D3

static int g_failures;
static int g_painted;
static HWND g_edit;
static HWND g_status;

static int str_eq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
static int g_first_failure_line;
static void check_line(int condition, int line) {
    if (!condition) {
        if (!g_first_failure_line) g_first_failure_line = line;
        ++g_failures;
    }
}
#define check(condition) check_line((condition), __LINE__)

static void run_checks(HWND hwnd, HINSTANCE instance) {
    // DLL loading + dynamic resolution, including ntdll (the module
    // real programs ask for first).
    HANDLE kernel32 = LoadLibraryA("kernel32.dll");
    check(kernel32 != NULL);
    check(GetProcAddress(kernel32, "CreateFileW") != NULL);
    check(GetModuleHandleA("ntdll.dll") != NULL);
    check(GetACP() == 65001);
    if (kernel32) FreeLibrary(kernel32);

    // Resources: a missing string id fails honestly, the built-in
    // MUI fallback answers for the editor UI ids.
    char text[128];
    check(LoadStringA(instance, 2, text, sizeof(text)) > 0);
    check(LoadStringA(instance, 60000, text, sizeof(text)) == 0);

    // FormatMessage system text.
    check(FormatMessageA(0x1000 /* FORMAT_MESSAGE_FROM_SYSTEM */, NULL, 2,
                         0, text, sizeof(text), NULL) > 0);

    // COM initialisation and GUID creation.
    HRESULT hr = CoInitializeEx(NULL, 2 /* COINIT_APARTMENTTHREADED */);
    check(hr == 0 || hr == 1); // S_OK or S_FALSE
    unsigned char guid[16];
    check(CoCreateGuid(guid) == 0);
    check((guid[7] & 0xF0) == 0x40); // version 4
    CoUninitialize();

    // File write / truncate / read back through the mapped layer.
    HANDLE file = CreateFileA("C:\\notepad-test.txt", GENERIC_WRITE, 0,
                              NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL,
                              NULL);
    check(file != INVALID_HANDLE_VALUE);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        const char* payload = "hello sagami\nsecond line\n";
        check(WriteFile(file, payload, (DWORD)test_len(payload),
                        &written, NULL));
        check(written == (DWORD)test_len(payload));
        check(SetFilePointer(file, 12, NULL, 0) == 12);
        check(SetEndOfFile(file));
        CloseHandle(file);
        file = CreateFileA("C:\\notepad-test.txt", GENERIC_READ, 0, NULL,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        check(file != INVALID_HANDLE_VALUE);
        if (file != INVALID_HANDLE_VALUE) {
            char back[64];
            DWORD read = 0;
            check(ReadFile(file, back, sizeof(back) - 1, &read, NULL));
            back[read] = '\0';
            check(read == 12);
            check(str_eq(back, "hello sagami"));
            CloseHandle(file);
        }
    }

    // EDIT control through EM_* messages.
    g_edit = CreateWindowExA(0, "EDIT", "",
                             WS_CHILD | WS_VISIBLE | ES_MULTILINE |
                                 ES_AUTOVSCROLL | WS_VSCROLL,
                             12, 12, 420, 140, hwnd, (HMENU)101,
                             instance, NULL);
    check(g_edit != NULL);
    check(GetDlgCtrlID(g_edit) == 101);
    SendMessageA(g_edit, EM_SETLIMITTEXT, 4096, 0);
    SendMessageA(g_edit, EM_REPLACESEL, 0, (LPARAM)"first line");
    SendMessageA(g_edit, EM_REPLACESEL, 0, (LPARAM)"\nsecond");
    check(SendMessageA(g_edit, EM_GETLINECOUNT, 0, 0) == 2);
    check(SendMessageA(g_edit, EM_GETMODIFY, 0, 0) != 0);
    SendMessageA(g_edit, EM_SETMODIFY, 0, 0);
    check(SendMessageA(g_edit, EM_GETMODIFY, 0, 0) == 0);
    check(SendMessageA(g_edit, EM_LINEINDEX, 1, 0) == 11);
    check(SendMessageA(g_edit, EM_LINELENGTH, 0, 0) == 10);
    SendMessageA(g_edit, EM_SETSEL, 0, 5);
    DWORD sel_start = 0, sel_end = 0;
    SendMessageA(g_edit, EM_GETSEL, (WPARAM)&sel_start,
                 (LPARAM)&sel_end);
    check(sel_start == 0 && sel_end == 5);
    check(SendMessageA(g_edit, EM_CANUNDO, 0, 0) != 0);
    check(SendMessageA(g_edit, EM_UNDO, 0, 0) != 0);

    // Clipboard: EDIT copy -> CF_TEXT/CF_UNICODETEXT -> paste,
    // and the clipboard APIs directly.
    SetWindowTextA(g_edit, "copy me");
    SendMessageA(g_edit, EM_SETSEL, 0, 4);
    SendMessageA(g_edit, WM_COPY, 0, 0);
    check(IsClipboardFormatAvailable(1));  // CF_TEXT
    check(IsClipboardFormatAvailable(13)); // CF_UNICODETEXT
    check(OpenClipboard(hwnd));
    const char* clip = (const char*)GetClipboardData(1);
    check(clip && str_eq(clip, "copy"));
    const unsigned short* clip_w =
        (const unsigned short*)GetClipboardData(13);
    check(clip_w && clip_w[0] == 'c' && clip_w[3] == 'y' &&
          clip_w[4] == 0);
    CloseClipboard();
    SendMessageA(g_edit, EM_SETSEL, 7, 7);
    SendMessageA(g_edit, WM_PASTE, 0, 0);
    char edit_text[64];
    GetWindowTextA(g_edit, edit_text, sizeof(edit_text));
    check(str_eq(edit_text, "copy mecopy"));
    SendMessageA(g_edit, EM_SETSEL, 0, 4);
    SendMessageA(g_edit, WM_CUT, 0, 0);
    GetWindowTextA(g_edit, edit_text, sizeof(edit_text));
    check(str_eq(edit_text, " mecopy"));

    // Unicode text round-trips through the W window-text APIs
    // (Japanese: U+3053 U+3093 U+306B U+3061 U+306F).
    static const unsigned short japanese[] = {
        0x3053, 0x3093, 0x306B, 0x3061, 0x306F, 0};
    check(SetWindowTextW(g_edit, japanese));
    unsigned short wide_back[32];
    check(GetWindowTextW(g_edit, wide_back, 32) == 5);
    check(wide_back[0] == 0x3053 && wide_back[4] == 0x306F &&
          wide_back[5] == 0);

    // Multiline scrolling: many lines, scroll down and back to
    // the caret.
    SetWindowTextA(g_edit, "l1\nl2\nl3\nl4\nl5\nl6\nl7\nl8\n"
                           "l9\nl10\nl11\nl12");
    check(SendMessageA(g_edit, EM_GETLINECOUNT, 0, 0) == 12);
    check(SendMessageA(g_edit, EM_LINESCROLL, 0, 5) != 0);
    SendMessageA(g_edit, EM_SETSEL, 0, 0);
    check(SendMessageA(g_edit, EM_SCROLLCARET, 0, 0) != 0);
    // Leave Japanese text on screen so the screenshot shows the
    // kana glyphs, not '?' placeholders.
    static const unsigned short japanese_line[] = {
        0x3053, 0x3093, 0x306B, 0x3061, 0x306F, 0x3001,
        0x30B5, 0x30AC, 0x30DF, 0xFF01, 0};
    check(SetWindowTextW(g_edit, japanese_line));

    // Font scaling, selection geometry and the caret.
    {
        HDC dc = GetDC(hwnd);
        check(dc != NULL);
        HFONT small = CreateFontA(-12, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0,
                                  0, 0, "M PLUS 1");
        HFONT large = CreateFontA(-30, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0,
                                  0, 0, "M PLUS 1");
        check(small != NULL && large != NULL);
        SIZE size_small = {0, 0}, size_large = {0, 0};
        SelectObject(dc, small);
        check(GetTextExtentPoint32A(dc, "hello sagami", 12,
                                    &size_small));
        SelectObject(dc, large);
        check(GetTextExtentPoint32A(dc, "hello sagami", 12,
                                    &size_large));
        // Wider and taller at the larger size, roughly in
        // proportion (30/12 = 2.5x, allow rounding).
        check(size_large.cx > size_small.cx * 2);
        check(size_large.cy == 30 && size_small.cy == 12);
        // Kana measures as real glyphs through the W API.
        static const unsigned short kana[] = {0x3053, 0x3093, 0x306B,
                                              0x3061, 0x306F, 0};
        SIZE size_kana = {0, 0};
        check(GetTextExtentPoint32W(dc, kana, 5, &size_kana));
        check(size_kana.cx > 40);
        ReleaseDC(hwnd, dc);

        // WM_SETFONT reaches the EDIT and WM_GETFONT returns it;
        // selection geometry follows the new font size.
        SetWindowTextA(g_edit, "hello sagami\nsecond line");
        SendMessageA(g_edit, WM_SETFONT, (WPARAM)large, 1);
        check((HFONT)SendMessageA(g_edit, WM_GETFONT, 0, 0) == large);
        LRESULT pos = SendMessageA(g_edit, EM_POSFROMCHAR, 5, 0);
        int pos_x = (short)(pos & 0xFFFF);
        int pos_y = (short)((pos >> 16) & 0xFFFF);
        check(pos_x > 40 && pos_y >= 0 && pos_y < 40);
        LRESULT at = SendMessageA(
            g_edit, EM_CHARFROMPOS, 0,
            (LPARAM)(((pos_y + 4) << 16) | (pos_x & 0xFFFF)));
        check((at & 0xFFFF) == 5);
        check(SendMessageA(g_edit, EM_GETFIRSTVISIBLELINE, 0, 0) ==
              0);
        // Selection still round-trips at the large font.
        SendMessageA(g_edit, EM_SETSEL, 0, 5);
        DWORD s0 = 0, s1 = 0;
        SendMessageA(g_edit, EM_GETSEL, (WPARAM)&s0, (LPARAM)&s1);
        check(s0 == 0 && s1 == 5);
        SendMessageA(g_edit, WM_SETFONT, (WPARAM)small, 1);
        check((HFONT)SendMessageA(g_edit, WM_GETFONT, 0, 0) == small);
        DeleteObject(large);
        DeleteObject(small);

        // Application caret lifecycle.
        check(CreateCaret(hwnd, NULL, 2, 18));
        check(SetCaretPos(30, 40));
        POINT caret = {0, 0};
        check(GetCaretPos(&caret));
        check(caret.x == 30 && caret.y == 40);
        check(ShowCaret(hwnd));
        check(HideCaret(hwnd));
        check(SetCaretBlinkTime(600));
        check(GetCaretBlinkTime() == 600);
        check(SetCaretBlinkTime(530));
        check(DestroyCaret());
        // Leave a visible selection + caret for the screenshot.
        SetWindowTextA(g_edit, "hello sagami\nnotepad works");
        SendMessageA(g_edit, EM_SETSEL, 0, 5);
    }

    // Status bar with parts.
    g_status = CreateStatusWindowA(WS_CHILD | WS_VISIBLE, "Ready", hwnd,
                                   102);
    check(g_status != NULL);
    int edges[2] = {200, -1};
    check(SendMessageA(g_status, SB_SETPARTS, 2, (LPARAM)edges) != 0);
    check(SendMessageA(g_status, SB_SETTEXTA, 1,
                       (LPARAM)"Ln 1, Col 1") != 0);
    char part[64];
    SendMessageA(g_status, SB_GETTEXTA, 1, (LPARAM)part);
    check(str_eq(part, "Ln 1, Col 1"));

    // System menu exists with the standard items.
    check(GetSystemMenu(hwnd, FALSE) != NULL);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        CREATESTRUCTA* cs = (CREATESTRUCTA*)lParam;
        run_checks(hwnd, cs ? cs->hInstance : NULL);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            ++g_failures;
            EndPaint(hwnd, &ps);
            return 0;
        }
        // Font drawing through a created font + mapping mode.
        HFONT font = CreateFontA(-16, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0,
                                 0, "M PLUS 1");
        check(font != NULL);
        HGDIOBJ old = SelectObject(hdc, font);
        char face[64];
        check(GetTextFaceA(hdc, sizeof(face), face) > 0);
        check(SetMapMode(hdc, 1 /* MM_TEXT */) >= 1);
        POINT point = {10, 20};
        check(LPtoDP(hdc, &point, 1));
        check(point.x == 10 && point.y == 20);
        SetBkMode(hdc, TRANSPARENT);
        char status[96];
        const char* base =
            g_failures ? "FAIL: a Notepad-class check failed"
                       : "PASS: Notepad-class APIs work";
        int at = 0;
        while (base[at]) { status[at] = base[at]; ++at; }
        if (g_failures) {
            const char* tag = " line ";
            for (int i = 0; tag[i]; ++i) status[at++] = tag[i];
            char digits[8];
            int n = 0, value = g_first_failure_line;
            if (!value) digits[n++] = '0';
            while (value) { digits[n++] = (char)('0' + value % 10); value /= 10; }
            while (n) status[at++] = digits[--n];
        }
        status[at] = '\0';
        TextOutA(hdc, 12, 164, status, test_len(status));
        if (old) SelectObject(hdc, old);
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
    HWND hwnd = test_create_main(hInstance, WndProc,
                                 "SagamiTestNotepadApi",
                                 "Test: Notepad-class APIs", 480, 260);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
