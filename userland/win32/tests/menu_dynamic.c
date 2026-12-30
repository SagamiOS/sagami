// Menu test: changing menus at run time.
// Buttons add, rename and remove items in the Dynamic menu; every
// step is verified by reading the menu back (item count, ids and
// text). Setup covers the rest of the editing surface:
// InsertMenuA, ModifyMenuA, SetMenuItemInfoA changing an item id,
// RemoveMenu detaching a submenu without destroying it versus
// DeleteMenu destroying one, and GetMenuInfo / SetMenuInfo.
// The EndMenu button only reports its return value: with no menu
// open there is nothing to end, so it is not part of PASS.
// PASS needs Add, Rename and Remove done in order. Exit 0 after.
#include "menu_test.h"

#define IDM_BASE 4701
#define IDM_ADDED 4702
#define IDM_RENAMED_ID 4703
#define IDM_EXIT 4704
#define IDC_ADD 1001
#define IDC_RENAME 1002
#define IDC_REMOVE 1003
#define IDC_ENDMENU 1004

static HMENU g_dynamic;
static int g_api_ok;
static int g_added;
static int g_renamed;
static int g_removed;

static int passed(void) {
    return g_api_ok && !mt_failures && g_added && g_renamed && g_removed;
}

// Editing checks that run once at setup on a scratch popup, so
// the visible Dynamic menu keeps a simple shape.
static int scratch_checks(void) {
    HMENU scratch = CreatePopupMenu();
    HMENU detached = CreatePopupMenu();
    HMENU doomed = CreatePopupMenu();
    if (!mt_check(scratch && detached && doomed)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(detached, MF_STRING, 4711, "Detached item");
    ok = ok && AppendMenuA(doomed, MF_STRING, 4712, "Doomed item");
    ok = ok && AppendMenuA(scratch, MF_STRING, 4713, "First");
    // Legacy InsertMenuA before command 4713, then ModifyMenuA.
    ok = ok && InsertMenuA(scratch, 4713, MF_BYCOMMAND | MF_STRING, 4714,
                           "Inserted");
    ok = ok && ModifyMenuA(scratch, 4714, MF_BYCOMMAND | MF_STRING, 4714,
                           "Modified");
    ok = ok && mt_add_popup(scratch, detached, "Detached");
    ok = ok && mt_add_popup(scratch, doomed, "Doomed");
    if (!mt_check(ok)) return 0;

    char text[64];
    ok = 1;
    ok = ok && mt_check(GetMenuItemCount(scratch) == 4);
    ok = ok && mt_check(GetMenuItemID(scratch, 0) == 4714);
    ok = ok && mt_check(mt_item_text(scratch, 4714, text, sizeof(text)) > 0 &&
                        mt_streq(text, "Modified"));
    // Change an item's id through SetMenuItemInfoA (MIIM_ID).
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_ID;
    info.wID = 4715;
    ok = ok && mt_check(SetMenuItemInfoA(scratch, 4713, FALSE, &info));
    ok = ok && mt_check(GetMenuItemID(scratch, 1) == 4715);
    ok = ok && mt_check(GetMenuState(scratch, 4713, MF_BYCOMMAND) ==
                        (UINT)-1);
    // RemoveMenu detaches but keeps the submenu alive...
    ok = ok && mt_check(RemoveMenu(scratch, 2, MF_BYPOSITION));
    ok = ok && mt_check(IsMenu(detached));
    ok = ok && mt_check(DestroyMenu(detached));
    // ...while DeleteMenu destroys the submenu with the item.
    ok = ok && mt_check(DeleteMenu(scratch, 2, MF_BYPOSITION));
    ok = ok && mt_check(!IsMenu(doomed));
    ok = ok && mt_check(GetMenuItemCount(scratch) == 2);
    ok = ok && mt_check(DestroyMenu(scratch));
    return ok;
}

static int build_menu(HWND hwnd) {
    HMENU bar = CreateMenu();
    g_dynamic = CreatePopupMenu();
    if (!mt_check(bar && g_dynamic)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_dynamic, MF_STRING, IDM_BASE, "&Base item");
    ok = ok && AppendMenuA(g_dynamic, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_dynamic, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(bar, g_dynamic, "&Dynamic");
    ok = ok && SetMenu(hwnd, bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;

    // MENUINFO round-trip on the popup: style, help id, menu data.
    MENUINFO menu_info = {0};
    menu_info.cbSize = sizeof(menu_info);
    menu_info.fMask = MIM_STYLE | MIM_HELPID | MIM_MENUDATA | MIM_MAXHEIGHT;
    menu_info.dwStyle = MNS_CHECKORBMP;
    menu_info.cyMax = 0;
    menu_info.dwContextHelpID = 77;
    menu_info.dwMenuData = 0x1234;
    ok = 1;
    ok = ok && mt_check(SetMenuInfo(g_dynamic, &menu_info));
    MENUINFO read_back = {0};
    read_back.cbSize = sizeof(read_back);
    read_back.fMask = MIM_STYLE | MIM_HELPID | MIM_MENUDATA | MIM_MAXHEIGHT;
    ok = ok && mt_check(GetMenuInfo(g_dynamic, &read_back));
    ok = ok && mt_check((read_back.dwStyle & MNS_CHECKORBMP) != 0);
    ok = ok && mt_check(read_back.dwContextHelpID == 77);
    ok = ok && mt_check(read_back.dwMenuData == 0x1234);
    ok = ok && mt_check(scratch_checks());
    return ok;
}

static void do_add(HWND hwnd) {
    if (g_added) {
        mt_show(passed(), "Item already added.");
        return;
    }
    int before = GetMenuItemCount(g_dynamic);
    int ok = mt_check(mt_insert_item(g_dynamic, 1, TRUE, IDM_ADDED,
                                     "&Added item"));
    ok = ok && mt_check(GetMenuItemCount(g_dynamic) == before + 1);
    ok = ok && mt_check(GetMenuItemID(g_dynamic, 1) == IDM_ADDED);
    DrawMenuBar(hwnd);
    if (ok) g_added = 1;
    mt_show(passed(), "Added item inserted (see Dynamic menu).");
}

static void do_rename(HWND hwnd) {
    if (!g_added || g_renamed) {
        mt_show(passed(), "Add the item first.");
        return;
    }
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STRING | MIIM_ID;
    info.wID = IDM_RENAMED_ID;
    info.dwTypeData = (LPSTR)"&Renamed item";
    int ok = mt_check(SetMenuItemInfoA(g_dynamic, IDM_ADDED, FALSE, &info));
    char text[64];
    ok = ok && mt_check(GetMenuItemID(g_dynamic, 1) == IDM_RENAMED_ID);
    ok = ok && mt_check(
                   mt_item_text(g_dynamic, IDM_RENAMED_ID, text,
                                sizeof(text)) > 0 &&
                   mt_streq(text, "&Renamed item"));
    DrawMenuBar(hwnd);
    if (ok) g_renamed = 1;
    mt_show(passed(), "Item renamed and given a new id.");
}

static void do_remove(HWND hwnd) {
    if (!g_renamed || g_removed) {
        mt_show(passed(), "Add and rename the item first.");
        return;
    }
    int before = GetMenuItemCount(g_dynamic);
    int ok = mt_check(DeleteMenu(g_dynamic, IDM_RENAMED_ID, MF_BYCOMMAND));
    ok = ok && mt_check(GetMenuItemCount(g_dynamic) == before - 1);
    ok = ok && mt_check(GetMenuState(g_dynamic, IDM_RENAMED_ID,
                                     MF_BYCOMMAND) == (UINT)-1);
    DrawMenuBar(hwnd);
    if (ok) g_removed = 1;
    mt_show(passed(), "Item removed from the Dynamic menu.");
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Click Add, then Rename, then Remove.");
        mt_label(hwnd, 44, "Open the Dynamic menu after each step");
        mt_label(hwnd, 68, "to see the item change.");
        mt_button(hwnd, IDC_ADD, 24, 100, 110, "Add item");
        mt_button(hwnd, IDC_RENAME, 146, 100, 110, "Rename item");
        mt_button(hwnd, IDC_REMOVE, 268, 100, 110, "Remove item");
        mt_button(hwnd, IDC_ENDMENU, 390, 100, 110, "EndMenu");
        mt_status_at(hwnd, 148);
        mt_show(passed(), g_api_ok ? "Setup editing checks OK."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDC_ADD:
            do_add(hwnd);
            break;
        case IDC_RENAME:
            do_rename(hwnd);
            break;
        case IDC_REMOVE:
            do_remove(hwnd);
            break;
        case IDC_ENDMENU: {
            // No menu is open here; just report the return value.
            char buf[96];
            test_fmt_int(buf, "EndMenu returned ", EndMenu(),
                         " (no menu was open).");
            mt_show(passed(), buf);
            break;
        }
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Dynamic menu item chosen.");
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

MT_MAIN("SagamiTestMenuDynamic", "Menu Test: Dynamic", 560, 260)
