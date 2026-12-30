// Menu test 2: resource loading must fail honestly.
// This .exe is linked with no resources at all, so every
// resource loader must return NULL (or 0) and set a last-error
// code instead of inventing a handle:
//   LoadMenuA / LoadMenuW by name and by MAKEINTRESOURCE id,
//   with a NULL instance and with GetModuleHandleA(NULL),
//   LoadAcceleratorsA, LoadStringA, LoadBitmapA, LoadIconA.
// Each call is preceded by SetLastError(0); a non-NULL result
// or a zero last-error afterwards is a failure (FAIL), because
// silently pretending a resource exists would crash or corrupt
// a real application later.
// Afterwards a hand-built menu must still work: SetMenu(hwnd,
// NULL) removes the bar (GetMenu reads back NULL), the real bar
// is restored, and choosing File > Mark passes the test.
// PASS needs every loader to fail cleanly plus Mark chosen.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_MARK 6001
#define IDM_EXIT 6002

static HMENU g_bar;
static int g_api_ok;
static int g_got_mark;
static int g_loaders_checked;

static int passed(void) {
    return g_api_ok && !mt_failures && g_got_mark;
}

// One loader call that must fail: result already evaluated by
// the caller between SetLastError(0) and this check.
static int failed_cleanly(int result_is_null) {
    ++g_loaders_checked;
    int ok = mt_check(result_is_null);
    ok = ok && mt_check(GetLastError() != 0);
    return ok;
}

static int check_loaders(void) {
    HINSTANCE self = GetModuleHandleA(NULL);
    int ok = mt_check(self != NULL);
    WCHAR wide_name[16];
    mt_widen(wide_name, "NoSuchMenu");

    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuA(NULL, "NoSuchMenu") == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuA(self, "NoSuchMenu") == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuA(self, MAKEINTRESOURCEA(101)) ==
                              NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuA(NULL, MAKEINTRESOURCEA(101)) ==
                              NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuW(NULL, wide_name) == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadMenuW(self, (LPCWSTR)MAKEINTRESOURCEA(102)) ==
                              NULL);
    SetLastError(0);
    ok = ok &&
         failed_cleanly(LoadAcceleratorsA(self, "NoSuchAccel") == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadAcceleratorsA(
                                  self, MAKEINTRESOURCEA(103)) == NULL);
    char buffer[64];
    buffer[0] = 'x';
    SetLastError(0);
    ok = ok && failed_cleanly(LoadStringA(self, 104, buffer,
                                          sizeof(buffer)) == 0);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadBitmapA(self, "NoSuchBitmap") == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadBitmapA(self, MAKEINTRESOURCEA(105)) ==
                              NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadIconA(self, "NoSuchIcon") == NULL);
    SetLastError(0);
    ok = ok && failed_cleanly(LoadIconA(self, MAKEINTRESOURCEA(106)) ==
                              NULL);
    return ok;
}

static int build_menu(HWND hwnd) {
    g_bar = CreateMenu();
    HMENU file = CreatePopupMenu();
    if (!mt_check(g_bar && file)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(file, MF_STRING, IDM_MARK, "&Mark");
    ok = ok && AppendMenuA(file, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(file, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(g_bar, file, "&File");
    ok = ok && SetMenu(hwnd, g_bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    ok = 1;
    ok = ok && mt_check(check_loaders());
    // Removing and restoring the bar must read back truthfully.
    ok = ok && mt_check(SetMenu(hwnd, NULL));
    ok = ok && mt_check(GetMenu(hwnd) == NULL);
    ok = ok && mt_check(DrawMenuBar(hwnd));
    ok = ok && mt_check(SetMenu(hwnd, g_bar));
    ok = ok && mt_check(GetMenu(hwnd) == g_bar);
    ok = ok && mt_check(DrawMenuBar(hwnd));
    // The hand-built menu survived the failed loads untouched.
    ok = ok && mt_check(IsMenu(g_bar));
    ok = ok && mt_check(GetMenuItemCount(file) == 3);
    ok = ok && mt_check(GetMenuItemID(file, 0) == IDM_MARK);
    return ok;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_CREATE: {
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "This program has no resources; every");
        mt_label(hwnd, 44, "LoadMenu/LoadString/... call must fail");
        mt_label(hwnd, 68, "with NULL and a last-error code.");
        mt_label(hwnd, 92, "Then choose File > Mark.");
        mt_status_at(hwnd, 132);
        char buf[128];
        test_fmt_int(buf, "Loaders checked: ", g_loaders_checked,
                     g_api_ok ? ", all failed cleanly."
                              : ", see FAIL.");
        mt_show(passed(), buf);
        return 0;
    }
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDM_MARK:
            g_got_mark = 1;
            mt_show(passed(), "Hand-built menu still works.");
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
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

MT_MAIN("SagamiTestMenu2Resource", "Menu Test 2: Resource Loading", 560,
        280)
