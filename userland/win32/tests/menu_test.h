#pragma once
// Shared helpers for the menu_* test programs: status line,
// self-check bookkeeping and small menu queries, so each test file
// only carries its own menu shape and pass condition. Exit-code
// convention is the same as every test (see test_ext.h): 0 = PASS,
// 1 = setup failure, 2 = closed before passing.
#include "test_ext.h"

__attribute__((unused)) static HWND mt_status;
__attribute__((unused)) static int mt_failures;

// Records one API self-check; returns the condition so callers can
// chain with &&. Any failure turns the status line into FAIL and
// keeps the test from passing.
static inline int mt_check(int cond) {
    if (!cond) ++mt_failures;
    return cond;
}

static inline int mt_streq(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}

// Compares a wide (UTF-16) string against plain ASCII text.
static inline int mt_wstreq(const WCHAR* w, const char* a) {
    int i = 0;
    while (a[i] && w[i] == (WCHAR)(unsigned char)a[i]) ++i;
    return a[i] == '\0' && w[i] == 0;
}

// Widens ASCII text into a WCHAR buffer (at least len + 1 entries).
static inline void mt_widen(WCHAR* dst, const char* src) {
    int i = 0;
    while (src[i]) {
        dst[i] = (WCHAR)(unsigned char)src[i];
        ++i;
    }
    dst[i] = 0;
}

static inline void mt_label(HWND hwnd, int y, const char* text) {
    CreateWindowExA(0, "STATIC", text, WS_CHILD | WS_VISIBLE, 24, y,
                    520, 22, hwnd, (HMENU)0, (HINSTANCE)0, NULL);
}

static inline void mt_button(HWND hwnd, int id, int x, int y, int width,
                             const char* text) {
    CreateWindowExA(0, "BUTTON", text,
                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                    x, y, width, 32, hwnd, (HMENU)(UINT_PTR)id,
                    (HINSTANCE)0, NULL);
}

static inline void mt_status_at(HWND hwnd, int y) {
    mt_status = CreateWindowExA(0, "STATIC", "", WS_CHILD | WS_VISIBLE,
                                24, y, 520, 22, hwnd, (HMENU)0,
                                (HINSTANCE)0, NULL);
}

// Status line: "PASS. <last>", "Pending. <last>" or, once any
// self-check has failed, "FAIL. <last>".
static inline void mt_show(int passed, const char* last) {
    char buf[160];
    int i = 0;
    const char* head =
        mt_failures ? "FAIL. " : (passed ? "PASS. " : "Pending. ");
    for (int j = 0; head[j]; ++j) buf[i++] = head[j];
    for (int j = 0; last[j] && i < 150; ++j) buf[i++] = last[j];
    buf[i] = '\0';
    if (mt_status) SetWindowTextA(mt_status, buf);
}

// Appends a popup to a menu bar (or another popup).
static inline int mt_add_popup(HMENU parent, HMENU popup,
                               const char* title) {
    return AppendMenuA(parent, MF_POPUP, (UINT_PTR)popup, title);
}

// Inserts a string item with InsertMenuItemA; by_position selects
// whether `at` is a position (TRUE) or a command id (FALSE).
static inline int mt_insert_item(HMENU menu, UINT at, BOOL by_position,
                                 UINT id, const char* text) {
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
    info.fType = MFT_STRING;
    info.wID = id;
    info.dwTypeData = (LPSTR)text;
    return InsertMenuItemA(menu, at, by_position, &info);
}

// Reads item info by command id. `text`/`text_size` may be NULL/0
// when the caller does not ask for MIIM_STRING.
static inline int mt_item_info(HMENU menu, UINT id, UINT mask,
                               MENUITEMINFOA* info, char* text,
                               int text_size) {
    *info = (MENUITEMINFOA){0};
    info->cbSize = sizeof(*info);
    info->fMask = mask;
    info->dwTypeData = text;
    info->cch = text_size > 0 ? (UINT)text_size : 0;
    return GetMenuItemInfoA(menu, id, FALSE, info);
}

// fState of an item by command id, or -1 if the query fails.
static inline int mt_item_state(HMENU menu, UINT id) {
    MENUITEMINFOA info;
    if (!mt_item_info(menu, id, MIIM_STATE, &info, NULL, 0)) return -1;
    return (int)info.fState;
}

// Copies an item's text (by command id) into buf; returns length.
static inline int mt_item_text(HMENU menu, UINT id, char* buf, int size) {
    return GetMenuStringA(menu, id, buf, size, MF_BYCOMMAND);
}

// WinMain boilerplate shared by the menu tests. The window proc
// must be named WndProc; setup failure exits with code 1.
#define MT_MAIN(class_name, title, width, height)                         \
    int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev,              \
                       LPSTR cmdLine, int cmdShow) {                      \
        (void)hPrev;                                                      \
        (void)cmdLine;                                                    \
        HWND hwnd = test_create_main(hInstance, WndProc, class_name,      \
                                     title, width, height);               \
        if (!hwnd) return 1;                                              \
        ShowWindow(hwnd, cmdShow);                                        \
        UpdateWindow(hwnd);                                               \
        return test_message_loop();                                       \
    }
