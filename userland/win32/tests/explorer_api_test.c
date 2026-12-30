// Explorer bring-up API test: the kernel32/user32/gdi32/shell32
// surface a shell binary imports first (module handles, system
// info, heap, interlocked/SRW/InitOnce/FLS, wide file APIs, file
// mapping, window enumeration, registered messages, scroll info,
// DIB sections, clip regions, SHAlloc, shlwapi strings, image
// lists). Checks are written to also pass on real Windows;
// intentionally different behaviour is an "info:" line.
// Exit code: 0 = PASS, 2 = checks failed.
#include "test_ext.h"

typedef long LONG;
typedef long long LONGLONG;
typedef struct {
    unsigned short wProcessorArchitecture;
    unsigned short wReserved;
    unsigned int dwPageSize;
    void* lpMinimumApplicationAddress;
    void* lpMaximumApplicationAddress;
    ULONG_PTR dwActiveProcessorMask;
    unsigned int dwNumberOfProcessors;
    unsigned int dwProcessorType;
    unsigned int dwAllocationGranularity;
    unsigned short wProcessorLevel;
    unsigned short wProcessorRevision;
} SYSTEM_INFO;
typedef struct {
    void* BaseAddress;
    void* AllocationBase;
    unsigned int AllocationProtect;
    unsigned short PartitionId;
    unsigned short Reserved;
    unsigned long long RegionSize;
    unsigned int State;
    unsigned int Protect;
    unsigned int Type;
} MEMORY_BASIC_INFORMATION;
typedef struct {
    unsigned int dwLowDateTime;
    unsigned int dwHighDateTime;
} FILETIME;
typedef struct {
    unsigned int dwFileAttributes;
    FILETIME ftCreationTime, ftLastAccessTime, ftLastWriteTime;
    unsigned int nFileSizeHigh, nFileSizeLow;
    unsigned int dwReserved0, dwReserved1;
    WCHAR cFileName[260];
    WCHAR cAlternateFileName[14];
} WIN32_FIND_DATAW;
typedef struct {
    unsigned int cbSize, fMask;
    int nMin, nMax;
    unsigned int nPage;
    int nPos, nTrackPos;
} SCROLLINFO;
typedef struct {
    unsigned int biSize;
    int biWidth, biHeight;
    unsigned short biPlanes, biBitCount;
    unsigned int biCompression, biSizeImage;
    int biXPelsPerMeter, biYPelsPerMeter;
    unsigned int biClrUsed, biClrImportant;
} BITMAPINFOHEADER;

__declspec(dllimport) int __stdcall GetModuleHandleExW(unsigned int, LPCWSTR, void**);
__declspec(dllimport) void* __stdcall LoadLibraryExW(LPCWSTR, void*, unsigned int);
__declspec(dllimport) unsigned int __stdcall GetModuleFileNameW(void*, LPWSTR, unsigned int);
__declspec(dllimport) void __stdcall GetSystemInfo(SYSTEM_INFO*);
__declspec(dllimport) unsigned long long __stdcall VirtualQuery(const void*, MEMORY_BASIC_INFORMATION*, unsigned long long);
__declspec(dllimport) void* __stdcall HeapCreate(unsigned int, unsigned long long, unsigned long long);
__declspec(dllimport) int __stdcall HeapDestroy(void*);
__declspec(dllimport) void* __stdcall HeapAlloc(void*, unsigned int, unsigned long long);
__declspec(dllimport) int __stdcall HeapFree(void*, unsigned int, void*);
__declspec(dllimport) unsigned long long __stdcall HeapSize(void*, unsigned int, const void*);
__declspec(dllimport) int __stdcall HeapValidate(void*, unsigned int, const void*);
__declspec(dllimport) void* __stdcall EncodePointer(void*);
__declspec(dllimport) void* __stdcall DecodePointer(void*);
__declspec(dllimport) int __stdcall MulDiv(int, int, int);
__declspec(dllimport) LONG __stdcall InterlockedIncrement(volatile LONG*);
__declspec(dllimport) LONG __stdcall InterlockedExchangeAdd(volatile LONG*, LONG);
__declspec(dllimport) void __stdcall InitializeSRWLock(void**);
__declspec(dllimport) void __stdcall AcquireSRWLockExclusive(void**);
__declspec(dllimport) void __stdcall ReleaseSRWLockExclusive(void**);
__declspec(dllimport) int __stdcall TryAcquireSRWLockShared(void**);
__declspec(dllimport) void __stdcall ReleaseSRWLockShared(void**);
typedef int(__stdcall* PINIT_ONCE_FN)(void*, void*, void**);
__declspec(dllimport) int __stdcall InitOnceExecuteOnce(void*, PINIT_ONCE_FN, void*, void**);
__declspec(dllimport) unsigned int __stdcall FlsAlloc(void(__stdcall*)(void*));
__declspec(dllimport) int __stdcall FlsSetValue(unsigned int, void*);
__declspec(dllimport) void* __stdcall FlsGetValue(unsigned int);
__declspec(dllimport) int __stdcall FlsFree(unsigned int);
__declspec(dllimport) unsigned int __stdcall ExpandEnvironmentStringsW(LPCWSTR, LPWSTR, unsigned int);
__declspec(dllimport) int __stdcall CreateDirectoryW(LPCWSTR, void*);
__declspec(dllimport) int __stdcall RemoveDirectoryW(LPCWSTR);
__declspec(dllimport) int __stdcall DeleteFileW(LPCWSTR);
__declspec(dllimport) int __stdcall CopyFileW(LPCWSTR, LPCWSTR, int);
__declspec(dllimport) unsigned int __stdcall GetFileAttributesW(LPCWSTR);
__declspec(dllimport) void* __stdcall FindFirstFileW(LPCWSTR, WIN32_FIND_DATAW*);
__declspec(dllimport) int __stdcall FindNextFileW(void*, WIN32_FIND_DATAW*);
__declspec(dllimport) int __stdcall FindClose(void*);
__declspec(dllimport) void* __stdcall CreateFileMappingW(void*, void*, unsigned int, unsigned int, unsigned int, LPCWSTR);
__declspec(dllimport) void* __stdcall MapViewOfFile(void*, unsigned int, unsigned int, unsigned int, unsigned long long);
__declspec(dllimport) int __stdcall UnmapViewOfFile(const void*);
__declspec(dllimport) int __stdcall CloseHandle(void*);
__declspec(dllimport) void* __stdcall CreateFileA(const char*, unsigned int, unsigned int, void*, unsigned int, unsigned int, void*);
__declspec(dllimport) int __stdcall WriteFile(void*, const void*, unsigned int, unsigned int*, void*);
__declspec(dllimport) HWND __stdcall FindWindowW(LPCWSTR, LPCWSTR);
__declspec(dllimport) HWND __stdcall FindWindowExW(HWND, HWND, LPCWSTR, LPCWSTR);
__declspec(dllimport) int __stdcall EnumChildWindows(HWND, int(__stdcall*)(HWND, long long), long long);
__declspec(dllimport) unsigned int __stdcall RegisterWindowMessageW(LPCWSTR);
__declspec(dllimport) unsigned int __stdcall RegisterClipboardFormatW(LPCWSTR);
__declspec(dllimport) int __stdcall SetScrollInfo(HWND, int, const SCROLLINFO*, int);
__declspec(dllimport) int __stdcall GetScrollInfo(HWND, int, SCROLLINFO*);
__declspec(dllimport) void* __stdcall CreateDIBSection(void*, const BITMAPINFOHEADER*, unsigned int, void**, void*, unsigned int);
__declspec(dllimport) int __stdcall GetDIBits(void*, void*, unsigned int, unsigned int, void*, BITMAPINFOHEADER*, unsigned int);
__declspec(dllimport) void* __stdcall CreateRectRgn(int, int, int, int);
__declspec(dllimport) void* __stdcall CreateEllipticRgn(int, int, int, int);
__declspec(dllimport) int __stdcall PtInRegion(void*, int, int);
__declspec(dllimport) int __stdcall GetRgnBox(void*, RECT*);
__declspec(dllimport) int __stdcall DeleteObject(void*);
__declspec(dllimport) void* __stdcall SHAlloc(unsigned long long);
__declspec(dllimport) void __stdcall SHFree(void*);
__declspec(dllimport) WCHAR* __stdcall StrCpyW(LPWSTR, LPCWSTR);
__declspec(dllimport) int __stdcall StrCmpIW(LPCWSTR, LPCWSTR);
__declspec(dllimport) int __stdcall PathAppendW(LPWSTR, LPCWSTR);
__declspec(dllimport) void* __stdcall ImageList_Create(int, int, unsigned int, int, int);
__declspec(dllimport) int __stdcall ImageList_Add(void*, void*, void*);
__declspec(dllimport) int __stdcall ImageList_GetImageCount(void*);
__declspec(dllimport) int __stdcall ImageList_Destroy(void*);
__declspec(dllimport) void* __stdcall CreateBitmap(int, int, unsigned int, unsigned int, const void*);

static int failures;
static char report[4096];
static int report_len;
static void line(const char* text) {
    for (int i = 0; text[i] && report_len < 4000; ++i)
        report[report_len++] = text[i];
    report[report_len++] = '\n';
    report[report_len] = '\0';
}
static void check(int ok, const char* name) {
    line(ok ? "PASS " : "FAIL ");
    report_len -= 1;
    line(name);
    if (!ok) ++failures;
}
static int init_once_calls;
static int __stdcall init_once_fn(void* once, void* param, void** ctx) {
    (void)once; (void)param; (void)ctx;
    ++init_once_calls;
    return 1;
}
static int child_count;
static int __stdcall count_child(HWND hwnd, long long param) {
    (void)hwnd; (void)param;
    ++child_count;
    return 1;
}
static int wstr_eq(const WCHAR* a, const char* b) {
    int i = 0;
    while (b[i]) {
        if (a[i] != (WCHAR)b[i]) return 0;
        ++i;
    }
    return a[i] == 0;
}

int __stdcall WinMain(void* instance, void* prev, char* cmd, int show) {
    (void)prev; (void)cmd; (void)show;
    void* module = 0;
    check(GetModuleHandleExW(0, L"kernel32.dll", &module) && module,
          "GetModuleHandleExW kernel32");
    check(LoadLibraryExW(L"shell32.dll", 0, 0) != 0, "LoadLibraryExW shell32");
    WCHAR path[260];
    unsigned int len = GetModuleFileNameW(0, path, 260);
    check(len > 4 && path[len - 4] == '.', "GetModuleFileNameW self");
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    check(info.dwPageSize == 4096 && info.dwNumberOfProcessors >= 1,
          "GetSystemInfo");
    MEMORY_BASIC_INFORMATION mbi;
    check(VirtualQuery((const void*)WinMain, &mbi, sizeof(mbi)) == sizeof(mbi) &&
              mbi.RegionSize > 0,
          "VirtualQuery code");
    void* heap = HeapCreate(0, 0, 0);
    void* block = heap ? HeapAlloc(heap, 0, 64) : 0;
    check(block && HeapSize(heap, 0, block) >= 64 &&
              HeapValidate(heap, 0, block),
          "HeapCreate/Alloc/Size/Validate");
    if (block) HeapFree(heap, 0, block);
    check(heap && HeapDestroy(heap), "HeapDestroy");
    check(DecodePointer(EncodePointer((void*)0x1234)) == (void*)0x1234,
          "Encode/DecodePointer");
    check(MulDiv(100, 3, 7) == 43 && MulDiv(-100, 3, 7) == -43, "MulDiv");
    volatile LONG counter = 41;
    check(InterlockedIncrement(&counter) == 42 &&
              InterlockedExchangeAdd(&counter, 8) == 42 && counter == 50,
          "Interlocked");
    void* lock = 0;
    InitializeSRWLock(&lock);
    AcquireSRWLockExclusive(&lock);
    ReleaseSRWLockExclusive(&lock);
    check(TryAcquireSRWLockShared(&lock), "SRW lock");
    ReleaseSRWLockShared(&lock);
    static void* once[4];
    InitOnceExecuteOnce(once, init_once_fn, 0, 0);
    InitOnceExecuteOnce(once, init_once_fn, 0, 0);
    check(init_once_calls == 1, "InitOnceExecuteOnce once");
    unsigned int fls = FlsAlloc(0);
    check(fls != 0xFFFFFFFFu && FlsSetValue(fls, (void*)0x77) &&
              FlsGetValue(fls) == (void*)0x77 && FlsFree(fls),
          "FLS");
    WCHAR expanded[260];
    unsigned int need = ExpandEnvironmentStringsW(
        L"%SystemRoot%\\explorer.exe", expanded, 260);
    check(need > 15 && expanded[1] == ':', "ExpandEnvironmentStringsW");
    // Wide file APIs under the writable temp area.
    CreateDirectoryW(L"C:\\Windows\\Temp\\sagami_explorer_test", 0);
    void* file = CreateFileA(
        "C:\\Windows\\Temp\\sagami_explorer_test\\a.txt", 0x40000000,
        0, 0, 2, 0x80, 0);
    unsigned int written = 0;
    check(file && file != (void*)-1 &&
              WriteFile(file, "hello", 5, &written, 0) && written == 5,
          "create test file");
    if (file && file != (void*)-1) CloseHandle(file);
    check(CopyFileW(L"C:\\Windows\\Temp\\sagami_explorer_test\\a.txt",
                    L"C:\\Windows\\Temp\\sagami_explorer_test\\b.txt", 1),
          "CopyFileW");
    check(GetFileAttributesW(
              L"C:\\Windows\\Temp\\sagami_explorer_test\\b.txt") !=
              0xFFFFFFFFu,
          "GetFileAttributesW");
    WIN32_FIND_DATAW found;
    void* find = FindFirstFileW(
        L"C:\\Windows\\Temp\\sagami_explorer_test\\*.txt", &found);
    int found_count = 0;
    if (find && find != (void*)-1) {
        ++found_count;
        while (FindNextFileW(find, &found)) ++found_count;
        FindClose(find);
    }
    check(found_count == 2, "FindFirstFileW/FindNextFileW");
    void* mapping = CreateFileMappingW((void*)-1, 0, 0x04, 0, 4096, 0);
    char* view = mapping ? (char*)MapViewOfFile(mapping, 0x000F001F, 0, 0, 0)
                         : 0;
    if (view) {
        view[0] = 'S';
        view[1] = 'O';
        view[2] = '\0';
    }
    check(view && view[0] == 'S' && UnmapViewOfFile(view),
          "anonymous file mapping");
    if (mapping) CloseHandle(mapping);
    DeleteFileW(L"C:\\Windows\\Temp\\sagami_explorer_test\\a.txt");
    DeleteFileW(L"C:\\Windows\\Temp\\sagami_explorer_test\\b.txt");
    check(RemoveDirectoryW(L"C:\\Windows\\Temp\\sagami_explorer_test"),
          "DeleteFileW/RemoveDirectoryW");
    unsigned int message = RegisterWindowMessageW(L"SagamiTestMessage");
    check(message >= 0xC000 &&
              RegisterWindowMessageW(L"SagamiTestMessage") == message &&
              RegisterClipboardFormatW(L"SagamiTestFormat") > message,
          "registered messages/formats");
    WCHAR buffer[64];
    StrCpyW(buffer, L"C:\\Windows");
    check(PathAppendW(buffer, L"explorer.exe") &&
              wstr_eq(buffer, "C:\\Windows\\explorer.exe") &&
              StrCmpIW(L"Explorer", L"explorer") == 0,
          "StrCpyW/PathAppendW/StrCmpIW");
    void* shell_block = SHAlloc(32);
    check(shell_block != 0, "SHAlloc");
    SHFree(shell_block);
    void* rgn = CreateRectRgn(10, 10, 50, 40);
    RECT box;
    check(rgn && PtInRegion(rgn, 20, 20) && !PtInRegion(rgn, 5, 5) &&
              GetRgnBox(rgn, &box) && box.left == 10 && box.bottom == 40,
          "rect region");
    if (rgn) DeleteObject(rgn);
    void* ellipse = CreateEllipticRgn(0, 0, 100, 100);
    check(ellipse && PtInRegion(ellipse, 50, 50) &&
              !PtInRegion(ellipse, 2, 2),
          "elliptic region");
    if (ellipse) DeleteObject(ellipse);
    BITMAPINFOHEADER dib = {sizeof(dib), 4, -4, 1, 32, 0, 64, 0, 0, 0, 0};
    void* bits = 0;
    void* bitmap = CreateDIBSection(0, &dib, 0, &bits, 0, 0);
    check(bitmap && bits, "CreateDIBSection");
    if (bits) ((unsigned int*)bits)[0] = 0xFF112233u;
    unsigned int readback[16];
    BITMAPINFOHEADER query = {sizeof(query), 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    check(bitmap && GetDIBits(0, bitmap, 0, 4, readback, &query, 0) == 4 &&
              readback[0] == 0xFF112233u,
          "GetDIBits");
    void* list = ImageList_Create(16, 16, 0x20, 4, 4);
    void* icon_bitmap = CreateBitmap(16, 16, 1, 32, 0);
    check(list && ImageList_Add(list, icon_bitmap, 0) == 0 &&
              ImageList_GetImageCount(list) == 1 && ImageList_Destroy(list),
          "ImageList");
    if (icon_bitmap) DeleteObject(icon_bitmap);
    if (bitmap) DeleteObject(bitmap);
    // A real window so enumeration and scroll info have a target.
    WNDCLASSA wc;
    for (int i = 0; i < (int)sizeof(wc); ++i) ((char*)&wc)[i] = 0;
    wc.hInstance = instance;
    wc.lpfnWndProc = DefWindowProcA;
    wc.lpszClassName = "SagamiExplorerTest";
    RegisterClassA(&wc);
    HWND window = CreateWindowExA(0, "SagamiExplorerTest",
                                  "Explorer API Test", 0x00CF0000,
                                  100, 100, 420, 320, 0, 0, instance, 0);
    HWND child = window ? CreateWindowExA(0, "BUTTON", "Child",
                                          0x50000000, 10, 10, 90, 28,
                                          window, 0, instance, 0)
                        : 0;
    ShowWindow(window, show);
    check(window && child && FindWindowW(L"SagamiExplorerTest", 0) == window &&
              FindWindowExW(window, 0, L"BUTTON", 0) == child,
          "FindWindowW/FindWindowExW");
    child_count = 0;
    EnumChildWindows(window, count_child, 0);
    check(child_count >= 1, "EnumChildWindows");
    SCROLLINFO scroll = {sizeof(scroll), 0x17, 0, 100, 10, 42, 0};
    SCROLLINFO read_scroll = {sizeof(read_scroll), 0x17, 0, 0, 0, 0, 0};
    check(SetScrollInfo(window, 1, &scroll, 1) == 42 &&
              GetScrollInfo(window, 1, &read_scroll) &&
              read_scroll.nPos == 42 && read_scroll.nMax == 100,
          "scroll info");
    line(failures ? "RESULT FAIL" : "RESULT PASS");
    MessageBoxA(window, report, "Explorer API Test", 0);
    return failures ? 2 : 0;
}
