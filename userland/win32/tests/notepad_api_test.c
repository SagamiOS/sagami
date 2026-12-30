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

static int g_failures;
static int g_painted;
static HWND g_edit;
static HWND g_status;

static int str_eq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
static void check(int condition) {
    if (!condition) ++g_failures;
}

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
        const char* status =
            g_failures ? "FAIL: a Notepad-class check failed"
                       : "PASS: Notepad-class APIs work";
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
