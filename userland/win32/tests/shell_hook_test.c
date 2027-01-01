// Shell-hook test: a window registered with
// RegisterShellHookWindow receives the SHELLHOOK registered
// message with HSHELL_* codes when top-level windows are
// created, activated, retitled and destroyed -- the feed a
// taskbar's task list is built from. Registration without
// delivery (the previous state) left the list permanently
// empty. Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

#define HSHELL_WINDOWCREATED 1
#define HSHELL_WINDOWDESTROYED 2
#define HSHELL_WINDOWACTIVATED 4
#define HSHELL_REDRAW 6
#define PM_REMOVE 1

__declspec(dllimport) BOOL PeekMessageA(MSG*, HWND, UINT, UINT, UINT);

__declspec(dllimport) UINT RegisterWindowMessageA(LPCSTR);
__declspec(dllimport) BOOL RegisterShellHookWindow(HWND);
__declspec(dllimport) BOOL DeregisterShellHookWindow(HWND);

static UINT shellhook_msg;
static HWND subject;
static int seen_created, seen_activated, seen_redraw;
static int seen_destroyed, failures;

static void check(int ok) {
    if (!ok) ++failures;
}

static LRESULT CALLBACK hook_proc(HWND hwnd, UINT msg, WPARAM wp,
                                  LPARAM lp) {
    if (msg == shellhook_msg && (HWND)lp == subject) {
        if (wp == HSHELL_WINDOWCREATED) seen_created = 1;
        if (wp == HSHELL_WINDOWACTIVATED) seen_activated = 1;
        if (wp == HSHELL_REDRAW) seen_redraw = 1;
        if (wp == HSHELL_WINDOWDESTROYED) seen_destroyed = 1;
        return 0;
    }
    if (msg == WM_DESTROY) PostQuitMessage(failures ? 2 : 0);
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static LRESULT CALLBACK subject_proc(HWND hwnd, UINT msg, WPARAM wp,
                                     LPARAM lp) {
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void pump(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

int WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
            int show) {
    (void)prev; (void)cmd; (void)show;
    shellhook_msg = RegisterWindowMessageA("SHELLHOOK");
    check(shellhook_msg >= 0xC000);
    HWND hook = test_create_main(hInstance, hook_proc, "ShellHookTest",
                                 "shell_hook_test", 320, 200);
    if (!hook) return 1;
    ShowWindow(hook, SW_SHOW);
    check(RegisterShellHookWindow(hook));

    subject = test_create_main(hInstance, subject_proc,
                               "ShellHookSubject", "subject", 200, 120);
    check(subject != NULL);
    if (!subject) return 1;
    ShowWindow(subject, SW_SHOW);
    SetForegroundWindow(subject);
    pump();
    check(seen_created);
    check(seen_activated);

    SetWindowTextA(subject, "subject renamed");
    pump();
    check(seen_redraw);

    DestroyWindow(subject);
    pump();
    check(seen_destroyed);

    check(DeregisterShellHookWindow(hook));
    DestroyWindow(hook);
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return failures ? 2 : (int)msg.wParam;
}
