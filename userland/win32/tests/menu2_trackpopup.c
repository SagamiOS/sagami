// Menu test 2: TrackPopupMenu flags.
// Seven guided popups, in order; each button shows the same
// Alpha / Beta / Gamma popup with a different flag set:
//   1. TPM_RETURNCMD: choose Alpha. The id is the return value
//      and no WM_COMMAND for it may arrive afterwards (checked
//      when step 2 starts, so a stray command cannot hide).
//   2. TPM_NONOTIFY | TPM_RETURNCMD: choose Beta. Return value
//      is the id, no WM_COMMAND, and no WM_ENTERMENULOOP /
//      WM_INITMENU / WM_INITMENUPOPUP / WM_MENUSELECT /
//      WM_EXITMENULOOP is delivered during the call (counts are
//      snapshotted before and compared after).
//   3. No RETURNCMD / NONOTIFY: choose Gamma. Return value is
//      nonzero (TRUE, not the id) and WM_COMMAND(Gamma) follows.
//   4. TPM_RETURNCMD, press Esc: return value 0, no command.
//   5. TPM_RIGHTALIGN | TPM_BOTTOMALIGN | TPM_RIGHTBUTTON |
//      TPM_NOANIMATION: right-click Alpha (left click also
//      accepted). The popup's bottom-right corner is the anchor.
//   6. TPM_CENTERALIGN | TPM_VCENTERALIGN | TPM_HORIZONTAL |
//      TPM_HORPOSANIMATION | TPM_VERPOSANIMATION, through
//      TrackPopupMenuEx with a TPMPARAMS exclude rectangle:
//      choose Beta.
//   7. TPM_LEFTALIGN | TPM_TOPALIGN | TPM_LEFTBUTTON |
//      TPM_VERTICAL | TPM_HORNEGANIMATION |
//      TPM_VERNEGANIMATION | TPM_LAYOUTRTL | TPM_WORKAREA |
//      TPM_RECURSE | TPM_RETURNCMD: choose Gamma.
// Alignment, animation, RTL and work-area placement are visual:
// the test verifies those flags are accepted and the popup stays
// usable and returns the right id; it does not claim to measure
// pixels. TPM_RECURSE has no effect when no menu is already
// displayed, which is the case in step 7.
// PASS needs all seven steps in order. Exit 0 after, 2 before.
#include "menu_test.h"

#define IDM_ALPHA 5201
#define IDM_BETA 5202
#define IDM_GAMMA 5203
#define IDC_STEP1 1001

static HMENU g_popup;
static int g_api_ok;
static int g_step; // next step to run, 0..6; 7 = done
static int g_notify_count;
static int g_command_count;
static int g_last_command;
static int g_expect_command; // id whose WM_COMMAND step 3 awaits
static int g_forbid_command; // id that must not arrive as WM_COMMAND

static int passed(void) {
    return g_api_ok && !mt_failures && g_step >= 7 && !g_forbid_command;
}

static int build_popup(void) {
    g_popup = CreatePopupMenu();
    if (!mt_check(g_popup != NULL)) return 0;
    int ok = 1;
    ok = ok && AppendMenuA(g_popup, MF_STRING, IDM_ALPHA, "&Alpha");
    ok = ok && AppendMenuA(g_popup, MF_STRING, IDM_BETA, "&Beta");
    ok = ok && AppendMenuA(g_popup, MF_SEPARATOR, 0, NULL);
    ok = ok && AppendMenuA(g_popup, MF_STRING, IDM_GAMMA, "&Gamma");
    if (!mt_check(ok)) return 0;
    char text[64];
    ok = 1;
    ok = ok && mt_check(GetMenuItemCount(g_popup) == 4);
    ok = ok && mt_check(mt_item_text(g_popup, IDM_BETA, text,
                                     sizeof(text)) > 0 &&
                        mt_streq(text, "&Beta"));
    ok = ok && mt_check(IsMenu(g_popup));
    return ok;
}

static void anchor(HWND hwnd, POINT* pt) {
    pt->x = 24;
    pt->y = 196;
    ClientToScreen(hwnd, pt);
}

// Runs one step. Returns 1 when the step verified and advanced.
static int run_step(HWND hwnd, int step) {
    // Step 3 (plain form) is only complete once WM_COMMAND
    // (Gamma) has actually arrived; it is posted, so by the
    // time the step 4 button is clicked it must have come.
    if (step == 3 && g_expect_command) {
        g_expect_command = 0;
        g_step = 2;
        mt_show(passed(), "Step 3 again: plain popup, choose Gamma.");
        return 0;
    }
    // A forbidden WM_COMMAND from the previous RETURNCMD step
    // would have arrived by now (it is posted, not sent).
    if (g_forbid_command) {
        if (!mt_check(g_last_command != g_forbid_command)) {
            mt_show(passed(), "WM_COMMAND arrived despite RETURNCMD.");
            return 0;
        }
        g_forbid_command = 0;
    }
    POINT pt;
    anchor(hwnd, &pt);
    SetForegroundWindow(hwnd);
    int notify_before = g_notify_count;
    int commands_before = g_command_count;
    int result = 0;
    UINT base = TPM_LEFTALIGN | TPM_TOPALIGN;
    switch (step) {
    case 0:
        result = TrackPopupMenu(g_popup, base | TPM_RETURNCMD,
                                (int)pt.x, (int)pt.y, 0, hwnd, NULL);
        break;
    case 1:
        result = TrackPopupMenu(g_popup,
                                base | TPM_NONOTIFY | TPM_RETURNCMD,
                                (int)pt.x, (int)pt.y, 0, hwnd, NULL);
        break;
    case 2:
        g_expect_command = IDM_GAMMA;
        result = TrackPopupMenu(g_popup, base | TPM_RIGHTBUTTON,
                                (int)pt.x, (int)pt.y, 0, hwnd, NULL);
        break;
    case 3:
        result = TrackPopupMenu(g_popup, base | TPM_RETURNCMD,
                                (int)pt.x, (int)pt.y, 0, hwnd, NULL);
        break;
    case 4: {
        POINT corner = {300, 196};
        ClientToScreen(hwnd, &corner);
        result = TrackPopupMenu(g_popup,
                                TPM_RIGHTALIGN | TPM_BOTTOMALIGN |
                                    TPM_RIGHTBUTTON | TPM_NOANIMATION |
                                    TPM_RETURNCMD,
                                (int)corner.x, (int)corner.y, 0, hwnd,
                                NULL);
        break;
    }
    case 5: {
        POINT center = {260, 150};
        ClientToScreen(hwnd, &center);
        TPMPARAMS params = {0};
        params.cbSize = sizeof(params);
        params.rcExclude.left = (LONG)center.x - 4;
        params.rcExclude.top = (LONG)center.y - 4;
        params.rcExclude.right = (LONG)center.x + 4;
        params.rcExclude.bottom = (LONG)center.y + 4;
        result = TrackPopupMenuEx(g_popup,
                                  TPM_CENTERALIGN | TPM_VCENTERALIGN |
                                      TPM_HORIZONTAL |
                                      TPM_HORPOSANIMATION |
                                      TPM_VERPOSANIMATION | TPM_RETURNCMD,
                                  (int)center.x, (int)center.y, hwnd,
                                  &params);
        break;
    }
    default:
        result = TrackPopupMenu(g_popup,
                                TPM_LEFTALIGN | TPM_TOPALIGN |
                                    TPM_LEFTBUTTON | TPM_VERTICAL |
                                    TPM_HORNEGANIMATION |
                                    TPM_VERNEGANIMATION | TPM_LAYOUTRTL |
                                    TPM_WORKAREA | TPM_RECURSE |
                                    TPM_RETURNCMD,
                                (int)pt.x, (int)pt.y, 0, hwnd, NULL);
        break;
    }
    PostMessageA(hwnd, WM_NULL, 0, 0);

    static const int want_id[7] = {IDM_ALPHA, IDM_BETA, 0, 0,
                                   IDM_ALPHA, IDM_BETA, IDM_GAMMA};
    int ok = 1;
    if (step == 2) {
        // Plain form: TRUE on success, the choice via WM_COMMAND.
        ok = ok && mt_check(result != 0);
        ok = ok && mt_check(g_notify_count > notify_before);
        if (ok) {
            ++g_step;
            mt_show(passed(), "Step 4: open popup, press Esc.");
        } else {
            g_expect_command = 0;
            mt_show(passed(), "Plain TrackPopupMenu failed.");
        }
        return ok;
    }
    if (step == 1) {
        // TPM_NONOTIFY: no menu notifications at all.
        ok = ok && mt_check(g_notify_count == notify_before);
    }
    // Choosing the wrong item (or cancelling a choose step, or
    // choosing in the Esc step) is a retry, not a failure: the
    // return value is a known id or 0, it just is not the one
    // this step asked for. An unknown return value is a failure.
    int known = result == 0 || result == IDM_ALPHA ||
                result == IDM_BETA || result == IDM_GAMMA;
    if (!known) ok = ok && mt_check(0);
    // No WM_COMMAND may be sent during a RETURNCMD call; a
    // posted one is caught by the forbidden-id check at the
    // start of the next step (Verify button after step 7).
    ok = ok && mt_check(g_command_count == commands_before);
    if (ok && ((step == 3 && result != 0) ||
               (step != 3 && result != want_id[step]))) {
        mt_show(passed(), step == 3 ? "Press Esc this time (retry)."
                                    : "Wrong item; retry this step.");
        return 0;
    }
    if (!ok) {
        mt_show(passed(),
                step == 3 ? "Esc did not cancel with return 0."
                          : "Wrong return value or notification.");
        return 0;
    }
    if (step == 6) {
        g_forbid_command = IDM_GAMMA;
        g_step = 7;
        mt_show(passed(), "Click Verify: no stray WM_COMMAND.");
        return 1;
    }
    g_forbid_command = want_id[step] ? want_id[step] : IDM_ALPHA;
    ++g_step;
    static const char* next_hint[7] = {
        "Step 2: NONOTIFY popup, choose Beta.",
        "Step 3: plain popup, choose Gamma.",
        "Step 4: open popup, press Esc.",
        "Step 5: right-align popup, choose Alpha.",
        "Step 6: center popup, choose Beta.",
        "Step 7: RTL/workarea popup, choose Gamma.",
        "Done.",
    };
    mt_show(passed(), next_hint[step]);
    return 1;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_api_ok = build_popup();
        mt_label(hwnd, 20, "Run the steps in order. Each button");
        mt_label(hwnd, 44, "opens the Alpha/Beta/Gamma popup with");
        mt_label(hwnd, 68, "different TrackPopupMenu flags.");
        static const char* names[7] = {
            "1 RETURNCMD: Alpha",   "2 NONOTIFY: Beta",
            "3 Plain: Gamma",       "4 RETURNCMD: Esc",
            "5 Right/bottom: Alpha", "6 Center/Ex: Beta",
            "7 RTL etc: Gamma",
        };
        for (int i = 0; i < 7; ++i) {
            int x = 24 + (i % 2) * 264;
            int y = 100 + (i / 2) * 44;
            mt_button(hwnd, IDC_STEP1 + i, x, y, 248, names[i]);
        }
        mt_button(hwnd, IDC_STEP1 + 7, 288, 232, 248, "Verify (no command)");
        mt_status_at(hwnd, 284);
        mt_show(passed(), g_api_ok ? "Step 1: RETURNCMD, choose Alpha."
                                   : "Popup setup check failed.");
        return 0;
    }
    case WM_ENTERMENULOOP:
    case WM_EXITMENULOOP:
    case WM_INITMENU:
    case WM_INITMENUPOPUP:
    case WM_MENUSELECT:
    case WM_UNINITMENUPOPUP:
        ++g_notify_count;
        return 0;
    case WM_COMMAND: {
        UINT id = (UINT)(wParam & 0xFFFF);
        if (id >= IDC_STEP1 && id <= IDC_STEP1 + 7) {
            int step = (int)id - IDC_STEP1;
            if (step == 7) {
                if (g_step == 7 && g_forbid_command) {
                    int ok = mt_check(g_last_command != g_forbid_command);
                    g_forbid_command = 0;
                    mt_show(passed() && ok,
                            ok ? "All TrackPopupMenu flags verified."
                               : "Stray WM_COMMAND after RETURNCMD.");
                    if (!ok) g_step = 6;
                } else {
                    mt_show(passed(), "Finish steps 1-7 first.");
                }
                return 0;
            }
            if (step != g_step) {
                char buf[96];
                test_fmt_int(buf, "Run step ", g_step + 1, " next.");
                mt_show(passed(), buf);
                return 0;
            }
            run_step(hwnd, step);
            return 0;
        }
        if (id == IDM_ALPHA || id == IDM_BETA || id == IDM_GAMMA) {
            ++g_command_count;
            g_last_command = (int)id;
            mt_check(((wParam >> 16) & 0xFFFF) == 0);
            mt_check(lParam == 0);
            if (g_expect_command == (int)id) {
                g_expect_command = 0;
                mt_show(passed(), "WM_COMMAND(Gamma) received.");
            } else {
                // Not immediately a failure: run_step checks the
                // forbidden id at the next step, once ordering is
                // unambiguous. Show it so it is visible.
                mt_show(passed(), "Unexpected menu WM_COMMAND.");
            }
            return 0;
        }
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(passed() && !g_forbid_command ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

MT_MAIN("SagamiTestMenu2TrackPopup", "Menu Test 2: TrackPopupMenu Flags",
        560, 360)
