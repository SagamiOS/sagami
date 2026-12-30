// Menu test 2: dynamic menu changes (deeper than menu_dynamic).
// Four edit buttons, in order, each verified by reading the
// menu back immediately; open the menus after each step to see
// the change. Finally choose the rebuilt item from the menu.
//   1. Add submenu: a "More" submenu with two items is appended
//      to the Edit popup at run time (GetSubMenu / count / text
//      / ids read back).
//   2. Separator round-trip: the "Target" item is converted to
//      a separator with ModifyMenuA, read back as MFT_SEPARATOR
//      with id 0, then converted back to a string item with a
//      new id and text.
//   3. State + data + default: SetMenuItemInfoA sets Target
//      checked, default, and dwItemData=0xABCD in one call;
//      state, data and GetMenuDefaultItem are read back. A
//      second call clears checked/default again.
//   4. Swap menu bar: SetMenu replaces the whole bar with an
//      alternate bar (GetMenu verified), then restores the
//      original. Then the Edit popup is emptied item by item
//      (DeleteMenu by position until count 0) and rebuilt with
//      "Rebuilt item" and Exit.
// PASS needs the four edits verified and Rebuilt item chosen.
// Exit 0 after PASS, 2 before.
#include "menu_test.h"

#define IDM_TARGET 5501
#define IDM_TARGET2 5502
#define IDM_MORE_A 5503
#define IDM_MORE_B 5504
#define IDM_ALT 5505
#define IDM_REBUILT 5506
#define IDM_EXIT 5507
#define IDC_ADD_SUB 1001
#define IDC_SEPARATOR 1002
#define IDC_STATE 1003
#define IDC_SWAP 1004

static HMENU g_bar;
static HMENU g_edit;
static HMENU g_alt_bar;
static int g_api_ok;
static int g_step; // edits done, 0..4
static int g_chose_rebuilt;

static int passed(void) {
    return g_api_ok && !mt_failures && g_step >= 4 && g_chose_rebuilt;
}

static int build_menu(HWND hwnd) {
    g_bar = CreateMenu();
    g_edit = CreatePopupMenu();
    g_alt_bar = CreateMenu();
    HMENU alt = CreatePopupMenu();
    if (!mt_check(g_bar && g_edit && g_alt_bar && alt)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_TARGET, "&Target item");
    ok = ok && AppendMenuA(g_edit, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_add_popup(g_bar, g_edit, "&Edit");
    ok = ok && AppendMenuA(alt, MF_STRING, IDM_ALT, "&Alternate item");
    ok = ok && mt_add_popup(g_alt_bar, alt, "&Alternate");
    ok = ok && SetMenu(hwnd, g_bar);
    ok = ok && DrawMenuBar(hwnd);
    if (!mt_check(ok)) return 0;
    ok = 1;
    ok = ok && mt_check(GetMenu(hwnd) == g_bar);
    ok = ok && mt_check(GetMenuItemCount(g_edit) == 3);
    ok = ok && mt_check(GetMenuItemID(g_edit, 0) == IDM_TARGET);
    return ok;
}

static int step_add_submenu(HWND hwnd) {
    HMENU more = CreatePopupMenu();
    int ok = mt_check(more != NULL);
    ok = ok && AppendMenuA(more, MF_STRING, IDM_MORE_A, "More &A");
    ok = ok && AppendMenuA(more, MF_STRING, IDM_MORE_B, "More &B");
    int before = GetMenuItemCount(g_edit);
    ok = ok && AppendMenuA(g_edit, MF_POPUP, (UINT_PTR)more, "&More");
    ok = ok && mt_check(GetMenuItemCount(g_edit) == before + 1);
    ok = ok && mt_check(GetSubMenu(g_edit, before) == more);
    ok = ok && mt_check(GetMenuItemID(g_edit, before) == (UINT)-1);
    ok = ok && mt_check(GetMenuItemCount(more) == 2);
    char text[64];
    ok = ok && mt_check(mt_item_text(more, IDM_MORE_B, text,
                                     sizeof(text)) > 0 &&
                        mt_streq(text, "More &B"));
    // A popup item has no command id; query it by position.
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_SUBMENU | MIIM_FTYPE;
    ok = ok && mt_check(GetMenuItemInfoA(g_edit, (UINT)before, TRUE,
                                         &info));
    ok = ok && mt_check(info.hSubMenu == more);
    DrawMenuBar(hwnd);
    return ok;
}

static int step_separator(HWND hwnd) {
    int ok = 1;
    ok = ok && ModifyMenuA(g_edit, IDM_TARGET, MF_BYCOMMAND | MF_SEPARATOR,
                           0, NULL);
    MENUITEMINFOA info;
    info = (MENUITEMINFOA){0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE | MIIM_ID;
    ok = ok && mt_check(GetMenuItemInfoA(g_edit, 0, TRUE, &info));
    ok = ok && mt_check((info.fType & MFT_SEPARATOR) != 0);
    ok = ok && mt_check(GetMenuItemID(g_edit, 0) == 0);
    ok = ok && mt_check(GetMenuState(g_edit, IDM_TARGET, MF_BYCOMMAND) ==
                        (UINT)-1);
    // Convert back, by position, with a new id and text.
    ok = ok && ModifyMenuA(g_edit, 0, MF_BYPOSITION | MF_STRING,
                           IDM_TARGET2, "&Target restored");
    char text[64];
    ok = ok && mt_check(GetMenuItemID(g_edit, 0) == IDM_TARGET2);
    ok = ok && mt_check(mt_item_text(g_edit, IDM_TARGET2, text,
                                     sizeof(text)) > 0 &&
                        mt_streq(text, "&Target restored"));
    info = (MENUITEMINFOA){0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_FTYPE;
    ok = ok && mt_check(GetMenuItemInfoA(g_edit, 0, TRUE, &info));
    ok = ok && mt_check((info.fType & MFT_SEPARATOR) == 0);
    DrawMenuBar(hwnd);
    return ok;
}

static int step_state(HWND hwnd) {
    MENUITEMINFOA info = {0};
    info.cbSize = sizeof(info);
    info.fMask = MIIM_STATE | MIIM_DATA;
    info.fState = MFS_CHECKED | MFS_DEFAULT;
    info.dwItemData = 0xABCD;
    int ok = mt_check(SetMenuItemInfoA(g_edit, IDM_TARGET2, FALSE, &info));
    MENUITEMINFOA got;
    ok = ok && mt_check(mt_item_info(g_edit, IDM_TARGET2,
                                     MIIM_STATE | MIIM_DATA, &got, NULL,
                                     0));
    ok = ok && mt_check((got.fState & MFS_CHECKED) != 0);
    ok = ok && mt_check((got.fState & MFS_DEFAULT) != 0);
    ok = ok && mt_check(got.dwItemData == 0xABCD);
    ok = ok && mt_check(GetMenuDefaultItem(g_edit, FALSE, 0) ==
                        IDM_TARGET2);
    // Clear checked/default again; data must survive.
    info.fState = MFS_UNCHECKED;
    info.fMask = MIIM_STATE;
    ok = ok && mt_check(SetMenuItemInfoA(g_edit, IDM_TARGET2, FALSE,
                                         &info));
    ok = ok && mt_check(mt_item_info(g_edit, IDM_TARGET2,
                                     MIIM_STATE | MIIM_DATA, &got, NULL,
                                     0));
    ok = ok && mt_check((got.fState & MFS_CHECKED) == 0);
    ok = ok && mt_check(got.dwItemData == 0xABCD);
    ok = ok && mt_check(GetMenuDefaultItem(g_edit, FALSE, 0) ==
                        (UINT)-1);
    DrawMenuBar(hwnd);
    return ok;
}

static int step_swap_and_rebuild(HWND hwnd) {
    int ok = 1;
    ok = ok && mt_check(SetMenu(hwnd, g_alt_bar));
    ok = ok && mt_check(GetMenu(hwnd) == g_alt_bar);
    ok = ok && mt_check(DrawMenuBar(hwnd));
    ok = ok && mt_check(SetMenu(hwnd, g_bar));
    ok = ok && mt_check(GetMenu(hwnd) == g_bar);
    ok = ok && mt_check(DrawMenuBar(hwnd));
    // Empty the Edit popup (this destroys the More submenu too),
    // then rebuild it with fresh items.
    int guard = 0;
    while (GetMenuItemCount(g_edit) > 0 && guard < 32) {
        ok = ok && mt_check(DeleteMenu(g_edit, 0, MF_BYPOSITION));
        ++guard;
    }
    ok = ok && mt_check(GetMenuItemCount(g_edit) == 0);
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_REBUILT,
                           "&Rebuilt item");
    ok = ok && AppendMenuA(g_edit, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_edit, MF_STRING, IDM_EXIT, "E&xit");
    ok = ok && mt_check(GetMenuItemCount(g_edit) == 3);
    ok = ok && mt_check(GetMenuItemID(g_edit, 0) == IDM_REBUILT);
    char text[64];
    ok = ok && mt_check(mt_item_text(g_edit, IDM_REBUILT, text,
                                     sizeof(text)) > 0 &&
                        mt_streq(text, "&Rebuilt item"));
    ok = ok && mt_check(GetMenuState(g_edit, IDM_TARGET2, MF_BYCOMMAND) ==
                        (UINT)-1);
    DrawMenuBar(hwnd);
    return ok;
}

static void run_step(HWND hwnd, int step) {
    if (step != g_step) {
        char buf[96];
        test_fmt_int(buf, "Run edit step ", g_step + 1, " next.");
        mt_show(passed(), buf);
        return;
    }
    int ok;
    const char* done;
    switch (step) {
    case 0:
        ok = step_add_submenu(hwnd);
        done = "Submenu added. Step 2: separator round-trip.";
        break;
    case 1:
        ok = step_separator(hwnd);
        done = "Separator round-trip OK. Step 3: state/data.";
        break;
    case 2:
        ok = step_state(hwnd);
        done = "State/data/default OK. Step 4: swap/rebuild.";
        break;
    default:
        ok = step_swap_and_rebuild(hwnd);
        done = "Bar swapped, menu rebuilt. Choose Rebuilt item.";
        break;
    }
    if (ok) {
        ++g_step;
        mt_show(passed(), done);
    } else {
        mt_show(passed(), "Edit step verification failed.");
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    (void)lParam;
    switch (msg) {
    case WM_CREATE:
        g_api_ok = build_menu(hwnd);
        mt_label(hwnd, 20, "Click the four edit buttons in order,");
        mt_label(hwnd, 44, "opening the Edit menu after each step.");
        mt_label(hwnd, 68, "Then choose Edit > Rebuilt item.");
        mt_button(hwnd, IDC_ADD_SUB, 24, 100, 124, "1 Add submenu");
        mt_button(hwnd, IDC_SEPARATOR, 160, 100, 124, "2 Separator");
        mt_button(hwnd, IDC_STATE, 296, 100, 124, "3 State/data");
        mt_button(hwnd, IDC_SWAP, 432, 100, 104, "4 Swap");
        mt_status_at(hwnd, 148);
        mt_show(passed(), g_api_ok ? "Step 1: add submenu."
                                   : "Menu setup check failed.");
        return 0;
    case WM_COMMAND:
        switch (wParam & 0xFFFF) {
        case IDC_ADD_SUB:
            run_step(hwnd, 0);
            break;
        case IDC_SEPARATOR:
            run_step(hwnd, 1);
            break;
        case IDC_STATE:
            run_step(hwnd, 2);
            break;
        case IDC_SWAP:
            run_step(hwnd, 3);
            break;
        case IDM_REBUILT:
            if (g_step >= 4) {
                g_chose_rebuilt = 1;
                mt_show(passed(), "Rebuilt item chosen.");
            } else {
                mt_show(passed(), "Finish the edit steps first.");
            }
            break;
        case IDM_MORE_A:
        case IDM_MORE_B:
            mt_show(passed(), "More submenu item chosen.");
            break;
        case IDM_ALT:
            mt_show(passed(), "Alternate item chosen.");
            break;
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
        default:
            mt_show(passed(), "Menu item chosen.");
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

MT_MAIN("SagamiTestMenu2Dynamic", "Menu Test 2: Dynamic Changes", 560, 260)
