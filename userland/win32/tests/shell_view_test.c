// Shell view test: IShellFolder::CreateViewObject -> IShellView
// backed by a SysListView32 populated from a real folder, plus
// IShellFolder::SetNameOf rename through the VFS and a minimal
// IShellBrowser (IOleWindow::GetWindow) supplied by the test, the
// same shape Explorer itself provides. Checks are written to also
// pass on real Windows. Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

typedef long HRESULT;
typedef struct {
    unsigned int Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
} GUID;
#define S_OK ((HRESULT)0)
#define COINIT_APARTMENTTHREADED 0x2
#define INVALID_FILE_ATTRIBUTES ((DWORD)-1)

static const GUID IID_IUnknown = {0x00000000, 0x0000, 0x0000,
                                  {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_IShellFolder = {0x000214E6, 0x0000, 0x0000,
                                      {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_IShellView = {0x000214E3, 0x0000, 0x0000,
                                    {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};

__declspec(dllimport) HRESULT CoInitializeEx(void*, DWORD);
__declspec(dllimport) void CoUninitialize(void);
__declspec(dllimport) HRESULT SHGetDesktopFolder(void**);
__declspec(dllimport) void CoTaskMemFree(void*);
__declspec(dllimport) BOOL CreateDirectoryW(LPCWSTR, void*);
__declspec(dllimport) void* CreateFileW(LPCWSTR, DWORD, DWORD, void*,
                                       DWORD, DWORD, void*);
__declspec(dllimport) BOOL CloseHandle(void*);
__declspec(dllimport) DWORD GetFileAttributesW(LPCWSTR);
__declspec(dllimport) BOOL DeleteFileW(LPCWSTR);
__declspec(dllimport) BOOL RemoveDirectoryW(LPCWSTR);

typedef struct IShellFolder IShellFolder;
typedef struct {
    HRESULT (*QueryInterface)(IShellFolder*, const GUID*, void**);
    unsigned long (*AddRef)(IShellFolder*);
    unsigned long (*Release)(IShellFolder*);
    HRESULT (*ParseDisplayName)(IShellFolder*, HWND, void*, LPCWSTR,
                                unsigned long*, void**, unsigned long*);
    void* EnumObjects;
    HRESULT (*BindToObject)(IShellFolder*, const void*, void*,
                            const GUID*, void**);
    void* BindToStorage;
    void* CompareIDs;
    HRESULT (*CreateViewObject)(IShellFolder*, HWND, const GUID*,
                                void**);
    void* GetAttributesOf;
    void* GetUIObjectOf;
    void* GetDisplayNameOf;
    HRESULT (*SetNameOf)(IShellFolder*, HWND, const void*, LPCWSTR,
                         DWORD, void**);
} IShellFolderVtbl;
struct IShellFolder { IShellFolderVtbl* lpVtbl; };

typedef struct IShellView IShellView;
typedef struct { UINT ViewMode; UINT fFlags; } FOLDERSETTINGS;
typedef struct { long left, top, right, bottom; } RECT_;
typedef struct {
    HRESULT (*QueryInterface)(IShellView*, const GUID*, void**);
    unsigned long (*AddRef)(IShellView*);
    unsigned long (*Release)(IShellView*);
    HRESULT (*GetWindow)(IShellView*, HWND*);
    void* ContextSensitiveHelp;
    void* TranslateAccelerator;
    void* EnableModeless;
    HRESULT (*UIActivate)(IShellView*, UINT);
    HRESULT (*Refresh)(IShellView*);
    HRESULT (*CreateViewWindow)(IShellView*, IShellView*,
                                const FOLDERSETTINGS*, void*,
                                const RECT_*, HWND*);
    HRESULT (*DestroyViewWindow)(IShellView*);
    HRESULT (*GetCurrentInfo)(IShellView*, FOLDERSETTINGS*);
    void* AddPropertySheetPages;
    void* SaveViewState;
    HRESULT (*SelectItem)(IShellView*, const void*, UINT);
    void* GetItemObject;
} IShellViewVtbl;
struct IShellView { IShellViewVtbl* lpVtbl; };

// Minimal IShellBrowser: only IOleWindow::GetWindow (slot 3) is
// exercised by the view; the rest are placeholders.
typedef struct {
    void** lpVtbl;
    void* vtbl[20];
    HWND hwnd;
} FakeBrowser;
static HRESULT WINAPI browser_qi(void* self, const GUID* iid, void** out) {
    (void)self; (void)iid;
    if (!out) return (HRESULT)0x80004003L;
    *out = self;
    return S_OK;
}
static unsigned long WINAPI browser_addref(void* self) {
    (void)self;
    return 2;
}
static unsigned long WINAPI browser_release(void* self) {
    (void)self;
    return 1;
}
static HRESULT WINAPI browser_get_window(void* self, HWND* out) {
    if (!out) return (HRESULT)0x80004003L;
    *out = ((FakeBrowser*)self)->hwnd;
    return S_OK;
}

static int g_failures;
static int g_painted;
static void check(int ok) {
    if (!ok) ++g_failures;
}
static void make_file(const WCHAR* path) {
    void* h = CreateFileW(path, 0x40000000, 0, NULL, 2, 0x80, NULL);
    check(h != (void*)(long long)-1 && h != NULL);
    if (h && h != (void*)(long long)-1) CloseHandle(h);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        check(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED) == S_OK);
        CreateDirectoryW(L"C:\\Temp", NULL);
        CreateDirectoryW(L"C:\\Temp\\sagami_view_test", NULL);
        DeleteFileW(L"C:\\Temp\\sagami_view_test\\alpha.txt");
        DeleteFileW(L"C:\\Temp\\sagami_view_test\\beta.txt");
        DeleteFileW(L"C:\\Temp\\sagami_view_test\\gamma.txt");
        make_file(L"C:\\Temp\\sagami_view_test\\alpha.txt");
        make_file(L"C:\\Temp\\sagami_view_test\\beta.txt");

        IShellFolder* desktop = NULL;
        check(SHGetDesktopFolder((void**)&desktop) == S_OK && desktop);
        void* pidl = NULL;
        unsigned long eaten = 0;
        check(desktop->lpVtbl->ParseDisplayName(
                  desktop, hwnd, NULL,
                  L"C:\\Temp\\sagami_view_test", &eaten, &pidl,
                  NULL) == S_OK && pidl);
        IShellFolder* folder = NULL;
        check(desktop->lpVtbl->BindToObject(
                  desktop, pidl, NULL, &IID_IShellFolder,
                  (void**)&folder) == S_OK && folder);
        IShellView* view = NULL;
        check(folder->lpVtbl->CreateViewObject(
                  folder, hwnd, &IID_IShellView,
                  (void**)&view) == S_OK && view);
        FakeBrowser browser;
        for (unsigned i = 0; i < sizeof(browser); ++i)
            ((char*)&browser)[i] = 0;
        browser.vtbl[0] = (void*)browser_qi;
        browser.vtbl[1] = (void*)browser_addref;
        browser.vtbl[2] = (void*)browser_release;
        browser.vtbl[3] = (void*)browser_get_window;
        browser.lpVtbl = browser.vtbl;
        browser.hwnd = hwnd;
        FOLDERSETTINGS settings = {1, 0}; // FVM_DETAILS
        RECT_ rect = {8, 8, 632, 360};
        HWND view_hwnd = NULL;
        check(view->lpVtbl->CreateViewWindow(
                  view, NULL, &settings, &browser, &rect,
                  &view_hwnd) == S_OK && view_hwnd);
        // LVM_GETITEMCOUNT: alpha.txt + beta.txt.
        check(SendMessageA(view_hwnd, 0x1004, 0, 0) == 2);
        FOLDERSETTINGS current = {0, 0};
        check(view->lpVtbl->GetCurrentInfo(view, &current) == S_OK &&
              current.ViewMode == 1);
        check(view->lpVtbl->UIActivate(view, 2) == S_OK);

        // Rename beta.txt -> gamma.txt through SetNameOf, then the
        // refreshed view still shows two items and the file moved.
        void* beta_pidl = NULL;
        check(folder->lpVtbl->ParseDisplayName(
                  folder, hwnd, NULL, L"beta.txt", &eaten,
                  &beta_pidl, NULL) == S_OK && beta_pidl);
        void* new_pidl = NULL;
        check(folder->lpVtbl->SetNameOf(folder, hwnd, beta_pidl,
                                        L"gamma.txt", 0,
                                        &new_pidl) == S_OK &&
              new_pidl);
        check(GetFileAttributesW(
                  L"C:\\Temp\\sagami_view_test\\gamma.txt") !=
              INVALID_FILE_ATTRIBUTES);
        check(GetFileAttributesW(
                  L"C:\\Temp\\sagami_view_test\\beta.txt") ==
              INVALID_FILE_ATTRIBUTES);
        check(view->lpVtbl->Refresh(view) == S_OK);
        check(SendMessageA(view_hwnd, 0x1004, 0, 0) == 2);
        // SVSI_SELECT|SVSI_DESELECTOTHERS|SVSI_ENSUREVISIBLE
        check(view->lpVtbl->SelectItem(view, new_pidl, 0x1 | 0x4 |
                                       0x8) == S_OK);
        check(SendMessageA(view_hwnd, 0x1032, 0, 0) == 1);
        check(view->lpVtbl->DestroyViewWindow(view) == S_OK);
        view->lpVtbl->Release(view);
        folder->lpVtbl->Release(folder);
        desktop->lpVtbl->Release(desktop);
        CoTaskMemFree(pidl);
        CoTaskMemFree(beta_pidl);
        CoTaskMemFree(new_pidl);
        DeleteFileW(L"C:\\Temp\\sagami_view_test\\alpha.txt");
        DeleteFileW(L"C:\\Temp\\sagami_view_test\\gamma.txt");
        RemoveDirectoryW(L"C:\\Temp\\sagami_view_test");
        CoUninitialize();
        (void)IID_IUnknown;
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        const char* status = g_failures
                                 ? "FAIL: shell view check failed"
                                 : "PASS: IShellView list + rename";
        TextOutA(hdc, 8, 380, status, test_len(status));
        EndPaint(hwnd, &ps);
        g_painted = 1;
        return 0;
    }
    case WM_DESTROY:
        PostQuitMessage(g_painted && !g_failures ? 0 : 2);
        return 0;
    default:
        return DefWindowProcA(hwnd, msg, wParam, lParam);
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrev, LPSTR cmdLine,
                   int cmdShow) {
    (void)hPrev;
    (void)cmdLine;
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestView",
                                 "Shell view", 656, 430);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
