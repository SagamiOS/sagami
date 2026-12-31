// WinUI / WinRT activation + SDDL test.
// Checks the combase activation foundation (RoInitialize apartment
// rules, honest REGDB_E_CLASSNOTREG for unregistered XAML class
// names, never S_OK with a NULL object) and SDDL conversion
// (ConvertStringSecurityDescriptorToSecurityDescriptorW,
// ConvertSidToStringSidW / ConvertStringSidToSidW round-trip).
// Checks are written to also pass on real Windows; where Windows
// would activate a real system XAML class, success with a
// non-NULL object is accepted too. Exit: 0 PASS, 1 setup, 2 fail.
#include "test_ext.h"

typedef long HRESULT;
typedef struct {
    unsigned int Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
} GUID;

#define S_OK ((HRESULT)0)
#define S_FALSE ((HRESULT)1)
#define E_POINTER ((HRESULT)0x80004003L)
#define E_INVALIDARG ((HRESULT)0x80070057L)
#define REGDB_E_CLASSNOTREG ((HRESULT)0x80040154L)
#define CO_E_NOTINITIALIZED ((HRESULT)0x800401F0L)
#define RPC_E_CHANGED_MODE ((HRESULT)0x80010106L)
#define RO_INIT_SINGLETHREADED 0
#define RO_INIT_MULTITHREADED 1

__declspec(dllimport) HRESULT RoInitialize(int);
__declspec(dllimport) void RoUninitialize(void);
__declspec(dllimport) HRESULT RoActivateInstance(void*, void**);
__declspec(dllimport) HRESULT RoGetActivationFactory(void*, const GUID*,
                                                    void**);
__declspec(dllimport) HRESULT WindowsCreateString(const WCHAR*, UINT,
                                                  void**);
__declspec(dllimport) HRESULT WindowsDeleteString(void*);
__declspec(dllimport) UINT WindowsGetStringLen(void*);
__declspec(dllimport) BOOL
ConvertStringSecurityDescriptorToSecurityDescriptorW(const WCHAR*,
                                                     DWORD, void**,
                                                     DWORD*);
__declspec(dllimport) BOOL ConvertSidToStringSidW(const void*, WCHAR**);
__declspec(dllimport) BOOL ConvertStringSidToSidW(const WCHAR*, void**);
__declspec(dllimport) BOOL GetSecurityDescriptorDacl(const void*, BOOL*,
                                                     void**, BOOL*);

static const GUID IID_IActivationFactory = {
    0x00000035, 0x0000, 0x0000,
    {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

static int failures;
static char report[4096];
static int report_len;

static void report_line(const char* text) {
    for (int i = 0; text[i] && report_len < 4000; ++i)
        report[report_len++] = text[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
}
static void check(int ok, const char* name) {
    report_line(ok ? "PASS: " : "FAIL: ");
    // Append the name after the prefix just written.
    report_len -= 1;
    for (int i = 0; name[i] && report_len < 4000; ++i)
        report[report_len++] = name[i];
    report[report_len++] = '\n';
    report[report_len] = 0;
    if (!ok) ++failures;
}
static int wlen(const WCHAR* s) {
    int n = 0;
    while (s[n]) ++n;
    return n;
}
static int weq(const WCHAR* a, const WCHAR* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
static void* make_hstring(const WCHAR* text) {
    void* string = NULL;
    if (WindowsCreateString(text, (UINT)wlen(text), &string) != S_OK)
        return NULL;
    return string;
}
// Activation must be honest: S_OK with an object, or a failure
// HRESULT with NULL. S_OK + NULL is the fake-success failure mode.
static int activation_honest(HRESULT hr, void* object) {
    if (hr == S_OK) return object != NULL;
    return object == NULL &&
           (hr == REGDB_E_CLASSNOTREG || hr == CO_E_NOTINITIALIZED);
}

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
    // Activation before RoInitialize must say so.
    void* class_id = make_hstring(
        L"Windows.UI.Xaml.Hosting.DesktopWindowXamlSource");
    void* object = (void*)1;
    HRESULT hr = RoActivateInstance(class_id, &object);
    check(activation_honest(hr, object) &&
              (hr != CO_E_NOTINITIALIZED || object == NULL),
          "activation before init is honest");
    check(RoActivateInstance(class_id, NULL) == E_POINTER,
          "activation NULL out is E_POINTER");
    check(RoInitialize(99) == E_INVALIDARG,
          "RoInitialize bad type is E_INVALIDARG");
    check(RoInitialize(RO_INIT_SINGLETHREADED) == S_OK,
          "RoInitialize STA");
    check(RoInitialize(RO_INIT_SINGLETHREADED) == S_FALSE,
          "RoInitialize STA again is S_FALSE");
    check(RoInitialize(RO_INIT_MULTITHREADED) == RPC_E_CHANGED_MODE,
          "RoInitialize MTA switch is RPC_E_CHANGED_MODE");

    object = (void*)1;
    hr = RoActivateInstance(class_id, &object);
    check(activation_honest(hr, object),
          "DesktopWindowXamlSource activation is honest");
    void* factory = (void*)1;
    hr = RoGetActivationFactory(class_id, &IID_IActivationFactory,
                                &factory);
    check(activation_honest(hr, factory),
          "DesktopWindowXamlSource factory is honest");
    void* winui3 = make_hstring(
        L"Microsoft.UI.Xaml.Hosting.DesktopWindowXamlSource");
    object = (void*)1;
    hr = RoActivateInstance(winui3, &object);
    check(activation_honest(hr, object),
          "WinUI 3 activation is honest");
    check(WindowsGetStringLen(class_id) == 47, "HSTRING length");
    WindowsDeleteString(class_id);
    WindowsDeleteString(winui3);
    RoUninitialize();
    RoUninitialize();

    // SDDL: the shape Explorer uses for its data directory.
    void* sd = NULL;
    DWORD sd_size = 0;
    BOOL ok = ConvertStringSecurityDescriptorToSecurityDescriptorW(
        L"D:(A;CIOI;KA;;;SY)(A;CIOI;KA;;;BA)", 1, &sd, &sd_size);
    check(ok && sd != NULL && sd_size >= 20, "SDDL DACL converts");
    if (ok && sd) {
        BOOL present = FALSE, defaulted = TRUE;
        void* dacl = NULL;
        check(GetSecurityDescriptorDacl(sd, &present, &dacl,
                                        &defaulted) &&
                  present && dacl != NULL,
              "SDDL DACL present");
        // ACL header: revision, sbz1, size, ace count.
        const unsigned char* acl = (const unsigned char*)dacl;
        check(acl && acl[0] == 2 && acl[4] == 2 && acl[5] == 0,
              "SDDL DACL has two ACEs");
    }
    void* bad = (void*)1;
    check(!ConvertStringSecurityDescriptorToSecurityDescriptorW(
              L"D:(A;CIOI;ZZ;;;SY)", 1, &bad, NULL) &&
              bad == NULL,
          "SDDL unknown rights fails honestly");

    // SID string round-trip.
    void* sid = NULL;
    check(ConvertStringSidToSidW(L"S-1-5-32-544", &sid) &&
              sid != NULL,
          "ConvertStringSidToSidW");
    WCHAR* sid_text = NULL;
    check(sid && ConvertSidToStringSidW(sid, &sid_text) &&
              sid_text && weq(sid_text, L"S-1-5-32-544"),
          "ConvertSidToStringSidW round-trip");
    void* bad_sid = (void*)1;
    check(!ConvertStringSidToSidW(L"not-a-sid", &bad_sid) &&
              bad_sid == NULL,
          "ConvertStringSidToSidW rejects garbage");

    HWND hwnd = test_create_main(hInstance, WndProc, "WinUITest",
                                 "WinUI activation test", 640, 480);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    return test_message_loop();
}
