// Menu test 2: radio-check items (deeper than menu_radio).
// Three radio groups in two popups:
//   View > Size: Small / Medium / Large (by command id)
//   View > Theme: Light / Dark (by position)
//   Quality: Low / Medium / High, created with MFT_RADIOCHECK
//     already set through InsertMenuItemA, in its own popup.
// Setup checks Medium / Light / Medium. Extra setup probes:
//   - CheckMenuRadioItem on a disabled item (Medium size) still
//     selects it programmatically; the item is re-enabled after.
//   - CheckMenuItem on a radio item checks it without clearing
//     the rest of the group (exclusivity is CheckMenuRadioItem's
//     job); a following CheckMenuRadioItem restores exactly one
//     checked item. MFT_RADIOCHECK must survive both calls.
// After every change, each group must have exactly one checked
// item and the other groups must be unchanged.
// PASS needs Large, then Dark, then High chosen from the menus,
// in that order. Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_SMALL 5701
#define IDM_MEDIUM 5702
#define IDM_LARGE 5703
#define IDM_LIGHT 5704
#define IDM_DARK 5705
#define IDM_LOW 5711
#define IDM_QMEDIUM 5712
#define IDM_HIGH 5713
#define IDM_EXIT 5714

// Positions inside the View popup (separators at 3 and 6).
#define POS_LIGHT 4
#define POS_DARK 5

static HMENU g_view;
static HMENU g_quality;
static int g_api_ok;
static int g_step; // 0 Large, 1 Dark, 2 High, 3 done

static int passed(void) {
    return g_api_ok && !mt_failures && g_step >= 3;
}

// Exactly `expected` checked in [first,last] of `menu`, and
// every item in the group carries MFT_RADIOCHECK (Windows keeps
// the type flag on unchecked radio items too).
static int group_ok(HMENU menu, UINT first, UINT last, UINT expected) {
    int ok = 1;
    int checked = 0;
    for (UINT id = first; id <= last; ++id) {
        MENUITEMINFOA info;
        ok = ok && mt_check(mt_item_info(menu, id,
                                         MIIM_STATE | MIIM_FTYPE, &info,
                                         NULL, 0));
        ok = ok && mt_check((info.fType & MFT_RADIOCHECK) != 0);
        if ((info.fState & MFS_CHECKED) != 0) {
            ++checked;
            ok = ok && mt_check(id == expected);
        }
    }
    ok = ok && mt_check(checked == 1);
    return ok;
}

static int all_groups_ok(UINT size, UINT theme, UINT quality) {
    int ok = 1;
    ok = ok && group_ok(g_view, IDM_SMALL, IDM_LARGE, size);
    ok = ok && group_ok(g_view, IDM_LIGHT, IDM_DARK, theme);
    ok = ok && group_ok(g_quality, IDM_LOW, IDM_HIGH, quality);
    return ok;
}

static UINT current_size(void) {
    for (UINT id = IDM_SMALL; id <= IDM_LARGE; ++id)
        if ((mt_item_state(g_view, id) & MFS_CHECKED) != 0) return id;
    return 0;
}

static UINT current_theme(void) {
    for (UINT id = IDM_LIGHT; id <= IDM_DARK; ++id)
        if ((mt_item_state(g_view, id) & MFS_CHECKED) != 0) return id;
    return 0;
}

static UINT current_quality(void) {
    for (UINT id = IDM_LOW; id <= IDM_HIGH; ++id)
        if ((mt_item_state(g_quality, id) & MFS_CHECKED) != 0) return id;
    return 0;
}

static int insert_radio(HMENU menu, UINT at, UINT id, const char* text) {
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID | MIIM_STRING | MIIM_FTYPE;
    info.fType = MFT_STRING | MFT_RADIOCHECK;
    info.wID = id;
    info.dwTypeData = (LPSTR)text;
    return InsertMenuItemA(menu, at, TRUE, &info);
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_view = CreatePopupMenu();
    g_quality = CreatePopupMenu();
    if (!mt_check(bar && g_view && g_quality)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_SMALL, "&Small");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_MEDIUM, "&Medium");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_LARGE, "&Large");
    ok = ok && AppendMenuA(g_view, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_LIGHT, "L&ight");
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_DARK, "&Dark");
    ok = ok && AppendMenuA(g_view, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_view, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && insert_radio(g_quality, 0, IDM_LOW, "&Low");
    ok = ok && insert_radio(g_quality, 1, IDM_QMEDIUM, "&Medium");
    ok = ok && insert_radio(g_quality, 2, IDM_HIGH, "&High");
    ok = ok && mt_add_popup(bar, g_view, "&View");
    ok = ok && mt_add_popup(bar, g_quality, "&Quality");
    ok = ok && SetMenu(hwnd, bar);
    if (!mt_check(ok)) return 0;

    ok = 1;
    ok = ok && mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE,
                                           IDM_MEDIUM, MF_BYCOMMAND));
    ok = ok && mt_check(CheckMenuRadioItem(g_view, POS_LIGHT, POS_DARK,
                                           POS_LIGHT, MF_BYPOSITION));
    ok = ok && mt_check(CheckMenuRadioItem(g_quality, IDM_LOW, IDM_HIGH,
                                           IDM_QMEDIUM, MF_BYCOMMAND));
    ok = ok && mt_check(all_groups_ok(IDM_MEDIUM, IDM_LIGHT, IDM_QMEDIUM));

    // Disabled radio item can still be selected programmatically.
    ok = ok && mt_check(EnableMenuItem(g_view, IDM_SMALL,
                                       MF_BYCOMMAND | MF_GRAYED) !=
                        (BOOL)-1);
    ok = ok && mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE,
                                           IDM_SMALL, MF_BYCOMMAND));
    ok = ok && mt_check(all_groups_ok(IDM_SMALL, IDM_LIGHT, IDM_QMEDIUM));
    ok = ok && mt_check(EnableMenuItem(g_view, IDM_SMALL,
                                       MF_BYCOMMAND | MF_ENABLED) !=
                        (BOOL)-1);
    ok = ok && mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE,
                                           IDM_MEDIUM, MF_BYCOMMAND));

    // CheckMenuItem alone does not enforce exclusivity: checking
    // Large this way leaves Medium checked too. The radio call
    // afterwards restores exactly one checked item.
    DWORD previous = CheckMenuItem(g_view, IDM_LARGE,
                                   MF_BYCOMMAND | MF_CHECKED);
    ok = ok && mt_check(previous != (DWORD)-1);
    ok = ok && mt_check((previous & MF_CHECKED) == 0);
    ok = ok && mt_check((mt_item_state(g_view, IDM_LARGE) &
                         MFS_CHECKED) != 0);
    ok = ok && mt_check((mt_item_state(g_view, IDM_MEDIUM) &
                         MFS_CHECKED) != 0);
    MENUITEMINFOA info;
    ok = ok && mt_check(mt_item_info(g_view, IDM_LARGE, MIIM_FTYPE,
                                     &info, NULL, 0));
    ok = ok && mt_check((info.fType & MFT_RADIOCHECK) != 0);
    ok = ok && mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE,
                                           IDM_MEDIUM, MF_BYCOMMAND));
    ok = ok && mt_check(all_groups_ok(IDM_MEDIUM, IDM_LIGHT, IDM_QMEDIUM));
    ok = ok && mt_check(DrawMenuBar(hwnd));
    return ok;
}

static void choose(HWND hwnd, UINT id) {
    int ok = 1;
    if (id >= IDM_SMALL && id <= IDM_LARGE) {
        ok = mt_check(CheckMenuRadioItem(g_view, IDM_SMALL, IDM_LARGE, id,
                                         MF_BYCOMMAND));
    } else if (id == IDM_LIGHT || id == IDM_DARK) {
        UINT pos = id == IDM_DARK ? POS_DARK : POS_LIGHT;
        ok = mt_check(CheckMenuRadioItem(g_view, POS_LIGHT, POS_DARK, pos,
                                         MF_BYPOSITION));
    } else {
        ok = mt_check(CheckMenuRadioItem(g_quality, IDM_LOW, IDM_HIGH, id,
                                         MF_BYCOMMAND));
    }
    ok = ok && mt_check(all_groups_ok(current_size(), current_theme(),
                                      current_quality()));
    DrawMenuBar(hwnd);
    if (!ok) {
        mt_show(passed(), "Radio group exclusivity broken.");
        return;
    }
    if (g_step == 0 && id == IDM_LARGE) {
        g_step = 1;
        mt_show(passed(), "Large set. Now View > Dark.");
    } else if (g_step == 1 && id == IDM_DARK) {
        g_step = 2;
        mt_show(passed(), "Dark set. Now Quality > High.");
    } else if (g_step == 2 && id == IDM_HIGH) {
        g_step = 3;
        mt_show(passed(), "All radio groups exclusive.");
    } else {
        mt_show(passed(), "Radio item chosen (out of order).");
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Choose, in order: View > Large,");
        mt_label(hwnd, 44, "View > Dark, Quality > High.");
        mt_label(hwnd, 68, "One radio dot per group at all times.");
        mt_status_at(hwnd, 108);
        mt_show(passed(), g_api_ok ? "Radio groups start exclusive."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND: {
        UINT id = (UINT)(wParam & 0xFFFF);
        if ((id >= IDM_SMALL && id <= IDM_DARK) ||
            (id >= IDM_LOW && id <= IDM_HIGH)) {
            choose(hwnd, id);
        } else if (id == IDM_EXIT) {
            DestroyWindow(hwnd);
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(passed() ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenu2Radio", "Menu Test 2: Radio Items", 560, 260)
