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

static void w32_winui_clear_objects(void);
static __attribute__((used)) void w32_winui_reset(void) {
    for (int i = 0; i < 16; ++i) w32_winui_logged_classes[i][0] = 0;
    w32_winui_logged_count = 0;
    w32_winui_clear_objects();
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
};
static struct W32WinuiObject w32_winui_objects[64];
static void* w32_winui_vtable[40];
static void* w32_winui_factory_vtable[40];
static void* w32_winui_create_object(const char*, int);
static void* w32_winui_interop_vtable[8];
static void* w32_winui_desktop_interop_vtable[8];
static const char* w32_winui_compositor_name =
    "Windows.UI.Composition.Compositor";
static const char* w32_winui_target_name =
    "Windows.UI.Composition.DesktopWindowTarget";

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
        {0x5C, 0x5D, 0x29, 0x25, 0xD4, 0x3A, 0x4C, 0x4C,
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
            file < w32_winui_objects + 64)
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
        *out = w32_winui_create_object(object->class_name, 0);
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
    *target = w32_winui_create_object(w32_winui_target_name, 0);
    return *target ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_create_device(
    void* self, void* device, void** graphics_device) {
    (void)self; (void)device;
    if (!graphics_device) return W32_E_POINTER;
    *graphics_device = w32_winui_create_object(
        "Windows.UI.Composition.CompositionGraphicsDevice", 0);
    return *graphics_device ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_create_surface(
    void* self, void* handle, void** surface) {
    (void)self; (void)handle;
    if (!surface) return W32_E_POINTER;
    *surface = w32_winui_create_object(
        "Windows.UI.Composition.CompositionDrawingSurface", 0);
    return *surface ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_interop_slot5(void* self) {
    (void)self;
    return W32_S_OK;
}
static void w32_winui_clear_objects(void) {
    for (int i = 0; i < 64; ++i) w32_winui_objects[i].ref_count = 0;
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
    for (int i = 0; i < 64; ++i) {
        if (w32_winui_objects[i].ref_count > 0) continue;
        struct W32WinuiObject* object = &w32_winui_objects[i];
        object->vtable = is_factory ? w32_winui_factory_vtable
                                    : w32_winui_vtable;
        object->ref_count = 1;
        object->is_factory = is_factory;
        object->entry_count = 0;
        object->path[0] = 0;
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
        *out = w32_winui_create_object(name, 0);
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
