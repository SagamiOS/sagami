// Explorer common-controls test: SysListView32 (report view with
// columns), SysTreeView32, SysTabControl32, msctls_progress32 and
// ToolbarWindow32 in one window, driven through their real
// LVM_*/TVM_*/TCM_*/PBM_*/TB_* messages. Checks are written to
// also pass on real Windows. Exit: 0 PASS, 1 setup, 2 failed.
#include "test_ext.h"

__declspec(dllimport) int InitCommonControlsEx(const void*);
__declspec(dllimport) void* ImageList_Create(int, int, UINT, int, int);
__declspec(dllimport) int ImageList_Add(void*, void*, void*);
__declspec(dllimport) int ImageList_GetImageCount(void*);
__declspec(dllimport) int ImageList_Draw(void*, int, HDC, int, int, UINT);
__declspec(dllimport) int ImageList_GetIconSize(void*, int*, int*);
__declspec(dllimport) int Shell_NotifyIconW(DWORD, void*);
__declspec(dllimport) HDC CreateCompatibleDC(HDC);
__declspec(dllimport) void* CreateCompatibleBitmap(HDC, int, int);
__declspec(dllimport) void* SelectObject(HDC, void*);
__declspec(dllimport) int DeleteDC(HDC);
__declspec(dllimport) int DeleteObject(void*);
__declspec(dllimport) void* CreateBitmap(int, int, UINT, UINT,
                                         const void*);
__declspec(dllimport) COLORREF GetPixel(HDC, int, int);
__declspec(dllimport) HDC GetDC(HWND);
__declspec(dllimport) int ReleaseDC(HWND, HDC);
typedef struct {
    int iBitmap; int idCommand; unsigned char fsState;
    unsigned char fsStyle; unsigned char reserved[6];
    unsigned long long dwData; long long iString;
} TBBUTTON_TEST;

#define ICC_LISTVIEW_CLASSES 0x00000001
#define ICC_TREEVIEW_CLASSES 0x00000002
#define ICC_BAR_CLASSES 0x00000004
#define ICC_TAB_CLASSES 0x00000008
#define ICC_PROGRESS_CLASS 0x00000020
#define LVS_REPORT 0x0001
#define LVCF_TEXT 0x0004
#define LVCF_WIDTH 0x0002
#define LVIF_TEXT 0x0001
#define LVIS_SELECTED 0x0002
#define TVIF_TEXT 0x0001
#define TCIF_TEXT 0x0001

typedef struct {
    UINT mask; int fmt; int cx; char* pszText; int cchTextMax;
    int iSubItem; int iImage; int iOrder;
} LVCOLUMNA;
typedef struct {
    UINT mask; int iItem; int iSubItem; UINT state; UINT stateMask;
    char* pszText; int cchTextMax; int iImage; LPARAM lParam;
    int iIndent; int iGroupId; UINT cColumns; UINT* puColumns;
    int* piColFmt; int iGroup;
} LVITEMA;
typedef struct {
    UINT mask; void* hItem; UINT state; UINT stateMask;
    char* pszText; int cchTextMax; int iImage; int iSelectedImage;
    int cChildren; LPARAM lParam;
} TVITEMA;
typedef struct {
    void* hParent; void* hInsertAfter; TVITEMA item;
} TVINSERTSTRUCTA;
typedef struct {
    UINT mask; DWORD dwState; DWORD dwStateMask; char* pszText;
    int cchTextMax; int iImage; LPARAM lParam;
} TCITEMA;

static int g_failures;
static int g_painted;
static HWND g_list;

static void check(int ok) {
    if (!ok) ++g_failures;
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        struct { DWORD size; DWORD classes; } icc = {
            8, ICC_LISTVIEW_CLASSES | ICC_TREEVIEW_CLASSES |
               ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_PROGRESS_CLASS};
        check(InitCommonControlsEx(&icc) != 0);
        HWND bar = CreateWindowExA(0, "ToolbarWindow32", "",
                                   WS_CHILD | WS_VISIBLE, 0, 0, 640, 28,
                                   hwnd, (HMENU)1, (HINSTANCE)0, NULL);
        check(bar != NULL);
        if (bar) {
            SendMessageA(bar, 0x041E, sizeof(TBBUTTON_TEST), 0);
            check(SendMessageA(bar, 0x041C, 0,
                               (LPARAM) "New\0Open\0Save\0\0") == 0);
            TBBUTTON_TEST buttons[2];
            for (unsigned i = 0; i < sizeof(buttons); ++i)
                ((char*)buttons)[i] = 0;
            buttons[0].iBitmap = -2; // I_IMAGENONE
            buttons[0].idCommand = 101;
            buttons[0].fsState = 4; // TBSTATE_ENABLED
            buttons[0].iString = 0;
            buttons[1].iBitmap = -2;
            buttons[1].idCommand = 102;
            buttons[1].fsState = 4;
            buttons[1].iString = 1;
            check(SendMessageA(bar, 0x0414, 2,
                               (LPARAM)buttons) != 0);
            check(SendMessageA(bar, 0x0418, 0, 0) == 2);
            TBBUTTON_TEST got;
            check(SendMessageA(bar, 0x0417, 1, (LPARAM)&got) != 0 &&
                  got.idCommand == 102);
            check(SendMessageA(bar, 0x0419, 102, 0) == 1);
            RECT item;
            check(SendMessageA(bar, 0x041D, 1, (LPARAM)&item) != 0 &&
                  item.right > item.left);
            check(SendMessageA(bar, 0x0401, 101, 0) != 0);
            check(SendMessageA(bar, 0x0400, 101, 0) == 0);
            check(SendMessageA(bar, 0x0416, 0, 0) != 0);
            check(SendMessageA(bar, 0x0418, 0, 0) == 1);
            // ImageList with a 32bpp bitmap: alpha must survive.
            unsigned int pixels[16 * 16];
            for (int i = 0; i < 16 * 16; ++i)
                pixels[i] = 0xFFFF0000u; // AARRGGBB-ish red
            void* bmp = CreateBitmap(16, 16, 1, 32, pixels);
            void* images = ImageList_Create(16, 16, 0x20, 1, 1);
            check(images != NULL && bmp != NULL);
            if (images && bmp) {
                check(ImageList_Add(images, bmp, NULL) == 0);
                check(ImageList_GetImageCount(images) == 1);
                int iw = 0, ih = 0;
                check(ImageList_GetIconSize(images, &iw, &ih) != 0 &&
                      iw == 16 && ih == 16);
                HDC screen = GetDC(hwnd);
                HDC mem = CreateCompatibleDC(screen);
                void* canvas = CreateCompatibleBitmap(screen, 16, 16);
                void* old_obj = SelectObject(mem, canvas);
                check(ImageList_Draw(images, 0, mem, 0, 0, 0) != 0);
                COLORREF px = GetPixel(mem, 8, 8);
                check((px & 0xFF) > 200); // red channel present
                SelectObject(mem, old_obj);
                DeleteObject(canvas);
                DeleteDC(mem);
                ReleaseDC(hwnd, screen);
            }
            // Shell_NotifyIcon registration round-trip.
            static unsigned char nid[1024];
            for (unsigned i = 0; i < sizeof(nid); ++i) nid[i] = 0;
            *(DWORD*)nid = 952; // cbSize (W, with GUID)
            *(HWND*)(nid + 8) = hwnd;
            *(UINT*)(nid + 16) = 7; // uID
            *(UINT*)(nid + 20) = 1 | 2 | 4; // message|icon|tip
            *(UINT*)(nid + 24) = 0x0400 + 20; // callback
            check(Shell_NotifyIconW(0, nid) != 0); // NIM_ADD
            check(Shell_NotifyIconW(0, nid) == 0); // duplicate
            check(Shell_NotifyIconW(1, nid) != 0); // NIM_MODIFY
            check(Shell_NotifyIconW(2, nid) != 0); // NIM_DELETE
            check(Shell_NotifyIconW(2, nid) == 0); // already gone
        }
        HWND tree = CreateWindowExA(0, "SysTreeView32", "",
                                    WS_CHILD | WS_VISIBLE, 8, 36, 180,
                                    300, hwnd, (HMENU)2, (HINSTANCE)0,
                                    NULL);
        check(tree != NULL);
        void* root = NULL;
        if (tree) {
            TVINSERTSTRUCTA ins;
            for (unsigned i = 0; i < sizeof(ins); ++i)
                ((char*)&ins)[i] = 0;
            ins.hParent = (void*)(long long)-65536; // TVI_ROOT
            ins.hInsertAfter = (void*)(long long)-65534; // TVI_LAST
            ins.item.mask = TVIF_TEXT;
            ins.item.pszText = "Desktop";
            root = (void*)SendMessageA(tree, 0x1100, 0, (LPARAM)&ins);
            check(root != NULL);
            ins.hParent = root;
            ins.item.pszText = "Documents";
            check(SendMessageA(tree, 0x1100, 0, (LPARAM)&ins) != 0);
            ins.item.pszText = "Pictures";
            check(SendMessageA(tree, 0x1100, 0, (LPARAM)&ins) != 0);
            check(SendMessageA(tree, 0x1105, 0, 0) == 3);
        }
        g_list = CreateWindowExA(0, "SysListView32", "",
                                 WS_CHILD | WS_VISIBLE | LVS_REPORT,
                                 196, 36, 436, 300, hwnd, (HMENU)3,
                                 (HINSTANCE)0, NULL);
        check(g_list != NULL);
        if (g_list) {
            LVCOLUMNA col;
            for (unsigned i = 0; i < sizeof(col); ++i)
                ((char*)&col)[i] = 0;
            col.mask = LVCF_TEXT | LVCF_WIDTH;
            col.cx = 240; col.pszText = "Name";
            check(SendMessageA(g_list, 0x101B, 0, (LPARAM)&col) == 0);
            col.cx = 120; col.pszText = "Type";
            check(SendMessageA(g_list, 0x101B, 1, (LPARAM)&col) == 1);
            const char* names[3] = {"notes.txt", "photo.png", "song.mp3"};
            for (int i = 0; i < 3; ++i) {
                LVITEMA item;
                for (unsigned j = 0; j < sizeof(item); ++j)
                    ((char*)&item)[j] = 0;
                item.mask = LVIF_TEXT;
                item.iItem = i;
                item.pszText = (char*)names[i];
                check(SendMessageA(g_list, 0x1007, 0, (LPARAM)&item) == i);
            }
            check(SendMessageA(g_list, 0x1004, 0, 0) == 3);
            char buf[64];
            LVITEMA get;
            for (unsigned j = 0; j < sizeof(get); ++j)
                ((char*)&get)[j] = 0;
            get.mask = LVIF_TEXT; get.iItem = 1;
            get.pszText = buf; get.cchTextMax = sizeof(buf);
            check(SendMessageA(g_list, 0x1005, 0, (LPARAM)&get) != 0);
            check(buf[0] == 'p' && buf[1] == 'h');
            LVITEMA sel;
            for (unsigned j = 0; j < sizeof(sel); ++j)
                ((char*)&sel)[j] = 0;
            sel.state = LVIS_SELECTED; sel.stateMask = LVIS_SELECTED;
            SendMessageA(g_list, 0x102B, 0, (LPARAM)&sel);
            check(SendMessageA(g_list, 0x1032, 0, 0) == 1);
        }
        HWND tab = CreateWindowExA(0, "SysTabControl32", "",
                                   WS_CHILD | WS_VISIBLE, 8, 344, 300,
                                   60, hwnd, (HMENU)4, (HINSTANCE)0,
                                   NULL);
        check(tab != NULL);
        if (tab) {
            TCITEMA item;
            for (unsigned j = 0; j < sizeof(item); ++j)
                ((char*)&item)[j] = 0;
            item.mask = TCIF_TEXT; item.pszText = "General";
            check(SendMessageA(tab, 0x1307, 0, (LPARAM)&item) == 0);
            item.pszText = "View";
            check(SendMessageA(tab, 0x1307, 1, (LPARAM)&item) == 1);
            check(SendMessageA(tab, 0x1304, 0, 0) == 2);
            check(SendMessageA(tab, 0x130C, 1, 0) == 0);
            check(SendMessageA(tab, 0x130B, 0, 0) == 1);
        }
        HWND prog = CreateWindowExA(0, "msctls_progress32", "",
                                    WS_CHILD | WS_VISIBLE, 324, 356,
                                    308, 20, hwnd, (HMENU)5,
                                    (HINSTANCE)0, NULL);
        check(prog != NULL);
        if (prog) {
            SendMessageA(prog, 0x0401, 0, (100 << 16) | 0);
            SendMessageA(prog, 0x0402, 65, 0);
            check(SendMessageA(prog, 0x0408, 0, 0) == 65);
        }
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        const char* status = g_failures
                                 ? "FAIL: common-control check failed"
                                 : "PASS: listview/tree/tab/progress";
        TextOutA(hdc, 8, 412, status, test_len(status));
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
    HWND hwnd = test_create_main(hInstance, WndProc, "SagamiTestCC",
                                 "Explorer common controls", 656, 470);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
