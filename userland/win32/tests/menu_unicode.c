// Menu test: wide-character (W) menu APIs.
// The whole bar is built with the W entry points: AppendMenuW,
// InsertMenuW and InsertMenuItemW, one item is renamed with
// SetMenuItemInfoW, and the result is read back with
// GetMenuStringW and GetMenuItemInfoW. Labels stay in the ASCII
// range so the same text can be shown in the status line.
// PASS needs File > New and Help > About chosen. Exit 0 after.
#include "menu_test.h"

#define IDM_NEW 5001
#define IDM_OPEN 5002
#define IDM_SAVE 5003
#define IDM_EXIT 5004
#define IDM_ABOUT 5011

static int g_api_ok;
static int g_got_new;
static int g_got_about;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_new && g_got_about;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    if (!mt_check(bar && file && help)) return 0;
    int ok = 1;
    ok = ok && AppendMenuW(file, MF_STRING, IDM_NEW, (LPCWSTR)L"&New");
    ok = ok && AppendMenuW(file, MF_STRING, IDM_SAVE, (LPCWSTR)L"&Save");
    ok = ok && AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuW(file, MF_STRING, IDM_EXIT, (LPCWSTR)L"E&xit");
    // Legacy InsertMenuW: Open goes before Save (by command id).
    ok = ok && InsertMenuW(file, IDM_SAVE, MF_BYCOMMAND | MF_STRING,
                           IDM_OPEN, (LPCWSTR)L"&Open");
    // InsertMenuItemW: About into the Help popup.
    MENUITEMINFOW info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
    info.fType = MFT_STRING;
    info.wID = IDM_ABOUT;
    info.dwTypeData = (LPWSTR)L"&About";
    ok = ok && InsertMenuItemW(help, 0, TRUE, &info);
    ok = ok && AppendMenuW(bar, MF_POPUP, (UINT_PTR)file, (LPCWSTR)L"&File");
    ok = ok && AppendMenuW(bar, MF_POPUP, (UINT_PTR)help, (LPCWSTR)L"&Help");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    // Rename Save to "Save As" through SetMenuItemInfoW.
    MENUITEMINFOW rename = {0};
    rename.cbSize = sizeof(rename);
    rename.fMask = MIIM_STRING;
    rename.dwTypeData = (LPWSTR)L"Save &As";
    ok = 1;
    ok = ok && mt_check(SetMenuItemInfoW(file, IDM_SAVE, FALSE, &rename));
    ok = ok && mt_check(GetMenuItemCount(bar) == 2);
    ok = ok && mt_check(GetMenuItemCount(file) == 5);
    ok = ok && mt_check(GetMenuItemID(file, 1) == IDM_OPEN);

    WCHAR text[64];
    ok = ok && mt_check(GetMenuStringW(file, IDM_NEW, text, 64,
                                       MF_BYCOMMAND) > 0);
    ok = ok && mt_check(mt_wstreq(text, "&New"));
    ok = ok && mt_check(GetMenuStringW(file, IDM_SAVE, text, 64,
                                       MF_BYCOMMAND) > 0);
    ok = ok && mt_check(mt_wstreq(text, "Save &As"));
    ok = ok && mt_check(GetMenuStringW(help, IDM_ABOUT, text, 64,
                                       MF_BYCOMMAND) > 0);
    ok = ok && mt_check(mt_wstreq(text, "&About"));

    // GetMenuItemInfoW with a caller buffer for the text.
    MENUITEMINFOW got = {0};
    got.cbSize = sizeof(got);
    got.fMask = MIIM_STRING | MIIM_ID | MIIM_FTYPE;
    got.dwTypeData = text;
    got.cch = 64;
    ok = ok && mt_check(GetMenuItemInfoW(file, IDM_OPEN, FALSE, &got));
    ok = ok && mt_check(got.wID == IDM_OPEN);
    ok = ok && mt_check(mt_wstreq(text, "&Open"));
    ok = ok && mt_check(got.cch >= 5);
    DrawMenuBar(hwnd);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "This menu bar was built with the W APIs.");
        mt_label(hwnd, 44, "Choose File > New, then Help > About.");
        mt_status_at(hwnd, 84);
        mt_show(passed(), g_api_ok ? "Wide menu text read back OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_NEW:
            g_got_new = 1;
            mt_show(passed(), "File > New chosen.");
            break;
        case IDM_ABOUT:
            g_got_about = 1;
            mt_show(passed(), "Help > About chosen.");
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Other menu command received.");
            break;
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenuUnicode", "Menu Test: Unicode (W APIs)", 560, 240)
