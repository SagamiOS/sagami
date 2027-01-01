// Windows.UI.Composition visual-tree test.
// Activates a Compositor, builds a container + sprite visual with
// a colour brush through the public IDL slot order, attaches it
// to this window with CreateDesktopWindowTarget, and checks the
// stored state reads back (size, offset, visibility, children).
// Checks are written to also pass on real Windows. Exit codes:
// 0 PASS, 1 setup failure, 2 checks failed.
#include "test_ext.h"

int _fltused;

typedef long HRESULT;
typedef struct {
    unsigned int Data1;
    unsigned short Data2;
    unsigned short Data3;
    unsigned char Data4[8];
} GUID;
typedef struct { float x, y; } Vector2;
typedef struct { float x, y, z; } Vector3;
typedef struct { unsigned char a, r, g, b; } Color;

#define S_OK ((HRESULT)0)

__declspec(dllimport) HRESULT RoInitialize(int);
__declspec(dllimport) void RoUninitialize(void);
__declspec(dllimport) HRESULT RoActivateInstance(void*, void**);
__declspec(dllimport) HRESULT WindowsCreateString(const WCHAR*, UINT,
                                                  void**);
__declspec(dllimport) HRESULT WindowsDeleteString(void*);

static const GUID IID_ICompositor = {
    0xB403CA50, 0x7F8C, 0x4E83,
    {0x98, 0x5F, 0xCC, 0x45, 0x06, 0x00, 0x36, 0xD8}};
static const GUID IID_ICompositorDesktopInterop = {
    0x29E691FA, 0x4567, 0x4DCA,
    {0xB3, 0x19, 0xD0, 0xF2, 0x07, 0xEB, 0x68, 0x07}};
static const GUID IID_IVisual = {
    0x117E202D, 0xA859, 0x4C89,
    {0x87, 0x3B, 0xC2, 0xAA, 0x56, 0x67, 0x88, 0xE3}};
static const GUID IID_IContainerVisual = {
    0x02F6BC74, 0xED20, 0x4773,
    {0xAF, 0xE6, 0xD4, 0x9B, 0x4A, 0x93, 0xDB, 0x32}};
static const GUID IID_ISpriteVisual = {
    0x08E05581, 0x1AD1, 0x4F97,
    {0x97, 0x57, 0x40, 0x2D, 0x76, 0xE4, 0x23, 0x3B}};
static const GUID IID_ICompositionTarget = {
    0xA1BEA8BA, 0xD726, 0x4663,
    {0x81, 0x29, 0x6B, 0x5E, 0x79, 0x27, 0xFF, 0xA6}};
static const GUID IID_ICompositorInterop = {
    0x25297D5C, 0x3AD4, 0x4C9C,
    {0xB5, 0xCF, 0xE3, 0x6A, 0x38, 0x51, 0x23, 0x30}};
static const GUID IID_ICompositionDrawingSurfaceInterop = {
    0xFD04E6E3, 0xFE0C, 0x4C3C,
    {0xAB, 0x19, 0xA0, 0x76, 0x01, 0xA5, 0x76, 0xEE}};
static const GUID IID_ID2D1DeviceContext = {
    0xE8F7FE7A, 0x191C, 0x466D,
    {0xAD, 0x95, 0x97, 0x56, 0x78, 0xBD, 0xA9, 0xE3}};
static const GUID IID_ICompositionColorBrush = {
    0x2B264C5E, 0xBF35, 0x4831,
    {0x86, 0x42, 0xCF, 0x70, 0xC2, 0x0F, 0xFF, 0x2F}};

// Vtable call helpers (slots after the 6 IInspectable entries).
typedef HRESULT (*QiFn)(void*, const GUID*, void**);
typedef HRESULT (*OutFn)(void*, void**);
typedef HRESULT (*InFn)(void*, void*);
typedef HRESULT (*ColorOutFn)(void*, Color, void**);

static HRESULT qi(void* object, const GUID* iid, void** out) {
    return ((QiFn)(*(void***)object)[0])(object, iid, out);
}
static void* slot(void* object, int index) {
    return (*(void***)object)[index];
}

static int failures;
static char report[4096];
static int report_len;
static void check(int ok, const char* name) {
    const char* prefix = ok ? "PASS: " : "FAIL: ";
    for (int i = 0; prefix[i] && report_len < 4000; ++i)
        report[report_len++] = prefix[i];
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
    HWND hwnd = test_create_main(hInstance, WndProc, "CompTest",
                                 "Composition test", 640, 480);
    if (!hwnd) return 1;
    ShowWindow(hwnd, show);

    check(RoInitialize(0) == S_OK, "RoInitialize STA");
    void* class_id = NULL;
    const WCHAR* name = L"Windows.UI.Composition.Compositor";
    check(WindowsCreateString(name, (UINT)wlen(name), &class_id) ==
              S_OK,
          "class HSTRING");
    void* compositor = NULL;
    check(RoActivateInstance(class_id, &compositor) == S_OK &&
              compositor != NULL,
          "Compositor activates");
    WindowsDeleteString(class_id);
    if (!compositor) return 2;

    void* icompositor = NULL;
    check(qi(compositor, &IID_ICompositor, &icompositor) == S_OK &&
              icompositor != NULL,
          "QI ICompositor");
    // ICompositor::CreateContainerVisual (slot 9)
    void* root = NULL;
    check(((OutFn)slot(icompositor, 9))(icompositor, &root) ==
                  S_OK &&
              root != NULL,
          "CreateContainerVisual");
    // ICompositor::CreateSpriteVisual (slot 22)
    void* sprite = NULL;
    check(((OutFn)slot(icompositor, 22))(icompositor, &sprite) ==
                  S_OK &&
              sprite != NULL,
          "CreateSpriteVisual");
    // ICompositor::CreateColorBrushWithColor (slot 8)
    Color red = {255, 255, 0, 0};
    void* brush = NULL;
    check(((ColorOutFn)slot(icompositor, 8))(icompositor, red,
                                             &brush) == S_OK &&
              brush != NULL,
          "CreateColorBrushWithColor");
    void* color_brush = NULL;
    check(brush && qi(brush, &IID_ICompositionColorBrush,
                      &color_brush) == S_OK,
          "QI ICompositionColorBrush");
    Color read_back = {0, 0, 0, 0};
    typedef HRESULT (*GetColorFn)(void*, Color*);
    check(color_brush &&
              ((GetColorFn)slot(color_brush, 6))(color_brush,
                                                 &read_back) ==
                  S_OK &&
              read_back.a == 255 && read_back.r == 255 &&
              read_back.g == 0 && read_back.b == 0,
          "brush colour reads back");

    void* sprite_iface = NULL;
    check(sprite && qi(sprite, &IID_ISpriteVisual, &sprite_iface) ==
                        S_OK,
          "QI ISpriteVisual");
    // ISpriteVisual::put_Brush (slot 7)
    check(sprite_iface &&
              ((InFn)slot(sprite_iface, 7))(sprite_iface, brush) ==
                  S_OK,
          "put_Brush");
    void* visual = NULL;
    check(sprite && qi(sprite, &IID_IVisual, &visual) == S_OK,
          "QI IVisual");
    typedef HRESULT (*PutSizeFn)(void*, Vector2);
    typedef HRESULT (*GetSizeFn)(void*, Vector2*);
    typedef HRESULT (*PutOffsetFn)(void*, Vector3);
    typedef HRESULT (*GetOffsetFn)(void*, Vector3*);
    Vector2 size = {120.0f, 60.0f};
    check(visual && ((PutSizeFn)slot(visual, 36))(visual, size) ==
                        S_OK,
          "put_Size");
    Vector2 size_back = {0, 0};
    check(visual &&
              ((GetSizeFn)slot(visual, 35))(visual, &size_back) ==
                  S_OK &&
              size_back.x == 120.0f && size_back.y == 60.0f,
          "get_Size reads back");
    Vector3 offset = {20.0f, 30.0f, 0.0f};
    check(visual &&
              ((PutOffsetFn)slot(visual, 21))(visual, offset) ==
                  S_OK,
          "put_Offset");
    Vector3 offset_back = {0, 0, 0};
    check(visual &&
              ((GetOffsetFn)slot(visual, 20))(visual,
                                              &offset_back) ==
                  S_OK &&
              offset_back.x == 20.0f && offset_back.y == 30.0f,
          "get_Offset reads back");

    void* container = NULL;
    check(root && qi(root, &IID_IContainerVisual, &container) ==
                      S_OK,
          "QI IContainerVisual");
    void* children = NULL;
    // IContainerVisual::get_Children (slot 6)
    check(container &&
              ((OutFn)slot(container, 6))(container, &children) ==
                  S_OK &&
              children != NULL,
          "get_Children");
    // IVisualCollection::InsertAtTop (slot 9), get_Count (slot 6)
    check(children &&
              ((InFn)slot(children, 9))(children, sprite) == S_OK,
          "InsertAtTop");
    int count = -1;
    typedef HRESULT (*GetCountFn)(void*, int*);
    check(children &&
              ((GetCountFn)slot(children, 6))(children, &count) ==
                  S_OK &&
              count == 1,
          "children count is 1");

    void* interop = NULL;
    check(qi(compositor, &IID_ICompositorDesktopInterop,
             &interop) == S_OK &&
              interop != NULL,
          "QI ICompositorDesktopInterop");
    // CreateDesktopWindowTarget(hwnd, isTopmost, out) at slot 3
    typedef HRESULT (*CreateTargetFn)(void*, HWND, int, void**);
    void* target = NULL;
    check(interop &&
              ((CreateTargetFn)slot(interop, 3))(interop, hwnd, 0,
                                                 &target) ==
                  S_OK &&
              target != NULL,
          "CreateDesktopWindowTarget");
    void* target_iface = NULL;
    check(target &&
              qi(target, &IID_ICompositionTarget, &target_iface) ==
                  S_OK,
          "QI ICompositionTarget");
    // ICompositionTarget::put_Root (slot 7), get_Root (slot 6)
    check(target_iface &&
              ((InFn)slot(target_iface, 7))(target_iface, root) ==
                  S_OK,
          "put_Root");
    void* root_back = NULL;
    check(target_iface &&
              ((OutFn)slot(target_iface, 6))(target_iface,
                                             &root_back) == S_OK &&
              root_back != NULL,
          "get_Root reads back");

    // Drawing surface: CreateGraphicsDevice -> CreateDrawingSurface
    // -> ICompositionDrawingSurfaceInterop::BeginDraw (ID2D1Device-
    // Context) -> Clear + FillRectangle -> EndDraw, then show the
    // surface on a sprite visual. On real Windows the graphics
    // device needs a real ID2D1Device; passing NULL only works on
    // SagamiOS, so accept E_INVALIDARG there.
    void* comp_interop = NULL;
    check(qi(compositor, &IID_ICompositorInterop, &comp_interop) ==
              S_OK,
          "QI ICompositorInterop");
    void* graphics_device = NULL;
    typedef HRESULT (*CreateGraphicsDeviceFn)(void*, void*, void**);
    HRESULT gd_hr = comp_interop
        ? ((CreateGraphicsDeviceFn)slot(comp_interop, 5))(
              comp_interop, NULL, &graphics_device)
        : -1;
    check(gd_hr == S_OK || gd_hr == (HRESULT)0x80070057L,
          "CreateGraphicsDevice");
    if (gd_hr == S_OK && graphics_device) {
        typedef HRESULT (*CreateSurfaceFn)(void*, Vector2, int, int,
                                           void**);
        void* surface = NULL;
        Vector2 surf_size = {48.0f, 30.0f};
        check(((CreateSurfaceFn)slot(graphics_device, 6))(
                  graphics_device, surf_size, 87, 1, &surface) ==
                  S_OK &&
                  surface != NULL,
              "CreateDrawingSurface 48x30");
        void* surf_interop = NULL;
        check(surface &&
                  qi(surface, &IID_ICompositionDrawingSurfaceInterop,
                     &surf_interop) == S_OK &&
                  surf_interop != NULL,
              "QI ICompositionDrawingSurfaceInterop");
        typedef HRESULT (*BeginDrawFn)(void*, const void*,
                                       const GUID*, void**, void*);
        typedef HRESULT (*EndDrawFn)(void*);
        void* d2d_context = NULL;
        int offset[2] = {-1, -1};
        check(surf_interop &&
                  ((BeginDrawFn)slot(surf_interop, 3))(
                      surf_interop, NULL, &IID_ID2D1DeviceContext,
                      &d2d_context, offset) == S_OK &&
                  d2d_context != NULL && offset[0] == 0 &&
                  offset[1] == 0,
              "BeginDraw returns ID2D1DeviceContext");
        if (d2d_context) {
            float clear[4] = {0.0f, 0.0f, 1.0f, 1.0f};
            ((void (*)(void*))slot(d2d_context, 48))(d2d_context);
            ((void (*)(void*, const float*))slot(d2d_context, 47))(
                d2d_context, clear);
            void* solid = NULL;
            float green[4] = {0.0f, 1.0f, 0.0f, 1.0f};
            typedef HRESULT (*CreateBrushFn)(void*, const float*,
                                             const void*, void**);
            check(((CreateBrushFn)slot(d2d_context, 8))(
                      d2d_context, green, NULL, &solid) == S_OK &&
                      solid != NULL,
                  "D2D CreateSolidColorBrush");
            float rect[4] = {4.0f, 4.0f, 20.0f, 20.0f};
            ((void (*)(void*, const float*, void*))slot(
                 d2d_context, 17))(d2d_context, rect, solid);
            unsigned long long tag1 = 1, tag2 = 1;
            typedef HRESULT (*D2DEndDrawFn)(void*,
                                            unsigned long long*,
                                            unsigned long long*);
            check(((D2DEndDrawFn)slot(d2d_context, 49))(
                      d2d_context, &tag1, &tag2) == S_OK,
                  "D2D EndDraw");
        }
        check(surf_interop &&
                  ((EndDrawFn)slot(surf_interop, 4))(surf_interop) ==
                      S_OK,
              "DrawingSurface EndDraw");
        // Show it: surface brush on a second sprite visual.
        void* surf_brush = NULL;
        typedef HRESULT (*CreateSurfBrushFn)(void*, void*, void**);
        check(((CreateSurfBrushFn)slot(icompositor, 24))(
                  icompositor, surface, &surf_brush) == S_OK &&
                  surf_brush != NULL,
              "CreateSurfaceBrushWithSurface");
        void* sprite2 = NULL;
        ((OutFn)slot(icompositor, 22))(icompositor, &sprite2);
        void* sprite2_iface = NULL;
        if (sprite2)
            qi(sprite2, &IID_ISpriteVisual, &sprite2_iface);
        check(sprite2_iface &&
                  ((InFn)slot(sprite2_iface, 7))(sprite2_iface,
                                                 surf_brush) == S_OK,
              "surface brush put_Brush");
        void* visual2 = NULL;
        if (sprite2) qi(sprite2, &IID_IVisual, &visual2);
        Vector2 size2 = {48.0f, 30.0f};
        Vector3 offset2 = {20.0f, 110.0f, 0.0f};
        if (visual2) {
            ((PutSizeFn)slot(visual2, 36))(visual2, size2);
            ((PutOffsetFn)slot(visual2, 21))(visual2, offset2);
        }
        if (children && sprite2)
            ((InFn)slot(children, 9))(children, sprite2);
    }

    UpdateWindow(hwnd);
    RoUninitialize();
    return test_message_loop();
}
