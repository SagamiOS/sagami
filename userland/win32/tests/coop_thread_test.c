// Cooperative thread test: CreateThread / SHCreateThread QUEUE
// the thread procedure in this single-thread runtime and return
// before it runs, like Windows. The procedure runs at blocking
// points (waits, Sleep, message waits). Its effects, exit code,
// ExitThread unwind, CREATE_SUSPENDED + ResumeThread, and
// WaitForSingleObject on the thread handle must all be real.
// Queueing is what lets Explorer's main thread continue after
// SHCreateThread to build the desktop while the tray thread
// waits its turn.
// Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

__declspec(dllimport) void* LoadLibraryA(const char*);
__declspec(dllimport) void* GetProcAddress(void*, const char*);
__declspec(dllimport) void* CreateThread(void*, unsigned long long,
                                         void*, void*, DWORD, DWORD*);
__declspec(dllimport) DWORD ResumeThread(void*);
__declspec(dllimport) BOOL GetExitCodeThread(void*, DWORD*);
__declspec(dllimport) DWORD WaitForSingleObject(void*, DWORD);
__declspec(dllimport) void ExitThread(DWORD);
__declspec(dllimport) void Sleep(DWORD);

static int failures;
static char report[2048];
static int report_len;
static void check(int ok, const char* name) {
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    for (int i = 0; prefix[i] && report_len < 2000; ++i)
        report[report_len++] = prefix[i];
    for (int i = 0; name[i] && report_len < 2000; ++i)
        report[report_len++] = name[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
    if (!ok) ++failures;
}

static int ran;
static DWORD WINAPI thread_proc(void* param) {
    if (param == (void*)0x5678) ran = 1;
    return 42;
}
static DWORD WINAPI exit_thread_proc(void* param) {
    (void)param;
    ran = 2;
    ExitThread(7);
    ran = 3; // must not be reached
    return 0;
}
static int callback_ran;
static DWORD WINAPI sh_callback(void* param) {
    (void)param;
    callback_ran = 1;
    return 0;
}
static DWORD WINAPI sh_proc(void* param) {
    (void)param;
    ran = callback_ran ? 4 : 5; // callback runs first
    return 0;
}
typedef BOOL (*SHCreateThreadFn)(void*, void*, DWORD, void*);

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp,
                                LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        DrawTextA(dc, report, -1, &rc, 0);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_DESTROY) {
        PostQuitMessage(failures ? 2 : 0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE prev, LPSTR cmd,
                   int show) {
    (void)prev;
    (void)cmd;
    DWORD tid = 0;
    ran = 0;
    void* thread = CreateThread(NULL, 0, (void*)thread_proc,
                                (void*)0x5678, 0, &tid);
    check(thread != NULL && tid != 0 && ran == 0,
          "CreateThread queues, returns before running");
    check(WaitForSingleObject(thread, 0) == 258 && ran == 0,
          "zero-timeout wait does not run it");
    check(WaitForSingleObject(thread, 5000) == 0 && ran == 1,
          "wait runs the queued procedure");
    DWORD code = 0;
    check(GetExitCodeThread(thread, &code) && code == 42,
          "GetExitCodeThread reports the exit code");
    check(WaitForSingleObject(thread, 0) == 0,
          "WaitForSingleObject on finished thread");

    ran = 0;
    void* suspended = CreateThread(NULL, 0, (void*)thread_proc,
                                   (void*)0x5678, 4, NULL);
    check(suspended != NULL && ran == 0,
          "CREATE_SUSPENDED does not run yet");
    check(WaitForSingleObject(suspended, 0) == 258,
          "suspended thread wait times out");
    ResumeThread(suspended);
    check(ran == 0, "ResumeThread queues the procedure");
    check(WaitForSingleObject(suspended, 5000) == 0 && ran == 1,
          "wait after resume runs it");

    ran = 0;
    void* exiting = CreateThread(NULL, 0, (void*)exit_thread_proc,
                                 NULL, 0, NULL);
    code = 0;
    check(exiting != NULL &&
              WaitForSingleObject(exiting, 5000) == 0 && ran == 2 &&
              GetExitCodeThread(exiting, &code) && code == 7,
          "ExitThread unwinds only the thread");

    void* shlwapi = LoadLibraryA("shlwapi.dll");
    SHCreateThreadFn sh_create =
        shlwapi ? (SHCreateThreadFn)GetProcAddress(shlwapi,
                                                   "SHCreateThread")
                : NULL;
    check(sh_create != NULL, "SHCreateThread resolves");
    ran = 0;
    callback_ran = 0;
    // CTF_THREAD_REF | CTF_COINIT_STA | CTF_REF_COUNTED |
    // CTF_OLEINITIALIZE | CTF_NOADDREFLIB: Explorer's own flags.
    check(sh_create && sh_create((void*)sh_proc, NULL, 0x282A,
                                 (void*)sh_callback) &&
              ran == 0,
          "SHCreateThread queues, returns before running");
    Sleep(10); // blocking point: queued procedure runs
    check(ran == 4, "SHCreateThread callback then procedure");

    HWND hwnd = test_create_main(hInstance, WndProc, "CoopThread",
                                 "Cooperative thread test", 640, 480);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    return test_message_loop();
}
