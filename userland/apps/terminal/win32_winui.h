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
};
static struct W32WinuiObject w32_winui_objects[8];
static void* w32_winui_vtable[40];
static void* w32_winui_factory_vtable[40];
static void* w32_winui_create_object(const char*, int);

W32_WINUI_VTBL w32_hresult w32_winui_qi(void* self, const void* iid,
                                          void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    const unsigned char* g = (const unsigned char*)iid;
    print("win32: WinRT QueryInterface iid=");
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

// IResourceManager slot 6/7: get_MainResourceMap /
// get_DefaultContext (declaration order). Both return a real
// IInspectable child object; their own interface methods still
// return E_NOTIMPL with the slot logged.
W32_WINUI_VTBL w32_hresult w32_winui_slot_6_impl(void* self,
                                                 void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    if (!streq(object->class_name, w32_winui_resource_manager))
        return W32_E_NOTIMPL;
    *out = w32_winui_create_object(
        "Windows.ApplicationModel.Resources.Core.ResourceMap", 0);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_WINUI_VTBL w32_hresult w32_winui_slot_7_impl(void* self,
                                                 void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32WinuiObject* object = (struct W32WinuiObject*)self;
    if (!streq(object->class_name, w32_winui_resource_manager))
        return W32_E_NOTIMPL;
    *out = w32_winui_create_object(
        "Windows.ApplicationModel.Resources.Core.ResourceContext",
        0);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
#define W32_WINUI_SLOT(n)                                              \
    W32_WINUI_VTBL w32_hresult w32_winui_slot_##n(void* self) {      \
        (void)self;                                                    \
        print("win32: WinRT unimplemented interface slot " #n "\n");   \
        return W32_E_NOTIMPL;                                          \
    }
W32_WINUI_SLOT(8)
W32_WINUI_SLOT(9) W32_WINUI_SLOT(10) W32_WINUI_SLOT(11)
W32_WINUI_SLOT(12) W32_WINUI_SLOT(13) W32_WINUI_SLOT(14)
W32_WINUI_SLOT(15) W32_WINUI_SLOT(16) W32_WINUI_SLOT(17)
W32_WINUI_SLOT(18) W32_WINUI_SLOT(19) W32_WINUI_SLOT(20)
W32_WINUI_SLOT(21) W32_WINUI_SLOT(22) W32_WINUI_SLOT(23)
W32_WINUI_SLOT(24) W32_WINUI_SLOT(25) W32_WINUI_SLOT(26)
W32_WINUI_SLOT(27) W32_WINUI_SLOT(28) W32_WINUI_SLOT(29)
W32_WINUI_SLOT(30) W32_WINUI_SLOT(31) W32_WINUI_SLOT(32)
W32_WINUI_SLOT(33) W32_WINUI_SLOT(34) W32_WINUI_SLOT(35)
W32_WINUI_SLOT(36) W32_WINUI_SLOT(37) W32_WINUI_SLOT(38)
W32_WINUI_SLOT(39)
static void w32_winui_clear_objects(void) {
    for (int i = 0; i < 8; ++i) w32_winui_objects[i].ref_count = 0;
}
W32_WINUI_HELPER void w32_winui_init_vtables(void) {
    if (w32_winui_vtable[0]) return;
    void* slots[] = {
        (void*)w32_winui_qi, (void*)w32_winui_addref,
        (void*)w32_winui_release, (void*)w32_winui_get_iids,
        (void*)w32_winui_get_class_name,
        (void*)w32_winui_get_trust_level,
        (void*)w32_winui_slot_6_impl, (void*)w32_winui_slot_7_impl,
        (void*)w32_winui_slot_8, (void*)w32_winui_slot_9,
        (void*)w32_winui_slot_10, (void*)w32_winui_slot_11,
        (void*)w32_winui_slot_12, (void*)w32_winui_slot_13,
        (void*)w32_winui_slot_14, (void*)w32_winui_slot_15,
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
}
W32_WINUI_HELPER void* w32_winui_create_object(const char* class_name,
                                               int is_factory) {
    w32_winui_init_vtables();
    for (int i = 0; i < 8; ++i) {
        if (w32_winui_objects[i].ref_count > 0) continue;
        struct W32WinuiObject* object = &w32_winui_objects[i];
        object->vtable = is_factory ? w32_winui_factory_vtable
                                    : w32_winui_vtable;
        object->ref_count = 1;
        object->is_factory = is_factory;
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
    if (w32_winui_class_is(class_id, w32_winui_resource_manager)) {
        *out = w32_winui_create_object(w32_winui_resource_manager, 0);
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
    if (w32_winui_class_is(class_id, w32_winui_resource_manager)) {
        *factory =
            w32_winui_create_object(w32_winui_resource_manager, 1);
        return *factory ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    w32_winui_log_class(class_id);
    return W32_REGDB_E_CLASSNOTREG;
}
// DispatcherQueue is the prerequisite for XAML islands. There is
// no dispatcher-queue thread model yet, so this fails honestly
// (E_NOTIMPL) with the output cleared, never fake success.
W32_WINUI_API w32_hresult w32_winui_CreateDispatcherQueueController(
    void* options, void** controller) {
    (void)options;
    if (!controller) return W32_E_POINTER;
    *controller = (void*)0;
    return W32_E_NOTIMPL;
}
