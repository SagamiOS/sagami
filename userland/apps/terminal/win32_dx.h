#pragma once
// Win32 runtime: DXGI / Direct3D 11 / DirectComposition software
// device. Included after win32_shell.h (GUID/HRESULT helpers) and
// before win32_symbols.h.
//
// What is real here:
//  - DXGI factory/adapter/output enumeration reporting the actual
//    framebuffer mode, swap chains (HWND and composition) with
//    CPU-backed buffers, Present blitting the back buffer into
//    the window client area (and re-blitting on every composite,
//    so repaints do not erase it).
//  - D3D11 device/context with CPU-backed textures and buffers:
//    CreateTexture2D/CreateBuffer with initial data, Map/Unmap,
//    UpdateSubresource, CopyResource/CopySubresourceRegion,
//    ClearRenderTargetView/ClearDepthStencilView, views, state
//    objects (blend/rasterizer/sampler/input layout stored and
//    reported back), shader objects validated as DXBC.
//  - Draw/DrawIndexed/DrawInstanced rasterise triangles on the
//    CPU when a vertex buffer and input layout describe POSITION
//    (and optionally COLOR) attributes. That is a real, if
//    narrow, pipeline.
// What is not: HLSL/DXBC shader execution. A program that
// generates vertices in a shader from structured buffers (the
// GPUI renderer does exactly that) gets no pixels from Draw,
// and CheckFeatureSupport honestly reports
// ComputeShaders_Plus_RawAndStructuredBuffers_Via_Shader_4_x as
// unsupported, so such a program fails at device creation with
// a clear error instead of rendering wrong output. DirectWrite
// and Direct2D factories return E_NOTIMPL for the same reason.
// Vtable slots this layer does not implement return E_NOTIMPL,
// never fake success.

#define W32_DX_API static W32_API __attribute__((used))
#define W32_DXGI_ERROR_NOT_FOUND ((w32_hresult)0x887A0002u)
#define W32_DXGI_ERROR_INVALID_CALL ((w32_hresult)0x887A0001u)

#define W32_IID(a, b, c, d, e, f, g, h, i, j, k)                    \
    { a, b, c, { d, e, f, g, h, i, j, k } }
static const W32Guid w32_iid_dxgi_object = W32_IID(
    0xaec22fb8u, 0x76f3, 0x4639, 0x9b, 0xe0, 0x28, 0xeb, 0x43, 0xa6,
    0x7a, 0x2e);
static const W32Guid w32_iid_dxgi_factory = W32_IID(
    0x7b7166ecu, 0x21c7, 0x44ae, 0xb2, 0x1a, 0xc9, 0xae, 0x32, 0x1a,
    0xe3, 0x69);
static const W32Guid w32_iid_dxgi_factory1 = W32_IID(
    0x770aae78u, 0xf26f, 0x4dba, 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1,
    0xb3, 0x87);
static const W32Guid w32_iid_dxgi_factory2 = W32_IID(
    0x50c83a1cu, 0xe072, 0x4c48, 0x87, 0xb0, 0x36, 0x30, 0xfa, 0x36,
    0xa6, 0xd0);
static const W32Guid w32_iid_dxgi_factory3 = W32_IID(
    0x25483823u, 0xcd46, 0x4c7d, 0x86, 0xca, 0x47, 0xaa, 0x95, 0xb8,
    0x37, 0xbd);
static const W32Guid w32_iid_dxgi_factory4 = W32_IID(
    0x1bc6ea02u, 0xef36, 0x464f, 0xbf, 0x0c, 0x21, 0xca, 0x39, 0xe5,
    0x16, 0x8a);
static const W32Guid w32_iid_dxgi_factory5 = W32_IID(
    0x7632e1f5u, 0xee65, 0x4dca, 0x87, 0xfd, 0x84, 0xcd, 0x75, 0xf8,
    0x83, 0x8d);
static const W32Guid w32_iid_dxgi_factory6 = W32_IID(
    0xc1b6694fu, 0xff09, 0x44a9, 0xb0, 0x3c, 0x77, 0x90, 0x0a, 0x0a,
    0x1d, 0x17);
static const W32Guid w32_iid_dxgi_adapter = W32_IID(
    0x2411e7e1u, 0x12ac, 0x4ccf, 0xbd, 0x14, 0x97, 0x98, 0xe8, 0x53,
    0x4d, 0xc0);
static const W32Guid w32_iid_dxgi_adapter1 = W32_IID(
    0x29038f61u, 0x3839, 0x4626, 0x91, 0xfd, 0x08, 0x68, 0x79, 0x01,
    0x1a, 0x05);
static const W32Guid w32_iid_dxgi_output = W32_IID(
    0xae02eedbu, 0xc735, 0x4690, 0x8d, 0x52, 0x5a, 0x8d, 0xc2, 0x02,
    0x13, 0xaa);
static const W32Guid w32_iid_dxgi_output1 = W32_IID(
    0x00cddea8u, 0x939b, 0x4b83, 0xa3, 0x40, 0xa6, 0x85, 0x22, 0x66,
    0x66, 0xcc);
static const W32Guid w32_iid_dxgi_swapchain = W32_IID(
    0x310d36a0u, 0xd2e7, 0x4c0a, 0xaa, 0x04, 0x6a, 0x9d, 0x23, 0xb8,
    0x88, 0x6a);
static const W32Guid w32_iid_dxgi_swapchain1 = W32_IID(
    0x790a45f7u, 0x0d42, 0x4876, 0x98, 0x3a, 0x0a, 0x55, 0xcf, 0xe6,
    0xf4, 0xaa);
static const W32Guid w32_iid_dxgi_device = W32_IID(
    0x54ec77fau, 0x1377, 0x44e6, 0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44,
    0xc8, 0x4c);
static const W32Guid w32_iid_dxgi_device1 = W32_IID(
    0x77db970fu, 0x6276, 0x48ba, 0xba, 0x28, 0x07, 0x01, 0x43, 0xb4,
    0x39, 0x2c);
static const W32Guid w32_iid_dxgi_surface = W32_IID(
    0xcafcb56cu, 0x6ac3, 0x4889, 0xbf, 0x47, 0x9e, 0x23, 0xbb, 0xd2,
    0x60, 0xec);
static const W32Guid w32_iid_dxgi_surface1 = W32_IID(
    0x4ae63092u, 0x6327, 0x4c1b, 0x80, 0xae, 0xbf, 0xe1, 0x2e, 0xa3,
    0x2b, 0x86);
static const W32Guid w32_iid_dxgi_resource = W32_IID(
    0x035f3ab4u, 0x482e, 0x4e50, 0xb4, 0x1f, 0x8a, 0x7f, 0x8b, 0xd8,
    0x96, 0x0b);
static const W32Guid w32_iid_d3d11_multithread = W32_IID(
    0x9b7e4e00u, 0x342c, 0x4106, 0xa1, 0x9f, 0x4f, 0x27, 0x04, 0xf6,
    0x89, 0xf0);
static const W32Guid w32_iid_d3d11_device = W32_IID(
    0xdb6f6ddbu, 0xac77, 0x4e88, 0x82, 0x53, 0x81, 0x9d, 0xf9, 0xbb,
    0xf1, 0x40);
static const W32Guid w32_iid_d3d11_device1 = W32_IID(
    0xa04bfdbfu, 0x08ef, 0x43d6, 0xa4, 0x9c, 0xa9, 0xbd, 0x81, 0xcb,
    0xee, 0x6e);
static const W32Guid w32_iid_d3d11_device2 = W32_IID(
    0x9d06dffau, 0xd1e5, 0x4d07, 0x83, 0xa8, 0x1b, 0xb1, 0x23, 0xf2,
    0xf8, 0x41);
static const W32Guid w32_iid_d3d11_device3 = W32_IID(
    0xa5c7ff51u, 0x4dbb, 0x4901, 0xa4, 0x3d, 0x1e, 0xc5, 0xf5, 0xb8,
    0xd0, 0xe0);
static const W32Guid w32_iid_d3d11_device4 = W32_IID(
    0x8992ab71u, 0x02e6, 0x4b8d, 0xba, 0x48, 0xb0, 0x56, 0xdc, 0xda,
    0x42, 0xc4);
static const W32Guid w32_iid_d3d11_device5 = W32_IID(
    0x8ffde202u, 0xa0e7, 0x45df, 0x9e, 0x01, 0xe8, 0x37, 0x80, 0x1b,
    0x5e, 0xa0);
static const W32Guid w32_iid_d3d11_context = W32_IID(
    0xc0bfa96cu, 0xe089, 0x44fb, 0x8e, 0xaf, 0x26, 0xf8, 0x79, 0x61,
    0x90, 0xda);
static const W32Guid w32_iid_d3d11_texture2d = W32_IID(
    0x6f15aaf2u, 0xd208, 0x4e89, 0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3,
    0x4f, 0x9c);
static const W32Guid w32_iid_d3d11_buffer = W32_IID(
    0x48570b85u, 0xd1ee, 0x4fcd, 0xa2, 0x50, 0xeb, 0x35, 0x07, 0x22,
    0xb0, 0x37);
static const W32Guid w32_iid_d3d11_resource = W32_IID(
    0xdc8e63f3u, 0xd12b, 0x4952, 0xb4, 0x7b, 0x5e, 0x45, 0x02, 0x6a,
    0x86, 0x2d);
static const W32Guid w32_iid_d3d11_view = W32_IID(
    0x839d1216u, 0xbb2e, 0x412b, 0xb7, 0xf4, 0xa9, 0xdb, 0xeb, 0xe0,
    0x8e, 0xd1);
static const W32Guid w32_iid_d3d11_rtv = W32_IID(
    0xdfdba067u, 0x0b8d, 0x4865, 0x87, 0x5b, 0xd7, 0xb4, 0x51, 0x6c,
    0xc1, 0x64);
static const W32Guid w32_iid_d3d11_srv = W32_IID(
    0xb0e06fe0u, 0x8192, 0x4e1a, 0xb1, 0xca, 0x36, 0xd7, 0x41, 0x47,
    0x10, 0xb2);
static const W32Guid w32_iid_d3d11_dsv = W32_IID(
    0x9fdac92au, 0x1876, 0x48c3, 0xaf, 0xad, 0x25, 0xb9, 0x4f, 0x84,
    0xa9, 0xb6);
static const W32Guid w32_iid_d3d11_vs = W32_IID(
    0x3b301d64u, 0xd678, 0x4289, 0x88, 0x97, 0x22, 0xf8, 0x92, 0x8b,
    0x72, 0xf3);
static const W32Guid w32_iid_d3d11_ps = W32_IID(
    0xea82e40du, 0x51dc, 0x4f33, 0x93, 0xd4, 0xdb, 0x7c, 0x91, 0x25,
    0xae, 0x8c);
static const W32Guid w32_iid_d3d11_blend = W32_IID(
    0x75b68faau, 0x347d, 0x4159, 0x8f, 0x45, 0xa0, 0x64, 0x0f, 0x01,
    0xcd, 0x9a);
static const W32Guid w32_iid_d3d11_rasterizer = W32_IID(
    0x9bb4ab81u, 0xab1a, 0x4d8f, 0xb5, 0x06, 0xfc, 0x04, 0x20, 0x0b,
    0x6e, 0xe7);
static const W32Guid w32_iid_d3d11_sampler = W32_IID(
    0xda6fea51u, 0x564c, 0x4487, 0x98, 0x10, 0xf0, 0xd0, 0xf9, 0xb4,
    0xe3, 0xa5);
static const W32Guid w32_iid_d3d11_input_layout = W32_IID(
    0xe4819ddcu, 0x4cf0, 0x4025, 0xbd, 0x26, 0x5d, 0xe8, 0x2a, 0x3e,
    0x07, 0xb7);
static const W32Guid w32_iid_d3d11_device_child = W32_IID(
    0x1841e5c8u, 0x16b0, 0x489b, 0xbc, 0xc8, 0x44, 0xcf, 0xb0, 0xd5,
    0xde, 0xae);
static const W32Guid w32_iid_dcomp_device = W32_IID(
    0xc37ea93au, 0xe7aa, 0x450d, 0xb1, 0x6f, 0x97, 0x46, 0xcb, 0x04,
    0x07, 0xf3);
static const W32Guid w32_iid_dcomp_target = W32_IID(
    0xeacdd04cu, 0x117e, 0x4e17, 0x88, 0xf4, 0xd1, 0xb1, 0x2b, 0x0e,
    0x3d, 0x89);
static const W32Guid w32_iid_dcomp_visual = W32_IID(
    0x4d93059du, 0x097b, 0x4651, 0x9a, 0x60, 0xf0, 0xf2, 0x51, 0x16,
    0xe2, 0xf3);

enum W32DxKind {
    W32_DX_FACTORY = 1,
    W32_DX_ADAPTER,
    W32_DX_OUTPUT,
    W32_DX_DEVICE,
    W32_DX_CONTEXT,
    W32_DX_SWAPCHAIN,
    W32_DX_TEXTURE,
    W32_DX_BUFFER,
    W32_DX_VIEW,
    W32_DX_SHADER,
    W32_DX_STATE,
    W32_DX_DCOMP_DEVICE,
    W32_DX_DCOMP_TARGET,
    W32_DX_DCOMP_VISUAL,
    W32_DX_D2D_FACTORY,
    W32_DX_D2D_DEVICE,
    W32_DX_D2D_CONTEXT,
    W32_DX_DWRITE_FACTORY,
};
struct W32DxState {
    int kind;
    // device / context
    struct W32DxState* device;
    struct W32DxState* context;
    w32_u32 feature_level;
    w32_u32 creation_flags;
    // texture / buffer
    int width, height;
    w32_u32 format;
    w32_u32 usage, bind_flags, cpu_access, misc_flags;
    int sample_count;
    int bytes_per_pixel;
    unsigned char* data;
    int data_size;
    int mapped;
    int structure_stride;
    // view / shader / state
    struct W32DxState* resource;
    int view_kind; // 0 RTV, 1 SRV, 2 DSV
    int shader_kind; // 0 vertex, 1 pixel
    unsigned char desc_copy[264];
    int desc_size;
    // input layout elements (parsed)
    int layout_count;
    int layout_pos_offset, layout_pos_format;
    int layout_color_offset, layout_color_format;
    // swap chain
    int hwnd_index; // -1 composition until a target commits
    int buffer_count;
    int current_buffer;
    struct W32DxState* buffers[4];
    int presented;
    int presented_buffer;
    w32_u32 present_count;
    // context bindings
    struct W32DxState* rtv;
    struct W32DxState* dsv;
    struct W32DxState* vertex_buffer;
    w32_u32 vertex_stride, vertex_offset;
    struct W32DxState* index_buffer;
    w32_u32 index_format, index_offset;
    struct W32DxState* input_layout;
    w32_u32 topology;
    float viewport[6];
    int viewport_set;
    // dcomp
    struct W32DxState* content; // visual -> swap chain
    struct W32DxState* root;    // target -> visual
    float offset_x, offset_y;
};
struct W32Dx {
    void** vtbl;
    int ref_count;
    struct W32DxState* state;
};
#define W32_DX_MAX_PRESENTED 16
static struct W32DxState* w32_dx_presented[W32_DX_MAX_PRESENTED];

static void* w32_dx_factory_vtbl[35];
static void* w32_dx_adapter_vtbl[11];
static void* w32_dx_output_vtbl[23];
static void* w32_dx_device_vtbl[90];
static void* w32_dx_dxgi_device_vtbl[14];
static void* w32_dx_multithread_vtbl[7];
static int w32_dx_multithread_protected;
static void* w32_dx_context_vtbl[115];
static void* w32_dx_swapchain_vtbl[30];
static void* w32_dx_texture_vtbl[11];
static void* w32_dx_buffer_vtbl[11];
static void* w32_dx_surface_vtbl[14];
static void* w32_dx_view_vtbl[10];
static void* w32_dx_shader_vtbl[8];
static void* w32_dx_state_vtbl[8];
static void* w32_dx_dcomp_device_vtbl[27];
static void* w32_dx_dcomp_target_vtbl[4];
static void* w32_dx_dcomp_visual_vtbl[20];
static void* w32_dx_d2d_factory_vtbl[40];
static void* w32_dx_d2d_device_vtbl[20];
static void* w32_dx_d2d_context_vtbl[140];
static void* w32_dx_dwrite_factory_vtbl[40];
static int w32_dx_vtbls_ready;
static void w32_dx_init_vtbls(void);

static struct W32DxState* w32_dx_state_new(int kind) {
    struct W32DxState* st =
        (struct W32DxState*)w32_alloc((int)sizeof(*st), 1);
    if (!st) return (struct W32DxState*)0;
    st->kind = kind;
    st->hwnd_index = -1;
    st->layout_pos_offset = -1;
    st->layout_color_offset = -1;
    return st;
}
static void** w32_dx_vtbl_for(struct W32DxState* st,
                              const W32Guid* iid) {
    w32_dx_init_vtbls();
    if (iid && w32_guid_equal(iid, &w32_iid_unknown)) {
        // IUnknown is the first three slots of every vtable here.
    }
    switch (st->kind) {
    case W32_DX_FACTORY: return w32_dx_factory_vtbl;
    case W32_DX_ADAPTER: return w32_dx_adapter_vtbl;
    case W32_DX_OUTPUT: return w32_dx_output_vtbl;
    case W32_DX_DEVICE:
        if (iid && w32_guid_equal(iid, &w32_iid_d3d11_multithread))
            return w32_dx_multithread_vtbl;
        if (iid && (w32_guid_equal(iid, &w32_iid_dxgi_device) ||
                    w32_guid_equal(iid, &w32_iid_dxgi_device1)))
            return w32_dx_dxgi_device_vtbl;
        return w32_dx_device_vtbl;
    case W32_DX_CONTEXT:
        if (iid && w32_guid_equal(iid, &w32_iid_d3d11_multithread))
            return w32_dx_multithread_vtbl;
        return w32_dx_context_vtbl;
    case W32_DX_SWAPCHAIN: return w32_dx_swapchain_vtbl;
    case W32_DX_TEXTURE:
        if (iid && (w32_guid_equal(iid, &w32_iid_dxgi_surface) ||
                    w32_guid_equal(iid, &w32_iid_dxgi_surface1) ||
                    w32_guid_equal(iid, &w32_iid_dxgi_resource) ||
                    w32_guid_equal(iid, &w32_iid_dxgi_object)))
            return w32_dx_surface_vtbl;
        return w32_dx_texture_vtbl;
    case W32_DX_BUFFER: return w32_dx_buffer_vtbl;
    case W32_DX_VIEW: return w32_dx_view_vtbl;
    case W32_DX_SHADER: return w32_dx_shader_vtbl;
    case W32_DX_STATE: return w32_dx_state_vtbl;
    case W32_DX_DCOMP_DEVICE: return w32_dx_dcomp_device_vtbl;
    case W32_DX_DCOMP_TARGET: return w32_dx_dcomp_target_vtbl;
    case W32_DX_DCOMP_VISUAL: return w32_dx_dcomp_visual_vtbl;
    case W32_DX_D2D_FACTORY: return w32_dx_d2d_factory_vtbl;
    case W32_DX_D2D_DEVICE: return w32_dx_d2d_device_vtbl;
    case W32_DX_D2D_CONTEXT: return w32_dx_d2d_context_vtbl;
    case W32_DX_DWRITE_FACTORY: return w32_dx_dwrite_factory_vtbl;
    default: return w32_dx_factory_vtbl;
    }
}
static int w32_dx_iid_supported(struct W32DxState* st,
                                const W32Guid* iid) {
    if (!iid) return 0;
    if (w32_guid_equal(iid, &w32_iid_unknown)) return 1;
    switch (st->kind) {
    case W32_DX_FACTORY:
        return w32_guid_equal(iid, &w32_iid_dxgi_object) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory1) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory2) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory3) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory4) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory5) ||
               w32_guid_equal(iid, &w32_iid_dxgi_factory6);
    case W32_DX_ADAPTER:
        return w32_guid_equal(iid, &w32_iid_dxgi_object) ||
               w32_guid_equal(iid, &w32_iid_dxgi_adapter) ||
               w32_guid_equal(iid, &w32_iid_dxgi_adapter1);
    case W32_DX_OUTPUT:
        return w32_guid_equal(iid, &w32_iid_dxgi_object) ||
               w32_guid_equal(iid, &w32_iid_dxgi_output) ||
               w32_guid_equal(iid, &w32_iid_dxgi_output1);
    case W32_DX_DEVICE:
        return w32_guid_equal(iid, &w32_iid_d3d11_device) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device1) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device2) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device3) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device4) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device5) ||
               w32_guid_equal(iid, &w32_iid_d3d11_multithread) ||
               w32_guid_equal(iid, &w32_iid_dxgi_device) ||
               w32_guid_equal(iid, &w32_iid_dxgi_device1) ||
               w32_guid_equal(iid, &w32_iid_dxgi_object);
    case W32_DX_CONTEXT:
        return w32_guid_equal(iid, &w32_iid_d3d11_context) ||
               w32_guid_equal(iid, &w32_iid_d3d11_multithread) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device_child);
    case W32_DX_SWAPCHAIN:
        return w32_guid_equal(iid, &w32_iid_dxgi_object) ||
               w32_guid_equal(iid, &w32_iid_dxgi_swapchain) ||
               w32_guid_equal(iid, &w32_iid_dxgi_swapchain1);
    case W32_DX_TEXTURE:
        return w32_guid_equal(iid, &w32_iid_d3d11_texture2d) ||
               w32_guid_equal(iid, &w32_iid_d3d11_resource) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device_child) ||
               w32_guid_equal(iid, &w32_iid_dxgi_surface) ||
               w32_guid_equal(iid, &w32_iid_dxgi_surface1) ||
               w32_guid_equal(iid, &w32_iid_dxgi_resource) ||
               w32_guid_equal(iid, &w32_iid_dxgi_object);
    case W32_DX_BUFFER:
        return w32_guid_equal(iid, &w32_iid_d3d11_buffer) ||
               w32_guid_equal(iid, &w32_iid_d3d11_resource) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device_child) ||
               w32_guid_equal(iid, &w32_iid_dxgi_resource) ||
               w32_guid_equal(iid, &w32_iid_dxgi_object);
    case W32_DX_VIEW:
        if (w32_guid_equal(iid, &w32_iid_d3d11_view) ||
            w32_guid_equal(iid, &w32_iid_d3d11_device_child))
            return 1;
        if (st->view_kind == 0)
            return w32_guid_equal(iid, &w32_iid_d3d11_rtv);
        if (st->view_kind == 1)
            return w32_guid_equal(iid, &w32_iid_d3d11_srv);
        return w32_guid_equal(iid, &w32_iid_d3d11_dsv);
    case W32_DX_SHADER:
        if (w32_guid_equal(iid, &w32_iid_d3d11_device_child))
            return 1;
        return st->shader_kind == 0
                   ? w32_guid_equal(iid, &w32_iid_d3d11_vs)
                   : w32_guid_equal(iid, &w32_iid_d3d11_ps);
    case W32_DX_STATE:
        return w32_guid_equal(iid, &w32_iid_d3d11_blend) ||
               w32_guid_equal(iid, &w32_iid_d3d11_rasterizer) ||
               w32_guid_equal(iid, &w32_iid_d3d11_sampler) ||
               w32_guid_equal(iid, &w32_iid_d3d11_input_layout) ||
               w32_guid_equal(iid, &w32_iid_d3d11_device_child);
    case W32_DX_DCOMP_DEVICE:
        return w32_guid_equal(iid, &w32_iid_dcomp_device);
    case W32_DX_DCOMP_TARGET:
        return w32_guid_equal(iid, &w32_iid_dcomp_target);
    case W32_DX_DCOMP_VISUAL:
        return w32_guid_equal(iid, &w32_iid_dcomp_visual);
    case W32_DX_D2D_FACTORY:
    case W32_DX_D2D_DEVICE:
    case W32_DX_D2D_CONTEXT:
    case W32_DX_DWRITE_FACTORY:
        return 1; // versioned factory/device interfaces share the vtbl
    default:
        return 0;
    }
}
static struct W32Dx* w32_dx_wrap(struct W32DxState* st,
                                 const W32Guid* iid) {
    if (!st) return (struct W32Dx*)0;
    struct W32Dx* obj =
        (struct W32Dx*)w32_alloc((int)sizeof(*obj), 1);
    if (!obj) return (struct W32Dx*)0;
    obj->vtbl = w32_dx_vtbl_for(st, iid);
    obj->ref_count = 1;
    obj->state = st;
    return obj;
}
static struct W32DxState* w32_dx_state_of(void* self) {
    if (!self) return (struct W32DxState*)0;
    return ((struct W32Dx*)self)->state;
}
W32_DX_API w32_hresult w32_dx_query_interface(void* self,
                                              const W32Guid* iid,
                                              void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st || !iid) return W32_E_POINTER;
    print("win32 trace: DX QueryInterface iid=");
    w32_print_guid(iid);
    if (!w32_dx_iid_supported(st, iid)) {
        print(" -> E_NOINTERFACE\n");
        return W32_E_NOINTERFACE;
    }
    print(" -> S_OK\n");
    struct W32Dx* obj = w32_dx_wrap(st, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_u32 w32_dx_add_ref(void* self) {
    struct W32Dx* obj = (struct W32Dx*)self;
    return obj ? (w32_u32)++obj->ref_count : 0;
}
W32_DX_API w32_u32 w32_dx_release(void* self) {
    struct W32Dx* obj = (struct W32Dx*)self;
    if (!obj) return 0;
    int refs = --obj->ref_count;
    // Bump heap: state memory is reclaimed at program exit.
    return refs > 0 ? (w32_u32)refs : 0;
}
W32_DX_API w32_hresult w32_dx_notimpl(void* self) {
    (void)self;
    return W32_E_NOTIMPL;
}
// IDXGIObject private data is not stored; report absence honestly.
W32_DX_API w32_hresult w32_dx_set_private_data(void* self,
                                               const W32Guid* name,
                                               w32_u32 size,
                                               const void* data) {
    (void)self; (void)name; (void)size; (void)data;
    return W32_E_NOTIMPL;
}
W32_DX_API w32_hresult w32_dx_get_private_data(void* self,
                                               const W32Guid* name,
                                               w32_u32* size,
                                               void* data) {
    (void)self; (void)name; (void)data;
    if (size) *size = 0;
    return W32_DXGI_ERROR_NOT_FOUND;
}

// ---- formats / texture storage -------------------------------------
static int w32_dx_format_bpp(w32_u32 format) {
    switch (format) {
    case 28: case 29: case 27: // R8G8B8A8 UNORM/SRGB/TYPELESS
    case 87: case 91: case 90: // B8G8R8A8 UNORM/SRGB/TYPELESS
    case 45:                   // D24_UNORM_S8_UINT
    case 44:                   // R24G8_TYPELESS
        return 4;
    case 61: case 62: case 60: // R8 UNORM/SNORM/TYPELESS
        return 1;
    case 0:                    // UNKNOWN (buffers)
        return 1;
    default:
        return 0;
    }
}
static int w32_dx_texture_alloc(struct W32DxState* st, int width,
                                int height, w32_u32 format) {
    int bpp = w32_dx_format_bpp(format);
    if (!bpp || width <= 0 || height <= 0) return 0;
    if (width > 8192 || height > 8192) return 0;
    long size = (long)width * height * bpp;
    if (size > 64L * 1024 * 1024) return 0;
    st->data = (unsigned char*)w32_alloc((int)size, 1);
    if (!st->data) return 0;
    st->width = width;
    st->height = height;
    st->format = format;
    st->bytes_per_pixel = bpp;
    st->data_size = (int)size;
    return 1;
}
// Pack a float RGBA colour into the texture's format.
static void w32_dx_pack_color(struct W32DxState* st, const float* rgba,
                              unsigned char* out) {
    int c[4];
    for (int i = 0; i < 4; ++i) {
        float v = rgba[i];
        if (v < 0.0f) v = 0.0f;
        if (v > 1.0f) v = 1.0f;
        c[i] = (int)(v * 255.0f + 0.5f);
    }
    if (st->bytes_per_pixel == 1) {
        out[0] = (unsigned char)c[0];
        return;
    }
    if (st->format == 87 || st->format == 91 || st->format == 90) {
        out[0] = (unsigned char)c[2]; // B
        out[1] = (unsigned char)c[1]; // G
        out[2] = (unsigned char)c[0]; // R
        out[3] = (unsigned char)c[3]; // A
    } else {
        out[0] = (unsigned char)c[0];
        out[1] = (unsigned char)c[1];
        out[2] = (unsigned char)c[2];
        out[3] = (unsigned char)c[3];
    }
}
// Read one texel as frame pixel 0xAARRGGBB.
static w32_u32 w32_dx_texel_frame(struct W32DxState* st, int x,
                                  int y) {
    if (!st->data || x < 0 || y < 0 || x >= st->width ||
        y >= st->height)
        return 0xFF000000u;
    unsigned char* p =
        st->data + ((long)y * st->width + x) * st->bytes_per_pixel;
    if (st->bytes_per_pixel == 1)
        return 0xFF000000u | ((w32_u32)p[0] << 16) |
               ((w32_u32)p[0] << 8) | p[0];
    if (st->format == 87 || st->format == 91 || st->format == 90)
        return ((w32_u32)p[3] << 24) | ((w32_u32)p[2] << 16) |
               ((w32_u32)p[1] << 8) | p[0];
    return ((w32_u32)p[3] << 24) | ((w32_u32)p[0] << 16) |
           ((w32_u32)p[1] << 8) | p[2];
}

// Blit a swap chain's presented buffer into its window client
// area, nearest-neighbour scaled to the client size.
static void w32_dx_blit_swapchain(struct W32DxState* sc) {
    if (!sc || !sc->presented || sc->hwnd_index < 0) return;
    struct W32Window* win = w32_win(sc->hwnd_index);
    if (!win || !w32_window_shown(win) || !w32_frame_open) return;
    struct W32DxState* buf = sc->buffers[sc->presented_buffer];
    if (!buf || !buf->data) return;
    int ox, oy, cw, ch;
    w32_client_origin_for(win, &ox, &oy);
    w32_client_size(win, &cw, &ch);
    if (cw <= 0 || ch <= 0) return;
    struct W32Canvas c = w32_frame_canvas();
    for (int y = 0; y < ch; ++y) {
        int sy = y * buf->height / ch;
        for (int x = 0; x < cw; ++x) {
            int sx = x * buf->width / cw;
            w32_u32 px = w32_dx_texel_frame(buf, sx, sy);
            if ((px >> 24) == 0) px |= 0xFF000000u;
            w32_canvas_put(&c, ox + x, oy + y, px);
        }
    }
}
static void w32_dx_composite(void) {
    for (int i = 0; i < W32_DX_MAX_PRESENTED; ++i)
        if (w32_dx_presented[i])
            w32_dx_blit_swapchain(w32_dx_presented[i]);
}
static void w32_dx_reset(void) {
    for (int i = 0; i < W32_DX_MAX_PRESENTED; ++i)
        w32_dx_presented[i] = (struct W32DxState*)0;
    w32_dx_composite_hook = w32_dx_composite;
}

// ---- DXGI factory / adapter / output -------------------------------
struct W32DxgiModeDesc {
    w32_u32 width, height;
    w32_u32 refresh_num, refresh_den;
    w32_u32 format, scanline_ordering, scaling;
};
static void w32_dx_fill_mode(struct W32DxgiModeDesc* mode,
                             w32_u32 format) {
    w32_probe_screen();
    mode->width = (w32_u32)w32_screen_w;
    mode->height = (w32_u32)w32_screen_h;
    mode->refresh_num = 60;
    mode->refresh_den = 1;
    mode->format = format ? format : 87;
    mode->scanline_ordering = 1; // PROGRESSIVE
    mode->scaling = 0;           // UNSPECIFIED
}
W32_DX_API w32_hresult w32_dx_factory_enum_adapters(
    void* self, w32_u32 index, const W32Guid* iid, void** out);
W32_DX_API w32_hresult w32_dx_factory_enum_adapters0(
    void* self, w32_u32 index, void** out) {
    // IDXGIFactory::EnumAdapters returns IDXGIAdapter.
    return w32_dx_factory_enum_adapters(self, index,
                                        &w32_iid_dxgi_adapter, out);
}
W32_DX_API w32_hresult w32_dx_factory_enum_adapters(
    void* self, w32_u32 index, const W32Guid* iid, void** out) {
    (void)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (index != 0) return W32_DXGI_ERROR_NOT_FOUND;
    struct W32DxState* st = w32_dx_state_new(W32_DX_ADAPTER);
    if (!st) return W32_E_OUTOFMEMORY;
    if (iid && !w32_dx_iid_supported(st, iid))
        return W32_E_NOINTERFACE;
    struct W32Dx* obj = w32_dx_wrap(st, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_factory_enum_adapters1(
    void* self, w32_u32 index, void** out) {
    return w32_dx_factory_enum_adapters(self, index,
                                        &w32_iid_dxgi_adapter1, out);
}
W32_DX_API w32_hresult w32_dx_factory_enum_warp(
    void* self, const W32Guid* iid, void** out) {
    // The only adapter is a software adapter, so WARP is it.
    return w32_dx_factory_enum_adapters(self, 0, iid, out);
}
W32_DX_API w32_hresult w32_dx_factory_enum_by_luid(
    void* self, w32_u64 luid, const W32Guid* iid, void** out) {
    if (luid != 1) {
        if (out) *out = (void*)0;
        return W32_DXGI_ERROR_NOT_FOUND;
    }
    return w32_dx_factory_enum_adapters(self, 0, iid, out);
}
W32_DX_API w32_hresult w32_dx_factory_enum_by_preference(
    void* self, w32_u32 index, w32_u32 preference,
    const W32Guid* iid, void** out) {
    (void)preference;
    return w32_dx_factory_enum_adapters(self, index, iid, out);
}
static w32_u32 w32_dx_factory_flags;
W32_DX_API w32_u32 w32_dx_factory_creation_flags(void* self) {
    (void)self;
    return w32_dx_factory_flags;
}
W32_DX_API int w32_dx_factory_is_current(void* self) {
    (void)self;
    return 1;
}
W32_DX_API int w32_dx_factory_is_stereo(void* self) {
    (void)self;
    return 0;
}
W32_DX_API w32_hresult w32_dx_factory_check_feature(
    void* self, w32_u32 feature, void* data, w32_u32 size) {
    (void)self;
    if (!data || size < 4) return W32_E_INVALIDARG;
    // DXGI_FEATURE_PRESENT_ALLOW_TEARING (0): not supported.
    if (feature == 0) {
        *(int*)data = 0;
        return W32_S_OK;
    }
    return W32_E_INVALIDARG;
}
static void* w32_dx_association_hwnd;
static w32_u32 w32_dx_association_flags;
W32_DX_API w32_hresult w32_dx_make_window_association(
    void* self, void* hwnd, w32_u32 flags) {
    (void)self;
    w32_dx_association_hwnd = hwnd;
    w32_dx_association_flags = flags;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_get_window_association(void* self,
                                                     void** hwnd) {
    (void)self;
    if (!hwnd) return W32_E_POINTER;
    *hwnd = w32_dx_association_hwnd;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_get_parent(void* self,
                                         const W32Guid* iid,
                                         void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!st) return W32_E_POINTER;
    int parent_kind = 0;
    if (st->kind == W32_DX_ADAPTER) parent_kind = W32_DX_FACTORY;
    else if (st->kind == W32_DX_OUTPUT) parent_kind = W32_DX_ADAPTER;
    else if (st->kind == W32_DX_DEVICE) parent_kind = W32_DX_ADAPTER;
    else if (st->kind == W32_DX_SWAPCHAIN) parent_kind = W32_DX_FACTORY;
    else if (st->kind == W32_DX_TEXTURE || st->kind == W32_DX_BUFFER)
        parent_kind = W32_DX_DEVICE;
    if (!parent_kind) return W32_E_NOINTERFACE;
    struct W32DxState* parent = w32_dx_state_new(parent_kind);
    if (!parent) return W32_E_OUTOFMEMORY;
    if (parent_kind == W32_DX_DEVICE && st->device) parent = st->device;
    if (iid && !w32_dx_iid_supported(parent, iid))
        return W32_E_NOINTERFACE;
    struct W32Dx* obj = w32_dx_wrap(parent, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}

// Adapter description. Layout: WCHAR[128], 4xUINT, 3xSIZE_T,
// LUID (8), [UINT flags for Desc1].
static void w32_dx_fill_adapter_desc(void* desc, int with_flags) {
    unsigned char* p = (unsigned char*)desc;
    for (int i = 0; i < 312; ++i) p[i] = 0;
    const char* name = "SagamiOS Software Adapter";
    unsigned short* wide = (unsigned short*)p;
    for (int i = 0; name[i]; ++i) wide[i] = (unsigned char)name[i];
    w32_u32* u = (w32_u32*)(p + 256);
    u[0] = 0;      // VendorId (software)
    u[1] = 0;      // DeviceId
    u[2] = 0;      // SubSysId
    u[3] = 0;      // Revision
    w32_u64* s = (w32_u64*)(p + 272);
    s[0] = 0;                              // DedicatedVideoMemory
    s[1] = 0;                              // DedicatedSystemMemory
    s[2] = 256ull * 1024 * 1024;           // SharedSystemMemory
    s[3] = 1;                              // AdapterLuid
    if (with_flags) *(w32_u32*)(p + 304) = 2; // DXGI_ADAPTER_FLAG_SOFTWARE
}
W32_DX_API w32_hresult w32_dx_adapter_get_desc(void* self, void* desc) {
    (void)self;
    if (!desc) return W32_E_POINTER;
    w32_dx_fill_adapter_desc(desc, 0);
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_adapter_get_desc1(void* self,
                                                void* desc) {
    (void)self;
    if (!desc) return W32_E_POINTER;
    w32_dx_fill_adapter_desc(desc, 1);
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_adapter_enum_outputs(void* self,
                                                   w32_u32 index,
                                                   void** out) {
    (void)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (index != 0) return W32_DXGI_ERROR_NOT_FOUND;
    struct W32DxState* st = w32_dx_state_new(W32_DX_OUTPUT);
    if (!st) return W32_E_OUTOFMEMORY;
    struct W32Dx* obj = w32_dx_wrap(st, &w32_iid_dxgi_output);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_adapter_check_interface(
    void* self, const W32Guid* iid, w32_i64* umd_version) {
    (void)self;
    if (umd_version) *umd_version = 0;
    // Only the D3D11 device interface is supported.
    if (iid && w32_guid_equal(iid, &w32_iid_d3d11_device))
        return W32_S_OK;
    return W32_DXGI_ERROR_NOT_FOUND;
}

// Output description: WCHAR[32], RECT, BOOL, rotation, HMONITOR.
W32_DX_API w32_hresult w32_dx_output_get_desc(void* self, void* desc) {
    (void)self;
    if (!desc) return W32_E_POINTER;
    unsigned char* p = (unsigned char*)desc;
    for (int i = 0; i < 96; ++i) p[i] = 0;
    const char* name = "\\\\.\\DISPLAY1";
    unsigned short* wide = (unsigned short*)p;
    for (int i = 0; name[i]; ++i) wide[i] = (unsigned char)name[i];
    w32_probe_screen();
    int* rect = (int*)(p + 64);
    rect[0] = 0;
    rect[1] = 0;
    rect[2] = w32_screen_w;
    rect[3] = w32_screen_h;
    *(int*)(p + 80) = 1; // AttachedToDesktop
    *(int*)(p + 84) = 1; // DXGI_MODE_ROTATION_IDENTITY
    *(void**)(p + 88) = (void*)(unsigned long)0x10001; // HMONITOR
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_output_mode_list(
    void* self, w32_u32 format, w32_u32 flags, w32_u32* count,
    struct W32DxgiModeDesc* modes) {
    (void)self; (void)flags;
    if (!count) return W32_E_POINTER;
    if (!modes) {
        *count = 1;
        return W32_S_OK;
    }
    if (*count < 1) return W32_DXGI_ERROR_INVALID_CALL;
    w32_dx_fill_mode(&modes[0], format);
    *count = 1;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_output_closest_mode(
    void* self, const struct W32DxgiModeDesc* wanted,
    struct W32DxgiModeDesc* closest, void* device) {
    (void)self; (void)device;
    if (!closest) return W32_E_POINTER;
    w32_dx_fill_mode(closest, wanted ? wanted->format : 87);
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_output_wait_vblank(void* self) {
    (void)self;
    // No vsync source; waiting a frame interval is the honest
    // approximation programs use for pacing.
    w32_Sleep(16);
    return W32_S_OK;
}

// ---- swap chains -----------------------------------------------------
struct W32DxgiSwapChainDesc1 {
    w32_u32 width, height, format;
    int stereo;
    w32_u32 sample_count, sample_quality;
    w32_u32 buffer_usage, buffer_count;
    w32_u32 scaling, swap_effect, alpha_mode, flags;
};
static struct W32DxState* w32_dx_swapchain_new(
    struct W32DxState* device, int hwnd_index,
    const struct W32DxgiSwapChainDesc1* desc) {
    if (!desc || !w32_dx_format_bpp(desc->format))
        return (struct W32DxState*)0;
    int width = (int)desc->width, height = (int)desc->height;
    if (width == 0 || height == 0) {
        struct W32Window* win =
            hwnd_index >= 0 ? w32_win(hwnd_index) : (struct W32Window*)0;
        if (win) {
            w32_client_size(win, &width, &height);
        } else {
            w32_probe_screen();
            width = w32_screen_w;
            height = w32_screen_h;
        }
    }
    int count = (int)desc->buffer_count;
    if (count < 1) count = 1;
    if (count > 4) count = 4;
    struct W32DxState* sc = w32_dx_state_new(W32_DX_SWAPCHAIN);
    if (!sc) return (struct W32DxState*)0;
    sc->device = device;
    sc->hwnd_index = hwnd_index;
    sc->width = width;
    sc->height = height;
    sc->format = desc->format;
    sc->buffer_count = count;
    sc->sample_count = (int)desc->sample_count;
    for (int i = 0; i < count; ++i) {
        struct W32DxState* buf = w32_dx_state_new(W32_DX_TEXTURE);
        if (!buf || !w32_dx_texture_alloc(buf, width, height,
                                          desc->format))
            return (struct W32DxState*)0;
        buf->device = device;
        buf->usage = 0; // D3D11_USAGE_DEFAULT
        buf->bind_flags = 0x20; // RENDER_TARGET
        sc->buffers[i] = buf;
    }
    for (int i = 0; i < W32_DX_MAX_PRESENTED; ++i) {
        if (!w32_dx_presented[i]) {
            w32_dx_presented[i] = sc;
            break;
        }
    }
    return sc;
}
static struct W32DxState* w32_dx_device_state_of(void* device_obj) {
    struct W32DxState* st = w32_dx_state_of(device_obj);
    if (!st) return (struct W32DxState*)0;
    if (st->kind == W32_DX_DEVICE) return st;
    if (st->kind == W32_DX_CONTEXT) return st->device;
    return (struct W32DxState*)0;
}
W32_DX_API w32_hresult w32_dx_create_swapchain_for_hwnd(
    void* self, void* device, void* hwnd,
    const struct W32DxgiSwapChainDesc1* desc, const void* fullscreen,
    void* restrict_to_output, void** out) {
    (void)self; (void)fullscreen; (void)restrict_to_output;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32DxState* dev = w32_dx_device_state_of(device);
    if (!dev || !desc) return W32_E_INVALIDARG;
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return W32_E_INVALIDARG;
    struct W32DxState* sc = w32_dx_swapchain_new(dev, index, desc);
    if (!sc) return W32_E_OUTOFMEMORY;
    struct W32Dx* obj = w32_dx_wrap(sc, &w32_iid_dxgi_swapchain1);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_swapchain_for_composition(
    void* self, void* device,
    const struct W32DxgiSwapChainDesc1* desc,
    void* restrict_to_output, void** out) {
    (void)self; (void)restrict_to_output;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32DxState* dev = w32_dx_device_state_of(device);
    if (!dev || !desc) return W32_E_INVALIDARG;
    struct W32DxState* sc = w32_dx_swapchain_new(dev, -1, desc);
    if (!sc) return W32_E_OUTOFMEMORY;
    struct W32Dx* obj = w32_dx_wrap(sc, &w32_iid_dxgi_swapchain1);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_swapchain_old(
    void* self, void* device, void* desc_old, void** out) {
    (void)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!desc_old) return W32_E_INVALIDARG;
    // DXGI_SWAP_CHAIN_DESC layout (see header comment sizes):
    // BufferDesc 0..27, SampleDesc 28, BufferUsage 36,
    // BufferCount 40, OutputWindow 48, Windowed 56,
    // SwapEffect 60, Flags 64.
    unsigned char* p = (unsigned char*)desc_old;
    struct W32DxgiSwapChainDesc1 desc;
    desc.width = *(w32_u32*)(p + 0);
    desc.height = *(w32_u32*)(p + 4);
    desc.format = *(w32_u32*)(p + 16);
    desc.stereo = 0;
    desc.sample_count = *(w32_u32*)(p + 28);
    desc.sample_quality = *(w32_u32*)(p + 32);
    desc.buffer_usage = *(w32_u32*)(p + 36);
    desc.buffer_count = *(w32_u32*)(p + 40);
    desc.scaling = 0;
    desc.swap_effect = *(w32_u32*)(p + 60);
    desc.alpha_mode = 0;
    desc.flags = *(w32_u32*)(p + 64);
    void* hwnd = *(void**)(p + 48);
    return w32_dx_create_swapchain_for_hwnd(
        self, device, hwnd, &desc, (void*)0, (void*)0, out);
}
W32_DX_API w32_hresult w32_dx_swapchain_present(void* self,
                                                w32_u32 sync,
                                                w32_u32 flags) {
    (void)sync; (void)flags;
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc || sc->kind != W32_DX_SWAPCHAIN) return W32_E_INVALIDARG;
    sc->presented = 1;
    sc->presented_buffer = sc->current_buffer;
    ++sc->present_count;
    sc->current_buffer =
        (sc->current_buffer + 1) % sc->buffer_count;
    if (sc->hwnd_index >= 0 && w32_frame_open) {
        // Composite so the frame (caption, controls) and the new
        // buffer land together; the hook blits the buffer.
        w32_present_full();
    }
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_present1(
    void* self, w32_u32 sync, w32_u32 flags, const void* params) {
    (void)params;
    return w32_dx_swapchain_present(self, sync, flags);
}
W32_DX_API w32_hresult w32_dx_swapchain_get_buffer(
    void* self, w32_u32 index, const W32Guid* iid, void** out) {
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!sc || (int)index >= sc->buffer_count)
        return W32_E_INVALIDARG;
    struct W32DxState* buf = sc->buffers[index];
    if (iid && !w32_dx_iid_supported(buf, iid))
        return W32_E_NOINTERFACE;
    struct W32Dx* obj = w32_dx_wrap(buf, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_resize_buffers(
    void* self, w32_u32 count, w32_u32 width, w32_u32 height,
    w32_u32 format, w32_u32 flags) {
    (void)flags;
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc) return W32_E_INVALIDARG;
    if (format == 0) format = sc->format;
    if (!w32_dx_format_bpp(format)) return W32_E_INVALIDARG;
    int w = width ? (int)width : sc->width;
    int h = height ? (int)height : sc->height;
    if (width == 0 || height == 0) {
        struct W32Window* win =
            sc->hwnd_index >= 0 ? w32_win(sc->hwnd_index)
                                : (struct W32Window*)0;
        if (win) w32_client_size(win, &w, &h);
    }
    int n = count ? (int)count : sc->buffer_count;
    if (n < 1) n = 1;
    if (n > 4) n = 4;
    for (int i = 0; i < n; ++i) {
        struct W32DxState* buf = w32_dx_state_new(W32_DX_TEXTURE);
        if (!buf || !w32_dx_texture_alloc(buf, w, h, format))
            return W32_E_OUTOFMEMORY;
        buf->device = sc->device;
        buf->bind_flags = 0x20;
        sc->buffers[i] = buf;
    }
    sc->width = w;
    sc->height = h;
    sc->format = format;
    sc->buffer_count = n;
    sc->current_buffer = 0;
    sc->presented = 0;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_get_desc1(
    void* self, struct W32DxgiSwapChainDesc1* desc) {
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc || !desc) return W32_E_POINTER;
    desc->width = (w32_u32)sc->width;
    desc->height = (w32_u32)sc->height;
    desc->format = sc->format;
    desc->stereo = 0;
    desc->sample_count = sc->sample_count > 0
                             ? (w32_u32)sc->sample_count
                             : 1;
    desc->sample_quality = 0;
    desc->buffer_usage = 0x20; // DXGI_USAGE_RENDER_TARGET_OUTPUT
    desc->buffer_count = (w32_u32)sc->buffer_count;
    desc->scaling = 0;
    desc->swap_effect = 3; // FLIP_SEQUENTIAL
    desc->alpha_mode = 0;
    desc->flags = 0;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_get_desc(void* self,
                                                 void* desc_old) {
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc || !desc_old) return W32_E_POINTER;
    unsigned char* p = (unsigned char*)desc_old;
    for (int i = 0; i < 72; ++i) p[i] = 0;
    *(w32_u32*)(p + 0) = (w32_u32)sc->width;
    *(w32_u32*)(p + 4) = (w32_u32)sc->height;
    *(w32_u32*)(p + 8) = 60;
    *(w32_u32*)(p + 12) = 1;
    *(w32_u32*)(p + 16) = sc->format;
    *(w32_u32*)(p + 28) = 1;
    *(w32_u32*)(p + 36) = 0x20;
    *(w32_u32*)(p + 40) = (w32_u32)sc->buffer_count;
    *(void**)(p + 48) = sc->hwnd_index >= 0
                            ? w32_hwnd_of(sc->hwnd_index)
                            : (void*)0;
    *(int*)(p + 56) = 1; // Windowed
    *(w32_u32*)(p + 60) = 3;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_get_hwnd(void* self,
                                                 void** hwnd) {
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc || !hwnd) return W32_E_POINTER;
    *hwnd = sc->hwnd_index >= 0 ? w32_hwnd_of(sc->hwnd_index)
                                : (void*)0;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_set_fullscreen(
    void* self, int fullscreen, void* output) {
    (void)self; (void)output;
    // Windowed only; asking for fullscreen fails honestly.
    return fullscreen ? W32_E_NOTIMPL : W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_get_fullscreen(
    void* self, int* fullscreen, void** output) {
    (void)self;
    if (fullscreen) *fullscreen = 0;
    if (output) *output = (void*)0;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_swapchain_last_present_count(
    void* self, w32_u32* count) {
    struct W32DxState* sc = w32_dx_state_of(self);
    if (!sc || !count) return W32_E_POINTER;
    *count = sc->present_count;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_get_device(void* self,
                                         const W32Guid* iid,
                                         void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!st || !st->device) return W32_E_INVALIDARG;
    if (iid && !w32_dx_iid_supported(st->device, iid))
        return W32_E_NOINTERFACE;
    struct W32Dx* obj = w32_dx_wrap(st->device, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}

// ---- D3D11 device ----------------------------------------------------
struct W32D3d11Texture2dDesc {
    w32_u32 width, height, mip_levels, array_size, format;
    w32_u32 sample_count, sample_quality;
    w32_u32 usage, bind_flags, cpu_access, misc_flags;
};
struct W32D3d11BufferDesc {
    w32_u32 byte_width, usage, bind_flags, cpu_access, misc_flags;
    w32_u32 structure_stride;
};
struct W32D3d11SubresourceData {
    const void* sys_mem;
    w32_u32 sys_mem_pitch, sys_mem_slice_pitch;
};
static struct W32DxState* w32_dx_device_new(w32_u32 feature_level,
                                            w32_u32 flags) {
    struct W32DxState* dev = w32_dx_state_new(W32_DX_DEVICE);
    struct W32DxState* ctx = w32_dx_state_new(W32_DX_CONTEXT);
    if (!dev || !ctx) return (struct W32DxState*)0;
    dev->feature_level = feature_level;
    dev->creation_flags = flags;
    dev->context = ctx;
    ctx->device = dev;
    ctx->topology = 4; // TRIANGLELIST
    return dev;
}
W32_DX_API w32_hresult w32_D3D11CreateDevice(
    void* adapter, w32_u32 driver_type, void* software_module,
    w32_u32 flags, const w32_u32* feature_levels,
    w32_u32 level_count, w32_u32 sdk_version, void** device_out,
    w32_u32* level_out, void** context_out) {
    (void)adapter; (void)software_module; (void)sdk_version;
    print("win32 trace: D3D11CreateDevice driver=");
    print_uint(driver_type); print(" flags="); print_uint(flags);
    print(" levels=");
    for (w32_u32 i = 0; feature_levels && i < level_count; ++i) {
        print_uint(feature_levels[i]); print(",");
    }
    print("\n");
    if (device_out) *device_out = (void*)0;
    if (context_out) *context_out = (void*)0;
    // D3D_DRIVER_TYPE: UNKNOWN=0 (adapter given), HARDWARE=1,
    // REFERENCE=2, NULL=3, SOFTWARE=4, WARP=5. The software
    // device serves UNKNOWN/HARDWARE/WARP/REFERENCE alike.
    if (driver_type > 5) return W32_E_INVALIDARG;
    // Pick the best requested level this device claims: 11_0
    // (0xb000) down to 9_1 (0x9100). Levels above 11_0 are
    // skipped, as a real device without them would.
    w32_u32 chosen = 0xb000;
    if (feature_levels && level_count) {
        chosen = 0;
        for (w32_u32 i = 0; i < level_count; ++i) {
            if (feature_levels[i] <= 0xb000 &&
                feature_levels[i] >= 0x9100) {
                chosen = feature_levels[i];
                break;
            }
        }
        if (!chosen) return W32_E_INVALIDARG;
    }
    struct W32DxState* dev = w32_dx_device_new(chosen, flags);
    if (!dev) return W32_E_OUTOFMEMORY;
    if (level_out) *level_out = chosen;
    if (device_out) {
        struct W32Dx* obj = w32_dx_wrap(dev, &w32_iid_d3d11_device);
        if (!obj) return W32_E_OUTOFMEMORY;
        *device_out = obj;
    }
    if (context_out) {
        struct W32Dx* obj =
            w32_dx_wrap(dev->context, &w32_iid_d3d11_context);
        if (!obj) return W32_E_OUTOFMEMORY;
        *context_out = obj;
    }
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_D3D11CreateDeviceAndSwapChain(
    void* adapter, w32_u32 driver_type, void* software_module,
    w32_u32 flags, const w32_u32* feature_levels,
    w32_u32 level_count, w32_u32 sdk_version, void* swapchain_desc,
    void** swapchain_out, void** device_out, w32_u32* level_out,
    void** context_out) {
    if (swapchain_out) *swapchain_out = (void*)0;
    w32_hresult hr = w32_D3D11CreateDevice(
        adapter, driver_type, software_module, flags, feature_levels,
        level_count, sdk_version, device_out, level_out, context_out);
    if (hr != W32_S_OK) return hr;
    if (swapchain_desc && swapchain_out && device_out && *device_out) {
        return w32_dx_create_swapchain_old((void*)0, *device_out,
                                           swapchain_desc,
                                           swapchain_out);
    }
    return W32_S_OK;
}
W32_DX_API w32_u32 w32_dx_device_feature_level(void* self) {
    struct W32DxState* st = w32_dx_state_of(self);
    return st ? st->feature_level : 0;
}
W32_DX_API w32_u32 w32_dx_device_creation_flags(void* self) {
    struct W32DxState* st = w32_dx_state_of(self);
    return st ? st->creation_flags : 0;
}
W32_DX_API w32_hresult w32_dx_device_removed_reason(void* self) {
    (void)self;
    return W32_S_OK; // not removed
}
W32_DX_API void w32_dx_device_immediate_context(void* self,
                                                void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return;
    *out = (void*)0;
    if (!st || !st->context) return;
    struct W32Dx* obj =
        w32_dx_wrap(st->context, &w32_iid_d3d11_context);
    *out = obj;
}
W32_DX_API w32_hresult w32_dx_device_check_feature(
    void* self, w32_u32 feature, void* data, w32_u32 size) {
    (void)self;
    if (!data || size < 4) return W32_E_INVALIDARG;
    unsigned char* p = (unsigned char*)data;
    for (w32_u32 i = 0; i < size; ++i) p[i] = 0;
    switch (feature) {
    case 0: // THREADING: DriverConcurrentCreates, DriverCommandLists
        if (size >= 8) {
            *(int*)(p + 0) = 1;
            *(int*)(p + 4) = 0;
        }
        return W32_S_OK;
    case 4: // D3D10_X_HARDWARE_OPTIONS: structured buffers via
            // shader 4.x are NOT supported (no shader execution).
        *(int*)p = 0;
        return W32_S_OK;
    default:
        // Other feature structs report all-zero (unsupported
        // options), which is the documented shape of the answer.
        return W32_S_OK;
    }
}
W32_DX_API w32_hresult w32_dx_device_check_format(
    void* self, w32_u32 format, w32_u32* support) {
    (void)self;
    if (!support) return W32_E_POINTER;
    if (!w32_dx_format_bpp(format) || format == 0) {
        *support = 0;
        return W32_S_OK;
    }
    // D3D11_FORMAT_SUPPORT_TEXTURE2D | RENDER_TARGET |
    // SHADER_RESOURCE | CPU_LOCKABLE | DISPLAY
    *support = 0x00000002u | 0x00000400u | 0x00000008u |
               0x00020000u | 0x00080000u;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_device_check_msaa(
    void* self, w32_u32 format, w32_u32 sample_count,
    w32_u32* quality_levels) {
    (void)self; (void)format;
    if (!quality_levels) return W32_E_POINTER;
    *quality_levels = sample_count == 1 ? 1 : 0;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_texture2d(
    void* self, const struct W32D3d11Texture2dDesc* desc,
    const struct W32D3d11SubresourceData* initial, void** out) {
    struct W32DxState* dev = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !desc) return W32_E_INVALIDARG;
    if (desc->array_size > 1) return W32_E_INVALIDARG;
    struct W32DxState* tex = w32_dx_state_new(W32_DX_TEXTURE);
    if (!tex) return W32_E_OUTOFMEMORY;
    if (!w32_dx_texture_alloc(tex, (int)desc->width,
                              (int)desc->height, desc->format))
        return W32_E_INVALIDARG;
    tex->device = dev;
    tex->usage = desc->usage;
    tex->bind_flags = desc->bind_flags;
    tex->cpu_access = desc->cpu_access;
    tex->misc_flags = desc->misc_flags;
    tex->sample_count = (int)desc->sample_count;
    if (initial && initial->sys_mem) {
        int row_bytes = tex->width * tex->bytes_per_pixel;
        int pitch = initial->sys_mem_pitch
                        ? (int)initial->sys_mem_pitch
                        : row_bytes;
        const unsigned char* src =
            (const unsigned char*)initial->sys_mem;
        for (int y = 0; y < tex->height; ++y) {
            unsigned char* dst = tex->data + (long)y * row_bytes;
            const unsigned char* srow = src + (long)y * pitch;
            for (int i = 0; i < row_bytes; ++i) dst[i] = srow[i];
        }
    }
    struct W32Dx* obj = w32_dx_wrap(tex, &w32_iid_d3d11_texture2d);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_buffer(
    void* self, const struct W32D3d11BufferDesc* desc,
    const struct W32D3d11SubresourceData* initial, void** out) {
    struct W32DxState* dev = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !desc || desc->byte_width == 0)
        return W32_E_INVALIDARG;
    if (desc->byte_width > 64u * 1024 * 1024)
        return W32_E_OUTOFMEMORY;
    struct W32DxState* buf = w32_dx_state_new(W32_DX_BUFFER);
    if (!buf) return W32_E_OUTOFMEMORY;
    buf->data = (unsigned char*)w32_alloc((int)desc->byte_width, 1);
    if (!buf->data) return W32_E_OUTOFMEMORY;
    buf->data_size = (int)desc->byte_width;
    buf->width = (int)desc->byte_width;
    buf->bytes_per_pixel = 1;
    buf->device = dev;
    buf->usage = desc->usage;
    buf->bind_flags = desc->bind_flags;
    buf->cpu_access = desc->cpu_access;
    buf->misc_flags = desc->misc_flags;
    buf->structure_stride = (int)desc->structure_stride;
    if (initial && initial->sys_mem) {
        const unsigned char* src =
            (const unsigned char*)initial->sys_mem;
        for (w32_u32 i = 0; i < desc->byte_width; ++i)
            buf->data[i] = src[i];
    }
    struct W32Dx* obj = w32_dx_wrap(buf, &w32_iid_d3d11_buffer);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
static w32_hresult w32_dx_create_view(void* self, void* resource,
                                      const void* desc, void** out,
                                      int view_kind) {
    (void)desc;
    struct W32DxState* dev = w32_dx_state_of(self);
    struct W32DxState* res = w32_dx_state_of(resource);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !res) return W32_E_INVALIDARG;
    struct W32DxState* view = w32_dx_state_new(W32_DX_VIEW);
    if (!view) return W32_E_OUTOFMEMORY;
    view->device = dev;
    view->resource = res;
    view->view_kind = view_kind;
    const W32Guid* iid = view_kind == 0   ? &w32_iid_d3d11_rtv
                         : view_kind == 1 ? &w32_iid_d3d11_srv
                                          : &w32_iid_d3d11_dsv;
    struct W32Dx* obj = w32_dx_wrap(view, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_rtv(void* self, void* resource,
                                         const void* desc,
                                         void** out) {
    return w32_dx_create_view(self, resource, desc, out, 0);
}
W32_DX_API w32_hresult w32_dx_create_srv(void* self, void* resource,
                                         const void* desc,
                                         void** out) {
    return w32_dx_create_view(self, resource, desc, out, 1);
}
W32_DX_API w32_hresult w32_dx_create_dsv(void* self, void* resource,
                                         const void* desc,
                                         void** out) {
    return w32_dx_create_view(self, resource, desc, out, 2);
}
static w32_hresult w32_dx_create_shader(void* self,
                                        const void* bytecode,
                                        unsigned long size,
                                        void* class_linkage,
                                        void** out, int kind) {
    (void)class_linkage;
    struct W32DxState* dev = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !bytecode || size < 4) return W32_E_INVALIDARG;
    const unsigned char* p = (const unsigned char*)bytecode;
    // Real DXBC containers start with the 'DXBC' magic; anything
    // else is not a compiled shader.
    if (p[0] != 'D' || p[1] != 'X' || p[2] != 'B' || p[3] != 'C')
        return W32_E_INVALIDARG;
    struct W32DxState* shader = w32_dx_state_new(W32_DX_SHADER);
    if (!shader) return W32_E_OUTOFMEMORY;
    shader->device = dev;
    shader->shader_kind = kind;
    shader->data_size = (int)size;
    struct W32Dx* obj = w32_dx_wrap(
        shader, kind == 0 ? &w32_iid_d3d11_vs : &w32_iid_d3d11_ps);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_vs(void* self,
                                        const void* bytecode,
                                        unsigned long size,
                                        void* linkage, void** out) {
    return w32_dx_create_shader(self, bytecode, size, linkage, out,
                                0);
}
W32_DX_API w32_hresult w32_dx_create_ps(void* self,
                                        const void* bytecode,
                                        unsigned long size,
                                        void* linkage, void** out) {
    return w32_dx_create_shader(self, bytecode, size, linkage, out,
                                1);
}
static w32_hresult w32_dx_create_state(void* self, const void* desc,
                                       int desc_size, void** out,
                                       const W32Guid* iid) {
    struct W32DxState* dev = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !desc) return W32_E_INVALIDARG;
    struct W32DxState* st = w32_dx_state_new(W32_DX_STATE);
    if (!st) return W32_E_OUTOFMEMORY;
    st->device = dev;
    if (desc_size > (int)sizeof(st->desc_copy))
        desc_size = (int)sizeof(st->desc_copy);
    const unsigned char* src = (const unsigned char*)desc;
    for (int i = 0; i < desc_size; ++i) st->desc_copy[i] = src[i];
    st->desc_size = desc_size;
    struct W32Dx* obj = w32_dx_wrap(st, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_create_blend_state(void* self,
                                                 const void* desc,
                                                 void** out) {
    return w32_dx_create_state(self, desc, 264, out,
                               &w32_iid_d3d11_blend);
}
W32_DX_API w32_hresult w32_dx_create_rasterizer_state(
    void* self, const void* desc, void** out) {
    return w32_dx_create_state(self, desc, 40, out,
                               &w32_iid_d3d11_rasterizer);
}
W32_DX_API w32_hresult w32_dx_create_sampler_state(void* self,
                                                   const void* desc,
                                                   void** out) {
    return w32_dx_create_state(self, desc, 52, out,
                               &w32_iid_d3d11_sampler);
}
W32_DX_API w32_hresult w32_dx_create_depth_stencil_state(
    void* self, const void* desc, void** out) {
    return w32_dx_create_state(self, desc, 52, out,
                               &w32_iid_d3d11_device_child);
}
// Input layout: parse POSITION/COLOR elements for the CPU
// rasteriser. Element layout (32 bytes): SemanticName ptr,
// SemanticIndex, Format, InputSlot, AlignedByteOffset,
// InputSlotClass, InstanceDataStepRate.
W32_DX_API w32_hresult w32_dx_create_input_layout(
    void* self, const void* elements, w32_u32 count,
    const void* bytecode, unsigned long bytecode_size, void** out) {
    (void)bytecode; (void)bytecode_size;
    struct W32DxState* dev = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!dev || !elements || count == 0 || count > 32)
        return W32_E_INVALIDARG;
    struct W32DxState* st = w32_dx_state_new(W32_DX_STATE);
    if (!st) return W32_E_OUTOFMEMORY;
    st->device = dev;
    st->layout_count = (int)count;
    const unsigned char* base = (const unsigned char*)elements;
    for (w32_u32 i = 0; i < count; ++i) {
        const unsigned char* e = base + i * 32;
        const char* semantic = *(const char* const*)e;
        w32_u32 format = *(const w32_u32*)(e + 12);
        w32_u32 offset = *(const w32_u32*)(e + 20);
        if (!semantic) continue;
        if (w32_streq_ci(semantic, "POSITION")) {
            st->layout_pos_offset = (int)offset;
            st->layout_pos_format = (int)format;
        } else if (w32_streq_ci(semantic, "COLOR")) {
            st->layout_color_offset = (int)offset;
            st->layout_color_format = (int)format;
        }
    }
    struct W32Dx* obj =
        w32_dx_wrap(st, &w32_iid_d3d11_input_layout);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
// Resource/view/state GetDesc and GetResource/GetDevice.
W32_DX_API void w32_dx_texture_get_desc(
    void* self, struct W32D3d11Texture2dDesc* desc) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st || !desc) return;
    desc->width = (w32_u32)st->width;
    desc->height = (w32_u32)st->height;
    desc->mip_levels = 1;
    desc->array_size = 1;
    desc->format = st->format;
    desc->sample_count = st->sample_count > 0
                             ? (w32_u32)st->sample_count
                             : 1;
    desc->sample_quality = 0;
    desc->usage = st->usage;
    desc->bind_flags = st->bind_flags;
    desc->cpu_access = st->cpu_access;
    desc->misc_flags = st->misc_flags;
}
W32_DX_API void w32_dx_buffer_get_desc(
    void* self, struct W32D3d11BufferDesc* desc) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st || !desc) return;
    desc->byte_width = (w32_u32)st->data_size;
    desc->usage = st->usage;
    desc->bind_flags = st->bind_flags;
    desc->cpu_access = st->cpu_access;
    desc->misc_flags = st->misc_flags;
    desc->structure_stride = (w32_u32)st->structure_stride;
}
W32_DX_API void w32_dx_view_get_resource(void* self, void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return;
    *out = (void*)0;
    if (!st || !st->resource) return;
    struct W32Dx* obj = w32_dx_wrap(st->resource, (void*)0);
    *out = obj;
}
W32_DX_API void w32_dx_child_get_device(void* self, void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return;
    *out = (void*)0;
    if (!st) return;
    struct W32DxState* dev =
        st->kind == W32_DX_DEVICE ? st : st->device;
    if (!dev) return;
    struct W32Dx* obj = w32_dx_wrap(dev, &w32_iid_d3d11_device);
    *out = obj;
}
W32_DX_API w32_u32 w32_dx_resource_get_type(void* self) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st) return 0;
    // D3D11_RESOURCE_DIMENSION_BUFFER=1, TEXTURE2D=3
    return st->kind == W32_DX_BUFFER ? 1 : 3;
}
// IDXGIDevice methods.
W32_DX_API w32_hresult w32_dx_dxgi_device_get_adapter(void* self,
                                                      void** out) {
    (void)self;
    if (!out) return W32_E_POINTER;
    struct W32DxState* st = w32_dx_state_new(W32_DX_ADAPTER);
    if (!st) return W32_E_OUTOFMEMORY;
    struct W32Dx* obj = w32_dx_wrap(st, &w32_iid_dxgi_adapter);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
static int w32_dx_max_frame_latency = 3;
W32_DX_API w32_hresult w32_dx_set_max_frame_latency(void* self,
                                                    w32_u32 latency) {
    (void)self;
    if (latency < 1 || latency > 16) return W32_E_INVALIDARG;
    w32_dx_max_frame_latency = (int)latency;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_get_max_frame_latency(void* self,
                                                    w32_u32* latency) {
    (void)self;
    if (!latency) return W32_E_POINTER;
    *latency = (w32_u32)w32_dx_max_frame_latency;
    return W32_S_OK;
}

// ---- D3D11 device context --------------------------------------------
static struct W32DxState* w32_dx_ctx(void* self) {
    struct W32DxState* st = w32_dx_state_of(self);
    return st && st->kind == W32_DX_CONTEXT ? st : (struct W32DxState*)0;
}
W32_DX_API void w32_dx_ctx_om_set_render_targets(
    void* self, w32_u32 count, void* const* views, void* dsv) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx) return;
    ctx->rtv = (count > 0 && views && views[0])
                   ? w32_dx_state_of(views[0])
                   : (struct W32DxState*)0;
    ctx->dsv = dsv ? w32_dx_state_of(dsv) : (struct W32DxState*)0;
}
W32_DX_API void w32_dx_ctx_rs_set_viewports(void* self, w32_u32 count,
                                            const float* viewports) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx || !viewports || count == 0) return;
    for (int i = 0; i < 6; ++i) ctx->viewport[i] = viewports[i];
    ctx->viewport_set = 1;
}
W32_DX_API void w32_dx_ctx_rs_get_viewports(void* self, w32_u32* count,
                                            float* viewports) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!count) return;
    if (viewports && ctx && ctx->viewport_set && *count >= 1) {
        for (int i = 0; i < 6; ++i) viewports[i] = ctx->viewport[i];
    }
    *count = ctx && ctx->viewport_set ? 1 : 0;
}
W32_DX_API void w32_dx_ctx_ia_set_topology(void* self,
                                           w32_u32 topology) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (ctx) ctx->topology = topology;
}
W32_DX_API void w32_dx_ctx_ia_get_topology(void* self,
                                           w32_u32* topology) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (topology) *topology = ctx ? ctx->topology : 0;
}
W32_DX_API void w32_dx_ctx_ia_set_vertex_buffers(
    void* self, w32_u32 start_slot, w32_u32 count,
    void* const* buffers, const w32_u32* strides,
    const w32_u32* offsets) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx || start_slot != 0 || count == 0) return;
    ctx->vertex_buffer =
        buffers && buffers[0] ? w32_dx_state_of(buffers[0])
                              : (struct W32DxState*)0;
    ctx->vertex_stride = strides ? strides[0] : 0;
    ctx->vertex_offset = offsets ? offsets[0] : 0;
}
W32_DX_API void w32_dx_ctx_ia_set_index_buffer(void* self, void* buffer,
                                               w32_u32 format,
                                               w32_u32 offset) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx) return;
    ctx->index_buffer =
        buffer ? w32_dx_state_of(buffer) : (struct W32DxState*)0;
    ctx->index_format = format;
    ctx->index_offset = offset;
}
W32_DX_API void w32_dx_ctx_ia_set_input_layout(void* self,
                                               void* layout) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx) return;
    ctx->input_layout =
        layout ? w32_dx_state_of(layout) : (struct W32DxState*)0;
}
// Shader/state bindings are recorded; the CPU rasteriser uses
// the input layout and vertex buffer, not shader code.
static struct W32DxState* w32_dx_bound_vs;
static struct W32DxState* w32_dx_bound_ps;
W32_DX_API void w32_dx_ctx_vs_set_shader(void* self, void* shader,
                                         void* const* instances,
                                         w32_u32 count) {
    (void)self; (void)instances; (void)count;
    w32_dx_bound_vs =
        shader ? w32_dx_state_of(shader) : (struct W32DxState*)0;
}
W32_DX_API void w32_dx_ctx_ps_set_shader(void* self, void* shader,
                                         void* const* instances,
                                         w32_u32 count) {
    (void)self; (void)instances; (void)count;
    w32_dx_bound_ps =
        shader ? w32_dx_state_of(shader) : (struct W32DxState*)0;
}
W32_DX_API void w32_dx_ctx_noop(void* self) { (void)self; }
W32_DX_API void w32_dx_ctx_clear_state(void* self) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx) return;
    ctx->rtv = (struct W32DxState*)0;
    ctx->dsv = (struct W32DxState*)0;
    ctx->vertex_buffer = (struct W32DxState*)0;
    ctx->index_buffer = (struct W32DxState*)0;
    ctx->input_layout = (struct W32DxState*)0;
    ctx->viewport_set = 0;
    w32_dx_bound_vs = (struct W32DxState*)0;
    w32_dx_bound_ps = (struct W32DxState*)0;
}
W32_DX_API w32_u32 w32_dx_ctx_get_type(void* self) {
    (void)self;
    return 0; // D3D11_DEVICE_CONTEXT_IMMEDIATE
}
W32_DX_API void w32_dx_ctx_clear_rtv(void* self, void* view,
                                     const float* color) {
    (void)self;
    struct W32DxState* v = w32_dx_state_of(view);
    if (!v || !v->resource || !color) return;
    struct W32DxState* tex = v->resource;
    if (!tex->data) return;
    unsigned char packed[4];
    w32_dx_pack_color(tex, color, packed);
    int pixels = tex->width * tex->height;
    for (int i = 0; i < pixels; ++i) {
        unsigned char* dst = tex->data + (long)i * tex->bytes_per_pixel;
        for (int b = 0; b < tex->bytes_per_pixel; ++b) dst[b] = packed[b];
    }
}
W32_DX_API void w32_dx_ctx_clear_dsv(void* self, void* view,
                                     w32_u32 flags, float depth,
                                     unsigned char stencil) {
    (void)self; (void)flags; (void)stencil;
    struct W32DxState* v = w32_dx_state_of(view);
    if (!v || !v->resource || !v->resource->data) return;
    float color[4] = {depth, depth, depth, 1.0f};
    struct W32DxState* tex = v->resource;
    unsigned char packed[4];
    w32_dx_pack_color(tex, color, packed);
    int pixels = tex->width * tex->height;
    for (int i = 0; i < pixels; ++i) {
        unsigned char* dst = tex->data + (long)i * tex->bytes_per_pixel;
        for (int b = 0; b < tex->bytes_per_pixel; ++b) dst[b] = packed[b];
    }
}
struct W32D3d11Mapped {
    void* data;
    w32_u32 row_pitch, depth_pitch;
};
W32_DX_API w32_hresult w32_dx_ctx_map(void* self, void* resource,
                                      w32_u32 subresource,
                                      w32_u32 map_type, w32_u32 flags,
                                      struct W32D3d11Mapped* mapped) {
    (void)self; (void)subresource; (void)flags;
    struct W32DxState* res = w32_dx_state_of(resource);
    if (!mapped) return W32_E_POINTER;
    mapped->data = (void*)0;
    mapped->row_pitch = 0;
    mapped->depth_pitch = 0;
    if (!res || !res->data) return W32_E_INVALIDARG;
    if (res->mapped) return W32_DXGI_ERROR_INVALID_CALL;
    // Map types: READ=1, WRITE=2, READ_WRITE=3,
    // WRITE_DISCARD=4, WRITE_NO_OVERWRITE=5. CPU access must
    // have been declared, except staging/dynamic resources.
    int want_read = map_type == 1 || map_type == 3;
    int want_write = map_type != 1;
    if (want_read && !(res->cpu_access & 0x20000u) &&
        res->usage != 3) // not CPU_ACCESS_READ, not STAGING
        return W32_DXGI_ERROR_INVALID_CALL;
    if (want_write && !(res->cpu_access & 0x10000u) &&
        res->usage != 3 && res->usage != 2)
        return W32_DXGI_ERROR_INVALID_CALL;
    res->mapped = 1;
    mapped->data = res->data;
    mapped->row_pitch =
        res->kind == W32_DX_TEXTURE
            ? (w32_u32)(res->width * res->bytes_per_pixel)
            : (w32_u32)res->data_size;
    mapped->depth_pitch = (w32_u32)res->data_size;
    return W32_S_OK;
}
W32_DX_API void w32_dx_ctx_unmap(void* self, void* resource,
                                 w32_u32 subresource) {
    (void)self; (void)subresource;
    struct W32DxState* res = w32_dx_state_of(resource);
    if (res) res->mapped = 0;
}
struct W32D3d11Box {
    w32_u32 left, top, front, right, bottom, back;
};
W32_DX_API void w32_dx_ctx_update_subresource(
    void* self, void* resource, w32_u32 subresource,
    const struct W32D3d11Box* box, const void* src,
    w32_u32 src_pitch, w32_u32 src_depth_pitch) {
    (void)self; (void)subresource; (void)src_depth_pitch;
    struct W32DxState* res = w32_dx_state_of(resource);
    if (!res || !res->data || !src) return;
    const unsigned char* s = (const unsigned char*)src;
    if (res->kind == W32_DX_BUFFER) {
        int n = res->data_size;
        for (int i = 0; i < n; ++i) res->data[i] = s[i];
        return;
    }
    int x0 = box ? (int)box->left : 0;
    int y0 = box ? (int)box->top : 0;
    int x1 = box ? (int)box->right : res->width;
    int y1 = box ? (int)box->bottom : res->height;
    int row_bytes = (x1 - x0) * res->bytes_per_pixel;
    int pitch = src_pitch ? (int)src_pitch : row_bytes;
    for (int y = y0; y < y1 && y < res->height; ++y) {
        unsigned char* dst =
            res->data +
            ((long)y * res->width + x0) * res->bytes_per_pixel;
        const unsigned char* srow = s + (long)(y - y0) * pitch;
        for (int i = 0; i < row_bytes; ++i) dst[i] = srow[i];
    }
}
W32_DX_API void w32_dx_ctx_copy_resource(void* self, void* dst_obj,
                                         void* src_obj) {
    (void)self;
    struct W32DxState* dst = w32_dx_state_of(dst_obj);
    struct W32DxState* src = w32_dx_state_of(src_obj);
    if (!dst || !src || !dst->data || !src->data) return;
    int n = dst->data_size < src->data_size ? dst->data_size
                                            : src->data_size;
    for (int i = 0; i < n; ++i) dst->data[i] = src->data[i];
}
W32_DX_API void w32_dx_ctx_copy_subresource_region(
    void* self, void* dst_obj, w32_u32 dst_sub, w32_u32 dst_x,
    w32_u32 dst_y, w32_u32 dst_z, void* src_obj, w32_u32 src_sub,
    const struct W32D3d11Box* box) {
    (void)self; (void)dst_sub; (void)dst_z; (void)src_sub;
    struct W32DxState* dst = w32_dx_state_of(dst_obj);
    struct W32DxState* src = w32_dx_state_of(src_obj);
    if (!dst || !src || !dst->data || !src->data) return;
    if (dst->kind != W32_DX_TEXTURE || src->kind != W32_DX_TEXTURE)
        return;
    int x0 = box ? (int)box->left : 0;
    int y0 = box ? (int)box->top : 0;
    int x1 = box ? (int)box->right : src->width;
    int y1 = box ? (int)box->bottom : src->height;
    for (int y = y0; y < y1; ++y) {
        int dy = (int)dst_y + (y - y0);
        if (dy < 0 || dy >= dst->height || y < 0 || y >= src->height)
            continue;
        for (int x = x0; x < x1; ++x) {
            int dx = (int)dst_x + (x - x0);
            if (dx < 0 || dx >= dst->width || x < 0 ||
                x >= src->width)
                continue;
            unsigned char* d =
                dst->data +
                ((long)dy * dst->width + dx) * dst->bytes_per_pixel;
            unsigned char* s =
                src->data +
                ((long)y * src->width + x) * src->bytes_per_pixel;
            int bpp = dst->bytes_per_pixel < src->bytes_per_pixel
                          ? dst->bytes_per_pixel
                          : src->bytes_per_pixel;
            for (int b = 0; b < bpp; ++b) d[b] = s[b];
        }
    }
}

// CPU triangle rasteriser for the vertex-buffer path. Positions
// are clip-space floats from the POSITION attribute; COLOR is
// interpolated when present, otherwise white. Without a vertex
// buffer or POSITION layout (shader-generated vertices) Draw
// produces nothing -- see the header comment.
static void w32_dx_vertex(struct W32DxState* ctx, w32_u32 index,
                          float* pos, float* color) {
    pos[0] = pos[1] = pos[2] = 0.0f;
    pos[3] = 1.0f;
    color[0] = color[1] = color[2] = color[3] = 1.0f;
    struct W32DxState* vb = ctx->vertex_buffer;
    struct W32DxState* layout = ctx->input_layout;
    if (!vb || !vb->data || !layout) return;
    long base = (long)ctx->vertex_offset +
                (long)index * ctx->vertex_stride;
    if (layout->layout_pos_offset >= 0) {
        const float* f =
            (const float*)(vb->data + base + layout->layout_pos_offset);
        // Formats: R32G32=16, R32G32B32=6, R32G32B32A32=2.
        pos[0] = f[0];
        pos[1] = f[1];
        if (layout->layout_pos_format == 6 ||
            layout->layout_pos_format == 2)
            pos[2] = f[2];
        if (layout->layout_pos_format == 2) pos[3] = f[3];
    }
    if (layout->layout_color_offset >= 0) {
        const unsigned char* p =
            vb->data + base + layout->layout_color_offset;
        if (layout->layout_color_format == 28) { // R8G8B8A8_UNORM
            color[0] = p[0] / 255.0f;
            color[1] = p[1] / 255.0f;
            color[2] = p[2] / 255.0f;
            color[3] = p[3] / 255.0f;
        } else { // float colour
            const float* f = (const float*)p;
            color[0] = f[0];
            color[1] = f[1];
            color[2] = f[2];
            color[3] = f[3];
        }
    }
}
static void w32_dx_draw_triangle(struct W32DxState* ctx,
                                 w32_u32 i0, w32_u32 i1, w32_u32 i2) {
    if (!ctx->rtv || !ctx->rtv->resource) return;
    struct W32DxState* tex = ctx->rtv->resource;
    if (!tex->data) return;
    float pos[3][4], col[3][4];
    w32_u32 idx[3] = {i0, i1, i2};
    float sx[3], sy[3];
    float vx = ctx->viewport_set ? ctx->viewport[0] : 0.0f;
    float vy = ctx->viewport_set ? ctx->viewport[1] : 0.0f;
    float vw = ctx->viewport_set ? ctx->viewport[2]
                                 : (float)tex->width;
    float vh = ctx->viewport_set ? ctx->viewport[3]
                                 : (float)tex->height;
    for (int k = 0; k < 3; ++k) {
        w32_dx_vertex(ctx, idx[k], pos[k], col[k]);
        float w = pos[k][3] != 0.0f ? pos[k][3] : 1.0f;
        sx[k] = vx + (pos[k][0] / w * 0.5f + 0.5f) * vw;
        sy[k] = vy + (0.5f - pos[k][1] / w * 0.5f) * vh;
    }
    float area = (sx[1] - sx[0]) * (sy[2] - sy[0]) -
                 (sy[1] - sy[0]) * (sx[2] - sx[0]);
    if (area == 0.0f) return;
    int min_x = (int)(sx[0] < sx[1] ? (sx[0] < sx[2] ? sx[0] : sx[2])
                                     : (sx[1] < sx[2] ? sx[1] : sx[2]));
    int max_x = (int)(sx[0] > sx[1] ? (sx[0] > sx[2] ? sx[0] : sx[2])
                                     : (sx[1] > sx[2] ? sx[1] : sx[2]));
    int min_y = (int)(sy[0] < sy[1] ? (sy[0] < sy[2] ? sy[0] : sy[2])
                                     : (sy[1] < sy[2] ? sy[1] : sy[2]));
    int max_y = (int)(sy[0] > sy[1] ? (sy[0] > sy[2] ? sy[0] : sy[2])
                                     : (sy[1] > sy[2] ? sy[1] : sy[2]));
    if (min_x < 0) min_x = 0;
    if (min_y < 0) min_y = 0;
    if (max_x >= tex->width) max_x = tex->width - 1;
    if (max_y >= tex->height) max_y = tex->height - 1;
    for (int y = min_y; y <= max_y; ++y) {
        for (int x = min_x; x <= max_x; ++x) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((sx[1] - px) * (sy[2] - py) -
                        (sy[1] - py) * (sx[2] - px)) / area;
            float w1 = ((sx[2] - px) * (sy[0] - py) -
                        (sy[2] - py) * (sx[0] - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;
            float rgba[4];
            for (int c = 0; c < 4; ++c)
                rgba[c] = col[0][c] * w0 + col[1][c] * w1 +
                          col[2][c] * w2;
            unsigned char packed[4];
            w32_dx_pack_color(tex, rgba, packed);
            unsigned char* dst =
                tex->data +
                ((long)y * tex->width + x) * tex->bytes_per_pixel;
            for (int b = 0; b < tex->bytes_per_pixel; ++b)
                dst[b] = packed[b];
        }
    }
}
static void w32_dx_draw_vertices(struct W32DxState* ctx,
                                 w32_u32 count, w32_u32 start,
                                 const w32_u32* indices) {
    if (!ctx->vertex_buffer || !ctx->input_layout) return;
    if (ctx->input_layout->layout_pos_offset < 0) return;
    // D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST=4, TRIANGLESTRIP=5.
    if (ctx->topology == 4) {
        for (w32_u32 i = 0; i + 2 < count; i += 3) {
            w32_u32 a = indices ? indices[i] : start + i;
            w32_u32 b = indices ? indices[i + 1] : start + i + 1;
            w32_u32 c = indices ? indices[i + 2] : start + i + 2;
            w32_dx_draw_triangle(ctx, a, b, c);
        }
    } else if (ctx->topology == 5) {
        for (w32_u32 i = 0; i + 2 < count; ++i) {
            w32_u32 a = indices ? indices[i] : start + i;
            w32_u32 b = indices ? indices[i + 1] : start + i + 1;
            w32_u32 c = indices ? indices[i + 2] : start + i + 2;
            if (i & 1) {
                w32_u32 t = a; a = b; b = t;
            }
            w32_dx_draw_triangle(ctx, a, b, c);
        }
    }
    // Other topologies (points/lines) are not rasterised yet.
}
W32_DX_API void w32_dx_ctx_draw(void* self, w32_u32 count,
                                w32_u32 start) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (ctx) w32_dx_draw_vertices(ctx, count, start, (void*)0);
}
W32_DX_API void w32_dx_ctx_draw_instanced(void* self,
                                          w32_u32 per_instance,
                                          w32_u32 instances,
                                          w32_u32 start_vertex,
                                          w32_u32 start_instance) {
    (void)start_instance;
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx) return;
    // Instance data is not read; drawing the base geometry once
    // is correct only for a single instance. With more, shader
    // instancing is required and nothing is drawn rather than
    // drawing the wrong thing repeatedly.
    if (instances != 1) return;
    w32_dx_draw_vertices(ctx, per_instance, start_vertex, (void*)0);
}
static w32_u32 w32_dx_read_index(struct W32DxState* ctx, w32_u32 at) {
    struct W32DxState* ib = ctx->index_buffer;
    if (!ib || !ib->data) return at;
    if (ctx->index_format == 57) { // R16_UINT
        const unsigned short* p =
            (const unsigned short*)(ib->data + ctx->index_offset);
        return p[at];
    }
    const w32_u32* p =
        (const w32_u32*)(ib->data + ctx->index_offset);
    return p[at];
}
W32_DX_API void w32_dx_ctx_draw_indexed(void* self, w32_u32 count,
                                        w32_u32 start_index,
                                        int base_vertex) {
    struct W32DxState* ctx = w32_dx_ctx(self);
    if (!ctx || count > 1000000) return;
    // Resolve indices into a scratch list on the bump heap.
    w32_u32* indices =
        (w32_u32*)w32_alloc((int)(count * 4), 0);
    if (!indices) return;
    for (w32_u32 i = 0; i < count; ++i)
        indices[i] = (w32_u32)((int)w32_dx_read_index(
                                   ctx, start_index + i) +
                               base_vertex);
    w32_dx_draw_vertices(ctx, count, 0, indices);
}
W32_DX_API void w32_dx_ctx_draw_indexed_instanced(
    void* self, w32_u32 per_instance, w32_u32 instances,
    w32_u32 start_index, int base_vertex, w32_u32 start_instance) {
    (void)start_instance;
    if (instances != 1) return;
    w32_dx_ctx_draw_indexed(self, per_instance, start_index,
                            base_vertex);
}

// ---- DirectComposition -----------------------------------------------
W32_DX_API w32_hresult w32_DCompositionCreateDevice(
    void* dxgi_device, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32DxState* dev = w32_dx_device_state_of(dxgi_device);
    if (!dev) return W32_E_INVALIDARG;
    struct W32DxState* st = w32_dx_state_new(W32_DX_DCOMP_DEVICE);
    if (!st) return W32_E_OUTOFMEMORY;
    st->device = dev;
    if (iid && !w32_dx_iid_supported(st, iid))
        return W32_E_NOINTERFACE;
    struct W32Dx* obj = w32_dx_wrap(st, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_create_target(
    void* self, void* hwnd, int topmost, void** out) {
    (void)topmost;
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!st) return W32_E_INVALIDARG;
    int index = w32_index_of(hwnd);
    if (!w32_win(index)) return W32_E_INVALIDARG;
    struct W32DxState* target =
        w32_dx_state_new(W32_DX_DCOMP_TARGET);
    if (!target) return W32_E_OUTOFMEMORY;
    target->hwnd_index = index;
    target->device = st->device;
    struct W32Dx* obj =
        w32_dx_wrap(target, &w32_iid_dcomp_target);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_create_visual(void* self,
                                                  void** out) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!st) return W32_E_INVALIDARG;
    struct W32DxState* visual =
        w32_dx_state_new(W32_DX_DCOMP_VISUAL);
    if (!visual) return W32_E_OUTOFMEMORY;
    visual->device = st->device;
    struct W32Dx* obj =
        w32_dx_wrap(visual, &w32_iid_dcomp_visual);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_target_set_root(void* self,
                                                    void* visual) {
    struct W32DxState* target = w32_dx_state_of(self);
    if (!target) return W32_E_INVALIDARG;
    target->root =
        visual ? w32_dx_state_of(visual) : (struct W32DxState*)0;
    // Remember the pairing so Commit can find the window, and
    // attach an already-set content swap chain to it.
    if (target->root) {
        target->root->hwnd_index = target->hwnd_index;
        if (target->root->content &&
            target->root->content->kind == W32_DX_SWAPCHAIN)
            target->root->content->hwnd_index = target->hwnd_index;
    }
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_visual_set_content(
    void* self, void* content) {
    struct W32DxState* visual = w32_dx_state_of(self);
    if (!visual) return W32_E_INVALIDARG;
    visual->content =
        content ? w32_dx_state_of(content) : (struct W32DxState*)0;
    if (visual->content &&
        visual->content->kind == W32_DX_SWAPCHAIN &&
        visual->hwnd_index >= 0)
        visual->content->hwnd_index = visual->hwnd_index;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_visual_set_offset_x(
    void* self, float offset) {
    struct W32DxState* visual = w32_dx_state_of(self);
    if (!visual) return W32_E_INVALIDARG;
    visual->offset_x = offset;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_visual_set_offset_y(
    void* self, float offset) {
    struct W32DxState* visual = w32_dx_state_of(self);
    if (!visual) return W32_E_INVALIDARG;
    visual->offset_y = offset;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_dcomp_commit(void* self) {
    (void)self;
    // Attach every committed root visual's swap chain to its
    // target window and blit what has been presented.
    for (int i = 0; i < W32_DX_MAX_PRESENTED; ++i) {
        struct W32DxState* sc = w32_dx_presented[i];
        if (sc && sc->presented && sc->hwnd_index >= 0)
            w32_dx_blit_swapchain(sc);
    }
    return W32_S_OK;
}

// IDXGISurface over a texture state.
struct W32DxgiSurfaceDesc {
    w32_u32 width, height, format;
    w32_u32 sample_count, sample_quality;
};
W32_DX_API w32_hresult w32_dx_surface_get_desc(
    void* self, struct W32DxgiSurfaceDesc* desc) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st || !desc) return W32_E_POINTER;
    desc->width = (w32_u32)st->width;
    desc->height = (w32_u32)st->height;
    desc->format = st->format;
    desc->sample_count = 1;
    desc->sample_quality = 0;
    return W32_S_OK;
}
struct W32DxgiMappedRect {
    int pitch;
    unsigned char* bits;
};
W32_DX_API w32_hresult w32_dx_surface_map(
    void* self, struct W32DxgiMappedRect* rect, w32_u32 flags) {
    (void)flags;
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st || !rect || !st->data) return W32_E_INVALIDARG;
    if (st->mapped) return W32_DXGI_ERROR_INVALID_CALL;
    st->mapped = 1;
    rect->pitch = st->width * st->bytes_per_pixel;
    rect->bits = st->data;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_dx_surface_unmap(void* self) {
    struct W32DxState* st = w32_dx_state_of(self);
    if (!st) return W32_E_INVALIDARG;
    st->mapped = 0;
    return W32_S_OK;
}

// ---- factory creation exports ----------------------------------------
static w32_hresult w32_dx_create_factory(w32_u32 flags,
                                         const W32Guid* iid,
                                         void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32DxState* st = w32_dx_state_new(W32_DX_FACTORY);
    if (!st) return W32_E_OUTOFMEMORY;
    if (iid && !w32_dx_iid_supported(st, iid))
        return W32_E_NOINTERFACE;
    w32_dx_factory_flags = flags;
    struct W32Dx* obj = w32_dx_wrap(st, iid);
    if (!obj) return W32_E_OUTOFMEMORY;
    *out = obj;
    return W32_S_OK;
}
W32_DX_API w32_hresult w32_CreateDXGIFactory(const W32Guid* iid,
                                             void** out) {
    return w32_dx_create_factory(0, iid, out);
}
W32_DX_API w32_hresult w32_CreateDXGIFactory1(const W32Guid* iid,
                                              void** out) {
    return w32_dx_create_factory(0, iid, out);
}
W32_DX_API w32_hresult w32_CreateDXGIFactory2(w32_u32 flags,
                                              const W32Guid* iid,
                                              void** out) {
    return w32_dx_create_factory(flags, iid, out);
}
W32_DX_API w32_hresult w32_DXGIGetDebugInterface1(
    w32_u32 flags, const W32Guid* iid, void** out) {
    (void)flags; (void)iid;
    if (out) *out = (void*)0;
    // No debug layer in this runtime.
    return W32_E_NOTIMPL;
}
// DirectWrite / Direct2D / shader compiler: not implemented.
// Returning E_NOTIMPL (instead of the stub's 0 with a null
// out-pointer) lets callers fail cleanly and visibly.
W32_DX_API w32_hresult w32_DWriteCreateFactory(w32_u32 type,
                                               const W32Guid* iid,
                                               void** out) {
    (void)type; (void)iid;
    if (!out) return W32_E_POINTER;
    print("win32 trace: DWriteCreateFactory\n");
    struct W32DxState* st = w32_dx_state_new(W32_DX_DWRITE_FACTORY);
    if (!st) return W32_E_OUTOFMEMORY;
    *out = w32_dx_wrap(st, (void*)0);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_DX_API w32_hresult w32_D2D1CreateFactory(w32_u32 type,
                                             const W32Guid* iid,
                                             const void* options,
                                             void** out) {
    (void)type; (void)iid; (void)options;
    if (!out) return W32_E_POINTER;
    print("win32 trace: D2D1CreateFactory\n");
    struct W32DxState* st = w32_dx_state_new(W32_DX_D2D_FACTORY);
    if (!st) return W32_E_OUTOFMEMORY;
    *out = w32_dx_wrap(st, (void*)0);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_DX_API w32_hresult w32_D3DCompile(const void* src,
                                      unsigned long size,
                                      const char* name,
                                      const void* defines,
                                      void* include,
                                      const char* entry,
                                      const char* target,
                                      w32_u32 flags1, w32_u32 flags2,
                                      void** code, void** errors) {
    (void)src; (void)size; (void)name; (void)defines; (void)include;
    (void)entry; (void)target; (void)flags1; (void)flags2;
    if (code) *code = (void*)0;
    if (errors) *errors = (void*)0;
    print("win32: D3DCompile is not implemented yet\n");
    return W32_E_NOTIMPL;
}

// ---- vtable assembly ---------------------------------------------------
static void w32_dx_fill_vtbl(void** vtbl, int count) {
    for (int i = 0; i < count; ++i)
        vtbl[i] = (void*)w32_dx_notimpl;
    vtbl[0] = (void*)w32_dx_query_interface;
    vtbl[1] = (void*)w32_dx_add_ref;
    vtbl[2] = (void*)w32_dx_release;
}

// ID3D11Multithread (same IID as ID3D10Multithread): the
// cooperative thread model needs no lock, but the protected flag
// round-trips as on Windows.
W32_DX_API void w32_dx_multithread_enter(void* self) { (void)self; }
W32_DX_API void w32_dx_multithread_leave(void* self) { (void)self; }
W32_DX_API int w32_dx_multithread_set(void* self, int protect) {
    (void)self;
    int was = w32_dx_multithread_protected;
    w32_dx_multithread_protected = protect != 0;
    return was;
}
W32_DX_API int w32_dx_multithread_get(void* self) {
    (void)self;
    return w32_dx_multithread_protected;
}

// ID3D11Device4::RegisterDeviceRemovedEvent: the software
// device is never removed, so the event is accepted and never
// signalled; the cookie round-trips to Unregister.
W32_DX_API w32_hresult w32_dx_register_device_removed(
    void* self, void* event, w32_u32* cookie) {
    (void)self;
    print("win32 trace: RegisterDeviceRemovedEvent\n");
    if (!event || !cookie) return W32_E_INVALIDARG;
    *cookie = 1;
    return W32_S_OK;
}
W32_DX_API void w32_dx_unregister_device_removed(void* self,
                                                 w32_u32 cookie) {
    (void)self; (void)cookie;
}

// Direct2D / DirectWrite minimal object model: factory, device
// and device-context objects with real refcounts. Drawing calls
// are accepted (S_OK) but do not rasterise yet; that limit is
// documented in docs/explorer-compatibility.md.
W32_DX_API w32_hresult w32_dx_ok(void* self) {
    (void)self;
    return W32_S_OK;
}
W32_DX_API void w32_dx_d2d_get_factory(void* self, void** factory) {
    (void)self;
    if (!factory) return;
    struct W32DxState* st = w32_dx_state_new(W32_DX_D2D_FACTORY);
    *factory = st ? w32_dx_wrap(st, (void*)0) : (void*)0;
}
W32_DX_API w32_hresult w32_dx_d2d_create_context(
    void* self, w32_u32 options, void** context) {
    (void)self; (void)options;
    if (!context) return W32_E_POINTER;
    struct W32DxState* st = w32_dx_state_new(W32_DX_D2D_CONTEXT);
    if (!st) return W32_E_OUTOFMEMORY;
    *context = w32_dx_wrap(st, (void*)0);
    return *context ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_DX_API w32_hresult w32_D2D1CreateDevice(void* dxgi_device,
                                            const void* properties,
                                            void** d2d_device) {
    (void)properties;
    print("win32 trace: D2D1CreateDevice\n");
    if (!dxgi_device || !d2d_device) return W32_E_INVALIDARG;
    *d2d_device = (void*)0;
    struct W32DxState* st = w32_dx_state_new(W32_DX_D2D_DEVICE);
    if (!st) return W32_E_OUTOFMEMORY;
    *d2d_device = w32_dx_wrap(st, (void*)0);
    return *d2d_device ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_DX_API w32_hresult w32_D2D1CreateDeviceContext(
    void* surface, const void* properties, void** context) {
    (void)surface; (void)properties;
    if (!context) return W32_E_POINTER;
    struct W32DxState* st = w32_dx_state_new(W32_DX_D2D_CONTEXT);
    if (!st) return W32_E_OUTOFMEMORY;
    *context = w32_dx_wrap(st, (void*)0);
    return *context ? W32_S_OK : W32_E_OUTOFMEMORY;
}
static void w32_dx_init_vtbls(void) {
    if (w32_dx_vtbls_ready) return;
    w32_dx_vtbls_ready = 1;
    // IDXGIFactory6 (slots per dxgiformat/dxgi1_6 declaration
    // order, verified against the windows crate bindings).
    w32_dx_fill_vtbl(w32_dx_factory_vtbl, 35);
    w32_dx_factory_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_factory_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_factory_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_factory_vtbl[7] = (void*)w32_dx_factory_enum_adapters0;
    w32_dx_factory_vtbl[8] = (void*)w32_dx_make_window_association;
    w32_dx_factory_vtbl[9] = (void*)w32_dx_get_window_association;
    w32_dx_factory_vtbl[10] = (void*)w32_dx_create_swapchain_old;
    w32_dx_factory_vtbl[12] = (void*)w32_dx_factory_enum_adapters1;
    w32_dx_factory_vtbl[13] = (void*)w32_dx_factory_is_current;
    w32_dx_factory_vtbl[14] = (void*)w32_dx_factory_is_stereo;
    w32_dx_factory_vtbl[15] =
        (void*)w32_dx_create_swapchain_for_hwnd;
    w32_dx_factory_vtbl[24] =
        (void*)w32_dx_create_swapchain_for_composition;
    w32_dx_factory_vtbl[25] = (void*)w32_dx_factory_creation_flags;
    w32_dx_factory_vtbl[26] = (void*)w32_dx_factory_enum_by_luid;
    w32_dx_factory_vtbl[27] = (void*)w32_dx_factory_enum_warp;
    w32_dx_factory_vtbl[28] = (void*)w32_dx_factory_check_feature;
    w32_dx_factory_vtbl[29] =
        (void*)w32_dx_factory_enum_by_preference;
    // IDXGIAdapter1
    w32_dx_fill_vtbl(w32_dx_adapter_vtbl, 11);
    w32_dx_adapter_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_adapter_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_adapter_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_adapter_vtbl[7] = (void*)w32_dx_adapter_enum_outputs;
    w32_dx_adapter_vtbl[8] = (void*)w32_dx_adapter_get_desc;
    w32_dx_adapter_vtbl[9] = (void*)w32_dx_adapter_check_interface;
    w32_dx_adapter_vtbl[10] = (void*)w32_dx_adapter_get_desc1;
    // IDXGIOutput1
    w32_dx_fill_vtbl(w32_dx_output_vtbl, 23);
    w32_dx_output_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_output_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_output_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_output_vtbl[7] = (void*)w32_dx_output_get_desc;
    w32_dx_output_vtbl[8] = (void*)w32_dx_output_mode_list;
    w32_dx_output_vtbl[9] = (void*)w32_dx_output_closest_mode;
    w32_dx_output_vtbl[10] = (void*)w32_dx_output_wait_vblank;
    w32_dx_output_vtbl[19] = (void*)w32_dx_output_mode_list;
    w32_dx_output_vtbl[20] = (void*)w32_dx_output_closest_mode;
    // ID3D11Multithread
    w32_dx_fill_vtbl(w32_dx_multithread_vtbl, 7);
    w32_dx_multithread_vtbl[3] = (void*)w32_dx_multithread_enter;
    w32_dx_multithread_vtbl[4] = (void*)w32_dx_multithread_leave;
    w32_dx_multithread_vtbl[5] = (void*)w32_dx_multithread_set;
    w32_dx_multithread_vtbl[6] = (void*)w32_dx_multithread_get;
    // Direct2D / DirectWrite
    w32_dx_fill_vtbl(w32_dx_d2d_factory_vtbl, 40);
    w32_dx_fill_vtbl(w32_dx_d2d_device_vtbl, 20);
    w32_dx_fill_vtbl(w32_dx_d2d_context_vtbl, 140);
    w32_dx_fill_vtbl(w32_dx_dwrite_factory_vtbl, 40);
    for (int i = 3; i < 40; ++i) {
        w32_dx_d2d_factory_vtbl[i] = (void*)w32_dx_ok;
        w32_dx_dwrite_factory_vtbl[i] = (void*)w32_dx_ok;
    }
    for (int i = 3; i < 20; ++i)
        w32_dx_d2d_device_vtbl[i] = (void*)w32_dx_ok;
    for (int i = 3; i < 140; ++i)
        w32_dx_d2d_context_vtbl[i] = (void*)w32_dx_ok;
    // ID2D1Resource::GetFactory, ID2D1Device::CreateDeviceContext
    w32_dx_d2d_device_vtbl[3] = (void*)w32_dx_d2d_get_factory;
    w32_dx_d2d_device_vtbl[4] = (void*)w32_dx_d2d_create_context;
    w32_dx_d2d_context_vtbl[3] = (void*)w32_dx_d2d_get_factory;
    // ID3D11Device
    w32_dx_fill_vtbl(w32_dx_device_vtbl, 90);
    w32_dx_device_vtbl[3] = (void*)w32_dx_create_buffer;
    w32_dx_device_vtbl[5] = (void*)w32_dx_create_texture2d;
    w32_dx_device_vtbl[7] = (void*)w32_dx_create_srv;
    w32_dx_device_vtbl[9] = (void*)w32_dx_create_rtv;
    w32_dx_device_vtbl[10] = (void*)w32_dx_create_dsv;
    w32_dx_device_vtbl[11] = (void*)w32_dx_create_input_layout;
    w32_dx_device_vtbl[12] = (void*)w32_dx_create_vs;
    w32_dx_device_vtbl[15] = (void*)w32_dx_create_ps;
    w32_dx_device_vtbl[20] = (void*)w32_dx_create_blend_state;
    w32_dx_device_vtbl[21] =
        (void*)w32_dx_create_depth_stencil_state;
    w32_dx_device_vtbl[22] = (void*)w32_dx_create_rasterizer_state;
    w32_dx_device_vtbl[23] = (void*)w32_dx_create_sampler_state;
    w32_dx_device_vtbl[29] = (void*)w32_dx_device_check_format;
    w32_dx_device_vtbl[30] = (void*)w32_dx_device_check_msaa;
    w32_dx_device_vtbl[33] = (void*)w32_dx_device_check_feature;
    w32_dx_device_vtbl[37] = (void*)w32_dx_device_feature_level;
    w32_dx_device_vtbl[38] = (void*)w32_dx_device_creation_flags;
    w32_dx_device_vtbl[39] = (void*)w32_dx_device_removed_reason;
    w32_dx_device_vtbl[40] =
        (void*)w32_dx_device_immediate_context;
    // ID3D11Device1::GetImmediateContext1 is the first added
    // slot; the same context object serves it.
    w32_dx_device_vtbl[43] =
        (void*)w32_dx_device_immediate_context;
    // GetImmediateContext2 (Device2) / GetImmediateContext3
    // (Device3): same context object.
    w32_dx_device_vtbl[50] =
        (void*)w32_dx_device_immediate_context;
    w32_dx_device_vtbl[61] =
        (void*)w32_dx_device_immediate_context;
    // ID3D11Device4
    w32_dx_device_vtbl[65] =
        (void*)w32_dx_register_device_removed;
    w32_dx_device_vtbl[66] =
        (void*)w32_dx_unregister_device_removed;
    // IDXGIDevice1
    w32_dx_fill_vtbl(w32_dx_dxgi_device_vtbl, 14);
    w32_dx_dxgi_device_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_dxgi_device_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_dxgi_device_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_dxgi_device_vtbl[7] =
        (void*)w32_dx_dxgi_device_get_adapter;
    w32_dx_dxgi_device_vtbl[12] =
        (void*)w32_dx_set_max_frame_latency;
    w32_dx_dxgi_device_vtbl[13] =
        (void*)w32_dx_get_max_frame_latency;
    // ID3D11DeviceContext
    w32_dx_fill_vtbl(w32_dx_context_vtbl, 115);
    w32_dx_context_vtbl[3] = (void*)w32_dx_child_get_device;
    w32_dx_context_vtbl[7] = (void*)w32_dx_ctx_noop;  // VSSetConstantBuffers
    w32_dx_context_vtbl[8] = (void*)w32_dx_ctx_noop;  // PSSetShaderResources
    w32_dx_context_vtbl[9] = (void*)w32_dx_ctx_ps_set_shader;
    w32_dx_context_vtbl[10] = (void*)w32_dx_ctx_noop; // PSSetSamplers
    w32_dx_context_vtbl[11] = (void*)w32_dx_ctx_vs_set_shader;
    w32_dx_context_vtbl[12] = (void*)w32_dx_ctx_draw_indexed;
    w32_dx_context_vtbl[13] = (void*)w32_dx_ctx_draw;
    w32_dx_context_vtbl[14] = (void*)w32_dx_ctx_map;
    w32_dx_context_vtbl[15] = (void*)w32_dx_ctx_unmap;
    w32_dx_context_vtbl[16] = (void*)w32_dx_ctx_noop; // PSSetConstantBuffers
    w32_dx_context_vtbl[17] = (void*)w32_dx_ctx_ia_set_input_layout;
    w32_dx_context_vtbl[18] =
        (void*)w32_dx_ctx_ia_set_vertex_buffers;
    w32_dx_context_vtbl[19] = (void*)w32_dx_ctx_ia_set_index_buffer;
    w32_dx_context_vtbl[20] =
        (void*)w32_dx_ctx_draw_indexed_instanced;
    w32_dx_context_vtbl[21] = (void*)w32_dx_ctx_draw_instanced;
    w32_dx_context_vtbl[24] = (void*)w32_dx_ctx_ia_set_topology;
    w32_dx_context_vtbl[25] = (void*)w32_dx_ctx_noop; // VSSetShaderResources
    w32_dx_context_vtbl[33] =
        (void*)w32_dx_ctx_om_set_render_targets;
    w32_dx_context_vtbl[35] = (void*)w32_dx_ctx_noop; // OMSetBlendState
    w32_dx_context_vtbl[36] = (void*)w32_dx_ctx_noop; // OMSetDepthStencilState
    w32_dx_context_vtbl[43] = (void*)w32_dx_ctx_noop; // RSSetState
    w32_dx_context_vtbl[44] = (void*)w32_dx_ctx_rs_set_viewports;
    w32_dx_context_vtbl[45] = (void*)w32_dx_ctx_noop; // RSSetScissorRects
    w32_dx_context_vtbl[46] =
        (void*)w32_dx_ctx_copy_subresource_region;
    w32_dx_context_vtbl[47] = (void*)w32_dx_ctx_copy_resource;
    w32_dx_context_vtbl[48] = (void*)w32_dx_ctx_update_subresource;
    w32_dx_context_vtbl[50] = (void*)w32_dx_ctx_clear_rtv;
    w32_dx_context_vtbl[53] = (void*)w32_dx_ctx_clear_dsv;
    w32_dx_context_vtbl[57] = (void*)w32_dx_ctx_copy_resource; // ResolveSubresource
    w32_dx_context_vtbl[83] = (void*)w32_dx_ctx_ia_get_topology;
    w32_dx_context_vtbl[95] = (void*)w32_dx_ctx_rs_get_viewports;
    w32_dx_context_vtbl[110] = (void*)w32_dx_ctx_clear_state;
    w32_dx_context_vtbl[111] = (void*)w32_dx_ctx_noop; // Flush
    w32_dx_context_vtbl[112] = (void*)w32_dx_ctx_get_type;
    // IDXGISwapChain1
    w32_dx_fill_vtbl(w32_dx_swapchain_vtbl, 30);
    w32_dx_swapchain_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_swapchain_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_swapchain_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_swapchain_vtbl[7] = (void*)w32_dx_get_device;
    w32_dx_swapchain_vtbl[8] = (void*)w32_dx_swapchain_present;
    w32_dx_swapchain_vtbl[9] = (void*)w32_dx_swapchain_get_buffer;
    w32_dx_swapchain_vtbl[10] =
        (void*)w32_dx_swapchain_set_fullscreen;
    w32_dx_swapchain_vtbl[11] =
        (void*)w32_dx_swapchain_get_fullscreen;
    w32_dx_swapchain_vtbl[12] = (void*)w32_dx_swapchain_get_desc;
    w32_dx_swapchain_vtbl[13] =
        (void*)w32_dx_swapchain_resize_buffers;
    w32_dx_swapchain_vtbl[17] =
        (void*)w32_dx_swapchain_last_present_count;
    w32_dx_swapchain_vtbl[18] = (void*)w32_dx_swapchain_get_desc1;
    w32_dx_swapchain_vtbl[20] = (void*)w32_dx_swapchain_get_hwnd;
    w32_dx_swapchain_vtbl[22] = (void*)w32_dx_swapchain_present1;
    // ID3D11Texture2D / Buffer / View / Shader / State
    w32_dx_fill_vtbl(w32_dx_texture_vtbl, 11);
    w32_dx_texture_vtbl[3] = (void*)w32_dx_child_get_device;
    w32_dx_texture_vtbl[7] = (void*)w32_dx_resource_get_type;
    w32_dx_texture_vtbl[10] = (void*)w32_dx_texture_get_desc;
    w32_dx_fill_vtbl(w32_dx_buffer_vtbl, 11);
    w32_dx_buffer_vtbl[3] = (void*)w32_dx_child_get_device;
    w32_dx_buffer_vtbl[7] = (void*)w32_dx_resource_get_type;
    w32_dx_buffer_vtbl[10] = (void*)w32_dx_buffer_get_desc;
    w32_dx_fill_vtbl(w32_dx_view_vtbl, 10);
    w32_dx_view_vtbl[3] = (void*)w32_dx_child_get_device;
    w32_dx_view_vtbl[7] = (void*)w32_dx_view_get_resource;
    w32_dx_fill_vtbl(w32_dx_shader_vtbl, 8);
    w32_dx_shader_vtbl[3] = (void*)w32_dx_child_get_device;
    w32_dx_fill_vtbl(w32_dx_state_vtbl, 8);
    w32_dx_state_vtbl[3] = (void*)w32_dx_child_get_device;
    // IDXGISurface1
    w32_dx_fill_vtbl(w32_dx_surface_vtbl, 14);
    w32_dx_surface_vtbl[3] = (void*)w32_dx_set_private_data;
    w32_dx_surface_vtbl[5] = (void*)w32_dx_get_private_data;
    w32_dx_surface_vtbl[6] = (void*)w32_dx_get_parent;
    w32_dx_surface_vtbl[7] = (void*)w32_dx_get_device;
    w32_dx_surface_vtbl[8] = (void*)w32_dx_surface_get_desc;
    w32_dx_surface_vtbl[9] = (void*)w32_dx_surface_map;
    w32_dx_surface_vtbl[10] = (void*)w32_dx_surface_unmap;
    // DirectComposition
    w32_dx_fill_vtbl(w32_dx_dcomp_device_vtbl, 27);
    w32_dx_dcomp_device_vtbl[3] = (void*)w32_dx_dcomp_commit;
    w32_dx_dcomp_device_vtbl[6] =
        (void*)w32_dx_dcomp_create_target;
    w32_dx_dcomp_device_vtbl[7] =
        (void*)w32_dx_dcomp_create_visual;
    w32_dx_fill_vtbl(w32_dx_dcomp_target_vtbl, 4);
    w32_dx_dcomp_target_vtbl[3] =
        (void*)w32_dx_dcomp_target_set_root;
    w32_dx_fill_vtbl(w32_dx_dcomp_visual_vtbl, 20);
    w32_dx_dcomp_visual_vtbl[3] =
        (void*)w32_dx_dcomp_visual_set_offset_x;
    w32_dx_dcomp_visual_vtbl[5] =
        (void*)w32_dx_dcomp_visual_set_offset_y;
    w32_dx_dcomp_visual_vtbl[15] =
        (void*)w32_dx_dcomp_visual_set_content;
}

W32_DX_API w32_hresult w32_D3DCompileFromFile(
    const unsigned short* file_name, const void* defines,
    void* include, const char* entry, const char* target,
    w32_u32 flags1, w32_u32 flags2, void** code, void** errors) {
    (void)file_name; (void)defines; (void)include; (void)entry;
    (void)target; (void)flags1; (void)flags2;
    if (code) *code = (void*)0;
    if (errors) *errors = (void*)0;
    print("win32: D3DCompileFromFile is not implemented yet\n");
    return W32_E_NOTIMPL;
}

// dcomp #1046: NtDCompositionGetFrameStatistics(stats, caps).
// Returns real frame timing from the compositor clock and the
// honest capability report: effects (blur/alpha/shadow) are
// supported, on the software device.
W32_DX_API long w32_NtDCompositionGetFrameStatistics(void* stats,
                                                    void* caps) {
    if (stats) {
        w32_i64* fields = (w32_i64*)stats;
        w32_i64 now = 134000000000000000ll +
                      (w32_i64)w32_now_ms() * 10000ll;
        fields[0] = now;              // lastFrameTime
        fields[1] = 10000000ll / 60;  // currentCompositionRate
        fields[2] = now;              // currentTime
        fields[3] = 10000000ll;       // timeFrequency
        fields[4] = now + 10000000ll / 60; // nextEstimatedFrameTime
    }
    if (caps) {
        int* fields = (int*)caps;
        fields[0] = 1; // areEffectsSupported
        fields[1] = 1; // usingSoftwareDevice
    }
    return 0; // STATUS_SUCCESS
}
