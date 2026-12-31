// Shell / COM compatibility test.
// Exercises the ole32 + shell32 + advapi32 + shlwapi surface that a
// shell program needs first: CoInitializeEx apartment rules,
// CoCreateInstance (registered CLSID_ShellDesktop and an
// unregistered class), IShellFolder::ParseDisplayName /
// EnumObjects through the real vtable, known folders, PIDL
// round-trips, SHGetFileInfoW, registry create/set/query/delete,
// path helpers, CommandLineToArgvW, and honest ShellExecuteExW
// failure for a missing file.
//
// Every PASS/FAIL check is written to also pass on real Windows.
// Behaviour that intentionally differs for now (no common
// controls, no process launch) is shown as an "info:" line and is
// not counted. Exit code: 0 = PASS, 1 = setup failure,
// 2 = closed before passing / checks failed.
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
#define REGDB_E_CLASSNOTREG ((HRESULT)0x80040154L)
#define COINIT_APARTMENTTHREADED 0x2
#define CLSCTX_INPROC_SERVER 0x1
#define KF_FLAG_CREATE 0x00008000
#define CSIDL_DESKTOPDIRECTORY 0x0010
#define CSIDL_FLAG_CREATE 0x8000
#define SHGFI_DISPLAYNAME 0x00000200
#define SHGFI_TYPENAME 0x00000400
#define SHGFI_ATTRIBUTES 0x00000800
#define SHGFI_USEFILEATTRIBUTES 0x00000010
#define SFGAO_FOLDER 0x20000000L
#define FILE_ATTRIBUTE_NORMAL 0x80
#define FILE_ATTRIBUTE_DIRECTORY 0x10
#define SHCONTF_FOLDERS 0x0020
#define SHCONTF_NONFOLDERS 0x0040
#define SEE_MASK_FLAG_NO_UI 0x00000400
#define REG_SZ 1
#define REG_DWORD 4
#define KEY_ALL_ACCESS 0xF003F
#define HKEY_CURRENT_USER ((void*)(long long)0xFFFFFFFF80000001LL)
#define HKEY_LOCAL_MACHINE ((void*)(long long)0xFFFFFFFF80000002LL)

static const GUID IID_IUnknown = {0x00000000, 0x0000, 0x0000,
                                  {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID IID_IShellFolder = {0x000214E6, 0x0000, 0x0000,
                                      {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID CLSID_ShellDesktop = {0x00021400, 0x0000, 0x0000,
                                        {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
static const GUID CLSID_Unregistered = {0x12345678, 0x1234, 0x5678,
                                        {0x9A, 0xBC, 0xDE, 0xF0,
                                         0x12, 0x34, 0x56, 0x78}};
static const GUID FOLDERID_Desktop = {0xB4BFCC3A, 0xDB2C, 0x424C,
                                      {0xB0, 0x29, 0x7F, 0xE9,
                                       0x9A, 0x87, 0xC6, 0x41}};

typedef struct IUnknown IUnknown;
typedef struct {
    HRESULT (*QueryInterface)(IUnknown*, const GUID*, void**);
    unsigned long (*AddRef)(IUnknown*);
    unsigned long (*Release)(IUnknown*);
} IUnknownVtbl;
struct IUnknown {
    IUnknownVtbl* lpVtbl;
};

typedef struct IShellFolder IShellFolder;
typedef struct {
    HRESULT (*QueryInterface)(IShellFolder*, const GUID*, void**);
    unsigned long (*AddRef)(IShellFolder*);
    unsigned long (*Release)(IShellFolder*);
    HRESULT (*ParseDisplayName)(IShellFolder*, HWND, void*, LPCWSTR,
                                unsigned long*, void**, unsigned long*);
    HRESULT (*EnumObjects)(IShellFolder*, HWND, unsigned long, void**);
    void* BindToObject;
    void* BindToStorage;
    void* CompareIDs;
    void* CreateViewObject;
    void* GetAttributesOf;
    void* GetUIObjectOf;
    void* GetDisplayNameOf;
    void* SetNameOf;
} IShellFolderVtbl;
struct IShellFolder {
    IShellFolderVtbl* lpVtbl;
};

typedef struct IEnumIDList IEnumIDList;
typedef struct {
    HRESULT (*QueryInterface)(IEnumIDList*, const GUID*, void**);
    unsigned long (*AddRef)(IEnumIDList*);
    unsigned long (*Release)(IEnumIDList*);
    HRESULT (*Next)(IEnumIDList*, unsigned long, void**,
                    unsigned long*);
    HRESULT (*Skip)(IEnumIDList*, unsigned long);
    HRESULT (*Reset)(IEnumIDList*);
    HRESULT (*Clone)(IEnumIDList*, void**);
} IEnumIDListVtbl;
struct IEnumIDList {
    IEnumIDListVtbl* lpVtbl;
};

typedef struct {
    void* hIcon;
    int iIcon;
    DWORD dwAttributes;
    WCHAR szDisplayName[260];
    WCHAR szTypeName[80];
} SHFILEINFOW;
_Static_assert(sizeof(SHFILEINFOW) == 696, "SHFILEINFOW size");

typedef struct {
    DWORD cbSize;
    unsigned long fMask;
    HWND hwnd;
    LPCWSTR lpVerb;
    LPCWSTR lpFile;
    LPCWSTR lpParameters;
    LPCWSTR lpDirectory;
    int nShow;
    void* hInstApp;
    void* lpIDList;
    LPCWSTR lpClass;
    void* hkeyClass;
    DWORD dwHotKey;
    void* hIcon;
    void* hProcess;
} SHELLEXECUTEINFOW;
_Static_assert(sizeof(SHELLEXECUTEINFOW) == 112,
               "SHELLEXECUTEINFOW size");

typedef struct {
    DWORD dwSize;
    DWORD dwICC;
} INITCOMMONCONTROLSEX;

__declspec(dllimport) HRESULT CoInitializeEx(void*, DWORD);
__declspec(dllimport) void CoUninitialize(void);
__declspec(dllimport) HRESULT CoCreateInstance(const GUID*, void*, DWORD,
                                               const GUID*, void**);
__declspec(dllimport) void* CoTaskMemAlloc(unsigned long long);
__declspec(dllimport) void CoTaskMemFree(void*);
__declspec(dllimport) int StringFromGUID2(const GUID*, LPWSTR, int);
__declspec(dllimport) HRESULT CLSIDFromString(LPCWSTR, GUID*);
__declspec(dllimport) HRESULT SHGetKnownFolderPath(const GUID*, DWORD,
                                                   void*, LPWSTR*);
__declspec(dllimport) HRESULT SHGetFolderPathW(HWND, int, void*, DWORD,
                                               LPWSTR);
__declspec(dllimport) unsigned long long SHGetFileInfoW(
    LPCWSTR, DWORD, SHFILEINFOW*, UINT, UINT);
__declspec(dllimport) BOOL ShellExecuteExW(SHELLEXECUTEINFOW*);
__declspec(dllimport) void* ILCreateFromPathW(LPCWSTR);
__declspec(dllimport) void ILFree(void*);
__declspec(dllimport) BOOL SHGetPathFromIDListW(const void*, LPWSTR);
__declspec(dllimport) LPWSTR* CommandLineToArgvW(LPCWSTR, int*);
__declspec(dllimport) long RegOpenKeyExW(void*, LPCWSTR, DWORD, DWORD,
                                         void**);
__declspec(dllimport) long RegCreateKeyExW(void*, LPCWSTR, DWORD, LPWSTR,
                                           DWORD, DWORD, void*, void**,
                                           DWORD*);
__declspec(dllimport) long RegQueryValueExW(void*, LPCWSTR, DWORD*, DWORD*,
                                            unsigned char*, DWORD*);
__declspec(dllimport) long RegSetValueExW(void*, LPCWSTR, DWORD, DWORD,
                                          const unsigned char*, DWORD);
__declspec(dllimport) long RegDeleteValueW(void*, LPCWSTR);
__declspec(dllimport) long RegDeleteKeyW(void*, LPCWSTR);
__declspec(dllimport) long RegCloseKey(void*);
__declspec(dllimport) long RegNotifyChangeKeyValue(void*, BOOL, DWORD,
                                                    void*, BOOL);
__declspec(dllimport) void* CreateEventW(void*, BOOL, BOOL, LPCWSTR);
__declspec(dllimport) BOOL ResetEvent(void*);
__declspec(dllimport) void* CreateThreadpoolWait(void*, void*, void*);
__declspec(dllimport) void SetThreadpoolWait(void*, void*, void*);
__declspec(dllimport) void CloseThreadpoolWait(void*);
__declspec(dllimport) BOOL SetEvent(void*);
static void* g_tp_done_event;
static int g_tp_wait_calls;
static void tp_wait_callback(void* instance, void* context, void* wait,
                             DWORD result) {
    (void)instance; (void)context; (void)wait;
    if (result == 0) ++g_tp_wait_calls;
    if (g_tp_done_event) SetEvent(g_tp_done_event);
}
__declspec(dllimport) BOOL PathFileExistsW(LPCWSTR);
__declspec(dllimport) BOOL PathIsDirectoryW(LPCWSTR);
__declspec(dllimport) LPWSTR PathCombineW(LPWSTR, LPCWSTR, LPCWSTR);
__declspec(dllimport) BOOL InitCommonControlsEx(
    const INITCOMMONCONTROLSEX*);
__declspec(dllimport) void* CreateEventA(void*, BOOL, BOOL, LPCSTR);
__declspec(dllimport) BOOL SetEvent(void*);
__declspec(dllimport) DWORD WaitForSingleObject(void*, DWORD);
__declspec(dllimport) BOOL CloseHandle(void*);
__declspec(dllimport) DWORD GetLogicalDrives(void);
__declspec(dllimport) void* LocalFree(void*);

#define MAX_LINES 40
static char g_lines[MAX_LINES][96];
static int g_line_count;
static int g_failures;
static int g_painted;

static void add_line(const char* text) {
    if (g_line_count >= MAX_LINES) return;
    int i = 0;
    while (text[i] && i < 95) {
        g_lines[g_line_count][i] = text[i];
        ++i;
    }
    g_lines[g_line_count][i] = '\0';
    ++g_line_count;
}
static void check(int ok, const char* name) {
    char buf[96];
    int i = 0;
    const char* prefix = ok ? "ok: " : "FAIL: ";
    while (prefix[i]) {
        buf[i] = prefix[i];
        ++i;
    }
    int j = 0;
    while (name[j] && i < 95) buf[i++] = name[j++];
    buf[i] = '\0';
    add_line(buf);
    if (!ok) ++g_failures;
}
static int wide_len(const WCHAR* s) {
    int n = 0;
    while (s && s[n]) ++n;
    return n;
}
static int wide_equal_ci(const WCHAR* a, const WCHAR* b) {
    int i = 0;
    while (a[i] && b[i]) {
        WCHAR ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (WCHAR)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (WCHAR)(cb + 32);
        if (ca != cb) return 0;
        ++i;
    }
    return a[i] == b[i];
}
static int wide_contains(const WCHAR* text, const char* needle) {
    int nlen = test_len(needle);
    for (int i = 0; text[i]; ++i) {
        int j = 0;
        while (j < nlen && text[i + j] == (WCHAR)needle[j]) ++j;
        if (j == nlen) return 1;
    }
    return 0;
}
static int guid_equal(const GUID* a, const GUID* b) {
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 ||
        a->Data3 != b->Data3)
        return 0;
    for (int i = 0; i < 8; ++i)
        if (a->Data4[i] != b->Data4[i]) return 0;
    return 1;
}

static void run_checks(void) {
    // Apartment rules: first S_OK, nested same-mode S_FALSE.
    check(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED) == S_OK,
          "CoInitializeEx first call S_OK");
    check(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED) == S_FALSE,
          "CoInitializeEx nested call S_FALSE");
    CoUninitialize();

    // CoTaskMem round-trip.
    unsigned char* block = (unsigned char*)CoTaskMemAlloc(64);
    int block_ok = block != NULL;
    if (block) {
        block[0] = 0x5A;
        block[63] = 0xA5;
        block_ok = block[0] == 0x5A && block[63] == 0xA5;
        CoTaskMemFree(block);
    }
    check(block_ok, "CoTaskMemAlloc/Free");

    // GUID text conversion (39 chars including the NUL).
    WCHAR guid_text[64];
    int guid_chars = StringFromGUID2(&IID_IUnknown, guid_text, 64);
    check(guid_chars == 39 && guid_text[0] == '{',
          "StringFromGUID2 length 39");
    GUID parsed;
    check(CLSIDFromString((LPCWSTR)L"{00021400-0000-0000-C000-"
                                   L"000000000046}",
                          &parsed) == S_OK &&
              guid_equal(&parsed, &CLSID_ShellDesktop),
          "CLSIDFromString ShellDesktop");

    // Unregistered class: exact HRESULT, NULL out pointer.
    void* object = (void*)1;
    HRESULT hr = CoCreateInstance(&CLSID_Unregistered, NULL,
                                  CLSCTX_INPROC_SERVER, &IID_IUnknown,
                                  &object);
    check(hr == REGDB_E_CLASSNOTREG && object == NULL,
          "CoCreateInstance unregistered REGDB_E_CLASSNOTREG");

    // Registered class: the shell desktop folder.
    IShellFolder* folder = NULL;
    hr = CoCreateInstance(&CLSID_ShellDesktop, NULL,
                          CLSCTX_INPROC_SERVER, &IID_IShellFolder,
                          (void**)&folder);
    check(hr == S_OK && folder != NULL,
          "CoCreateInstance ShellDesktop IShellFolder");
    WCHAR desktop[260];
    desktop[0] = 0;
    if (folder) {
        IUnknown* unknown = NULL;
        check(folder->lpVtbl->QueryInterface(folder, &IID_IUnknown,
                                             (void**)&unknown) ==
                      S_OK &&
                  unknown != NULL,
              "IShellFolder QueryInterface IUnknown");
        if (unknown) {
            unsigned long after_add = unknown->lpVtbl->AddRef(unknown);
            unsigned long after_release =
                unknown->lpVtbl->Release(unknown);
            check(after_add == after_release + 1,
                  "AddRef/Release counts move together");
            unknown->lpVtbl->Release(unknown);
        }
    }

    // Known folder + legacy CSIDL path agree on the desktop.
    LPWSTR known = NULL;
    hr = SHGetKnownFolderPath(&FOLDERID_Desktop, KF_FLAG_CREATE, NULL,
                              &known);
    check(hr == S_OK && known && wide_contains(known, "Desktop"),
          "SHGetKnownFolderPath Desktop");
    if (known) {
        int i = 0;
        while (known[i] && i < 259) {
            desktop[i] = known[i];
            ++i;
        }
        desktop[i] = 0;
        CoTaskMemFree(known);
    }
    WCHAR csidl_path[260];
    hr = SHGetFolderPathW(NULL,
                          CSIDL_DESKTOPDIRECTORY | CSIDL_FLAG_CREATE,
                          NULL, 0, csidl_path);
    check(hr == S_OK && wide_len(csidl_path) > 0,
          "SHGetFolderPathW desktop directory");

    // PIDL round-trip through the desktop path.
    void* pidl = ILCreateFromPathW(desktop);
    WCHAR round_trip[260];
    check(pidl != NULL && SHGetPathFromIDListW(pidl, round_trip) &&
              wide_equal_ci(round_trip, desktop),
          "ILCreateFromPathW + SHGetPathFromIDListW");
    if (pidl) ILFree(pidl);

    // ParseDisplayName + EnumObjects through the vtable.
    if (folder) {
        void* parsed_pidl = NULL;
        unsigned long eaten = 0;
        unsigned long attributes = SFGAO_FOLDER;
        hr = folder->lpVtbl->ParseDisplayName(
            folder, NULL, NULL, desktop, &eaten, &parsed_pidl,
            &attributes);
        check(hr == S_OK && parsed_pidl != NULL,
              "IShellFolder::ParseDisplayName desktop");
        if (parsed_pidl) ILFree(parsed_pidl);
        IEnumIDList* enumerator = NULL;
        hr = folder->lpVtbl->EnumObjects(
            folder, NULL, SHCONTF_FOLDERS | SHCONTF_NONFOLDERS,
            (void**)&enumerator);
        check(hr == S_OK && enumerator != NULL,
              "IShellFolder::EnumObjects");
        if (enumerator) {
            void* child = NULL;
            unsigned long fetched = 0;
            HRESULT next_hr =
                enumerator->lpVtbl->Next(enumerator, 1, &child,
                                         &fetched);
            check((next_hr == S_OK && fetched == 1 && child) ||
                      (next_hr == S_FALSE && fetched == 0),
                  "IEnumIDList::Next S_OK or S_FALSE");
            if (child) ILFree(child);
            enumerator->lpVtbl->Release(enumerator);
        }
        folder->lpVtbl->Release(folder);
    }

    // SHGetFileInfoW: real folder, missing file, attribute-only.
    SHFILEINFOW info;
    unsigned long long got = SHGetFileInfoW(
        desktop, 0, &info, sizeof(info),
        SHGFI_DISPLAYNAME | SHGFI_TYPENAME | SHGFI_ATTRIBUTES);
    check(got != 0 && wide_len(info.szDisplayName) > 0 &&
              (info.dwAttributes & SFGAO_FOLDER) != 0,
          "SHGetFileInfoW desktop folder");
    got = SHGetFileInfoW((LPCWSTR)L"C:\\__sagami_no_such_dir__\\x.txt",
                         0, &info, sizeof(info), SHGFI_DISPLAYNAME);
    check(got == 0, "SHGetFileInfoW missing file returns 0");
    got = SHGetFileInfoW((LPCWSTR)L"C:\\probe.txt",
                         FILE_ATTRIBUTE_NORMAL, &info, sizeof(info),
                         SHGFI_DISPLAYNAME | SHGFI_USEFILEATTRIBUTES);
    check(got != 0 && wide_equal_ci(info.szDisplayName,
                                    (LPCWSTR)L"probe.txt"),
          "SHGetFileInfoW USEFILEATTRIBUTES");

    // Registry: create, set, query, delete; seeded keys readable.
    void* key = NULL;
    DWORD disposition = 0;
    long status = RegCreateKeyExW(
        HKEY_CURRENT_USER, (LPCWSTR)L"Software\\SagamiShellTest", 0,
        NULL, 0, KEY_ALL_ACCESS, NULL, &key, &disposition);
    check(status == 0 && key != NULL, "RegCreateKeyExW");
    if (key) {
        DWORD number = 42;
        check(RegSetValueExW(key, (LPCWSTR)L"Number", 0, REG_DWORD,
                             (const unsigned char*)&number,
                             sizeof(number)) == 0,
              "RegSetValueExW DWORD");
        DWORD read_back = 0;
        DWORD type = 0;
        DWORD size = sizeof(read_back);
        check(RegQueryValueExW(key, (LPCWSTR)L"Number", NULL, &type,
                               (unsigned char*)&read_back, &size) ==
                      0 &&
                  type == REG_DWORD && read_back == 42,
              "RegQueryValueExW DWORD round-trip");
        const WCHAR* text = (const WCHAR*)L"shell";
        check(RegSetValueExW(key, (LPCWSTR)L"Text", 0, REG_SZ,
                             (const unsigned char*)text, 12) == 0,
              "RegSetValueExW REG_SZ");
        WCHAR text_back[16];
        size = sizeof(text_back);
        check(RegQueryValueExW(key, (LPCWSTR)L"Text", NULL, &type,
                               (unsigned char*)text_back, &size) ==
                      0 &&
                  type == REG_SZ &&
                  wide_equal_ci(text_back, (LPCWSTR)L"shell"),
              "RegQueryValueExW REG_SZ round-trip");
        // RegNotifyChangeKeyValue (async, one-shot) + threadpool
        // wait: the pattern Explorer uses for its Search key.
        void* change_event = CreateEventW(NULL, TRUE, FALSE, NULL);
        check(change_event != NULL, "CreateEventW");
        check(RegNotifyChangeKeyValue(
                  key, FALSE, 0x10000005 /* LAST_SET|THREAD_AGNOSTIC */,
                  change_event, TRUE) == 0,
              "RegNotifyChangeKeyValue registers");
        DWORD changed = 43;
        RegSetValueExW(key, (LPCWSTR)L"Number", 0, REG_DWORD,
                       (const unsigned char*)&changed,
                       sizeof(changed));
        check(WaitForSingleObject(change_event, 2000) == 0,
              "registry change signals the event");
        ResetEvent(change_event);
        RegSetValueExW(key, (LPCWSTR)L"Number", 0, REG_DWORD,
                       (const unsigned char*)&number,
                       sizeof(number));
        check(WaitForSingleObject(change_event, 0) == 258,
              "registry notification is one-shot");
        g_tp_done_event = CreateEventW(NULL, TRUE, FALSE, NULL);
        void* tp_wait =
            CreateThreadpoolWait((void*)tp_wait_callback, NULL, NULL);
        check(tp_wait != NULL, "CreateThreadpoolWait");
        if (tp_wait) {
            SetThreadpoolWait(tp_wait, change_event, NULL);
            SetEvent(change_event);
            check(WaitForSingleObject(g_tp_done_event, 2000) == 0 &&
                      g_tp_wait_calls == 1,
                  "threadpool wait callback runs");
            CloseThreadpoolWait(tp_wait);
        }
        if (g_tp_done_event) CloseHandle(g_tp_done_event);
        if (change_event) CloseHandle(change_event);
        RegDeleteValueW(key, (LPCWSTR)L"Number");
        RegDeleteValueW(key, (LPCWSTR)L"Text");
        RegCloseKey(key);
        check(RegDeleteKeyW(HKEY_CURRENT_USER,
                            (LPCWSTR)L"Software\\SagamiShellTest") == 0,
              "RegDeleteKeyW cleanup");
    }
    void* version_key = NULL;
    status = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        (LPCWSTR)L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0,
        KEY_ALL_ACCESS, &version_key);
    int product_ok = 0;
    if (status == 0 && version_key) {
        WCHAR product[128];
        DWORD type = 0;
        DWORD size = sizeof(product);
        product_ok =
            RegQueryValueExW(version_key, (LPCWSTR)L"ProductName", NULL,
                             &type, (unsigned char*)product, &size) ==
                0 &&
            type == REG_SZ && wide_len(product) > 0;
        RegCloseKey(version_key);
    }
    check(product_ok, "RegQueryValueExW ProductName");

    // Path helpers + drive model.
    WCHAR combined[260];
    check(PathCombineW(combined, desktop,
                       (LPCWSTR)L"probe.txt") != NULL &&
              wide_contains(combined, "probe.txt"),
          "PathCombineW");
    check(PathFileExistsW(desktop) && PathIsDirectoryW(desktop) != 0,
          "PathFileExistsW / PathIsDirectoryW desktop");
    check((GetLogicalDrives() & (1u << 2)) != 0,
          "GetLogicalDrives has C:");

    // CommandLineToArgvW quoting.
    int arg_count = 0;
    LPWSTR* argv = CommandLineToArgvW(
        (LPCWSTR)L"prog \"a b\" c", &arg_count);
    check(argv != NULL && arg_count == 3 &&
              wide_equal_ci(argv[1], (LPCWSTR)L"a b"),
          "CommandLineToArgvW quoted argument");
    if (argv) LocalFree(argv);

    // Event basics (kernel32).
    void* event = CreateEventA(NULL, TRUE, FALSE, NULL);
    check(event != NULL && SetEvent(event) &&
              WaitForSingleObject(event, 0) == 0,
          "CreateEventA / SetEvent / WaitForSingleObject");
    if (event) CloseHandle(event);

    // ShellExecuteExW on a missing file fails, with the Windows
    // error code, and launches nothing.
    SHELLEXECUTEINFOW execute;
    for (unsigned int i = 0; i < sizeof(execute); ++i)
        ((unsigned char*)&execute)[i] = 0;
    execute.cbSize = sizeof(execute);
    execute.fMask = SEE_MASK_FLAG_NO_UI;
    execute.lpVerb = (LPCWSTR)L"open";
    execute.lpFile =
        (LPCWSTR)L"C:\\__sagami_no_such_dir__\\missing.exe";
    execute.nShow = SW_SHOW;
    SetLastError(0);
    BOOL executed = ShellExecuteExW(&execute);
    check(!executed && GetLastError() == 2 &&
              execute.hProcess == NULL,
          "ShellExecuteExW missing file ERROR_FILE_NOT_FOUND");

    // Intentional differences, shown but not counted.
    INITCOMMONCONTROLSEX controls;
    controls.dwSize = sizeof(controls);
    controls.dwICC = 0x00004000; // ICC_LISTVIEW_CLASSES
    add_line(InitCommonControlsEx(&controls)
                 ? "info: InitCommonControlsEx succeeded"
                 : "info: InitCommonControlsEx failed (no list-view "
                   "class yet)");

    CoUninitialize();
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            EndPaint(hwnd, &ps);
            return 0;
        }
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(32, 64, 128));
        const char* title = "Shell / COM compatibility";
        TextOutA(hdc, 24, 16, title, test_len(title));
        SetTextColor(hdc, g_failures ? RGB(180, 0, 0) : RGB(0, 120, 0));
        const char* status = g_failures ? "FAIL: see lines below"
                                        : "PASS: all shell checks";
        TextOutA(hdc, 24, 40, status, test_len(status));
        SetTextColor(hdc, RGB(0, 0, 0));
        for (int i = 0; i < g_line_count; ++i) {
            TextOutA(hdc, 24, 68 + i * 18, g_lines[i],
                     test_len(g_lines[i]));
        }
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
    run_checks();
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestShell",
                                 "Shell / COM compatibility", 640,
                                 68 + MAX_LINES * 18 + 32);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
