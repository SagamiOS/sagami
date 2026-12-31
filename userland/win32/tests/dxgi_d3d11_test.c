// DXGI / D3D11 / DirectComposition + Phase 7 GDI/window test.
//
// This exercises the SagamiOS software DX device end to end:
// factory/adapter/output enumeration, device creation, a
// composition swap chain, ClearRenderTargetView, a CPU-rasterised
// POSITION+COLOR triangle, Map/Unmap read-back of the presented
// pixels, Present, and DirectComposition target/visual/commit.
// It also checks the GDI and USER32 additions that landed with it
// (hatch brushes, Arc/Pie/Chord, palettes, viewport/window orgs,
// polygon fill modes, rect helpers, CharUpper/Lower, dialog-item
// integers, top/next window, SendMessageTimeoutA).
//
// Honest limits, checked rather than hidden: shader execution
// does not exist, so CheckFeatureSupport must report structured
// buffers via shader 4.x as unsupported, and the DirectWrite
// factory must fail with E_NOTIMPL. The DXBC blobs below are only
// magic-validated by this runtime; this test is therefore a
// SagamiOS runtime test, not a portable Windows shader test.
//
// Exit codes follow the suite convention: 0 PASS, 1 setup
// failure, 2 closed before passing / checks failed.
#include "test_ext.h"

// No CRT is linked; float constants make clang reference this.
int _fltused = 0;

typedef long HRESULT;
typedef struct {
    unsigned int data1;
    unsigned short data2;
    unsigned short data3;
    unsigned char data4[8];
} GUID;

#define S_OK ((HRESULT)0)
#define E_NOTIMPL ((HRESULT)0x80004001L)
#define SUCCEEDED(hr) ((hr) >= 0)
#define FAILED(hr) ((hr) < 0)

static const GUID IID_IDXGIFactory6 = {
    0xc1b6694fu, 0xff09, 0x44a9,
    {0xb0, 0x3c, 0x77, 0x90, 0x0a, 0x0a, 0x1d, 0x17}};
static const GUID IID_IDXGIDevice = {
    0x54ec77fau, 0x1377, 0x44e6,
    {0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c}};
static const GUID IID_ID3D11Texture2D = {
    0x6f15aaf2u, 0xd208, 0x4e89,
    {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}};
static const GUID IID_IDCompositionDevice = {
    0xc37ea93au, 0xe7aa, 0x450d,
    {0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04, 0x07, 0xf3}};

__declspec(dllimport) HRESULT CreateDXGIFactory2(UINT, const GUID*,
                                                 void**);
__declspec(dllimport) HRESULT D3D11CreateDevice(
    void*, UINT, void*, UINT, const UINT*, UINT, UINT, void**,
    UINT*, void**);
__declspec(dllimport) HRESULT DCompositionCreateDevice(void*,
                                                       const GUID*,
                                                       void**);
__declspec(dllimport) HRESULT DWriteCreateFactory(UINT, const GUID*,
                                                  void**);

// Minimal COM vtable shapes (slot order is the real ABI order).
typedef struct {
    HRESULT (*QueryInterface)(void*, const GUID*, void**);
    unsigned int (*AddRef)(void*);
    unsigned int (*Release)(void*);
} IUnknownVtbl;

typedef struct {
    void* slots[7]; // IUnknown + IDXGIObject
    HRESULT (*EnumAdapters)(void*, UINT, void**);
    void* make_window_association;
    void* get_window_association;
    void* create_swap_chain;
    void* slot11;
    HRESULT (*EnumAdapters1)(void*, UINT, void**);
    int (*IsCurrent)(void*);
    void* is_stereo;
    HRESULT (*CreateSwapChainForHwnd)(void*, void*, HWND,
                                      const void*, const void*,
                                      void*, void**);
    void* slots16_23[8];
    HRESULT (*CreateSwapChainForComposition)(void*, void*,
                                             const void*, void*,
                                             void**);
} FactoryVtbl;

typedef struct {
    void* slots[7];
    HRESULT (*EnumOutputs)(void*, UINT, void**);
    HRESULT (*GetDesc)(void*, void*);
    void* check_interface;
    HRESULT (*GetDesc1)(void*, void*);
} AdapterVtbl;

typedef struct {
    void* slots[7];
    HRESULT (*GetDesc)(void*, void*);
    HRESULT (*GetDisplayModeList)(void*, UINT, UINT, UINT*, void*);
} OutputVtbl;

typedef struct {
    void* slots[3];
    HRESULT (*CreateBuffer)(void*, const void*, const void*, void**);
    void* create_texture1d;
    HRESULT (*CreateTexture2D)(void*, const void*, const void*,
                               void**);
    void* create_texture3d;
    HRESULT (*CreateShaderResourceView)(void*, void*, const void*,
                                        void**);
    void* create_uav;
    HRESULT (*CreateRenderTargetView)(void*, void*, const void*,
                                      void**);
    void* create_dsv;
    HRESULT (*CreateInputLayout)(void*, const void*, UINT,
                                 const void*, unsigned long long,
                                 void**);
    HRESULT (*CreateVertexShader)(void*, const void*,
                                  unsigned long long, void*, void**);
    void* slots13_14[2];
    HRESULT (*CreatePixelShader)(void*, const void*,
                                 unsigned long long, void*, void**);
    void* slots16_28[13];
    HRESULT (*CheckFormatSupport)(void*, UINT, UINT*);
    void* check_msaa;
    void* slots31_32[2];
    HRESULT (*CheckFeatureSupport)(void*, UINT, void*, UINT);
    void* slots34_36[3];
    UINT (*GetFeatureLevel)(void*);
} DeviceVtbl;

typedef struct {
    void* slots[7]; // IUnknown + ID3D11DeviceChild
    void* vs_set_constant_buffers;
    void* ps_set_shader_resources;
    void (*PSSetShader)(void*, void*, void* const*, UINT);
    void* ps_set_samplers;
    void (*VSSetShader)(void*, void*, void* const*, UINT);
    void* draw_indexed;
    void (*Draw)(void*, UINT, UINT);
    HRESULT (*Map)(void*, void*, UINT, UINT, UINT, void*);
    void (*Unmap)(void*, void*, UINT);
    void* ps_set_constant_buffers;
    void (*IASetInputLayout)(void*, void*);
    void (*IASetVertexBuffers)(void*, UINT, UINT, void* const*,
                               const UINT*, const UINT*);
    void* ia_set_index_buffer;
    void* draw_indexed_instanced;
    void* draw_instanced;
    void* slots22_23[2];
    void (*IASetPrimitiveTopology)(void*, UINT);
    void* slots25_32[8];
    void (*OMSetRenderTargets)(void*, UINT, void* const*, void*);
    void* om_set_rt_uav;
    void* om_set_blend;
    void* om_set_depth;
    void* slots37_42[6];
    void* rs_set_state;
    void (*RSSetViewports)(void*, UINT, const void*);
    void* rs_set_scissor;
    void* copy_subresource_region;
    void (*CopyResource)(void*, void*, void*);
    void (*UpdateSubresource)(void*, void*, UINT, const void*,
                              const void*, UINT, UINT);
    void* copy_structure_count;
    void (*ClearRenderTargetView)(void*, void*, const float*);
} ContextVtbl;

typedef struct {
    void* slots[7];
    void* get_device;
    HRESULT (*Present)(void*, UINT, UINT);
    HRESULT (*GetBuffer)(void*, UINT, const GUID*, void**);
    void* slots10_16[7];
    HRESULT (*GetLastPresentCount)(void*, UINT*);
    HRESULT (*GetDesc1)(void*, void*);
} SwapChainVtbl;

typedef struct {
    void* slots[3];
    HRESULT (*Commit)(void*);
    void* wait_commit;
    void* frame_statistics;
    HRESULT (*CreateTargetForHwnd)(void*, HWND, int, void**);
    HRESULT (*CreateVisual)(void*, void**);
} DCompDeviceVtbl;

typedef struct {
    void* slots[3];
    HRESULT (*SetRoot)(void*, void*);
} DCompTargetVtbl;

typedef struct {
    void* slots[15];
    HRESULT (*SetContent)(void*, void*);
} DCompVisualVtbl;

#define VTBL(obj, type) (*(type* const*)(obj))
#define RELEASE(obj)                                                   \
    do {                                                               \
        if (obj) {                                                     \
            VTBL(obj, IUnknownVtbl)->Release(obj);                     \
            (obj) = NULL;                                              \
        }                                                              \
    } while (0)

static int g_failures;
static int g_failure_lines[8];
static int g_painted;
static HWND g_child_a;
static HWND g_child_b;

static void note_failure(int line) {
    if (g_failures < 8) g_failure_lines[g_failures] = line;
    ++g_failures;
}
#define check(condition)                                               \
    do {                                                               \
        if (!(condition)) note_failure(__LINE__);                      \
    } while (0)
#define check_hr(hr)                                                   \
    do {                                                               \
        if (FAILED(hr)) note_failure(__LINE__);                        \
    } while (0)
__declspec(dllimport) void OutputDebugStringA(const char*);

// ---- extra GDI / USER32 declarations --------------------------------
typedef void* HPALETTE;
typedef struct {
    UINT style;
    int width;
    COLORREF color;
} LOGPEN;
typedef struct {
    unsigned char red, green, blue, flags;
} PALETTEENTRY;
typedef struct {
    unsigned short version;
    unsigned short count;
    PALETTEENTRY entries[4];
} LOGPALETTE;

__declspec(dllimport) HPEN CreatePenIndirect(const LOGPEN*);
__declspec(dllimport) int GetBkMode(HDC);
__declspec(dllimport) HBRUSH CreateHatchBrush(int, COLORREF);
__declspec(dllimport) BOOL Arc(HDC, int, int, int, int, int, int,
                               int, int);
__declspec(dllimport) BOOL Pie(HDC, int, int, int, int, int, int,
                               int, int);
__declspec(dllimport) BOOL Chord(HDC, int, int, int, int, int, int,
                                 int, int);
__declspec(dllimport) BOOL AngleArc(HDC, int, int, DWORD, float,
                                    float);
__declspec(dllimport) HPALETTE CreatePalette(const LOGPALETTE*);
__declspec(dllimport) HPALETTE SelectPalette(HDC, HPALETTE, BOOL);
__declspec(dllimport) UINT RealizePalette(HDC);
__declspec(dllimport) COLORREF GetNearestColor(HDC, COLORREF);
__declspec(dllimport) UINT GetNearestPaletteIndex(HPALETTE, COLORREF);
__declspec(dllimport) UINT GetPaletteEntries(HPALETTE, UINT, UINT,
                                             PALETTEENTRY*);
__declspec(dllimport) BOOL SetViewportOrgEx(HDC, int, int, POINT*);
__declspec(dllimport) BOOL SetWindowOrgEx(HDC, int, int, POINT*);
__declspec(dllimport) int SetPolyFillMode(HDC, int);
__declspec(dllimport) int GetPolyFillMode(HDC);
__declspec(dllimport) BOOL GetCharWidth32A(HDC, UINT, UINT, int*);
__declspec(dllimport) BOOL PatBlt(HDC, int, int, int, int, DWORD);
__declspec(dllimport) BOOL CopyRect(RECT*, const RECT*);
__declspec(dllimport) BOOL EqualRect(const RECT*, const RECT*);
__declspec(dllimport) BOOL IntersectRect(RECT*, const RECT*,
                                         const RECT*);
__declspec(dllimport) char* CharUpperA(char*);
__declspec(dllimport) char* CharLowerA(char*);
__declspec(dllimport) BOOL SetDlgItemInt(HWND, int, UINT, BOOL);
__declspec(dllimport) UINT GetDlgItemInt(HWND, int, BOOL*, BOOL);
__declspec(dllimport) HWND GetTopWindow(HWND);
__declspec(dllimport) HWND GetNextWindow(HWND, UINT);
__declspec(dllimport) BOOL ScrollWindow(HWND, int, int, const RECT*,
                                        const RECT*);
__declspec(dllimport) LRESULT SendMessageTimeoutA(HWND, UINT, WPARAM,
                                                  LPARAM, UINT, UINT,
                                                  ULONG_PTR*);

#define HS_HORIZONTAL 0
#define ALTERNATE 1
#define WINDING 2
#define PATCOPY 0x00F00021L
#define GW_HWNDNEXT 2
#define GW_HWNDPREV 3
#define SMTO_NORMAL 0

static void run_gdi_checks(HWND hwnd) {
    HDC screen = GetDC(hwnd);
    check(screen != NULL);
    if (!screen) return;
    HDC mem = CreateCompatibleDC(screen);
    check(mem != NULL);
    HBITMAP bmp = CreateCompatibleBitmap(screen, 160, 160);
    check(bmp != NULL);
    if (!mem || !bmp) {
        if (bmp) DeleteObject(bmp);
        if (mem) DeleteDC(mem);
        ReleaseDC(hwnd, screen);
        return;
    }
    HGDIOBJ old_bmp = SelectObject(mem, bmp);

    // Background: opaque blue.
    HBRUSH blue = CreateSolidBrush(RGB(0, 0, 255));
    HGDIOBJ old_brush = SelectObject(mem, blue);
    check(PatBlt(mem, 0, 0, 160, 160, PATCOPY));
    SelectObject(mem, old_brush);
    DeleteObject(blue);
    check(GetPixel(mem, 5, 5) == RGB(0, 0, 255));

    // Hatch brush: horizontal red lines over the blue background
    // in transparent mode; gaps must stay blue.
    check(SetBkMode(mem, TRANSPARENT) != 0);
    check(GetBkMode(mem) == TRANSPARENT);
    HBRUSH hatch = CreateHatchBrush(HS_HORIZONTAL, RGB(255, 0, 0));
    check(hatch != NULL);
    old_brush = SelectObject(mem, hatch);
    check(Rectangle(mem, 0, 0, 32, 32));
    SelectObject(mem, old_brush);
    DeleteObject(hatch);
    int saw_red = 0, saw_blue = 0;
    for (int y = 0; y < 32; ++y) {
        COLORREF px = GetPixel(mem, 16, y);
        if (px == RGB(255, 0, 0)) saw_red = 1;
        if (px == RGB(0, 0, 255)) saw_blue = 1;
    }
    check(saw_red && saw_blue);

    // CreatePenIndirect + Arc/Pie/Chord/AngleArc return success.
    LOGPEN logpen = {PS_SOLID, 1, RGB(255, 255, 0)};
    HPEN pen = CreatePenIndirect(&logpen);
    check(pen != NULL);
    HGDIOBJ old_pen = SelectObject(mem, pen);
    HBRUSH green = CreateSolidBrush(RGB(0, 200, 0));
    old_brush = SelectObject(mem, green);
    check(Arc(mem, 40, 0, 72, 32, 72, 16, 40, 16));
    check(Pie(mem, 80, 0, 112, 32, 112, 16, 80, 16));
    check(Chord(mem, 120, 0, 152, 32, 152, 16, 120, 16));
    check(AngleArc(mem, 56, 56, 14, 0.0f, 180.0f));
    // Pie interior near the centre is filled green.
    check(GetPixel(mem, 96, 12) == RGB(0, 200, 0));
    SelectObject(mem, old_brush);
    DeleteObject(green);
    SelectObject(mem, old_pen);
    DeleteObject(pen);

    // Palette: nearest colour/index and entry read-back.
    LOGPALETTE palette = {0x300, 4,
                          {{255, 0, 0, 0},
                           {0, 255, 0, 0},
                           {0, 0, 255, 0},
                           {255, 255, 255, 0}}};
    HPALETTE pal = CreatePalette(&palette);
    check(pal != NULL);
    SelectPalette(mem, pal, FALSE);
    check(RealizePalette(mem) == 4);
    check(GetNearestColor(mem, RGB(240, 20, 20)) == RGB(255, 0, 0));
    check(GetNearestPaletteIndex(pal, RGB(20, 240, 20)) == 1);
    PALETTEENTRY entries[4];
    check(GetPaletteEntries(pal, 0, 4, entries) == 4);
    check(entries[2].blue == 255 && entries[2].red == 0);
    DeleteObject(pal);

    // Viewport org shifts drawing; window org shifts it back.
    HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
    old_brush = SelectObject(mem, white);
    check(SetViewportOrgEx(mem, 100, 100, NULL));
    check(Rectangle(mem, 0, 0, 8, 8));
    // GetPixel takes logical coordinates, so the white rect is
    // read back at (4,4) while the viewport org is shifted.
    check(GetPixel(mem, 4, 4) == RGB(255, 255, 255));
    check(SetWindowOrgEx(mem, 100, 100, NULL));
    check(Rectangle(mem, 100, 100, 108, 108));
    check(GetPixel(mem, 104, 104) == RGB(255, 255, 255));
    check(SetViewportOrgEx(mem, 0, 0, NULL));
    check(SetWindowOrgEx(mem, 0, 0, NULL));
    SelectObject(mem, old_brush);
    DeleteObject(white);

    // Polygon fill mode is stored and reported.
    check(SetPolyFillMode(mem, WINDING) == ALTERNATE);
    check(GetPolyFillMode(mem) == WINDING);
    check(SetPolyFillMode(mem, ALTERNATE) == WINDING);

    // Character widths are positive and ordered sanely.
    int widths[3] = {0, 0, 0};
    check(GetCharWidth32A(mem, 'A', 'C', widths));
    check(widths[0] > 0 && widths[1] > 0 && widths[2] > 0);

    SelectObject(mem, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd, screen);
}

static void run_user_checks(HWND hwnd) {
    RECT a = {0, 0, 100, 80};
    RECT b = {50, 40, 150, 120};
    RECT out = {0, 0, 0, 0};
    check(CopyRect(&out, &a));
    check(EqualRect(&out, &a));
    check(IntersectRect(&out, &a, &b));
    check(out.left == 50 && out.top == 40 && out.right == 100 &&
          out.bottom == 80);

    char text[] = "SagamiOS";
    check(CharUpperA(text) == text);
    check(text[0] == 'S' && text[1] == 'A' && text[7] == 'S');
    check(CharLowerA(text) == text);
    check(text[0] == 's' && text[7] == 's');
    check(CharUpperA((char*)(ULONG_PTR)'a') ==
          (char*)(ULONG_PTR)'A');

    check(SetDlgItemInt(hwnd, 100, 4242, FALSE));
    BOOL translated = FALSE;
    check(GetDlgItemInt(hwnd, 100, &translated, FALSE) == 4242);
    check(translated);
    check(SetDlgItemInt(hwnd, 100, (UINT)-17, TRUE));
    check((int)GetDlgItemInt(hwnd, 100, &translated, TRUE) == -17);

    // Child B was created after A, so B is on top and A is next.
    check(GetTopWindow(hwnd) == g_child_b);
    check(GetNextWindow(g_child_b, GW_HWNDNEXT) == g_child_a);
    check(GetNextWindow(g_child_a, GW_HWNDPREV) == g_child_b);

    check(ScrollWindow(hwnd, 0, 0, NULL, NULL));
    ULONG_PTR result = 0;
    check(SendMessageTimeoutA(hwnd, WM_NULL, 0, 0, SMTO_NORMAL,
                              1000, &result) != 0);
}

struct SwapChainDesc1 {
    UINT width, height, format;
    int stereo;
    UINT sample_count, sample_quality;
    UINT buffer_usage, buffer_count;
    UINT scaling, swap_effect, alpha_mode, flags;
};
struct Texture2DDesc {
    UINT width, height, mip_levels, array_size, format;
    UINT sample_count, sample_quality;
    UINT usage, bind_flags, cpu_access, misc_flags;
};
struct BufferDesc {
    UINT byte_width, usage, bind_flags, cpu_access, misc_flags;
    UINT structure_stride;
};
struct SubresourceData {
    const void* sys_mem;
    UINT sys_mem_pitch, sys_mem_slice_pitch;
};
struct MappedSubresource {
    void* data;
    UINT row_pitch, depth_pitch;
};
struct InputElement {
    const char* semantic;
    UINT semantic_index;
    UINT format;
    UINT input_slot;
    UINT aligned_byte_offset;
    UINT input_slot_class;
    UINT instance_step_rate;
};
struct Vertex {
    float x, y, z;
    unsigned int color; // R8G8B8A8 bytes in memory order
};

#define DXGI_FORMAT_B8G8R8A8_UNORM 87
#define DXGI_FORMAT_R32G32B32_FLOAT 6
#define DXGI_FORMAT_R8G8B8A8_UNORM 28
#define D3D11_USAGE_DEFAULT 0
#define D3D11_USAGE_DYNAMIC 2
#define D3D11_USAGE_STAGING 3
#define D3D11_BIND_VERTEX_BUFFER 0x1
#define D3D11_BIND_RENDER_TARGET 0x20
#define D3D11_CPU_ACCESS_WRITE 0x10000
#define D3D11_CPU_ACCESS_READ 0x20000
#define D3D11_MAP_READ 1
#define D3D11_MAP_WRITE_DISCARD 4
#define D3D11_FEATURE_D3D10_X_HARDWARE_OPTIONS 4

static void run_dx_checks(HWND hwnd) {
    void* factory = NULL;
    check_hr(CreateDXGIFactory2(0, &IID_IDXGIFactory6, &factory));
    check(factory != NULL);
    if (!factory) return;
    check(VTBL(factory, FactoryVtbl)->IsCurrent(factory));

    void* adapter = NULL;
    check_hr(VTBL(factory, FactoryVtbl)
                 ->EnumAdapters1(factory, 0, &adapter));
    check(adapter != NULL);
    if (adapter) {
        unsigned char desc[312];
        for (int i = 0; i < 312; ++i) desc[i] = 0;
        check_hr(VTBL(adapter, AdapterVtbl)->GetDesc1(adapter, desc));
        // Description starts with the wide adapter name; the
        // software flag is the last UINT of DXGI_ADAPTER_DESC1.
        check(desc[0] == 'S' && desc[2] == 'a');
        check(*(UINT*)(desc + 304) == 2); // DXGI_ADAPTER_FLAG_SOFTWARE
        void* output = NULL;
        check_hr(VTBL(adapter, AdapterVtbl)
                     ->EnumOutputs(adapter, 0, &output));
        check(output != NULL);
        if (output) {
            unsigned char output_desc[96];
            check_hr(VTBL(output, OutputVtbl)
                         ->GetDesc(output, output_desc));
            int* rect = (int*)(output_desc + 64);
            check(rect[2] > 0 && rect[3] > 0);
            UINT mode_count = 0;
            check_hr(VTBL(output, OutputVtbl)->GetDisplayModeList(
                output, DXGI_FORMAT_B8G8R8A8_UNORM, 0, &mode_count,
                NULL));
            check(mode_count == 1);
            RELEASE(output);
        }
        RELEASE(adapter);
    }

    UINT levels[] = {0xb100, 0xb000, 0xa100}; // 11_1, 11_0, 10_1
    void* device = NULL;
    void* context = NULL;
    UINT chosen = 0;
    check_hr(D3D11CreateDevice(NULL, 1, NULL, 0, levels, 3, 7,
                               &device, &chosen, &context));
    check(device != NULL && context != NULL);
    check(chosen == 0xb000); // 11_1 is not claimed
    if (!device || !context) {
        RELEASE(device);
        RELEASE(context);
        RELEASE(factory);
        return;
    }
    check(VTBL(device, DeviceVtbl)->GetFeatureLevel(device) ==
          0xb000);

    // Structured buffers via shader 4.x must be reported as
    // unsupported: there is no shader execution in this runtime.
    int structured = 1;
    check_hr(VTBL(device, DeviceVtbl)->CheckFeatureSupport(
        device, D3D11_FEATURE_D3D10_X_HARDWARE_OPTIONS, &structured,
        sizeof(structured)));
    check(structured == 0);
    UINT format_support = 0;
    check_hr(VTBL(device, DeviceVtbl)->CheckFormatSupport(
        device, DXGI_FORMAT_B8G8R8A8_UNORM, &format_support));
    check(format_support != 0);

    // DirectWrite is honestly absent.
    void* dwrite = (void*)1;
    HRESULT hr = DWriteCreateFactory(0, &IID_IDCompositionDevice,
                                    &dwrite);
    check(hr == E_NOTIMPL && dwrite == NULL);

    // Composition swap chain, 64x64 BGRA, two buffers.
    struct SwapChainDesc1 sc_desc = {0};
    sc_desc.width = 64;
    sc_desc.height = 64;
    sc_desc.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sc_desc.sample_count = 1;
    sc_desc.buffer_usage = 0x20; // DXGI_USAGE_RENDER_TARGET_OUTPUT
    sc_desc.buffer_count = 2;
    sc_desc.swap_effect = 3; // FLIP_SEQUENTIAL
    void* swap_chain = NULL;
    check_hr(VTBL(factory, FactoryVtbl)
                 ->CreateSwapChainForComposition(
                     factory, device, &sc_desc, NULL, &swap_chain));
    check(swap_chain != NULL);
    if (!swap_chain) {
        RELEASE(context);
        RELEASE(device);
        RELEASE(factory);
        return;
    }

    void* back_buffer = NULL;
    check_hr(VTBL(swap_chain, SwapChainVtbl)
                 ->GetBuffer(swap_chain, 0, &IID_ID3D11Texture2D,
                             &back_buffer));
    check(back_buffer != NULL);
    void* rtv = NULL;
    check_hr(VTBL(device, DeviceVtbl)
                 ->CreateRenderTargetView(device, back_buffer, NULL,
                                          &rtv));
    check(rtv != NULL);

    // Clear to blue, then draw a red/green/blue triangle.
    float blue[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    VTBL(context, ContextVtbl)->ClearRenderTargetView(context, rtv,
                                                      blue);

    static const unsigned char dxbc[] = {'D', 'X', 'B', 'C', 0, 0,
                                         0,   0,   0,   0,   0, 0};
    void* vs = NULL;
    void* ps = NULL;
    check_hr(VTBL(device, DeviceVtbl)->CreateVertexShader(
        device, dxbc, sizeof(dxbc), NULL, &vs));
    check_hr(VTBL(device, DeviceVtbl)->CreatePixelShader(
        device, dxbc, sizeof(dxbc), NULL, &ps));
    check(vs != NULL && ps != NULL);

    struct InputElement elements[2] = {
        {"POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, 0, 0},
        {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 12, 0, 0}};
    void* layout = NULL;
    check_hr(VTBL(device, DeviceVtbl)->CreateInputLayout(
        device, elements, 2, dxbc, sizeof(dxbc), &layout));
    check(layout != NULL);

    struct Vertex vertices[3] = {
        {0.0f, 0.8f, 0.0f, 0xFF0000FFu},   // top, red (RGBA bytes)
        {0.8f, -0.8f, 0.0f, 0xFF00FF00u}, // bottom right, green
        {-0.8f, -0.8f, 0.0f, 0xFFFF0000u} // bottom left, blue
    };
    struct BufferDesc vb_desc = {0};
    vb_desc.byte_width = sizeof(vertices);
    vb_desc.usage = D3D11_USAGE_DYNAMIC;
    vb_desc.bind_flags = D3D11_BIND_VERTEX_BUFFER;
    vb_desc.cpu_access = D3D11_CPU_ACCESS_WRITE;
    struct SubresourceData vb_data = {vertices, 0, 0};
    void* vertex_buffer = NULL;
    check_hr(VTBL(device, DeviceVtbl)->CreateBuffer(
        device, &vb_desc, &vb_data, &vertex_buffer));
    check(vertex_buffer != NULL);

    // Map/Unmap round-trip on the dynamic vertex buffer.
    struct MappedSubresource mapped = {0};
    check_hr(VTBL(context, ContextVtbl)
                 ->Map(context, vertex_buffer, 0,
                       D3D11_MAP_WRITE_DISCARD, 0, &mapped));
    check(mapped.data != NULL);
    if (mapped.data) {
        struct Vertex* dst = (struct Vertex*)mapped.data;
        for (int i = 0; i < 3; ++i) dst[i] = vertices[i];
    }
    VTBL(context, ContextVtbl)->Unmap(context, vertex_buffer, 0);

    float viewport[6] = {0.0f, 0.0f, 64.0f, 64.0f, 0.0f, 1.0f};
    VTBL(context, ContextVtbl)
        ->RSSetViewports(context, 1, viewport);
    VTBL(context, ContextVtbl)
        ->OMSetRenderTargets(context, 1, &rtv, NULL);
    VTBL(context, ContextVtbl)
        ->IASetInputLayout(context, layout);
    UINT stride = sizeof(struct Vertex);
    UINT offset = 0;
    VTBL(context, ContextVtbl)->IASetVertexBuffers(
        context, 0, 1, &vertex_buffer, &stride, &offset);
    VTBL(context, ContextVtbl)
        ->IASetPrimitiveTopology(context, 4); // TRIANGLELIST
    VTBL(context, ContextVtbl)->VSSetShader(context, vs, NULL, 0);
    VTBL(context, ContextVtbl)->PSSetShader(context, ps, NULL, 0);
    VTBL(context, ContextVtbl)->Draw(context, 3, 0);

    // Read the result back through a staging texture.
    struct Texture2DDesc staging_desc = {0};
    staging_desc.width = 64;
    staging_desc.height = 64;
    staging_desc.mip_levels = 1;
    staging_desc.array_size = 1;
    staging_desc.format = DXGI_FORMAT_B8G8R8A8_UNORM;
    staging_desc.sample_count = 1;
    staging_desc.usage = D3D11_USAGE_STAGING;
    staging_desc.cpu_access =
        D3D11_CPU_ACCESS_READ | D3D11_CPU_ACCESS_WRITE;
    void* staging = NULL;
    check_hr(VTBL(device, DeviceVtbl)->CreateTexture2D(
        device, &staging_desc, NULL, &staging));
    check(staging != NULL);
    if (staging) {
        VTBL(context, ContextVtbl)
            ->CopyResource(context, staging, back_buffer);
        struct MappedSubresource readback = {0};
        check_hr(VTBL(context, ContextVtbl)
                     ->Map(context, staging, 0, D3D11_MAP_READ, 0,
                           &readback));
        check(readback.data != NULL && readback.row_pitch == 256);
        if (readback.data) {
            const unsigned char* pixels =
                (const unsigned char*)readback.data;
            // Corner stays clear-blue: BGRA = 255,0,0,255.
            const unsigned char* corner = pixels;
            check(corner[0] == 255 && corner[1] == 0 &&
                  corner[2] == 0 && corner[3] == 255);
            // Centre is inside the triangle and is a blend, so
            // it must differ from the clear colour and have a
            // substantial red or green component.
            const unsigned char* centre =
                pixels + 32 * readback.row_pitch + 32 * 4;
            check(centre[3] == 255);
            check(centre[2] > 40 || centre[1] > 40);
            check(!(centre[0] == 255 && centre[1] == 0 &&
                    centre[2] == 0));
        }
        VTBL(context, ContextVtbl)->Unmap(context, staging, 0);
        RELEASE(staging);
    }

    check_hr(VTBL(swap_chain, SwapChainVtbl)
                 ->Present(swap_chain, 0, 0));
    UINT present_count = 0;
    check_hr(VTBL(swap_chain, SwapChainVtbl)
                 ->GetLastPresentCount(swap_chain, &present_count));
    check(present_count == 1);

    // DirectComposition: target + visual + content + commit.
    void* dxgi_device = NULL;
    check_hr(VTBL(device, IUnknownVtbl)
                 ->QueryInterface(device, &IID_IDXGIDevice,
                                  &dxgi_device));
    check(dxgi_device != NULL);
    void* dcomp = NULL;
    check_hr(DCompositionCreateDevice(dxgi_device,
                                      &IID_IDCompositionDevice,
                                      &dcomp));
    check(dcomp != NULL);
    if (dcomp) {
        void* target = NULL;
        void* visual = NULL;
        check_hr(VTBL(dcomp, DCompDeviceVtbl)
                     ->CreateTargetForHwnd(dcomp, hwnd, TRUE,
                                           &target));
        check_hr(VTBL(dcomp, DCompDeviceVtbl)
                     ->CreateVisual(dcomp, &visual));
        check(target != NULL && visual != NULL);
        if (target && visual) {
            check_hr(VTBL(visual, DCompVisualVtbl)
                         ->SetContent(visual, swap_chain));
            check_hr(VTBL(target, DCompTargetVtbl)
                         ->SetRoot(target, visual));
            check_hr(VTBL(dcomp, DCompDeviceVtbl)->Commit(dcomp));
            // Present again now that composition owns the chain.
            check_hr(VTBL(swap_chain, SwapChainVtbl)
                         ->Present(swap_chain, 0, 0));
        }
        RELEASE(visual);
        RELEASE(target);
        RELEASE(dcomp);
    }
    RELEASE(dxgi_device);
    RELEASE(vertex_buffer);
    RELEASE(layout);
    RELEASE(ps);
    RELEASE(vs);
    RELEASE(rtv);
    RELEASE(back_buffer);
    RELEASE(swap_chain);
    RELEASE(context);
    RELEASE(device);
    RELEASE(factory);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_child_a = CreateWindowExA(
            0, "STATIC", "0", WS_CHILD | WS_VISIBLE, 24, 300, 120,
            22, hwnd, (HMENU)(ULONG_PTR)100, (HINSTANCE)0, NULL);
        g_child_b = CreateWindowExA(
            0, "STATIC", "dx", WS_CHILD | WS_VISIBLE, 160, 300, 120,
            22, hwnd, (HMENU)(ULONG_PTR)101, (HINSTANCE)0, NULL);
        if (!g_child_a || !g_child_b) ++g_failures;
        // Self-driving finish: the composition swap chain covers
        // the client area, so the result is also put in the
        // caption and the window closes itself after a few
        // seconds (Escape/close still work before that).
        SetTimer(hwnd, 1, 3500, NULL);
        return 0;
    case WM_TIMER:
        KillTimer(hwnd, 1);
        PostQuitMessage(g_painted && !g_failures ? 0 : 2);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (!hdc) {
            ++g_failures;
            EndPaint(hwnd, &ps);
            return 0;
        }
        if (!g_painted) {
            // Run the checks once, before painting the status.
            // Present/composition blit into the client area; the
            // status text is drawn afterwards at the bottom.
            run_gdi_checks(hwnd);
            run_user_checks(hwnd);
            run_dx_checks(hwnd);
        }
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(0, 0, 0));
        char status[96];
        if (g_failures) {
            char line_text[96];
            test_fmt_int(line_text, "FAIL: ", g_failures,
                         " check(s), lines ");
            test_fmt_int(status, line_text, g_failure_lines[0], ",");
            test_fmt_int(line_text, status, g_failure_lines[1], ",");
            test_fmt_int(status, line_text, g_failure_lines[2], "");
        } else {
            test_fmt_int(status,
                         "PASS: DXGI/D3D11/DComp + GDI checks ("
                         "failures: ",
                         0, ")");
        }
        TextOutA(hdc, 24, 270, status, test_len(status));
        SetWindowTextA(hwnd, status);
        if (!g_painted) OutputDebugStringA(status);
        const char* hint =
            "Window closes itself; exit 0 = PASS.";
        TextOutA(hdc, 24, 330, hint, test_len(hint));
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
    HWND hwnd = test_create_main(hInstance, WndProc,
                                 "SagamiTestDxgiD3d11",
                                 "DXGI / D3D11 / DComp Test", 520,
                                 400);
    if (!hwnd) return 1;
    ShowWindow(hwnd, cmdShow);
    UpdateWindow(hwnd);
    return test_message_loop();
}
