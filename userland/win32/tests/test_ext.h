#pragma once
// Extra Win32 declarations for the test programs in this directory.
// ../win32.h only declares what sample.c uses, so the tests declare
// the rest of what they call here instead of widening that header.
// Everything below is a standard Win32 constant or prototype, and
// every function is exported by the SagamiOS Win32 runtime (see the
// .def files one directory up).
#include "../win32.h"

typedef void* HPEN;
typedef void* HBITMAP;
typedef unsigned long long UINT_PTR;
typedef unsigned long long ULONG_PTR;
typedef unsigned long COLORREF;
typedef unsigned short WCHAR;
typedef const WCHAR* LPCWSTR;
typedef WCHAR* LPWSTR;

#define WM_NULL 0x0000
#define WM_CONTEXTMENU 0x007B
#define WM_KEYDOWN 0x0100
#define WM_KEYUP 0x0101
#define WM_CHAR 0x0102
#define WM_SYSKEYDOWN 0x0104
#define WM_INITMENU 0x0116
#define WM_INITMENUPOPUP 0x0117
#define WM_MENUSELECT 0x011F
#define WM_TIMER 0x0113
#define WM_MOUSEMOVE 0x0200
#define WM_LBUTTONUP 0x0202
#define WM_RBUTTONDOWN 0x0204

#define VK_BACK 0x08
#define VK_RETURN 0x0D
#define VK_ESCAPE 0x1B
#define VK_SPACE 0x20
#define VK_LEFT 0x25
#define VK_UP 0x26
#define VK_RIGHT 0x27
#define VK_DOWN 0x28
#define VK_MENU 0x12
#define VK_F10 0x79

#define MB_OKCANCEL 0x00000001L
#define MB_YESNO 0x00000004L
#define MB_ICONQUESTION 0x00000020L
#define MB_ICONWARNING 0x00000030L
#define IDCANCEL 2
#define IDYES 6
#define IDNO 7

#define MF_STRING 0x00000000L
#define MF_POPUP 0x00000010L
#define MF_SEPARATOR 0x00000800L
#define MF_ENABLED 0x00000000L
#define MF_GRAYED 0x00000001L
#define MF_DISABLED 0x00000002L
#define MF_BITMAP 0x00000004L
#define MF_UNCHECKED 0x00000000L
#define MF_CHECKED 0x00000008L
#define MF_MENUBARBREAK 0x00000020L
#define MF_MENUBREAK 0x00000040L
#define MF_HILITE 0x00000080L
#define MF_UNHILITE 0x00000000L
#define MF_OWNERDRAW 0x00000100L
#define MF_BYCOMMAND 0x00000000L
#define MF_BYPOSITION 0x00000400L
#define MF_DEFAULT 0x00001000L
#define MF_SYSMENU 0x00002000L
#define MF_HELP 0x00004000L
#define MF_RIGHTJUSTIFY 0x00004000L

// MENUITEMINFO fMask (MIIM_*), fType (MFT_*) and fState (MFS_*).
#define MIIM_STATE 0x00000001
#define MIIM_ID 0x00000002
#define MIIM_SUBMENU 0x00000004
#define MIIM_CHECKMARKS 0x00000008
#define MIIM_TYPE 0x00000010
#define MIIM_DATA 0x00000020
#define MIIM_STRING 0x00000040
#define MIIM_BITMAP 0x00000080
#define MIIM_FTYPE 0x00000100

#define MFT_STRING 0x00000000
#define MFT_BITMAP 0x00000004
#define MFT_MENUBARBREAK 0x00000020
#define MFT_MENUBREAK 0x00000040
#define MFT_OWNERDRAW 0x00000100
#define MFT_RADIOCHECK 0x00000200
#define MFT_SEPARATOR 0x00000800
#define MFT_RIGHTORDER 0x00002000
#define MFT_RIGHTJUSTIFY 0x00004000

#define MFS_ENABLED 0x00000000
#define MFS_GRAYED 0x00000003
#define MFS_DISABLED 0x00000003
#define MFS_UNCHECKED 0x00000000
#define MFS_CHECKED 0x00000008
#define MFS_HILITE 0x00000080
#define MFS_UNHILITE 0x00000000
#define MFS_DEFAULT 0x00001000

// MENUINFO fMask (MIM_*) and dwStyle (MNS_*).
#define MIM_MAXHEIGHT 0x00000001
#define MIM_BACKGROUND 0x00000002
#define MIM_HELPID 0x00000004
#define MIM_MENUDATA 0x00000008
#define MIM_STYLE 0x00000010
#define MIM_APPLYTOSUBMENUS 0x80000000

#define MNS_NOCHECK 0x80000000
#define MNS_MODELESS 0x40000000
#define MNS_DRAGDROP 0x20000000
#define MNS_AUTODISMISS 0x10000000
#define MNS_NOTIFYBYPOS 0x08000000
#define MNS_CHECKORBMP 0x04000000

// TrackPopupMenu flags.
#define TPM_LEFTBUTTON 0x0000
#define TPM_RIGHTBUTTON 0x0002
#define TPM_LEFTALIGN 0x0000
#define TPM_CENTERALIGN 0x0004
#define TPM_RIGHTALIGN 0x0008
#define TPM_TOPALIGN 0x0000
#define TPM_VCENTERALIGN 0x0010
#define TPM_BOTTOMALIGN 0x0020
#define TPM_HORIZONTAL 0x0000
#define TPM_VERTICAL 0x0040
#define TPM_NONOTIFY 0x0080
#define TPM_RETURNCMD 0x0100
#define TPM_RECURSE 0x0001
#define TPM_HORPOSANIMATION 0x0400
#define TPM_HORNEGANIMATION 0x0800
#define TPM_VERPOSANIMATION 0x1000
#define TPM_VERNEGANIMATION 0x2000
#define TPM_NOANIMATION 0x4000
#define TPM_LAYOUTRTL 0x8000
#define TPM_WORKAREA 0x10000

// GetMenuDefaultItem flags.
#define GMDI_USEDISABLED 0x0001
#define GMDI_GOINTOPOPUPS 0x0002

// Special hbmpItem values.
#define HBMMENU_CALLBACK ((HBITMAP)(long long)-1)
#define HBMMENU_SYSTEM ((HBITMAP)(long long)1)
#define HBMMENU_MBAR_RESTORE ((HBITMAP)(long long)2)
#define HBMMENU_MBAR_MINIMIZE ((HBITMAP)(long long)3)
#define HBMMENU_MBAR_CLOSE ((HBITMAP)(long long)5)
#define HBMMENU_MBAR_CLOSE_D ((HBITMAP)(long long)6)
#define HBMMENU_MBAR_MINIMIZE_D ((HBITMAP)(long long)7)
#define HBMMENU_POPUP_CLOSE ((HBITMAP)(long long)8)
#define HBMMENU_POPUP_RESTORE ((HBITMAP)(long long)9)
#define HBMMENU_POPUP_MAXIMIZE ((HBITMAP)(long long)10)
#define HBMMENU_POPUP_MINIMIZE ((HBITMAP)(long long)11)

typedef struct {
    UINT cbSize;
    UINT fMask;
    UINT fType;
    UINT fState;
    UINT wID;
    HMENU hSubMenu;
    HBITMAP hbmpChecked;
    HBITMAP hbmpUnchecked;
    ULONG_PTR dwItemData;
    LPSTR dwTypeData;
    UINT cch;
    HBITMAP hbmpItem;
} MENUITEMINFOA;

typedef struct {
    UINT cbSize;
    UINT fMask;
    UINT fType;
    UINT fState;
    UINT wID;
    HMENU hSubMenu;
    HBITMAP hbmpChecked;
    HBITMAP hbmpUnchecked;
    ULONG_PTR dwItemData;
    LPWSTR dwTypeData;
    UINT cch;
    HBITMAP hbmpItem;
} MENUITEMINFOW;

typedef struct {
    DWORD cbSize;
    DWORD fMask;
    DWORD dwStyle;
    UINT cyMax;
    HBRUSH hbrBack;
    DWORD dwContextHelpID;
    ULONG_PTR dwMenuData;
} MENUINFO;

// The runtime expects the standard 64-bit layouts.
_Static_assert(sizeof(MENUITEMINFOA) == 80, "MENUITEMINFOA size");
_Static_assert(sizeof(MENUITEMINFOW) == 80, "MENUITEMINFOW size");
_Static_assert(sizeof(MENUINFO) == 40, "MENUINFO size");

#define PS_SOLID 0
#define CLR_INVALID ((COLORREF)0xFFFFFFFFL)

__declspec(dllimport) BOOL SetWindowTextA(HWND, LPCSTR);
__declspec(dllimport) int GetWindowTextA(HWND, LPSTR, int);
__declspec(dllimport) BOOL GetClientRect(HWND, RECT*);
__declspec(dllimport) BOOL InvalidateRect(HWND, const RECT*, BOOL);
__declspec(dllimport) BOOL DestroyWindow(HWND);
__declspec(dllimport) HWND SetFocus(HWND);
__declspec(dllimport) BOOL PostMessageA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) LRESULT SendMessageA(HWND, UINT, WPARAM, LPARAM);
__declspec(dllimport) BOOL MoveWindow(HWND, int, int, int, int, BOOL);
__declspec(dllimport) int FillRect(HDC, const RECT*, HBRUSH);

__declspec(dllimport) HMENU CreateMenu(void);
__declspec(dllimport) HMENU CreatePopupMenu(void);
__declspec(dllimport) BOOL AppendMenuA(HMENU, UINT, UINT_PTR, LPCSTR);
__declspec(dllimport) BOOL AppendMenuW(HMENU, UINT, UINT_PTR, LPCWSTR);
__declspec(dllimport) BOOL InsertMenuA(HMENU, UINT, UINT, UINT_PTR, LPCSTR);
__declspec(dllimport) BOOL InsertMenuW(HMENU, UINT, UINT, UINT_PTR, LPCWSTR);
__declspec(dllimport) BOOL ModifyMenuA(HMENU, UINT, UINT, UINT_PTR, LPCSTR);
__declspec(dllimport) BOOL ModifyMenuW(HMENU, UINT, UINT, UINT_PTR, LPCWSTR);
__declspec(dllimport) BOOL DeleteMenu(HMENU, UINT, UINT);
__declspec(dllimport) BOOL RemoveMenu(HMENU, UINT, UINT);
__declspec(dllimport) BOOL SetMenu(HWND, HMENU);
__declspec(dllimport) HMENU GetMenu(HWND);
__declspec(dllimport) BOOL DrawMenuBar(HWND);
__declspec(dllimport) BOOL DestroyMenu(HMENU);
__declspec(dllimport) BOOL IsMenu(HMENU);
__declspec(dllimport) HMENU LoadMenuA(HINSTANCE, LPCSTR);
__declspec(dllimport) HMENU LoadMenuW(HINSTANCE, LPCWSTR);
__declspec(dllimport) HMENU GetSubMenu(HMENU, int);
__declspec(dllimport) int GetMenuItemCount(HMENU);
__declspec(dllimport) UINT GetMenuItemID(HMENU, int);
__declspec(dllimport) UINT GetMenuState(HMENU, UINT, UINT);
__declspec(dllimport) int GetMenuStringA(HMENU, UINT, LPSTR, int, UINT);
__declspec(dllimport) int GetMenuStringW(HMENU, UINT, LPWSTR, int, UINT);
__declspec(dllimport) DWORD CheckMenuItem(HMENU, UINT, UINT);
__declspec(dllimport) BOOL CheckMenuRadioItem(HMENU, UINT, UINT, UINT, UINT);
__declspec(dllimport) BOOL EnableMenuItem(HMENU, UINT, UINT);
__declspec(dllimport) BOOL InsertMenuItemA(HMENU, UINT, BOOL,
                                          const MENUITEMINFOA*);
__declspec(dllimport) BOOL InsertMenuItemW(HMENU, UINT, BOOL,
                                          const MENUITEMINFOW*);
__declspec(dllimport) BOOL SetMenuItemInfoA(HMENU, UINT, BOOL,
                                           const MENUITEMINFOA*);
__declspec(dllimport) BOOL SetMenuItemInfoW(HMENU, UINT, BOOL,
                                           const MENUITEMINFOW*);
__declspec(dllimport) BOOL GetMenuItemInfoA(HMENU, UINT, BOOL,
                                           MENUITEMINFOA*);
__declspec(dllimport) BOOL GetMenuItemInfoW(HMENU, UINT, BOOL,
                                           MENUITEMINFOW*);
__declspec(dllimport) UINT GetMenuDefaultItem(HMENU, BOOL, UINT);
__declspec(dllimport) BOOL SetMenuDefaultItem(HMENU, UINT, BOOL);
__declspec(dllimport) BOOL GetMenuInfo(HMENU, MENUINFO*);
__declspec(dllimport) BOOL SetMenuInfo(HMENU, const MENUINFO*);
__declspec(dllimport) BOOL EndMenu(void);
__declspec(dllimport) BOOL TrackPopupMenu(HMENU, UINT, int, int, int, HWND,
                                         const RECT*);
__declspec(dllimport) BOOL TrackPopupMenuEx(HMENU, UINT, int, int, HWND,
                                           void*);
__declspec(dllimport) HDC GetDC(HWND);
__declspec(dllimport) int ReleaseDC(HWND, HDC);
__declspec(dllimport) BOOL ClientToScreen(HWND, POINT*);
__declspec(dllimport) BOOL GetCursorPos(POINT*);
__declspec(dllimport) BOOL SetForegroundWindow(HWND);
__declspec(dllimport) DWORD GetLastError(void);
__declspec(dllimport) void SetLastError(DWORD);

__declspec(dllimport) UINT_PTR SetTimer(HWND, UINT_PTR, UINT, void*);
__declspec(dllimport) BOOL KillTimer(HWND, UINT_PTR);

__declspec(dllimport) BOOL Ellipse(HDC, int, int, int, int);
__declspec(dllimport) BOOL RoundRect(HDC, int, int, int, int, int, int);
__declspec(dllimport) BOOL Polygon(HDC, const POINT*, int);
__declspec(dllimport) HPEN CreatePen(int, int, COLORREF);
__declspec(dllimport) BOOL MoveToEx(HDC, int, int, POINT*);
__declspec(dllimport) BOOL LineTo(HDC, int, int);
__declspec(dllimport) COLORREF SetPixel(HDC, int, int, COLORREF);
__declspec(dllimport) COLORREF GetPixel(HDC, int, int);
__declspec(dllimport) HBITMAP CreateBitmap(int, int, UINT, UINT,
                                          const void*);
__declspec(dllimport) HBITMAP CreateCompatibleBitmap(HDC, int, int);
__declspec(dllimport) HDC CreateCompatibleDC(HDC);
__declspec(dllimport) BOOL DeleteDC(HDC);

// ---- small shared helpers (no CRT: the tests link /nodefaultlib) ----

static inline int test_len(const char* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}

// Writes "<prefix><value><suffix>" into buf (at least 96 bytes).
static inline void test_fmt_int(char* buf, const char* prefix, int value,
                                const char* suffix) {
    int i = 0;
    for (int j = 0; prefix[j]; ++j) buf[i++] = prefix[j];
    if (value < 0) {
        buf[i++] = '-';
        value = -value;
    }
    char digits[12];
    int d = 0;
    if (value == 0) digits[d++] = '0';
    while (value > 0) {
        digits[d++] = (char)('0' + value % 10);
        value /= 10;
    }
    while (d > 0) buf[i++] = digits[--d];
    for (int j = 0; suffix[j]; ++j) buf[i++] = suffix[j];
    buf[i] = '\0';
}

// Registers the class and creates the main window, like sample.c.
// Returns NULL on failure (the caller then exits with code 1).
static inline HWND test_create_main(HINSTANCE hInstance, WNDPROC proc,
                                    const char* class_name,
                                    const char* title, int width,
                                    int height) {
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = proc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    wc.lpszClassName = class_name;
    if (!RegisterClassA(&wc)) return NULL;
    return CreateWindowExA(0, class_name, title, WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT, CW_USEDEFAULT, width, height,
                           NULL, NULL, hInstance, NULL);
}

// The classic message loop; returns the PostQuitMessage exit code.
// Exit-code convention for every test: 0 = PASS, 1 = setup failure,
// 2 = window closed before the test passed.
static inline int test_message_loop(void) {
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
