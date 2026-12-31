// SEH / C++ exception test: a real C++ throw must be caught by
// type, destructors must run during unwinding, catch (...) must
// catch, RaiseException must be caught by __try/__except, and
// RtlLookupFunctionEntry must find unwind data. Exit 0 = PASS,
// otherwise the failing stage number. The result is also shown
// in a window so a screenshot proves it.
extern "C" {
#include "test_ext.h"
}

// The MSVC type_info vftable the compiler references for every
// type descriptor. The runtime never calls through it.
extern "C" void* __cdecl type_info_vftable_slot() { return 0; }
extern "C" __declspec(dllexport) void* type_info_vtable[1] = {
    (void*)&type_info_vftable_slot};
#pragma comment(linker, "/alternatename:??_7type_info@@6B@=type_info_vtable")

extern "C" __declspec(dllimport) void RaiseException(DWORD, DWORD, DWORD,
                                          const unsigned long long*);
extern "C" __declspec(dllimport) void* RtlLookupFunctionEntry(
    unsigned long long, unsigned long long*, void*);

struct Err {
    int code;
};
static int destructor_ran;
struct Guard {
    int* target;
    ~Guard() {
        destructor_ran = 1;
        *target += 10;
    }
};
__declspec(noinline) static void boom(int* target) {
    Guard guard{target};
    throw Err{42};
}
__declspec(noinline) static void boom_int() { throw 7; }

// __try cannot share a function with C++ try, so the SEH half
// of the test lives here. Returns 1 when the handler ran.
__declspec(noinline) static int seh_raise_and_catch() {
    __try {
        RaiseException(0xE0000001, 0, 0, 0);
        return 0;
    } __except (1 /* EXCEPTION_EXECUTE_HANDLER */) {
        return 1;
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp,
                                LPARAM lp) {
    if (msg == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

extern "C" int WINAPI WinMain(HINSTANCE instance, HINSTANCE prev,
                              char* cmdline, int show) {
    (void)prev;
    (void)cmdline;
    int local = 0;
    try {
        boom(&local);
        return 1; // throw did not unwind
    } catch (Err& e) {
        local += e.code;
    }
    if (!destructor_ran) return 2;
    if (local != 52) return 3;
    try {
        boom_int();
        return 4;
    } catch (...) {
        local += 100;
    }
    if (local != 152) return 5;
    local += seh_raise_and_catch();
    if (local != 153) return 7;
    unsigned long long base = 0;
    void* entry = RtlLookupFunctionEntry(
        (unsigned long long)(void*)&WinMain, &base, 0);
    if (!entry || !base) return 8;

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.lpszClassName = "SehTest";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowExA(0, "SehTest",
                                "SEH test: PASS (153)",
                                WS_OVERLAPPEDWINDOW, 200, 150, 420,
                                160, 0, 0, instance, 0);
    if (!hwnd) return 9;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageA(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}
