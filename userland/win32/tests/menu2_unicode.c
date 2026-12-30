// Menu test 2: Unicode (W) menus with Japanese text.
// The bar is built entirely with the W entry points and Japanese
// labels (with ASCII mnemonics in parentheses, as Japanese
// Windows menus usually show them):
//   File popup: New / Open / Save / separator / Exit,
//   Help popup: About, plus one long Japanese item used for
//   buffer-size checks.
// Verified by reading back with the W APIs:
//   - GetMenuStringW returns the exact UTF-16 text and length.
//   - GetMenuItemInfoW with dwTypeData=NULL reports cch as the
//     text length; with a buffer of cch+1 it returns the text;
//     with a too-small buffer the text is truncated and still
//     NUL-terminated, and the prefix matches.
//   - GetMenuStringW with an exact-size buffer and with a
//     one-too-small buffer behaves the same way.
//   - SetMenuItemInfoW renames Save to "Save As" (Japanese) and
//     ModifyMenuW renames Open; both read back exactly.
//   - InsertMenuW / InsertMenuItemW place items at the right
//     positions; counts and ids are checked.
// The instructions on screen are ASCII because the STATIC
// control is created with the A API; the menu text itself is
// Japanese. PASS needs New and About chosen from the bar.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_NEW 5601
#define IDM_OPEN 5602
#define IDM_SAVE 5603
#define IDM_LONG 5604
#define IDM_EXIT 5605
#define IDM_ABOUT 5611

static int g_api_ok;
static int g_got_new;
static int g_got_about;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_new && g_got_about;
}

static int wlen(const WCHAR* w) {
    int n = 0;
    while (w[n]) ++n;
    return n;
}

static int weq(const WCHAR* a, const WCHAR* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}

// First `n` code units of a match b, and a is NUL-terminated.
static int wprefix(const WCHAR* a, const WCHAR* b, int n) {
    for (int i = 0; i < n; ++i)
        if (a[i] != b[i]) return 0;
    return a[n] == 0;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    HMENU help = CreatePopupMenu();
    if (!mt_check(bar && file && help)) return 0;
    static const WCHAR* new_text = (const WCHAR*)L"新規作成(&N)";
    static const WCHAR* open_text = (const WCHAR*)L"開く(&O)";
    static const WCHAR* save_text = (const WCHAR*)L"保存(&S)";
    static const WCHAR* save_as_text = (const WCHAR*)L"名前を付けて保存(&A)";
    static const WCHAR* long_text =
        (const WCHAR*)L"とても長い日本語のメニュー項目です(&L)";
    static const WCHAR* exit_text = (const WCHAR*)L"終了(&X)";
    static const WCHAR* about_text = (const WCHAR*)L"バージョン情報(&A)";
    int ok = 1;
    ok = ok && AppendMenuW(file, MF_STRING, IDM_NEW, new_text);
    ok = ok && AppendMenuW(file, MF_STRING, IDM_SAVE, save_text);
    ok = ok && AppendMenuW(file, MF_STRING, IDM_LONG, long_text);
    ok = ok && AppendMenuW(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuW(file, MF_STRING, IDM_EXIT, exit_text);
    // Legacy InsertMenuW: Open goes before Save (by command id).
    ok = ok && InsertMenuW(file, IDM_SAVE, MF_BYCOMMAND | MF_STRING,
                           IDM_OPEN, open_text);
    // InsertMenuItemW: About into Help, with item data.
    MENUITEMINFOW info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE | MIIM_DATA;
    info.fType = MFT_STRING;
    info.wID = IDM_ABOUT;
    info.dwTypeData = (LPWSTR)about_text;
    info.dwItemData = 0x5601;
    ok = ok && InsertMenuItemW(help, 0, TRUE, &info);
    ok = ok && AppendMenuW(bar, MF_POPUP, (UINT_PTR)file,
                           (const WCHAR*)L"ファイル(&F)");
    ok = ok && AppendMenuW(bar, MF_POPUP, (UINT_PTR)help,
                           (const WCHAR*)L"ヘルプ(&H)");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    ok = 1;
    ok = ok && mt_check(GetMenuItemCount(bar) == 2);
    ok = ok && mt_check(GetMenuItemCount(file) == 6);
    ok = ok && mt_check(GetMenuItemID(file, 1) == IDM_OPEN);
    ok = ok && mt_check(GetSubMenu(bar, 0) == file);

    // Exact text and length through GetMenuStringW.
    WCHAR text[64];
    int len = GetMenuStringW(file, IDM_NEW, text, 64, MF_BYCOMMAND);
    ok = ok && mt_check(len == wlen(new_text));
    ok = ok && mt_check(weq(text, new_text));
    len = GetMenuStringW(help, IDM_ABOUT, text, 64, MF_BYCOMMAND);
    ok = ok && mt_check(len == wlen(about_text));
    ok = ok && mt_check(weq(text, about_text));

    // Rename Save -> Save As with SetMenuItemInfoW, Open with
    // ModifyMenuW; both must read back exactly.
    MENUITEMINFOW rename = {0};
    rename.cbSize = sizeof(rename);
    rename.fMask = MIIM_STRING;
    rename.dwTypeData = (LPWSTR)save_as_text;
    ok = ok && mt_check(SetMenuItemInfoW(file, IDM_SAVE, FALSE, &rename));
    ok = ok && mt_check(ModifyMenuW(file, IDM_OPEN,
                                    MF_BYCOMMAND | MF_STRING, IDM_OPEN,
                                    (const WCHAR*)L"ファイルを開く(&O)"));
    len = GetMenuStringW(file, IDM_SAVE, text, 64, MF_BYCOMMAND);
    ok = ok && mt_check(len == wlen(save_as_text));
    ok = ok && mt_check(weq(text, save_as_text));
    len = GetMenuStringW(file, IDM_OPEN, text, 64, MF_BYCOMMAND);
    ok = ok && mt_check(weq(text, (const WCHAR*)L"ファイルを開く(&O)"));

    // Buffer sizing on the long item: first ask for the length
    // with dwTypeData=NULL (cch comes back as the text length).
    MENUITEMINFOW query = {0};
    query.cbSize = sizeof(query);
    query.fMask = MIIM_STRING;
    query.dwTypeData = NULL;
    query.cch = 0;
    ok = ok && mt_check(GetMenuItemInfoW(file, IDM_LONG, FALSE, &query));
    ok = ok && mt_check((int)query.cch == wlen(long_text));
    // Exact-size buffer (cch + 1) returns the whole text.
    query.dwTypeData = text;
    query.cch = (UINT)(wlen(long_text) + 1);
    ok = ok && mt_check(GetMenuItemInfoW(file, IDM_LONG, FALSE, &query));
    ok = ok && mt_check(weq(text, long_text));
    // Too-small buffer: truncated, NUL-terminated, prefix exact.
    WCHAR small[5];
    query.dwTypeData = small;
    query.cch = 5;
    ok = ok && mt_check(GetMenuItemInfoW(file, IDM_LONG, FALSE, &query));
    ok = ok && mt_check(wprefix(small, long_text, 4));
    // Same through GetMenuStringW: exact size, then too small.
    WCHAR exact[40];
    len = GetMenuStringW(file, IDM_LONG, exact, wlen(long_text) + 1,
                         MF_BYCOMMAND);
    ok = ok && mt_check(len == wlen(long_text));
    ok = ok && mt_check(weq(exact, long_text));
    len = GetMenuStringW(file, IDM_LONG, small, 5, MF_BYCOMMAND);
    ok = ok && mt_check(len == 4);
    ok = ok && mt_check(wprefix(small, long_text, 4));
    // Item data set through InsertMenuItemW reads back.
    MENUITEMINFOW got = {0};
    got.cbSize = sizeof(got);
    got.fMask = MIIM_DATA | MIIM_ID;
    ok = ok && mt_check(GetMenuItemInfoW(help, IDM_ABOUT, FALSE, &got));
    ok = ok && mt_check(got.wID == IDM_ABOUT);
    ok = ok && mt_check(got.dwItemData == 0x5601);
    DrawMenuBar(hwnd);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "The menu bar text is Japanese (W APIs).");
        mt_label(hwnd, 44, "Choose File > New (first item), then");
        mt_label(hwnd, 68, "Help > About. Buffer checks ran at setup.");
        mt_status_at(hwnd, 108);
        mt_show(passed(), g_api_ok ? "Japanese menu text read back OK."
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

MT_MAIN("SagamiTestMenu2Unicode", "Menu Test 2: Unicode (Japanese)", 560,
        260)
