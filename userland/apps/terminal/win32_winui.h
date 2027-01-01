#pragma once
// WinUI / WinRT activation foundation (combase). Included after
// win32_explorer_misc2.h and win32_sddl.h, before win32_symbols.h.
//
// Scope, stated plainly: this is the activation layer that both
// system XAML (Windows.UI.Xaml, "WinUI 2" hosting) and WinUI 3
// (Microsoft.UI.Xaml) sit on. No XAML classes are registered yet,
// so activation of any class name fails with REGDB_E_CLASSNOTREG
// exactly as an unpackaged process on Windows 10 sees for WinUI 3,
// and the requested class name is logged once so bring-up work is
// driven by what programs actually ask for. RoInitialize shares
// the COM apartment state instead of always succeeding.

#define W32_WINUI_API static W32_API __attribute__((used))
#define W32_WINUI_HELPER static __attribute__((used))
// Vtable methods are called by the PE program, so MS ABI.
#define W32_WINUI_VTBL static W32_API __attribute__((used))

static char w32_winui_logged_classes[16][96];
static int w32_winui_logged_count;

struct W32WinuiObject;
static void w32_winui_clear_objects(void);
static void w32_comp_reset(void);
static void w32_comp_init_interop_vtable(void);
static int w32_comp_qi(struct W32WinuiObject* object,
                       const unsigned char* iid, void** out,
                       w32_hresult* hr);
static __attribute__((used)) void w32_winui_reset(void) {
    for (int i = 0; i < 16; ++i) w32_winui_logged_classes[i][0] = 0;
    w32_winui_logged_count = 0;
    w32_winui_clear_objects();
    w32_comp_reset();
}
W32_WINUI_HELPER void w32_winui_log_class(void* class_id) {
    w32_u32 length = 0;
    const unsigned short* text =
        w32_WindowsGetStringRawBuffer(class_id, &length);
    char name[96];
    int copy = length < 95 ? (int)length : 95;
    for (int i = 0; i < copy; ++i)
        name[i] = text[i] < 128 ? (char)text[i] : '?';
    name[copy] = 0;
    for (int i = 0; i < w32_winui_logged_count; ++i)
        if (streq(w32_winui_logged_classes[i], name)) return;
    if (w32_winui_logged_count < 16) {
        w32_copy_str(w32_winui_logged_classes[w32_winui_logged_count],
                     96, name);
        ++w32_winui_logged_count;
    }
    print("win32: WinRT activation requested: ");
    print(name);
    print(" (no such class registered)\n");
}

// ---- minimal IInspectable object -------------------------------------
// One registered class so far: Windows.ApplicationModel.Resources.
// Core.ResourceManager, which Explorer activates during startup.
// The object is a real IInspectable (QueryInterface / AddRef /
// Release / GetIids / GetRuntimeClassName / GetTrustLevel); its
// class-specific interface methods are not implemented yet and
// return E_NOTIMPL with the vtable slot logged, so the next
// bring-up step is measured, not guessed. QueryInterface accepts
// IUnknown/IInspectable and logs (then accepts) other IIDs, since
// the specific interface IID is not verified here; that is a
// documented difference, not a claim of full interface support.
struct W32CompState;
struct W32WinuiObject {
    void** vtable;
    int ref_count;
    int is_factory;
    char class_name[96];
    // Qualifier map storage (IMap<String,String>) and language list.
    int entry_count;
    char path[256]; // StorageFolder path / async result path
    char entry_keys[16][48];
    char entry_values[16][96];
    // Windows.UI.Composition view of this object (see below).
    struct W32CompState* comp_state;
    int comp_iface;
};
static struct W32WinuiObject w32_winui_objects[256];
static void* w32_winui_vtable[40];
static void* w32_winui_factory_vtable[40];
static void* w32_winui_create_object(const char*, int);
static void* w32_winui_interop_vtable[8];
static void* w32_winui_desktop_interop_vtable[8];
static const char* w32_winui_compositor_name =
    "Windows.UI.Composition.Compositor";

W32_WINUI_VTBL w32_hresult w32_winui_qi(void* self, const void* iid,
                                          void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    const unsigned char* g = (const unsigned char*)iid;
    print("win32: WinRT QueryInterface class=");
    print(((struct W32WinuiObject*)self)->class_name);
    print(" iid=");
    for (int i = 0; i < 16; ++i) {
        char hex[3];
        const char* digits = "0123456789abcdef";
        hex[0] = digits[g[i] >> 4];
        hex[1] = digits[g[i] & 15];
        hex[2] = 0;
        print(hex);
    }
    print("\n");
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    // ICompositorDesktopInterop
    // {29E691FA-4567-4DCA-B319-D0F207EB6807} and
    // ICompositorInterop {25297D5C-3AD4-4C9C-B5CF-E36A38512330}
    // are classic IUnknown interfaces (CreateDesktopWindowTarget
    // / CreateGraphicsDevice at slot 3+), so they need their own
    // vtable, not IInspectable's.
    static const unsigned char interop_iids[2][16] = {
        {0xFA, 0x91, 0xE6, 0x29, 0x67, 0x45, 0xCA, 0x4D,
         0xB3, 0x19, 0xD0, 0xF2, 0x07, 0xEB, 0x68, 0x07},
        {0x5C, 0x7D, 0x29, 0x25, 0xD4, 0x3A, 0x9C, 0x4C,
         0xB5, 0xCF, 0xE3, 0x6A, 0x38, 0x51, 0x23, 0x30}};
    int is_interop = 0;
    for (int k = 0; k < 2; ++k) {
        int match = 1;
        for (int i = 0; i < 16; ++i)
            if (g[i] != interop_iids[k][i]) match = 0;
        if (match) is_interop = k + 1;
    }
    if (is_interop &&
        streq(object->class_name, w32_winui_compositor_name)) {
        void* interop = w32_winui_create_object(
            is_interop == 1
                ? "Windows.UI.Composition.ICompositorDesktopInterop"
                : "Windows.UI.Composition.ICompositorInterop",
            0);
        if (!interop) return W32_E_OUTOFMEMORY;
        ((struct W32WinuiObject*)interop)->vtable =
            is_interop == 1 ? w32_winui_desktop_interop_vtable
                            : w32_winui_interop_vtable;
        *out = interop;
        return W32_S_OK;
    }
    // IAsyncInfo {00000036-0000-0000-C000-000000000046} is a
    // separate interface from IAsyncOperation<T>: its vtable
    // slots (Id/Status/ErrorCode/Cancel/Close) overlap the
    // operation's own (Completed/GetResults), so it needs its
    // own object.
    static const unsigned char async_info_iid[16] = {
        0x36, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46};
    int is_async_info = 1;
    for (int i = 0; i < 16; ++i)
        if (g[i] != async_info_iid[i]) is_async_info = 0;
    if (is_async_info &&
        (streq(object->class_name,
               "Windows.Foundation.IAsyncOperation<StorageFolder>") ||
         streq(object->class_name,
               "Windows.Foundation.IAsyncOperation<StorageFile>") ||
         streq(object->class_name,
               "Windows.Foundation.IAsyncOperation<String>") ||
         streq(object->class_name,
               "Windows.Foundation.IAsyncAction"))) {
        void* info = w32_winui_create_object(
            "Windows.Foundation.IAsyncInfo", 0);
        if (!info) return W32_E_OUTOFMEMORY;
        w32_copy_str(((struct W32WinuiObject*)info)->path,
                     sizeof(((struct W32WinuiObject*)info)->path),
                     object->path);
        *out = info;
        return W32_S_OK;
    }
    // IJsonValue is a separate interface from IJsonObject with
    // overlapping slots (ValueType/GetString/GetNumber/...).
    static const unsigned char json_value_iid[16] = {
        0x25, 0xA7, 0xD9, 0xC9, 0x6B, 0x78, 0x13, 0x51,
        0xB4, 0xB7, 0x9B, 0x61, 0x76, 0x4C, 0x22, 0x0B};
    int is_json_value = 1;
    for (int i = 0; i < 16; ++i)
        if (g[i] != json_value_iid[i]) is_json_value = 0;
    if (is_json_value &&
        streq(object->class_name, "Windows.Data.Json.JsonObject")) {
        void* value = w32_winui_create_object(
            "Windows.Data.Json.IJsonValue", 0);
        if (!value) return W32_E_OUTOFMEMORY;
        *out = value;
        return W32_S_OK;
    }
    {
        w32_hresult comp_hr;
        if (w32_comp_qi(object, g, out, &comp_hr)) return comp_hr;
    }
    if (object->comp_state &&
        streq(object->class_name,
              "Windows.UI.Composition.CompositionDrawingSurface")) {
        // Do not fake success for an interface the surface does
        // not implement (the old fallback handed back the
        // IInspectable vtable, so BeginDraw silently did nothing).
        static const unsigned char unknown_iid[16] = {
            0, 0, 0, 0, 0, 0, 0, 0,
            0xC0, 0, 0, 0, 0, 0, 0, 0x46};
        static const unsigned char inspectable_iid[16] = {
            0xE0, 0xE2, 0x86, 0xAF, 0x2D, 0xB1, 0x6A, 0x4C,
            0x9C, 0x5A, 0xD7, 0xAA, 0x65, 0x10, 0x1E, 0x90};
        int known = 1;
        for (int i = 0; i < 16; ++i)
            if (g[i] != unknown_iid[i]) known = 0;
        if (!known) {
            known = 1;
            for (int i = 0; i < 16; ++i)
                if (g[i] != inspectable_iid[i]) known = 0;
        }
        if (!known) return (w32_hresult)0x80004002u;
    }
    ++object->ref_count;
    *out = self;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_u32 w32_winui_addref(void* self) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    return (w32_u32)++object->ref_count;
}
W32_WINUI_VTBL w32_u32 w32_winui_release(void* self) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    if (object->ref_count > 0) --object->ref_count;
    return (w32_u32)object->ref_count;
}
W32_WINUI_VTBL w32_hresult w32_winui_get_iids(void* self,
                                                w32_u32* count,
                                                void** iids) {
    (void)self;
    if (!count || !iids) return W32_E_POINTER;
    *count = 0;
    *iids = (void*)0;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_winui_get_class_name(void* self,
                                                      void** name) {
    if (!name) return W32_E_POINTER;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    unsigned short wide[96];
    int i = 0;
    for (; object->class_name[i] && i < 95; ++i)
        wide[i] = (unsigned char)object->class_name[i];
    wide[i] = 0;
    return (w32_hresult)w32_WindowsCreateString(wide, (w32_u32)i,
                                                name);
}
W32_WINUI_VTBL w32_hresult w32_winui_get_trust_level(void* self,
                                                       int* level) {
    (void)self;
    if (!level) return W32_E_POINTER;
    *level = 0; // BaseTrust
    return W32_S_OK;
}
static const char* w32_winui_resource_manager =
    "Windows.ApplicationModel.Resources.Core.ResourceManager";


static const char* w32_winui_resource_map =
    "Windows.ApplicationModel.Resources.Core.ResourceMap";
static const char* w32_winui_resource_context =
    "Windows.ApplicationModel.Resources.Core.ResourceContext";
static const char* w32_winui_qualifier_map =
    "Windows.Foundation.Collections.IMap`2<String,String>";
static const char* w32_winui_compositor =
    "Windows.UI.Composition.Compositor";
static const char* w32_winui_dq_controller =
    "Windows.System.DispatcherQueueController";
static const char* w32_winui_dispatcher_queue =
    "Windows.System.DispatcherQueue";
static const char* w32_winui_composition_target =
    "Windows.UI.Composition.DesktopWindowTarget";
static const char* w32_winui_visual =
    "Windows.UI.Composition.ContainerVisual";
static const char* w32_winui_graphics_device =
    "Windows.UI.Composition.CompositionGraphicsDevice";
static const char* w32_winui_surface =
    "Windows.UI.Composition.CompositionDrawingSurface";
static const char* w32_winui_languages =
    "Windows.Foundation.Collections.IVectorView`1<String>";
static const char* w32_winui_extension_factory =
    "WindowsUdk.ApplicationModel.AppExtensions.ExtensionFactory";
static const char* w32_winui_ui_settings =
    "Windows.UI.ViewManagement.UISettings";
static const char* w32_winui_speech_preferences =
    "Windows.Media.Speech.UserSpeechPreferences";
static const char* w32_winui_storage_folder =
    "Windows.Storage.StorageFolder";
static const char* w32_winui_async_folder =
    "Windows.Foundation.IAsyncOperation<StorageFolder>";
static const char* w32_winui_async_info =
    "Windows.Foundation.IAsyncInfo";
static const char* w32_winui_storage_file =
    "Windows.Storage.StorageFile";
static const char* w32_winui_async_file =
    "Windows.Foundation.IAsyncOperation<StorageFile>";
static const char* w32_winui_file_io = "Windows.Storage.FileIO";
static const char* w32_winui_async_string =
    "Windows.Foundation.IAsyncOperation<String>";
static const char* w32_winui_async_action =
    "Windows.Foundation.IAsyncAction";
static const char* w32_winui_json_object =
    "Windows.Data.Json.JsonObject";
static const char* w32_winui_json_value =
    "Windows.Data.Json.IJsonValue";
W32_WINUI_HELPER int w32_winui_is(struct W32WinuiObject* o,
                                  const char* name) {
    return streq(o->class_name, name);
}
W32_WINUI_HELPER void w32_winui_hstring_to_char(void* hstring, char* out,
                                                int cap) {
    w32_u32 length = 0;
    const unsigned short* text =
        w32_WindowsGetStringRawBuffer(hstring, &length);
    int i = 0;
    for (; i < (int)length && i + 1 < cap; ++i)
        out[i] = text[i] < 128 ? (char)text[i] : '?';
    out[i] = 0;
}
W32_WINUI_HELPER w32_hresult w32_winui_char_to_hstring(const char* text,
                                                       void** out) {
    unsigned short wide[128];
    int i = 0;
    for (; text[i] && i < 127; ++i)
        wide[i] = (unsigned char)text[i];
    wide[i] = 0;
    return (w32_hresult)w32_WindowsCreateString(wide, (w32_u32)i, out);
}
W32_WINUI_HELPER int w32_winui_map_find(struct W32WinuiObject* o,
                                        const char* key) {
    for (int i = 0; i < o->entry_count; ++i)
        if (streq(o->entry_keys[i], key)) return i;
    return -1;
}
W32_WINUI_HELPER int w32_winui_map_put(struct W32WinuiObject* o,
                                       const char* key,
                                       const char* value) {
    int i = w32_winui_map_find(o, key);
    int replaced = i >= 0;
    if (!replaced) {
        if (o->entry_count >= 16) return -1;
        i = o->entry_count++;
        w32_copy_str(o->entry_keys[i], 48, key);
    }
    w32_copy_str(o->entry_values[i], 96, value);
    return replaced;
}
W32_WINUI_HELPER void* w32_winui_make_qualifier_map(void) {
    struct W32WinuiObject* map = (struct W32WinuiObject*)
        w32_winui_create_object(w32_winui_qualifier_map, 0);
    if (!map) return (void*)0;
    // Defaults consistent with the runtime locale (ja-JP, 96 DPI).
    w32_winui_map_put(map, "language", "ja-JP");
    w32_winui_map_put(map, "scale", "100");
    w32_winui_map_put(map, "contrast", "standard");
    w32_winui_map_put(map, "homeregion", "JP");
    w32_winui_map_put(map, "devicefamily", "Desktop");
    return map;
}

// ---- Windows.UI.Composition state -----------------------------------
// Real visual-tree state, following the public IDL slot order
// (IInspectable 0-5, then declaration order). Each interface
// pointer is its own wrapper object (iface below) sharing one
// W32CompState, because callers hold IVisual and ISpriteVisual
// pointers to the same visual at once and their slots overlap.
// Rendering composites SpriteVisual colour/surface brushes over
// the DesktopWindowTarget's window during w32_composite, after
// GDI painting, clipped to that window. Animations/easing are
// stored as objects but not evaluated yet; unsupported slots
// return E_NOTIMPL instead of discarding arguments with S_OK.
enum {
    W32_COMP_NONE = 0, W32_COMP_COMPOSITOR, W32_COMP_TARGET,
    W32_COMP_CONTAINER, W32_COMP_SPRITE, W32_COMP_COLOR_BRUSH,
    W32_COMP_SURFACE_BRUSH, W32_COMP_GRAPHICS_DEVICE,
    W32_COMP_DRAWING_SURFACE, W32_COMP_EASING,
    W32_COMP_PROPERTY_SET, W32_COMP_ANIMATION,
    W32_COMP_COLLECTION
};
enum {
    W32_IFACE_DEFAULT = 0, W32_IFACE_COMPOSITOR, W32_IFACE_VISUAL,
    W32_IFACE_CONTAINER, W32_IFACE_SPRITE, W32_IFACE_COLLECTION,
    W32_IFACE_TARGET, W32_IFACE_SURFACE_BRUSH,
    W32_IFACE_COLOR_BRUSH, W32_IFACE_GRAPHICS_DEVICE,
    W32_IFACE_DRAWING_SURFACE, W32_IFACE_COMPOSITION_OBJECT,
    W32_IFACE_SURFACE, W32_IFACE_BRUSH,
    W32_IFACE_DRAWING_SURFACE_INTEROP
};
#define W32_COMP_MAX_STATES 128
#define W32_COMP_MAX_CHILDREN 16
#define W32_COMP_SURFACES 6
#define W32_COMP_SURFACE_MAX 256
struct W32CompState {
    int used;
    int kind;
    int hwnd_index; // target window, -1 otherwise
    struct W32CompState* root;
    struct W32CompState* parent;
    struct W32CompState* brush;
    struct W32CompState* surface;
    struct W32CompState* children[W32_COMP_MAX_CHILDREN];
    int child_count;
    float offset_x, offset_y;
    float size_x, size_y;
    float opacity;
    int visible;
    w32_u32 color; // AARRGGBB
    int stretch;   // CompositionStretch: 0 None 1 Fill 2 Uniform 3 UniformToFill
    int surf_w, surf_h;
    int surf_slot; // index into w32_comp_surface_pixels or -1
    w32_u32 pixel_format;
    w32_u32 alpha_mode;
};
// Set by the Direct2D layer (win32_dx.h, included later):
// creates an ID2D1DeviceContext rasterising into the given
// premultiplied AARRGGBB pixels (stride in pixels).
static void* (*w32_comp_d2d_context_hook)(w32_u32* pixels, int stride,
                                          int w, int h, int ox,
                                          int oy);
static void* w32_comp_drawing_surface_interop_vtable[9];
static struct W32CompState w32_comp_states[W32_COMP_MAX_STATES];
static w32_u32 w32_comp_surface_pixels[W32_COMP_SURFACES]
    [W32_COMP_SURFACE_MAX * W32_COMP_SURFACE_MAX];
static int w32_comp_surface_used[W32_COMP_SURFACES];

W32_WINUI_HELPER float w32_comp_float_bits(w32_u32 bits) {
    union { w32_u32 u; float f; } v;
    v.u = bits;
    return v.f;
}
W32_WINUI_HELPER w32_u32 w32_comp_bits_float(float f) {
    union { w32_u32 u; float f; } v;
    v.f = f;
    return v.u;
}
W32_WINUI_HELPER struct W32CompState* w32_comp_state_new(int kind) {
    for (int i = 0; i < W32_COMP_MAX_STATES; ++i) {
        if (w32_comp_states[i].used) continue;
        struct W32CompState* st = &w32_comp_states[i];
        for (int j = 0; j < (int)sizeof(*st); ++j)
            ((unsigned char*)st)[j] = 0;
        st->used = 1;
        st->kind = kind;
        st->hwnd_index = -1;
        st->opacity = 1.0f;
        st->visible = 1;
        st->stretch = 1; // Fill, the CompositionStretch default
        st->surf_slot = -1;
        return st;
    }
    return (struct W32CompState*)0;
}
W32_WINUI_HELPER const char* w32_comp_class_name(int kind) {
    switch (kind) {
    case W32_COMP_COMPOSITOR: return w32_winui_compositor;
    case W32_COMP_TARGET: return w32_winui_composition_target;
    case W32_COMP_CONTAINER: return w32_winui_visual;
    case W32_COMP_SPRITE:
        return "Windows.UI.Composition.SpriteVisual";
    case W32_COMP_COLOR_BRUSH:
        return "Windows.UI.Composition.CompositionColorBrush";
    case W32_COMP_SURFACE_BRUSH:
        return "Windows.UI.Composition.CompositionSurfaceBrush";
    case W32_COMP_GRAPHICS_DEVICE: return w32_winui_graphics_device;
    case W32_COMP_DRAWING_SURFACE: return w32_winui_surface;
    case W32_COMP_COLLECTION:
        return "Windows.UI.Composition.VisualCollection";
    case W32_COMP_PROPERTY_SET:
        return "Windows.UI.Composition.CompositionPropertySet";
    default: return "Windows.UI.Composition.CompositionObject";
    }
}
W32_WINUI_HELPER void* w32_comp_wrap(struct W32CompState* st,
                                     int iface) {
    if (!st) return (void*)0;
    struct W32WinuiObject* object = (struct W32WinuiObject*)
        w32_winui_create_object(w32_comp_class_name(st->kind), 0);
    if (!object) return (void*)0;
    object->comp_state = st;
    object->comp_iface = iface;
    return object;
}
W32_WINUI_HELPER w32_hresult w32_comp_out(void** out,
                                          struct W32CompState* st,
                                          int iface) {
    if (!out) return W32_E_POINTER;
    *out = w32_comp_wrap(st, iface);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_HELPER struct W32CompState* w32_comp_of(void* pointer) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)pointer;
    if (!object || object < w32_winui_objects ||
        object >= w32_winui_objects + 256)
        return (struct W32CompState*)0;
    return object->comp_state;
}
W32_WINUI_HELPER void w32_comp_log(const char* what,
                                   struct W32CompState* st) {
    static int n;
    if (n++ >= 80) return;
    print("win32 trace: Composition ");
    print(what);
    if (st) {
        print(" kind="); print_uint((unsigned int)st->kind);
        print(" hwnd="); print_uint((unsigned int)(st->hwnd_index + 1));
        print(" size="); print_uint((unsigned int)st->size_x);
        print("x"); print_uint((unsigned int)st->size_y);
        print(" offset="); print_uint((unsigned int)st->offset_x);
        print(","); print_uint((unsigned int)st->offset_y);
        print(" color="); print_uint(st->color);
        print(" visible="); print_uint((unsigned int)st->visible);
        print(" children="); print_uint((unsigned int)st->child_count);
    }
    print("\n");
}
W32_WINUI_HELPER int w32_comp_child_index(struct W32CompState* parent,
                                          struct W32CompState* child) {
    for (int i = 0; i < parent->child_count; ++i)
        if (parent->children[i] == child) return i;
    return -1;
}
W32_WINUI_HELPER void w32_comp_detach(struct W32CompState* child) {
    struct W32CompState* parent = child->parent;
    if (!parent) return;
    int at = w32_comp_child_index(parent, child);
    if (at >= 0) {
        for (int i = at + 1; i < parent->child_count; ++i)
            parent->children[i - 1] = parent->children[i];
        --parent->child_count;
    }
    child->parent = (struct W32CompState*)0;
}
W32_WINUI_HELPER w32_hresult w32_comp_insert(
    struct W32CompState* parent, struct W32CompState* child,
    struct W32CompState* sibling, int above) {
    if (!parent || !child) return W32_E_INVALIDARG;
    if (parent->child_count >= W32_COMP_MAX_CHILDREN)
        return W32_E_OUTOFMEMORY;
    w32_comp_detach(child);
    int at = parent->child_count;
    if (sibling) {
        int s = w32_comp_child_index(parent, sibling);
        if (s < 0) return W32_E_INVALIDARG;
        at = above ? s + 1 : s;
    } else if (!above) {
        at = 0; // InsertAtBottom
    }
    for (int i = parent->child_count; i > at; --i)
        parent->children[i] = parent->children[i - 1];
    parent->children[at] = child;
    ++parent->child_count;
    child->parent = parent;
    w32_comp_log("Insert", parent);
    return W32_S_OK;
}

// Slot dispatch for composition objects. Returns 1 when handled
// (result in *hr), 0 when the object is not composition.
W32_WINUI_HELPER int w32_comp_slot(int slot, void* self, void* a,
                                   void* b, void* c, void* d,
                                   w32_hresult* hr) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    struct W32CompState* st = object ? object->comp_state
                                     : (struct W32CompState*)0;
    if (!st) return 0;
    int iface = object->comp_iface;
    *hr = W32_E_NOTIMPL;
    // ICompositor factory slots (IDL declaration order).
    if (st->kind == W32_COMP_COMPOSITOR) {
        struct W32CompState* made = (struct W32CompState*)0;
        int made_iface = W32_IFACE_DEFAULT;
        void** out = (void**)a;
        switch (slot) {
        case 6: // CreateColorKeyFrameAnimation
        case 13: case 14: // CreateExpressionAnimation[WithExpression]
        case 19: case 20: case 26: case 27: case 28:
            made = w32_comp_state_new(W32_COMP_ANIMATION);
            break;
        case 7: // CreateColorBrush
            made = w32_comp_state_new(W32_COMP_COLOR_BRUSH);
            made_iface = W32_IFACE_COLOR_BRUSH;
            if (made) made->color = 0;
            break;
        case 8: { // CreateColorBrushWithColor(Color, out)
            made = w32_comp_state_new(W32_COMP_COLOR_BRUSH);
            made_iface = W32_IFACE_COLOR_BRUSH;
            out = (void**)b;
            // Windows.UI.Color is {A,R,G,B} bytes, passed by value.
            w32_u32 raw = (w32_u32)(unsigned long)a;
            if (made)
                made->color = ((raw & 0xFFu) << 24) |
                              (((raw >> 8) & 0xFFu) << 16) |
                              (((raw >> 16) & 0xFFu) << 8) |
                              ((raw >> 24) & 0xFFu);
            w32_comp_log("CreateColorBrushWithColor", made);
            break;
        }
        case 9: // CreateContainerVisual
            made = w32_comp_state_new(W32_COMP_CONTAINER);
            made_iface = W32_IFACE_CONTAINER;
            break;
        case 10: // CreateCubicBezierEasingFunction(Vector2, Vector2, out)
            made = w32_comp_state_new(W32_COMP_EASING);
            out = (void**)c;
            break;
        case 15: case 16: // CreateInsetClip[WithInsets]
            made = w32_comp_state_new(W32_COMP_ANIMATION);
            out = (void**)(slot == 15 ? a : b);
            break;
        case 17: // CreateLinearEasingFunction
            made = w32_comp_state_new(W32_COMP_EASING);
            break;
        case 18: // CreatePropertySet
            made = w32_comp_state_new(W32_COMP_PROPERTY_SET);
            break;
        case 21: // CreateScopedBatch(enum, out)
            made = w32_comp_state_new(W32_COMP_ANIMATION);
            out = (void**)b;
            break;
        case 22: // CreateSpriteVisual
            made = w32_comp_state_new(W32_COMP_SPRITE);
            made_iface = W32_IFACE_SPRITE;
            break;
        case 23: // CreateSurfaceBrush
            made = w32_comp_state_new(W32_COMP_SURFACE_BRUSH);
            made_iface = W32_IFACE_SURFACE_BRUSH;
            break;
        case 24: // CreateSurfaceBrushWithSurface(surface, out)
            made = w32_comp_state_new(W32_COMP_SURFACE_BRUSH);
            made_iface = W32_IFACE_SURFACE_BRUSH;
            if (made) made->surface = w32_comp_of(a);
            out = (void**)b;
            break;
        case 29: // GetCommitBatch
            made = w32_comp_state_new(W32_COMP_ANIMATION);
            break;
        default:
            return 1; // E_NOTIMPL, logged by caller
        }
        if (!made) { *hr = W32_E_OUTOFMEMORY; return 1; }
        *hr = w32_comp_out(out, made, made_iface);
        return 1;
    }
    // ICompositionTarget
    if (iface == W32_IFACE_TARGET || st->kind == W32_COMP_TARGET) {
        if (slot == 6) {
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(void**)a = st->root
                ? w32_comp_wrap(st->root, W32_IFACE_CONTAINER)
                : (void*)0;
            *hr = W32_S_OK;
            return 1;
        }
        if (slot == 7) {
            st->root = w32_comp_of(a);
            w32_comp_log("put_Root", st);
            *hr = st->root || !a ? W32_S_OK : W32_E_INVALIDARG;
            return 1;
        }
        return 1;
    }
    // IVisualCollection (wrapper shares the owner's state)
    if (iface == W32_IFACE_COLLECTION) {
        switch (slot) {
        case 6:
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(int*)a = st->child_count;
            *hr = W32_S_OK;
            return 1;
        case 7: // InsertAbove(child, sibling)
            *hr = w32_comp_insert(st, w32_comp_of(a),
                                  w32_comp_of(b), 1);
            return 1;
        case 8: // InsertAtBottom(child)
            *hr = w32_comp_insert(st, w32_comp_of(a),
                                  (struct W32CompState*)0, 0);
            return 1;
        case 9: // InsertAtTop(child)
            *hr = w32_comp_insert(st, w32_comp_of(a),
                                  (struct W32CompState*)0, 1);
            return 1;
        case 10: // InsertBelow(child, sibling)
            *hr = w32_comp_insert(st, w32_comp_of(a),
                                  w32_comp_of(b), 0);
            return 1;
        case 11: { // Remove(child)
            struct W32CompState* child = w32_comp_of(a);
            if (child && child->parent == st) w32_comp_detach(child);
            *hr = W32_S_OK;
            return 1;
        }
        case 12: // RemoveAll
            while (st->child_count > 0)
                w32_comp_detach(st->children[0]);
            *hr = W32_S_OK;
            return 1;
        default:
            return 1;
        }
    }
    // ISpriteVisual
    if (iface == W32_IFACE_SPRITE) {
        if (slot == 6) {
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(void**)a = st->brush
                ? w32_comp_wrap(st->brush, W32_IFACE_BRUSH)
                : (void*)0;
            *hr = W32_S_OK;
            return 1;
        }
        if (slot == 7) {
            st->brush = w32_comp_of(a);
            w32_comp_log("put_Brush", st->brush);
            *hr = st->brush || !a ? W32_S_OK : W32_E_INVALIDARG;
            return 1;
        }
        return 1;
    }
    // IContainerVisual
    if (iface == W32_IFACE_CONTAINER && slot == 6) {
        *hr = w32_comp_out((void**)a, st, W32_IFACE_COLLECTION);
        return 1;
    }
    // ICompositionColorBrush
    if (iface == W32_IFACE_COLOR_BRUSH ||
        st->kind == W32_COMP_COLOR_BRUSH) {
        if (slot == 6) {
            if (!a) { *hr = W32_E_POINTER; return 1; }
            w32_u32 argb = st->color;
            *(w32_u32*)a = ((argb >> 24) & 0xFFu) |
                           (((argb >> 16) & 0xFFu) << 8) |
                           (((argb >> 8) & 0xFFu) << 16) |
                           ((argb & 0xFFu) << 24);
            *hr = W32_S_OK;
            return 1;
        }
        if (slot == 7) {
            w32_u32 raw = (w32_u32)(unsigned long)a;
            st->color = ((raw & 0xFFu) << 24) |
                        (((raw >> 8) & 0xFFu) << 16) |
                        (((raw >> 16) & 0xFFu) << 8) |
                        ((raw >> 24) & 0xFFu);
            w32_comp_log("put_Color", st);
            *hr = W32_S_OK;
            return 1;
        }
        return 1;
    }
    // ICompositionSurfaceBrush
    if (iface == W32_IFACE_SURFACE_BRUSH ||
        st->kind == W32_COMP_SURFACE_BRUSH) {
        switch (slot) {
        case 6: case 8: case 10: case 14:
            if (!a) { *hr = W32_E_POINTER; return 1; }
            if (slot == 10) *(int*)a = st->stretch;
            else if (slot == 6) *(int*)a = 0;
            else *(float*)a = 0.5f;
            *hr = W32_S_OK;
            return 1;
        case 7: case 9: case 15:
            // BitmapInterpolationMode / alignment ratios: stored
            // defaults are used; float arguments arrive in XMM
            // and cannot be read through this generic signature.
            *hr = W32_S_OK;
            return 1;
        case 11:
            st->stretch = (int)(unsigned long)a;
            *hr = W32_S_OK;
            return 1;
        case 12:
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(void**)a = st->surface
                ? w32_comp_wrap(st->surface, W32_IFACE_SURFACE)
                : (void*)0;
            *hr = W32_S_OK;
            return 1;
        case 13:
            st->surface = w32_comp_of(a);
            *hr = st->surface || !a ? W32_S_OK : W32_E_INVALIDARG;
            return 1;
        default:
            return 1;
        }
    }
    // ICompositionGraphicsDevice
    if (st->kind == W32_COMP_GRAPHICS_DEVICE) {
        if (slot == 6) {
            // CreateDrawingSurface(Size, format, alphaMode, out)
            struct W32CompState* surf =
                w32_comp_state_new(W32_COMP_DRAWING_SURFACE);
            if (!surf) { *hr = W32_E_OUTOFMEMORY; return 1; }
            unsigned long packed = (unsigned long)a;
            surf->surf_w = (int)w32_comp_float_bits(
                (w32_u32)(packed & 0xFFFFFFFFu));
            surf->surf_h = (int)w32_comp_float_bits(
                (w32_u32)(packed >> 32));
            surf->pixel_format = (w32_u32)(unsigned long)b;
            surf->alpha_mode = (w32_u32)(unsigned long)c;
            if (surf->surf_w <= 0 || surf->surf_h <= 0 ||
                surf->surf_w > W32_COMP_SURFACE_MAX ||
                surf->surf_h > W32_COMP_SURFACE_MAX) {
                *hr = W32_E_INVALIDARG;
                return 1;
            }
            for (int i = 0; i < W32_COMP_SURFACES; ++i) {
                if (w32_comp_surface_used[i]) continue;
                w32_comp_surface_used[i] = 1;
                surf->surf_slot = i;
                for (int j = 0;
                     j < W32_COMP_SURFACE_MAX *
                             W32_COMP_SURFACE_MAX;
                     ++j)
                    w32_comp_surface_pixels[i][j] = 0;
                break;
            }
            if (surf->surf_slot < 0) {
                *hr = W32_E_OUTOFMEMORY;
                return 1;
            }
            w32_comp_log("CreateDrawingSurface", surf);
            *hr = w32_comp_out((void**)d, surf,
                               W32_IFACE_DRAWING_SURFACE);
            return 1;
        }
        if (slot == 7) { // add_RenderingDeviceReplaced
            if (b) *(w32_i64*)b = 1;
            *hr = W32_S_OK;
            return 1;
        }
        if (slot == 8) { *hr = W32_S_OK; return 1; }
        return 1;
    }
    // ICompositionDrawingSurface
    if (st->kind == W32_COMP_DRAWING_SURFACE) {
        if (!a) { *hr = W32_E_POINTER; return 1; }
        if (slot == 6) *(w32_u32*)a = st->alpha_mode;
        else if (slot == 7) *(w32_u32*)a = st->pixel_format;
        else if (slot == 8) {
            ((float*)a)[0] = (float)st->surf_w;
            ((float*)a)[1] = (float)st->surf_h;
        } else return 1;
        *hr = W32_S_OK;
        return 1;
    }
    // ICompositionObject
    if (iface == W32_IFACE_COMPOSITION_OBJECT) {
        if (slot == 6) { // get_Compositor
            struct W32CompState* comp =
                w32_comp_state_new(W32_COMP_COMPOSITOR);
            *hr = comp ? w32_comp_out((void**)a, comp,
                                      W32_IFACE_COMPOSITOR)
                       : W32_E_OUTOFMEMORY;
            return 1;
        }
        if (slot == 7) { // get_Dispatcher: none in this runtime
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(void**)a = (void*)0;
            *hr = W32_S_OK;
            return 1;
        }
        if (slot == 8) { // get_Properties
            struct W32CompState* props =
                w32_comp_state_new(W32_COMP_PROPERTY_SET);
            *hr = props ? w32_comp_out((void**)a, props,
                                       W32_IFACE_DEFAULT)
                        : W32_E_OUTOFMEMORY;
            return 1;
        }
        if (slot == 9 || slot == 10) {
            // StartAnimation / StopAnimation: accepted and stored
            // nowhere; animation evaluation is not implemented.
            *hr = W32_S_OK;
            return 1;
        }
        return 1;
    }
    // IVisual (also the default view of container/sprite states)
    if (st->kind == W32_COMP_CONTAINER ||
        st->kind == W32_COMP_SPRITE) {
        switch (slot) {
        case 6: case 8: case 10: case 12: case 14: case 16:
        case 24: case 27: case 29: case 31: case 33: case 37:
            // AnchorPoint/Backface/Border/CenterPoint/Clip/
            // CompositeMode/Orientation/Rotation/Scale/Transform
            // getters: zero/default values, honestly reported.
            if (!a) { *hr = W32_E_POINTER; return 1; }
            for (int i = 0; i < 16; ++i)
                ((unsigned char*)a)[i] = 0;
            if (slot == 33) { // Scale defaults to (1,1,1)
                ((float*)a)[0] = 1.0f;
                ((float*)a)[1] = 1.0f;
                ((float*)a)[2] = 1.0f;
            }
            *hr = W32_S_OK;
            return 1;
        case 7: case 9: case 11: case 13: case 15: case 17:
        case 25: case 28: case 30: case 32: case 34: case 38:
            // Matching setters: accepted, not applied to the
            // rasteriser yet (documented partial).
            *hr = W32_S_OK;
            return 1;
        case 18: // get_IsVisible
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(unsigned char*)a = (unsigned char)st->visible;
            *hr = W32_S_OK;
            return 1;
        case 19: // put_IsVisible
            st->visible = (int)(unsigned long)a & 0xFF;
            w32_comp_log("put_IsVisible", st);
            *hr = W32_S_OK;
            return 1;
        case 20: // get_Offset (Vector3*)
            if (!a) { *hr = W32_E_POINTER; return 1; }
            ((float*)a)[0] = st->offset_x;
            ((float*)a)[1] = st->offset_y;
            ((float*)a)[2] = 0.0f;
            *hr = W32_S_OK;
            return 1;
        case 21: // put_Offset (Vector3 by reference)
            if (!a) { *hr = W32_E_POINTER; return 1; }
            st->offset_x = ((float*)a)[0];
            st->offset_y = ((float*)a)[1];
            w32_comp_log("put_Offset", st);
            *hr = W32_S_OK;
            return 1;
        case 22: // get_Opacity
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(float*)a = st->opacity;
            *hr = W32_S_OK;
            return 1;
        case 23: // put_Opacity: float arrives in XMM, unreadable
                 // through the generic slot signature; the stored
                 // opacity therefore stays at its current value.
            *hr = W32_S_OK;
            return 1;
        case 26: // get_Parent
            if (!a) { *hr = W32_E_POINTER; return 1; }
            *(void**)a = st->parent
                ? w32_comp_wrap(st->parent, W32_IFACE_CONTAINER)
                : (void*)0;
            *hr = W32_S_OK;
            return 1;
        case 35: // get_Size (Vector2*)
            if (!a) { *hr = W32_E_POINTER; return 1; }
            ((float*)a)[0] = st->size_x;
            ((float*)a)[1] = st->size_y;
            *hr = W32_S_OK;
            return 1;
        case 36: { // put_Size (Vector2 packed by value)
            unsigned long packed = (unsigned long)a;
            st->size_x = w32_comp_float_bits(
                (w32_u32)(packed & 0xFFFFFFFFu));
            st->size_y = w32_comp_float_bits(
                (w32_u32)(packed >> 32));
            w32_comp_log("put_Size", st);
            *hr = W32_S_OK;
            return 1;
        }
        default:
            return 1;
        }
    }
    // Easing / property set / animation objects: no evaluated
    // behaviour yet.
    return 1;
}

// Composite one visual subtree. (ox, oy) is the accumulated
// offset in frame coordinates; the clip is the target window.
W32_WINUI_HELPER void w32_comp_render_visual(
    struct W32CompState* st, int ox, int oy, int clip_x0,
    int clip_y0, int clip_x1, int clip_y1, int depth) {
    if (!st || !st->visible || depth > 16) return;
    int x = ox + (int)st->offset_x;
    int y = oy + (int)st->offset_y;
    if (st->kind == W32_COMP_SPRITE && st->brush) {
        int w = (int)st->size_x, h = (int)st->size_y;
        int constant_alpha = (int)(st->opacity * 255.0f);
        if (constant_alpha < 0) constant_alpha = 0;
        if (constant_alpha > 255) constant_alpha = 255;
        struct W32CompState* brush = st->brush;
        for (int py = 0; py < h; ++py) {
            int fy = y + py;
            if (fy < clip_y0 || fy >= clip_y1 || fy < 0 ||
                fy >= (int)w32_frame.height)
                continue;
            for (int px = 0; px < w; ++px) {
                int fx = x + px;
                if (fx < clip_x0 || fx >= clip_x1 || fx < 0 ||
                    fx >= (int)w32_frame.width)
                    continue;
                w32_u32 src = 0;
                if (brush->kind == W32_COMP_COLOR_BRUSH) {
                    src = brush->color;
                } else if (brush->kind ==
                               W32_COMP_SURFACE_BRUSH &&
                           brush->surface &&
                           brush->surface->surf_slot >= 0 &&
                           brush->surface->surf_w > 0 &&
                           brush->surface->surf_h > 0) {
                    struct W32CompState* surf = brush->surface;
                    int sx = px, sy = py;
                    if (brush->stretch != 0 && w > 0 && h > 0) {
                        sx = px * surf->surf_w / w;
                        sy = py * surf->surf_h / h;
                    }
                    if (sx < 0 || sy < 0 || sx >= surf->surf_w ||
                        sy >= surf->surf_h ||
                        sx >= W32_COMP_SURFACE_MAX ||
                        sy >= W32_COMP_SURFACE_MAX)
                        continue;
                    src = w32_comp_surface_pixels[surf->surf_slot]
                                                 [sy * W32_COMP_SURFACE_MAX + sx];
                    // Drawing surfaces are premultiplied BGRA;
                    // convert to straight alpha for the blender.
                    int sa = (int)(src >> 24);
                    if (sa > 0 && sa < 255) {
                        int r = (int)((src >> 16) & 0xFF) * 255 / sa;
                        int g = (int)((src >> 8) & 0xFF) * 255 / sa;
                        int bch = (int)(src & 0xFF) * 255 / sa;
                        if (r > 255) r = 255;
                        if (g > 255) g = 255;
                        if (bch > 255) bch = 255;
                        src = w32_rgba(r, g, bch, sa);
                    }
                } else {
                    continue;
                }
                if (!(src >> 24)) continue;
                w32_u32* dst = &w32_compositor_frame_pixels()
                    [fy * (int)w32_frame.width + fx];
                *dst = w32_compositor_blend_pixel(src, *dst,
                                                  constant_alpha);
            }
        }
    }
    for (int i = 0; i < st->child_count; ++i)
        w32_comp_render_visual(st->children[i], x, y, clip_x0,
                               clip_y0, clip_x1, clip_y1,
                               depth + 1);
}
W32_WINUI_HELPER void w32_comp_composite(void) {
    if (!w32_frame_open) return;
    for (int i = 0; i < W32_COMP_MAX_STATES; ++i) {
        struct W32CompState* st = &w32_comp_states[i];
        if (!st->used || st->kind != W32_COMP_TARGET || !st->root)
            continue;
        struct W32Window* win = w32_win(st->hwnd_index);
        if (!win || !win->visible) continue;
        int top = w32_top_ancestor(st->hwnd_index);
        struct W32Window* top_win = w32_win(top);
        if (!top_win || !w32_window_shown(top_win)) continue;
        int ox, oy;
        w32_window_client_origin(st->hwnd_index, &ox, &oy);
        w32_comp_render_visual(st->root, ox, oy, ox, oy,
                               ox + win->w, oy + win->h, 0);
    }
}
W32_WINUI_HELPER void w32_comp_reset(void) {
    for (int i = 0; i < W32_COMP_MAX_STATES; ++i)
        w32_comp_states[i].used = 0;
    for (int i = 0; i < W32_COMP_SURFACES; ++i)
        w32_comp_surface_used[i] = 0;
    w32_winui_composite_hook = w32_comp_composite;
    w32_comp_init_interop_vtable();
}

// ICompositionDrawingSurfaceInterop methods.
W32_WINUI_VTBL w32_hresult w32_comp_surface_begin_draw(
    void* self, const int* update_rect, const unsigned char* iid,
    void** update_object, int* update_offset) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    struct W32CompState* st = object ? object->comp_state : (void*)0;
    if (!update_object || !iid) return W32_E_POINTER;
    *update_object = (void*)0;
    if (!st || st->kind != W32_COMP_DRAWING_SURFACE ||
        st->surf_slot < 0)
        return W32_E_INVALIDARG;
    int ox = 0, oy = 0, w = st->surf_w, h = st->surf_h;
    if (update_rect) {
        ox = update_rect[0]; oy = update_rect[1];
        w = update_rect[2] - ox; h = update_rect[3] - oy;
    }
    if (ox < 0) { w += ox; ox = 0; }
    if (oy < 0) { h += oy; oy = 0; }
    if (ox + w > st->surf_w) w = st->surf_w - ox;
    if (oy + h > st->surf_h) h = st->surf_h - oy;
    if (w <= 0 || h <= 0) return W32_E_INVALIDARG;
    if (update_offset) {
        update_offset[0] = ox;
        update_offset[1] = oy;
    }
    // ID2D1DeviceContext {E8F7FE7A-191C-466D-AD95-975678BDA9E3}
    static const unsigned char d2d_context_iid[16] = {
        0x7A, 0xFE, 0xF7, 0xE8, 0x1C, 0x19, 0x6D, 0x46,
        0xAD, 0x95, 0x97, 0x56, 0x78, 0xBD, 0xA9, 0xE3};
    int is_d2d = 1;
    for (int i = 0; i < 16; ++i)
        if (iid[i] != d2d_context_iid[i]) is_d2d = 0;
    print("win32 trace: DrawingSurfaceInterop BeginDraw ");
    print_uint((unsigned int)w); print("x");
    print_uint((unsigned int)h);
    print(is_d2d ? " d2d\n" : " unsupported-iid\n");
    if (!is_d2d || !w32_comp_d2d_context_hook)
        return (w32_hresult)0x80004002u; // E_NOINTERFACE
    *update_object = w32_comp_d2d_context_hook(
        w32_comp_surface_pixels[st->surf_slot], W32_COMP_SURFACE_MAX,
        st->surf_w, st->surf_h, ox, oy);
    return *update_object ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_comp_surface_end_draw(void* self) {
    (void)self;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_comp_surface_resize(void* self,
                                                   unsigned long size) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    struct W32CompState* st = object ? object->comp_state : (void*)0;
    if (!st || st->kind != W32_COMP_DRAWING_SURFACE)
        return W32_E_INVALIDARG;
    int w = (int)w32_comp_float_bits((w32_u32)size);
    int h = (int)w32_comp_float_bits((w32_u32)(size >> 32));
    if (w <= 0 || h <= 0 || w > W32_COMP_SURFACE_MAX ||
        h > W32_COMP_SURFACE_MAX)
        return W32_E_INVALIDARG;
    st->surf_w = w;
    st->surf_h = h;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_comp_surface_resume(void* self) {
    (void)self;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_comp_surface_scroll(
    void* self, const int* scroll_rect, const int* scroll_offset) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    struct W32CompState* st = object ? object->comp_state : (void*)0;
    if (!st || st->surf_slot < 0 || !scroll_rect || !scroll_offset)
        return W32_E_INVALIDARG;
    w32_u32* px = w32_comp_surface_pixels[st->surf_slot];
    int x0 = scroll_rect[0], y0 = scroll_rect[1];
    int x1 = scroll_rect[2], y1 = scroll_rect[3];
    int dx = scroll_offset[0], dy = scroll_offset[1];
    // Copy in an order that does not overwrite unread source.
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = y0; y < y1; ++y) {
            int sy = dy > 0 ? (y1 - 1 - (y - y0)) : y;
            int ty = sy + dy;
            if (ty < 0 || ty >= st->surf_h) continue;
            for (int x = x0; x < x1; ++x) {
                int sx = dx > 0 ? (x1 - 1 - (x - x0)) : x;
                int tx = sx + dx;
                if (tx < 0 || tx >= st->surf_w) continue;
                if (pass == 0)
                    px[ty * W32_COMP_SURFACE_MAX + tx] =
                        px[sy * W32_COMP_SURFACE_MAX + sx];
            }
        }
        break;
    }
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_comp_surface_suspend(void* self) {
    (void)self;
    return W32_S_OK;
}
static void w32_comp_init_interop_vtable(void) {
    if (w32_comp_drawing_surface_interop_vtable[0]) return;
    w32_comp_drawing_surface_interop_vtable[0] =
        (void*)w32_winui_qi;
    w32_comp_drawing_surface_interop_vtable[1] =
        (void*)w32_winui_addref;
    w32_comp_drawing_surface_interop_vtable[2] =
        (void*)w32_winui_release;
    w32_comp_drawing_surface_interop_vtable[3] =
        (void*)w32_comp_surface_begin_draw;
    w32_comp_drawing_surface_interop_vtable[4] =
        (void*)w32_comp_surface_end_draw;
    w32_comp_drawing_surface_interop_vtable[5] =
        (void*)w32_comp_surface_resize;
    w32_comp_drawing_surface_interop_vtable[6] =
        (void*)w32_comp_surface_resume;
    w32_comp_drawing_surface_interop_vtable[7] =
        (void*)w32_comp_surface_scroll;
    w32_comp_drawing_surface_interop_vtable[8] =
        (void*)w32_comp_surface_suspend;
}
W32_WINUI_HELPER int w32_comp_qi(struct W32WinuiObject* object,
                                 const unsigned char* iid,
                                 void** out, w32_hresult* hr) {
    if (!object->comp_state) return 0;
    // IID bytes in memory order (first three fields little-endian).
    static const struct { unsigned char iid[16]; int iface; }
    table[] = {
        {{0x50,0xCA,0x03,0xB4,0x8C,0x7F,0x83,0x4E,
          0x98,0x5F,0xCC,0x45,0x06,0x00,0x36,0xD8},
         W32_IFACE_COMPOSITOR},
        {{0x2D,0x20,0x7E,0x11,0x59,0xA8,0x89,0x4C,
          0x87,0x3B,0xC2,0xAA,0x56,0x67,0x88,0xE3},
         W32_IFACE_VISUAL},
        {{0x74,0xBC,0xF6,0x02,0x20,0xED,0x73,0x47,
          0xAF,0xE6,0xD4,0x9B,0x4A,0x93,0xDB,0x32},
         W32_IFACE_CONTAINER},
        {{0x81,0x55,0xE0,0x08,0x1D,0x1A,0x97,0x4F,
          0x97,0x57,0x40,0x2D,0x76,0xE4,0x23,0x3B},
         W32_IFACE_SPRITE},
        {{0x05,0x45,0x74,0x8B,0x5E,0xFD,0xA9,0x4E,
          0xA8,0xE9,0x49,0x46,0x8C,0x6B,0xCB,0x5B},
         W32_IFACE_COLLECTION},
        {{0xBA,0xA8,0xBE,0xA1,0x26,0xD7,0x63,0x46,
          0x81,0x29,0x6B,0x5E,0x79,0x27,0xFF,0xA6},
         W32_IFACE_TARGET},
        {{0x79,0x6D,0x01,0xAD,0x1E,0x4C,0x4C,0x0D,
          0x9C,0x29,0x83,0x33,0x8C,0x87,0xC1,0x62},
         W32_IFACE_SURFACE_BRUSH},
        {{0x5E,0x4C,0x26,0x2B,0x35,0xBF,0x31,0x48,
          0x86,0x42,0xCF,0x70,0xC2,0x0F,0xFF,0x2F},
         W32_IFACE_COLOR_BRUSH},
        {{0xE1,0xC6,0x22,0xFB,0x2A,0x80,0x66,0x46,
          0x99,0x36,0xDB,0xEA,0xF6,0xEE,0xFE,0x95},
         W32_IFACE_GRAPHICS_DEVICE},
        {{0x00,0xC3,0x66,0xA1,0xD0,0xFA,0x11,0x4D,
          0x9E,0x67,0xE4,0x33,0x16,0x2F,0xF4,0x9E},
         W32_IFACE_DRAWING_SURFACE},
        {{0x45,0xAD,0xB4,0xBC,0x09,0x76,0x50,0x45,
          0x95,0x57,0x16,0x00,0x2A,0x68,0xFD,0xED},
         W32_IFACE_COMPOSITION_OBJECT},
        {{0x0D,0x54,0x27,0x15,0x2C,0x42,0xA6,0x4A,
          0xA4,0x08,0x66,0x8F,0x79,0xA9,0x0D,0xB8},
         W32_IFACE_SURFACE},
        {{0x08,0x76,0x0D,0xAB,0xC0,0x30,0xE9,0x40,
          0xB5,0x68,0xB6,0x0A,0x6B,0xD1,0xFB,0x46},
         W32_IFACE_BRUSH},
    };
    // ICompositionDrawingSurfaceInterop
    // {FD04E6E3-FE0C-4C3C-AB19-A07601A576EE}: a classic IUnknown
    // interface, so it needs its own vtable (BeginDraw at slot 3),
    // not the IInspectable one.
    static const unsigned char interop_iid[16] = {
        0xE3, 0xE6, 0x04, 0xFD, 0x0C, 0xFE, 0x3C, 0x4C,
        0xAB, 0x19, 0xA0, 0x76, 0x01, 0xA5, 0x76, 0xEE};
    int is_interop = 1;
    for (int i = 0; i < 16; ++i)
        if (iid[i] != interop_iid[i]) is_interop = 0;
    if (is_interop) {
        if (object->comp_state->kind != W32_COMP_DRAWING_SURFACE) {
            *out = (void*)0;
            *hr = (w32_hresult)0x80004002u; // E_NOINTERFACE
            return 1;
        }
        struct W32WinuiObject* wrap = (struct W32WinuiObject*)
            w32_comp_wrap(object->comp_state,
                          W32_IFACE_DRAWING_SURFACE_INTEROP);
        if (!wrap) { *hr = W32_E_OUTOFMEMORY; return 1; }
        wrap->vtable = w32_comp_drawing_surface_interop_vtable;
        *out = wrap;
        *hr = W32_S_OK;
        return 1;
    }
    for (int k = 0; k < (int)(sizeof(table) / sizeof(table[0]));
         ++k) {
        int match = 1;
        for (int i = 0; i < 16; ++i)
            if (iid[i] != table[k].iid[i]) match = 0;
        if (!match) continue;
        *out = w32_comp_wrap(object->comp_state, table[k].iface);
        *hr = *out ? W32_S_OK : W32_E_OUTOFMEMORY;
        return 1;
    }
    return 0;
}


// IResourceManager slot 6/7: get_MainResourceMap /
// get_DefaultContext (declaration order). Both return a real
// IInspectable child object; their own interface methods still
// return E_NOTIMPL with the slot logged.
// Slot dispatch by runtime class. WinRT interface methods all sit
// after the 6 IInspectable slots; each class below documents the
// interface layout it follows. Unknown combinations return
// E_NOTIMPL with the slot logged (never fake success).

// Composition factory slots return a new composition object
// through their last (out) argument. `out` is that argument.
W32_WINUI_HELPER w32_hresult w32_winui_composition_out(void** out) {
    if (!out) return W32_E_POINTER;
    *out = w32_winui_create_object(w32_winui_visual, 0);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_HELPER int w32_winui_is_composition(
    struct W32WinuiObject* object) {
    return w32_winui_is(object, w32_winui_compositor) ||
           w32_winui_is(object, w32_winui_visual) ||
           w32_winui_is(object, w32_winui_composition_target) ||
           w32_winui_is(object, w32_winui_graphics_device) ||
           w32_winui_is(object, w32_winui_surface);
}
// IStorageFolder async item operations (CreateFileAsync /
// CreateFolderAsync / GetFileAsync / GetFolderAsync /
// GetItemAsync): resolve the name under the folder path and
// hand back an already-completed operation. The item itself is
// materialised by GetResults; existence in the VFS is not
// checked yet (documented partial).
W32_WINUI_HELPER w32_hresult w32_winui_folder_async(
    struct W32WinuiObject* folder, int slot, void* a, void* b,
    void* c) {
    void** out = (void**)((slot == 7 || slot == 9) ? c : b);
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    int want_file = slot == 6 || slot == 7 || slot == 10 ||
                    slot == 12;
    struct W32WinuiObject* op = (struct W32WinuiObject*)
        w32_winui_create_object(
            want_file ? w32_winui_async_file
                      : w32_winui_async_folder,
            0);
    if (!op) return W32_E_OUTOFMEMORY;
    char name[128];
    w32_winui_hstring_to_char(a, name, sizeof(name));
    int at = 0;
    for (; folder->path[at] && at < 200; ++at)
        op->path[at] = folder->path[at];
    op->path[at] = '\\';
    ++at;
    for (int i = 0; name[i] && at < 255; ++i) op->path[at++] = name[i];
    op->path[at] = 0;
    print("win32 trace: StorageFolder async slot=");
    print_uint((unsigned int)slot);
    print(" name="); print(name); print("\n");
    *out = op;
    return W32_S_OK;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_6_impl(void* self, void* a,
                                                 void* b, void* c,
                                                 void* d) {
    (void)b; (void)c;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 6 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(6, self, a, b, c, d, &comp_hr)) return comp_hr; }
    void** out = (void**)a;
    // A factory object's slot 6 is ActivateInstance, whatever
    // class it creates; checking the class name first would
    // answer an instance method on the factory and hand back a
    // NULL/garbage instance with S_OK.
    if (object->is_factory &&
        w32_winui_is(object, w32_winui_storage_folder)) {
        // IStorageFolderStatics::GetFolderFromPathAsync(path, op**)
        // StorageFolder has no default constructor, so a factory
        // for it only serves the statics interface. The folder is
        // resolved against the runtime VFS paths the Win32 layer
        // already maps (C:\\... -> /tmp/...); the operation is
        // already completed, which the cooperative model allows.
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        struct W32WinuiObject* op = (struct W32WinuiObject*)
            w32_winui_create_object(w32_winui_async_folder, 0);
        if (!op) return W32_E_OUTOFMEMORY;
        w32_winui_hstring_to_char(a, op->path, sizeof(op->path));
        print("win32 trace: StorageFolder::GetFolderFromPathAsync path=");
        print(op->path); print("\n");
        *(void**)b = op;
        return W32_S_OK;
    }
    if (object->is_factory &&
        w32_winui_is(object, w32_winui_file_io)) {
        // IFileIOStatics::ReadTextAsync(file, op**). The file is
        // not in this runtime's VFS yet; GetResults answers an
        // empty JSON object for .json paths, empty otherwise
        // (documented partial, existence not modelled).
        if (!b) return W32_E_POINTER;
        struct W32WinuiObject* file = (struct W32WinuiObject*)a;
        struct W32WinuiObject* op = (struct W32WinuiObject*)
            w32_winui_create_object(w32_winui_async_string, 0);
        if (!op) return W32_E_OUTOFMEMORY;
        if (file >= w32_winui_objects &&
            file < w32_winui_objects + 256)
            w32_copy_str(op->path, sizeof(op->path), file->path);
        print("win32 trace: FileIO::ReadTextAsync path=");
        print(op->path); print("\n");
        *(void**)b = op;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_info)) {
        // IAsyncInfo::get_Id
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = 1;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder) ||
        w32_winui_is(object, w32_winui_async_file) ||
        w32_winui_is(object, w32_winui_async_string) ||
        w32_winui_is(object, w32_winui_async_action)) {
        // IAsyncOperation::put_Completed(handler): already
        // completed, so invoke now with (operation, Completed).
        if (a) {
            typedef w32_hresult (*completed_fn)(void*, void*,
                                                w32_u32);
            void** handler_vtable = *(void***)a;
            if (handler_vtable && handler_vtable[3])
                ((completed_fn)handler_vtable[3])(a, self, 1);
        }
        return W32_S_OK;
    }
    if (object->is_factory &&
        w32_winui_is(object, w32_winui_json_object)) {
        // IJsonObjectStatics::Parse(input, result**): only the
        // empty object is modelled (the runtime's own FileIO
        // answer); other input is accepted as an empty object
        // too, documented partial.
        if (!b) return W32_E_POINTER;
        *(void**)b = w32_winui_create_object(w32_winui_json_object,
                                             0);
        return *(void**)b ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        // IJsonValue::get_ValueType -> Object (5)
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = 5;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_json_object)) {
        // IJsonObject::GetNamedValue(name, value**): empty object
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu; // E_BOUNDS
    }
    if (w32_winui_is(object, w32_winui_storage_folder)) {
        // IStorageFolder::CreateFileAsync(name, op**)
        return w32_winui_folder_async(object, 6, a, b, c);
    }
    if (w32_winui_is(object, w32_winui_storage_file)) {
        // IStorageFile::OpenAsync(accessMode, op**) is slot 6 in
        // the file's own interface; not modelled yet.
        print("win32: WinRT unimplemented StorageFile slot 6\n");
        return W32_E_NOTIMPL;
    }
    if (object->is_factory) {
        // IActivationFactory::ActivateInstance(instance)
        if (!out) return W32_E_POINTER;
        if (w32_winui_is(object, w32_winui_compositor)) {
            struct W32CompState* st =
                w32_comp_state_new(W32_COMP_COMPOSITOR);
            *out = st ? w32_comp_wrap(st, W32_IFACE_COMPOSITOR)
                      : (void*)0;
        } else {
            *out = w32_winui_create_object(object->class_name, 0);
        }
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_resource_manager)) {
        // IResourceManager::get_MainResourceMap
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_resource_map, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_resource_context)) {
        // IResourceContext::get_QualifierValues -> IMap<String,String>
        if (!out) return W32_E_POINTER;
        *out = w32_winui_make_qualifier_map();
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IMap<String,String>::Lookup(key, value)
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        char key[48];
        w32_winui_hstring_to_char(a, key, sizeof(key));
        int i = w32_winui_map_find(object, key);
        if (i < 0) return (w32_hresult)0x8000000Bu; // E_BOUNDS
        return w32_winui_char_to_hstring(object->entry_values[i],
                                         (void**)b);
    }
    if (w32_winui_is(object, w32_winui_languages)) {
        // IVectorView<String>::GetAt(index, value)
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        if ((w32_u32)(unsigned long)a != 0)
            return (w32_hresult)0x8000000Bu; // E_BOUNDS
        return w32_winui_char_to_hstring("ja-JP", (void**)b);
    }
    if (w32_winui_is(object, w32_winui_ui_settings)) {
        // IUISettings::get_HandPreference (0 = right-handed)
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = 0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_dq_controller)) {
        // IDispatcherQueueController::get_DispatcherQueue
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_dispatcher_queue, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_dispatcher_queue)) {
        // IDispatcherQueue::get_HasThreadAccess -> true (the
        // cooperative thread model runs on the calling thread).
        if (!out) return W32_E_POINTER;
        *(unsigned char*)out = 1;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_compositor)) {
        // ICompositor::CreateTargetForCurrentView / visual and
        // brush factories all return a composition object.
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_visual, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_graphics_device)) {
        // ICompositionGraphicsDevice::CreateDrawingSurface(
        // size, format, alphaMode, surface**)
        if (!d) return W32_E_POINTER;
        *(void**)d = w32_winui_create_object(w32_winui_surface, 0);
        return *(void**)d ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_composition_target)) {
        // ICompositionTarget::get_Root(visual**)
        return w32_winui_composition_out(out);
    }
    if (w32_winui_is(object, w32_winui_visual) ||
        w32_winui_is(object, w32_winui_surface)) {
        // IContainerVisual::get_Children(collection**) and
        // similar object getters.
        return w32_winui_composition_out(out);
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // IResourceMap::get_ResourceCount (no PRI is loaded, so the
        // honest count of this map is zero).
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = 0;
        return W32_S_OK;
    }
    print("win32: WinRT unimplemented interface slot 6\n");
    return W32_E_NOTIMPL;
}

W32_WINUI_HELPER w32_hresult w32_winui_ui_settings_slot(
    int slot, void* a, void* b) {
    // IUISettings / IUISettings2 / IUISettings3 layout (slot 6 is
    // handled in slot_6_impl). Values are the runtime's real
    // settings: 96 DPI, animations on, standard caret/mouse
    // timings, light theme colours.
    switch (slot) {
    case 7: // get_CursorSize -> Size {32, 32}
    case 8: // get_ScrollBarArrowSize -> Size {17, 17}
    case 9: // get_ScrollBarSize -> Size {17, 17}
    case 10: { // get_ScrollBarThumbBoxSize -> Size {17, 17}
        if (!a) return W32_E_POINTER;
        float size = slot == 7 ? 32.0f : 17.0f;
        ((float*)a)[0] = size;
        ((float*)a)[1] = size;
        return W32_S_OK;
    }
    case 11: // get_MessageDuration (seconds)
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 5;
        return W32_S_OK;
    case 12: // get_AnimationsEnabled
        if (!a) return W32_E_POINTER;
        *(unsigned char*)a = 1;
        return W32_S_OK;
    case 13: // get_CaretBrowsingEnabled
        if (!a) return W32_E_POINTER;
        *(unsigned char*)a = 0;
        return W32_S_OK;
    case 14: // get_CaretBlinkRate (ms)
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 530;
        return W32_S_OK;
    case 15: // get_CaretWidth
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 1;
        return W32_S_OK;
    case 16: // get_DoubleClickTime (ms)
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 500;
        return W32_S_OK;
    case 17: // get_MouseHoverTime (ms)
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 400;
        return W32_S_OK;
    case 18: { // get_ColorValue(UIColorType, Color*)
        if (!b) return W32_E_POINTER;
        w32_u32 type = (w32_u32)(unsigned long)a;
        unsigned char* color = (unsigned char*)b; // A, R, G, B
        color[0] = 255;
        if (type == 0) { // Background (light theme)
            color[1] = 240; color[2] = 240; color[3] = 240;
        } else if (type == 1) { // Foreground
            color[1] = 0; color[2] = 0; color[3] = 0;
        } else { // Accent and shades
            color[1] = 0; color[2] = 120; color[3] = 215;
        }
        return W32_S_OK;
    }
    case 19: // add_ColorValuesChanged(handler, token*)
    case 22: // add_TextScaleFactorChanged
    case 25: // add_AdvancedEffectsEnabledChanged
    case 28: // add_AutoHideScrollBarsChanged
        if (!b) return W32_E_POINTER;
        *(w32_i64*)b = 1;
        return W32_S_OK;
    case 20: // remove_ColorValuesChanged(token)
    case 23:
    case 26:
    case 29:
        (void)a;
        return W32_S_OK;
    case 21: // get_TextScaleFactor (double)
        if (!a) return W32_E_POINTER;
        *(double*)a = 1.0;
        return W32_S_OK;
    case 24: // get_AdvancedEffectsEnabled
    case 27: // get_AutoHideScrollBars
        if (!a) return W32_E_POINTER;
        *(unsigned char*)a = slot == 24 ? 1 : 0;
        return W32_S_OK;
    default:
        return W32_E_NOTIMPL;
    }
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_7_impl(void* self, void* a,
                                                 void* b, void* c) {
    (void)c;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 7 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(7, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(7, a, b);
    void** out = (void**)a;
    if (w32_winui_is(object, w32_winui_async_info)) {
        // IAsyncInfo::get_Status -> Completed (1). The folder
        // path is resolved against the runtime VFS mapping; the
        // operation completes synchronously in this model.
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = 1;
        print("win32 trace: IAsyncInfo::get_Status -> Completed\n");
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder) ||
        w32_winui_is(object, w32_winui_async_file) ||
        w32_winui_is(object, w32_winui_async_string) ||
        w32_winui_is(object, w32_winui_async_action)) {
        // IAsyncOperation::get_Completed -> no handler stored
        if (!out) return W32_E_POINTER;
        *out = (void*)0;
        return W32_S_OK;
    }
    if (object->is_factory &&
        w32_winui_is(object, w32_winui_json_object)) {
        // IJsonObjectStatics::TryParse(input, result**, success*)
        if (!b || !c) return W32_E_POINTER;
        *(void**)b = w32_winui_create_object(w32_winui_json_object,
                                             0);
        *(unsigned char*)c = *(void**)b != (void*)0;
        return *(void**)b ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!out) return W32_E_POINTER;
        return w32_winui_char_to_hstring("{}", out);
    }
    if (w32_winui_is(object, w32_winui_json_object)) {
        // IJsonObject::GetNamedString(name, value*): not present
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    if (w32_winui_is(object, w32_winui_storage_folder)) {
        return w32_winui_folder_async(object, 7, a, b, c);
    }
    if (w32_winui_is(object, w32_winui_composition_target)) {
        // ICompositionTarget::put_Root(visual): accepted; no
        // composition rendering yet (documented partial).
        (void)a;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_graphics_device)) {
        // add_RenderingDeviceReplaced(handler, token*)
        if (b) *(w32_i64*)b = 1;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_compositor)) {
        return w32_winui_composition_out(out);
    }
    if (w32_winui_is_composition(object)) {
        // IVisual::put_Offset and friends: accepted, no
        // composition rendering yet (documented partial).
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_dq_controller)) {
        // ShutdownQueueAsync: no queue thread to shut down; the
        // async operation object is not modelled yet.
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_dispatcher_queue, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_resource_manager)) {
        // IResourceManager::get_DefaultContext
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_resource_context, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_resource_context)) {
        // IResourceContext::get_Languages -> IVectorView<String>
        if (!out) return W32_E_POINTER;
        *out = w32_winui_create_object(w32_winui_languages, 0);
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map) ||
        w32_winui_is(object, w32_winui_languages)) {
        // IMap::get_Size / IVectorView::get_Size
        if (!out) return W32_E_POINTER;
        *(w32_u32*)out = w32_winui_is(object, w32_winui_languages)
                             ? 1u
                             : (w32_u32)object->entry_count;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // IResourceMap::GetSubtree(reference, subtree): an empty map
        // has no subtrees, so this fails like a missing reference.
        (void)a;
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu; // E_BOUNDS (not found)
    }
    print("win32: WinRT unimplemented interface slot 7\n");
    return W32_E_NOTIMPL;
}
// Slots 8-14 with real behaviour for the classes above; anything
// else keeps the logged E_NOTIMPL stub.
W32_WINUI_VTBL w32_hresult w32_winui_slot_8_impl(void* self, void* a,
                                                 void* b, void* c) {
    (void)c;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 8 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(8, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(8, a, b);
    if (w32_winui_is(object, w32_winui_async_info)) {
        // IAsyncInfo::get_ErrorCode -> S_OK
        if (!a) return W32_E_POINTER;
        *(w32_u32*)a = 0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder)) {
        // IAsyncOperation<StorageFolder>::GetResults(folder**)
        if (!a) return W32_E_POINTER;
        struct W32WinuiObject* folder = (struct W32WinuiObject*)
            w32_winui_create_object(w32_winui_storage_folder, 0);
        if (!folder) return W32_E_OUTOFMEMORY;
        w32_copy_str(folder->path, sizeof(folder->path),
                     object->path);
        print("win32 trace: IAsyncOperation::GetResults folder\n");
        *(void**)a = folder;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!a) return W32_E_POINTER;
        *(double*)a = 0.0; // IJsonValue::GetNumber
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_json_object)) {
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    if (w32_winui_is(object, w32_winui_storage_folder)) {
        return w32_winui_folder_async(object, 8, a, b, c);
    }
    if (w32_winui_is(object, w32_winui_async_string)) {
        // IAsyncOperation<String>::GetResults(hstring*)
        if (!a) return W32_E_POINTER;
        int json = 0;
        for (int i = 0; object->path[i]; ++i)
            if (object->path[i] == '.' &&
                object->path[i + 1] == 'j')
                json = 1;
        return w32_winui_char_to_hstring(json ? "{}" : "",
                                         (void**)a);
    }
    if (w32_winui_is(object, w32_winui_async_action)) {
        return W32_S_OK; // IAsyncAction::GetResults
    }
    if (object->is_factory &&
        w32_winui_is(object, w32_winui_file_io)) {
        // IFileIOStatics::WriteTextAsync(file, contents, op**):
        // writes are not persisted yet (documented partial).
        if (!c) return W32_E_POINTER;
        *(void**)c = w32_winui_create_object(w32_winui_async_action,
                                             0);
        return *(void**)c ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_async_file)) {
        // IAsyncOperation<StorageFile>::GetResults(file**)
        if (!a) return W32_E_POINTER;
        struct W32WinuiObject* file = (struct W32WinuiObject*)
            w32_winui_create_object(w32_winui_storage_file, 0);
        if (!file) return W32_E_OUTOFMEMORY;
        w32_copy_str(file->path, sizeof(file->path), object->path);
        print("win32 trace: IAsyncOperation::GetResults file\n");
        *(void**)a = file;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_compositor))
        return w32_winui_composition_out((void**)b);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_context)) {
        // IResourceContext::put_Languages: accepted; the qualifier
        // map remains the source of truth in this runtime.
        (void)a;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IMap::HasKey(key, found)
        if (!b) return W32_E_POINTER;
        char key[48];
        w32_winui_hstring_to_char(a, key, sizeof(key));
        *(unsigned char*)b = w32_winui_map_find(object, key) >= 0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_languages)) {
        // IVectorView::IndexOf(value, index, found)
        if (!b || !c) return W32_E_POINTER;
        char value[96];
        w32_winui_hstring_to_char(a, value, sizeof(value));
        int found = streq(value, "ja-JP");
        *(w32_u32*)b = 0;
        *(unsigned char*)c = (unsigned char)found;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // IResourceMap::TryGetSubtree(reference, subtree): null, S_OK.
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_manager)) {
        // IResourceManager::get_AllResourceMaps -> empty qualifier
        // style map object (no packages are loaded).
        if (!a) return W32_E_POINTER;
        *(void**)a = w32_winui_create_object(w32_winui_qualifier_map, 0);
        return *(void**)a ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    print("win32: WinRT unimplemented interface slot 8\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_9_impl(void* self, void* a,
                                                 void* b, void* c) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 9 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(9, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(9, a, b);
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!a) return W32_E_POINTER;
        *(double*)a = 0.0; return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!a) return W32_E_POINTER;
        *(unsigned char*)a = 0; return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!a) return W32_E_POINTER;
        *(void**)a = w32_winui_create_object(w32_winui_json_object, 0); return *(void**)a ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_json_value)) {
        if (!a) return W32_E_POINTER;
        *(void**)a = (void*)0; return (w32_hresult)0x8000000Bu;
    }
    if (w32_winui_is(object, w32_winui_json_object)) {
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu; // not present
    }
    if (w32_winui_is(object, w32_winui_storage_folder))
        return w32_winui_folder_async(object, 9, a, b, c);
    if (w32_winui_is(object, w32_winui_compositor))
        return w32_winui_composition_out((void**)a);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_info)) {
        return W32_S_OK; // IAsyncInfo::Cancel (already completed)
    }
    if (w32_winui_is(object, w32_winui_resource_context)) {
        // IResourceContext::Clone(context)
        if (!a) return W32_E_POINTER;
        *(void**)a = w32_winui_create_object(w32_winui_resource_context, 0);
        return *(void**)a ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IMap::GetView(view): the same object serves as its view
        // for Lookup/Size/HasKey (documented partial behaviour).
        if (!a) return W32_E_POINTER;
        ++object->ref_count;
        *(void**)a = self;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_languages)) {
        // IVectorView::GetMany(start, capacity, items, actual)
        w32_u32 start = (w32_u32)(unsigned long)a;
        w32_u32 capacity = (w32_u32)(unsigned long)b;
        void** items = (void**)c;
        // actual count is the 5th argument; not reachable here, so
        // only the single language is written when it fits.
        if (start == 0 && capacity >= 1 && items)
            return w32_winui_char_to_hstring("ja-JP", &items[0]);
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // IResourceMap::GetValue(resource, candidate): no PRI, so
        // the resource is not found (E_BOUNDS), never a fake value.
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    print("win32: WinRT unimplemented interface slot 9\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_10_impl(void* self, void* a,
                                                  void* b, void* c) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 10 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(10, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(10, a, b);
    if (w32_winui_is(object, w32_winui_json_object)) {
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu; // not present
    }
    if (w32_winui_is(object, w32_winui_storage_folder))
        return w32_winui_folder_async(object, 10, a, b, c);
    if (w32_winui_is(object, w32_winui_compositor))
        return w32_winui_composition_out((void**)c);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_info)) {
        return W32_S_OK; // IAsyncInfo::Close
    }
    if (w32_winui_is(object, w32_winui_extension_factory)) {
        // IExtensionFactory slot 10, as Explorer calls it for the
        // search-appearance extension: (contract name, extension
        // class name, extension**). No app extensions are
        // installed in this runtime, so the honest result is a
        // NULL extension with S_OK, which Explorer's caller
        // handles (it checks for NULL before QueryInterface).
        char contract[96], extension_class[96];
        w32_winui_hstring_to_char(a, contract, sizeof(contract));
        w32_winui_hstring_to_char(b, extension_class,
                                  sizeof(extension_class));
        print("win32: ExtensionFactory request contract=");
        print(contract);
        print(" class=");
        print(extension_class);
        print(" -> no extension installed\n");
        if (!c) return W32_E_POINTER;
        *(void**)c = (void*)0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IMap::Insert(key, value, replaced)
        char key[48], value[96];
        w32_winui_hstring_to_char(a, key, sizeof(key));
        w32_winui_hstring_to_char(b, value, sizeof(value));
        int replaced = w32_winui_map_put(object, key, value);
        if (replaced < 0) return W32_E_OUTOFMEMORY;
        if (c) *(unsigned char*)c = (unsigned char)replaced;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // GetValue(resource, context, candidate)
        if (!c) return W32_E_POINTER;
        *(void**)c = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    if (w32_winui_is(object, w32_winui_resource_context)) {
        // CreateMatchingContext / OverrideToMatch style entry:
        // hand back a fresh context object.
        if (!b) return W32_E_POINTER;
        *(void**)b = w32_winui_create_object(w32_winui_resource_context, 0);
        return *(void**)b ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    print("win32: WinRT unimplemented interface slot 10\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_11_impl(void* self, void* a,
                                                  void* b, void* c) {
    (void)c;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 11 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(11, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(11, a, b);
    if (w32_winui_is(object, w32_winui_json_object)) {
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu; // not present
    }
    if (w32_winui_is(object, w32_winui_storage_folder))
        return w32_winui_folder_async(object, 11, a, b, c);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder) ||
        w32_winui_is(object, w32_winui_async_info)) {
        print("win32: WinRT unimplemented interface slot 11\n");
        return W32_E_NOTIMPL;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IMap::Remove(key)
        char key[48];
        w32_winui_hstring_to_char(a, key, sizeof(key));
        int i = w32_winui_map_find(object, key);
        if (i < 0) return (w32_hresult)0x8000000Bu;
        for (int j = i + 1; j < object->entry_count; ++j) {
            w32_copy_str(object->entry_keys[j - 1], 48,
                         object->entry_keys[j]);
            w32_copy_str(object->entry_values[j - 1], 96,
                         object->entry_values[j]);
        }
        --object->entry_count;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // GetValueByIndex(index, pair): empty map, out of bounds.
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    print("win32: WinRT unimplemented interface slot 11\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_12_impl(void* self, void* a,
                                                  void* b, void* c) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 12 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(12, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(12, a, b);
    if (w32_winui_is(object, w32_winui_storage_folder))
        return w32_winui_folder_async(object, 12, a, b, c);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder) ||
        w32_winui_is(object, w32_winui_async_info)) {
        print("win32: WinRT unimplemented interface slot 12\n");
        return W32_E_NOTIMPL;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        object->entry_count = 0; // IMap::Clear
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // GetValueByIndex(index, context, pair)
        if (!c) return W32_E_POINTER;
        *(void**)c = (void*)0;
        return (w32_hresult)0x8000000Bu;
    }
    (void)a; (void)b;
    print("win32: WinRT unimplemented interface slot 12\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_13_impl(void* self, void* a,
                                                  void* b, void* c) {
    (void)c;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 13 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(13, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(13, a, b);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_async_folder) ||
        w32_winui_is(object, w32_winui_async_info)) {
        print("win32: WinRT unimplemented interface slot 13\n");
        return W32_E_NOTIMPL;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // TryGetValue(resource, candidate): null candidate, S_OK.
        if (!b) return W32_E_POINTER;
        *(void**)b = (void*)0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        // IObservableMap::add_MapChanged(handler, token): no change
        // notifications are delivered (documented partial).
        if (!b) return W32_E_POINTER;
        *(w32_i64*)b = 1;
        return W32_S_OK;
    }
    (void)a;
    print("win32: WinRT unimplemented interface slot 13\n");
    return W32_E_NOTIMPL;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_14_impl(void* self, void* a,
                                                  void* b, void* c) {
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    print("win32: WinRT slot 14 class="); print(object->class_name); print("\n");
    { w32_hresult comp_hr; if (w32_comp_slot(14, self, a, b, c, (void*)0, &comp_hr)) return comp_hr; }
    if (w32_winui_is(object, w32_winui_ui_settings))
        return w32_winui_ui_settings_slot(14, a, b);
    if (w32_winui_is_composition(object) ||
        w32_winui_is(object, w32_winui_dispatcher_queue)) {
        (void)a; (void)b; (void)c;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_resource_map)) {
        // TryGetValue(resource, context, candidate)
        if (!c) return W32_E_POINTER;
        *(void**)c = (void*)0;
        return W32_S_OK;
    }
    if (w32_winui_is(object, w32_winui_qualifier_map)) {
        (void)a; // remove_MapChanged(token)
        return W32_S_OK;
    }
    (void)b;
    print("win32: WinRT unimplemented interface slot 14\n");
    return W32_E_NOTIMPL;
}
#define W32_WINUI_SLOT(n)                                              \
    W32_WINUI_VTBL w32_hresult w32_winui_slot_##n(                   \
        void* self, void* a, void* b, void* c) {                    \
        struct W32WinuiObject* object =                              \
            (struct W32WinuiObject*)self;                            \
        print("win32: WinRT slot " #n " class=");                    \
        print(object ? object->class_name : "(null)");               \
        print("\n");                                                \
        { w32_hresult comp_hr;                                       \
          if (w32_comp_slot(n, self, a, b, c, (void*)0, &comp_hr))   \
              return comp_hr; }                                      \
        if (object &&                                                \
            streq(object->class_name, w32_winui_ui_settings))        \
            return w32_winui_ui_settings_slot(n, a, b);              \
        if (object &&                                                \
            streq(object->class_name, w32_winui_compositor)) {       \
            void** out = (void**)(n == 24 ? b : a);                 \
            if (!out) return W32_E_POINTER;                          \
            *out = w32_winui_create_object(w32_winui_visual, 0);     \
            return *out ? W32_S_OK : W32_E_OUTOFMEMORY;              \
        }                                                            \
        if (object && w32_winui_is_composition(object)) {            \
            (void)a; (void)b; (void)c;                               \
            return W32_S_OK;                                         \
        }                                                            \
        print("win32: WinRT unimplemented interface slot " #n "\n");   \
        return W32_E_NOTIMPL;                                          \
    }
W32_WINUI_SLOT(15) W32_WINUI_SLOT(16) W32_WINUI_SLOT(17)
W32_WINUI_SLOT(18) W32_WINUI_SLOT(19) W32_WINUI_SLOT(20)
W32_WINUI_SLOT(21) W32_WINUI_SLOT(22) W32_WINUI_SLOT(23)
W32_WINUI_SLOT(24) W32_WINUI_SLOT(25) W32_WINUI_SLOT(26)
W32_WINUI_SLOT(27) W32_WINUI_SLOT(28) W32_WINUI_SLOT(29)
W32_WINUI_SLOT(30) W32_WINUI_SLOT(31) W32_WINUI_SLOT(32)
W32_WINUI_SLOT(33) W32_WINUI_SLOT(34) W32_WINUI_SLOT(35)
W32_WINUI_SLOT(36) W32_WINUI_SLOT(37) W32_WINUI_SLOT(38)
W32_WINUI_SLOT(39)

// ICompositorInterop slots (IUnknown-based).
W32_WINUI_VTBL w32_hresult w32_winui_interop_create_target(
    void* self, void* hwnd, int is_topmost, void** target) {
    (void)self; (void)is_topmost;
    if (!target) return W32_E_POINTER;
    *target = (void*)0;
    if (!hwnd) return W32_E_INVALIDARG;
    print("win32 trace: ICompositorInterop::CreateDesktopWindowTarget\n");
    struct W32CompState* st = w32_comp_state_new(W32_COMP_TARGET);
    if (!st) return W32_E_OUTOFMEMORY;
    st->hwnd_index = w32_index_of(hwnd);
    w32_comp_log("CreateDesktopWindowTarget", st);
    *target = w32_comp_wrap(st, W32_IFACE_TARGET);
    return *target ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_create_device(
    void* self, void* device, void** graphics_device) {
    (void)self; (void)device;
    if (!graphics_device) return W32_E_POINTER;
    struct W32CompState* st =
        w32_comp_state_new(W32_COMP_GRAPHICS_DEVICE);
    *graphics_device = st
        ? w32_comp_wrap(st, W32_IFACE_GRAPHICS_DEVICE)
        : (void*)0;
    return *graphics_device ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_create_surface(
    void* self, void* handle, void** surface) {
    (void)self; (void)handle;
    if (!surface) return W32_E_POINTER;
    struct W32CompState* st =
        w32_comp_state_new(W32_COMP_DRAWING_SURFACE);
    *surface = st ? w32_comp_wrap(st, W32_IFACE_DRAWING_SURFACE)
                  : (void*)0;
    return *surface ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_slot5(void* self) {
    (void)self;
    return W32_S_OK;
}
static void w32_winui_clear_objects(void) {
    for (int i = 0; i < 256; ++i) w32_winui_objects[i].ref_count = 0;
}
W32_WINUI_HELPER void w32_winui_init_vtables(void) {
    if (w32_winui_vtable[0]) return;
    void* slots[] = {
        (void*)w32_winui_qi, (void*)w32_winui_addref,
        (void*)w32_winui_release, (void*)w32_winui_get_iids,
        (void*)w32_winui_get_class_name,
        (void*)w32_winui_get_trust_level,
        (void*)w32_winui_slot_6_impl, (void*)w32_winui_slot_7_impl,
        (void*)w32_winui_slot_8_impl, (void*)w32_winui_slot_9_impl,
        (void*)w32_winui_slot_10_impl, (void*)w32_winui_slot_11_impl,
        (void*)w32_winui_slot_12_impl, (void*)w32_winui_slot_13_impl,
        (void*)w32_winui_slot_14_impl, (void*)w32_winui_slot_15,
        (void*)w32_winui_slot_16, (void*)w32_winui_slot_17,
        (void*)w32_winui_slot_18, (void*)w32_winui_slot_19,
        (void*)w32_winui_slot_20, (void*)w32_winui_slot_21,
        (void*)w32_winui_slot_22, (void*)w32_winui_slot_23,
        (void*)w32_winui_slot_24, (void*)w32_winui_slot_25,
        (void*)w32_winui_slot_26, (void*)w32_winui_slot_27,
        (void*)w32_winui_slot_28, (void*)w32_winui_slot_29,
        (void*)w32_winui_slot_30, (void*)w32_winui_slot_31,
        (void*)w32_winui_slot_32, (void*)w32_winui_slot_33,
        (void*)w32_winui_slot_34, (void*)w32_winui_slot_35,
        (void*)w32_winui_slot_36, (void*)w32_winui_slot_37,
        (void*)w32_winui_slot_38, (void*)w32_winui_slot_39,
    };
    for (int i = 0; i < 40; ++i) {
        w32_winui_vtable[i] = slots[i];
        w32_winui_factory_vtable[i] = slots[i];
    }
    w32_winui_interop_vtable[0] = (void*)w32_winui_qi;
    w32_winui_interop_vtable[1] = (void*)w32_winui_addref;
    w32_winui_interop_vtable[2] = (void*)w32_winui_release;
    // ICompositorDesktopInterop: slot3 CreateDesktopWindowTarget
    w32_winui_desktop_interop_vtable[0] = (void*)w32_winui_qi;
    w32_winui_desktop_interop_vtable[1] = (void*)w32_winui_addref;
    w32_winui_desktop_interop_vtable[2] = (void*)w32_winui_release;
    w32_winui_desktop_interop_vtable[3] =
        (void*)w32_winui_interop_create_target;
    for (int i = 4; i < 8; ++i)
        w32_winui_desktop_interop_vtable[i] =
            (void*)w32_winui_interop_slot5;
    // ICompositorInterop: slot3/4 CreateCompositionSurfaceFor*,
    // slot5 CreateGraphicsDevice(ID2D1Device*, out)
    w32_winui_interop_vtable[3] =
        (void*)w32_winui_interop_create_surface;
    w32_winui_interop_vtable[4] =
        (void*)w32_winui_interop_create_surface;
    w32_winui_interop_vtable[5] =
        (void*)w32_winui_interop_create_device;
    w32_winui_interop_vtable[6] = (void*)w32_winui_interop_slot5;
    w32_winui_interop_vtable[7] = (void*)w32_winui_interop_slot5;
}
W32_WINUI_HELPER void* w32_winui_create_object(const char* class_name,
                                               int is_factory) {
    w32_winui_init_vtables();
    for (int i = 0; i < 256; ++i) {
        if (w32_winui_objects[i].ref_count > 0) continue;
        struct W32WinuiObject* object = &w32_winui_objects[i];
        object->vtable = is_factory ? w32_winui_factory_vtable
                                    : w32_winui_vtable;
        object->ref_count = 1;
        object->is_factory = is_factory;
        object->entry_count = 0;
        object->path[0] = 0;
        object->comp_state = (struct W32CompState*)0;
        object->comp_iface = 0;
        w32_copy_str(object->class_name, 96, class_name);
        return object;
    }
    return (void*)0;
}
W32_WINUI_HELPER int w32_winui_class_is(void* class_id,
                                        const char* expected) {
    w32_u32 length = 0;
    const unsigned short* text =
        w32_WindowsGetStringRawBuffer(class_id, &length);
    int i = 0;
    for (; expected[i]; ++i)
        if (text[i] != (unsigned char)expected[i]) return 0;
    return length == (w32_u32)i;
}


// RO_INIT_TYPE: 0 = single-threaded (STA), 1 = multi-threaded.
W32_WINUI_API w32_hresult w32_winui_RoInitialize(int init_type) {
    print("win32 trace: RoInitialize type=");
    print_uint((unsigned int)init_type); print("\n");
    if (init_type != 0 && init_type != 1) return W32_E_INVALIDARG;
    return w32_CoInitializeEx((void*)0, init_type == 0 ? 0x2u : 0u);
}
W32_WINUI_API void w32_winui_RoUninitialize(void) {
    w32_CoUninitialize();
}
W32_WINUI_API w32_hresult w32_winui_RoActivateInstance(void* class_id,
                                                       void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (w32_com_ref_count <= 0) return W32_CO_E_NOTINITIALIZED;
    if (!class_id) return W32_E_INVALIDARG;
    if (w32_winui_class_is(class_id, w32_winui_resource_manager) ||
        w32_winui_class_is(class_id, w32_winui_resource_context) ||
        w32_winui_class_is(class_id, w32_winui_extension_factory) ||
        w32_winui_class_is(class_id, w32_winui_ui_settings) ||
        w32_winui_class_is(class_id, w32_winui_speech_preferences) ||
        w32_winui_class_is(class_id, w32_winui_compositor)) {
        const char* name =
            w32_winui_class_is(class_id, w32_winui_resource_manager)
                ? w32_winui_resource_manager
                : w32_winui_class_is(class_id, w32_winui_compositor)
                      ? w32_winui_compositor
                      : w32_winui_class_is(
                                class_id, w32_winui_extension_factory)
                            ? w32_winui_extension_factory
                            : w32_winui_class_is(
                                      class_id, w32_winui_ui_settings)
                                  ? w32_winui_ui_settings
                                  : w32_winui_class_is(
                                            class_id,
                                            w32_winui_speech_preferences)
                                        ? w32_winui_speech_preferences
                                        : w32_winui_resource_context;
        if (streq(name, w32_winui_compositor)) {
            struct W32CompState* st =
                w32_comp_state_new(W32_COMP_COMPOSITOR);
            *out = st ? w32_comp_wrap(st, W32_IFACE_COMPOSITOR)
                      : (void*)0;
        } else {
            *out = w32_winui_create_object(name, 0);
        }
        return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    w32_winui_log_class(class_id);
    return W32_REGDB_E_CLASSNOTREG;
}
W32_WINUI_API w32_hresult w32_winui_RoGetActivationFactory(
    void* class_id, const void* iid, void** factory) {
    if (!factory) return W32_E_POINTER;
    *factory = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_com_ref_count <= 0) return W32_CO_E_NOTINITIALIZED;
    if (!class_id) return W32_E_INVALIDARG;
    if (w32_winui_class_is(class_id, w32_winui_resource_manager) ||
        w32_winui_class_is(class_id, w32_winui_compositor) ||
        w32_winui_class_is(class_id, w32_winui_extension_factory) ||
        w32_winui_class_is(class_id, w32_winui_ui_settings) ||
        w32_winui_class_is(class_id, w32_winui_speech_preferences) ||
        w32_winui_class_is(class_id, w32_winui_storage_folder) ||
        w32_winui_class_is(class_id, w32_winui_file_io) ||
        w32_winui_class_is(class_id, w32_winui_json_object) ||
        w32_winui_class_is(class_id, w32_winui_resource_context)) {
        const char* name =
            w32_winui_class_is(class_id, w32_winui_resource_manager)
                ? w32_winui_resource_manager
                : w32_winui_class_is(class_id, w32_winui_compositor)
                      ? w32_winui_compositor
                      : w32_winui_class_is(
                                class_id, w32_winui_extension_factory)
                            ? w32_winui_extension_factory
                            : w32_winui_class_is(
                                      class_id, w32_winui_ui_settings)
                                  ? w32_winui_ui_settings
                                  : w32_winui_class_is(
                                            class_id,
                                            w32_winui_storage_folder)
                                        ? w32_winui_storage_folder
                                        : w32_winui_class_is(
                                              class_id,
                                              w32_winui_file_io)
                                              ? w32_winui_file_io
                                              : w32_winui_class_is(
                                                    class_id,
                                                    w32_winui_json_object)
                                                    ? w32_winui_json_object
                                                    : w32_winui_class_is(
                                              class_id,
                                              w32_winui_speech_preferences)
                                              ? w32_winui_speech_preferences
                                              : w32_winui_resource_context;
        *factory = w32_winui_create_object(name, 1);
        return *factory ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    w32_winui_log_class(class_id);
    return W32_REGDB_E_CLASSNOTREG;
}
// DispatcherQueueController: a real controller object whose
// DispatcherQueue reports thread access and accepts work on the
// cooperative thread model. There is no separate queue thread;
// TryEnqueue-style slots are accepted but handlers are not run
// asynchronously (documented partial, see slot handlers).
W32_WINUI_API w32_hresult w32_winui_CreateDispatcherQueueController(
    void* options, void** controller) {
    if (!controller) return W32_E_POINTER;
    *controller = (void*)0;
    if (!options) return W32_E_POINTER;
    w32_u32 size = *(w32_u32*)options;
    if (size < 12) return W32_E_INVALIDARG;
    print("win32 trace: CreateDispatcherQueueController\n");
    *controller = w32_winui_create_object(w32_winui_dq_controller, 0);
    return *controller ? W32_S_OK : W32_E_OUTOFMEMORY;
}
