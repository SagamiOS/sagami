#pragma once
// Minimal Win32 declarations for building sample programs without the
// Windows SDK. Only what the samples use; the real API surface lives
// in the SagamiOS Win32 runtime (userland/apps/terminal/win32_api.h).
typedef void* HWND;
typedef void* HINSTANCE;
typedef void* HDC;
typedef void* HBRUSH;
typedef void* HICON;
typedef void* HCURSOR;
typedef void* HMENU;
typedef void* HGDIOBJ;
typedef unsigned int UINT;
typedef unsigned long DWORD;
typedef long LONG;
typedef unsigned long long WPARAM;
typedef long long LPARAM;
typedef long long LRESULT;
typedef int BOOL;
typedef unsigned short WORD;
typedef const char* LPCSTR;
typedef char* LPSTR;
#define WINAPI
#define CALLBACK
#define NULL ((void*)0)
#define TRUE 1
#define FALSE 0
#define WM_CREATE 0x0001
#define WM_DESTROY 0x0002
#define WM_PAINT 0x000F
#define WM_CLOSE 0x0010
#define WM_COMMAND 0x0111
#define WM_LBUTTONDOWN 0x0201
#define WS_OVERLAPPEDWINDOW 0x00CF0000L
#define WS_CHILD 0x40000000L
#define WS_VISIBLE 0x10000000L
#define WS_BORDER 0x00800000L
#define WS_TABSTOP 0x00010000L
#define BS_PUSHBUTTON 0x00000000L
#define SS_LEFT 0x00000000L
#define CW_USEDEFAULT ((int)0x80000000)
#define SW_SHOW 5
#define COLOR_WINDOW 5
#define IDOK 1
#define MB_OK 0x00000000L
#define MB_ICONINFORMATION 0x00000040L
typedef LRESULT (*WNDPROC)(HWND, UINT, WPARAM, LPARAM);
typedef struct {
    UINT style;
    WNDPROC lpfnWndProc;
    int cbClsExtra;
    int cbWndExtra;
    HINSTANCE hInstance;
    HICON hIcon;
    HCURSOR hCursor;
    HBRUSH hbrBackground;
    LPCSTR lpszMenuName;
    LPCSTR lpszClassName;
} WNDCLASSA;
typedef struct { LONG x; LONG y; } POINT;
typedef struct { LONG left; LONG top; LONG right; LONG bottom; } RECT;
typedef struct {
    HWND hwnd;
    UINT message;
    WPARAM wParam;
    LPARAM lParam;
    DWORD time;
    POINT pt;
} MSG;
typedef struct {
    HDC hdc;
    BOOL fErase;
    RECT rcPaint;
    BOOL fRestore;
    BOOL fIncUpdate;
    unsigned char rgbReserved[32];
} PAINTSTRUCT;
__declspec(dllimport) unsigned short RegisterClassA(const WNDCLASSA*);
__declspec(dllimport) HWND CreateWindowExA(DWORD, LPCSTR, LPCSTR, DWORD,
                                           int, int, int, int, HWND, HMENU,
                                           HINSTANCE, void*);
__declspec(dllimport) BOOL ShowWindow(HWND, int);
__declspec(dllimport) BOOL UpdateWindow(HWND);
__declspec(dllimport) BOOL GetMessageA(MSG*, HWND, UINT, UINT);
__declspec(dllimport) BOOL TranslateMessage(const MSG*);
__declspec(dllimport) LRESULT DispatchMessageA(const MSG*);
__declspec(dllimport) LRESULT DefWindowProcA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) void PostQuitMessage(int);
__declspec(dllimport) HDC BeginPaint(HWND, PAINTSTRUCT*);
__declspec(dllimport) BOOL EndPaint(HWND, const PAINTSTRUCT*);
__declspec(dllimport) int MessageBoxA(HWND, LPCSTR, LPCSTR, UINT);
__declspec(dllimport) HCURSOR LoadCursorA(HINSTANCE, LPCSTR);
__declspec(dllimport) HBRUSH GetSysColorBrush(int);
__declspec(dllimport) BOOL TextOutA(HDC, int, int, LPCSTR, int);
__declspec(dllimport) int DrawTextA(HDC, LPCSTR, int, RECT*, UINT);
__declspec(dllimport) int SetBkMode(HDC, int);
__declspec(dllimport) unsigned long SetTextColor(HDC, unsigned long);
__declspec(dllimport) BOOL Rectangle(HDC, int, int, int, int);
__declspec(dllimport) HBRUSH CreateSolidBrush(unsigned long);
__declspec(dllimport) HGDIOBJ SelectObject(HDC, HGDIOBJ);
__declspec(dllimport) BOOL DeleteObject(HGDIOBJ);
__declspec(dllimport) DWORD GetTickCount(void);
__declspec(dllimport) void ExitProcess(UINT);
#define IDC_ARROW ((LPCSTR)32512)
#define DT_LEFT 0x00000000
#define DT_WORDBREAK 0x00000010
#define TRANSPARENT 1
#define RGB(r, g, b) ((unsigned long)((r) | ((g) << 8) | ((b) << 16)))
