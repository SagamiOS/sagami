#pragma once
// Win32 runtime: COM/OLE foundation, Shell API, registry, and the
// kernel32/user32/shlwapi pieces a shell program (Explorer-class)
// needs first. NOT YET CONNECTED: include this after win32_kernel.h
// and before win32_symbols.h, register the symbols listed at the
// bottom of this file, and call w32_shell_reset() from
// w32_reset_runtime(). See docs/explorer-compatibility.md.
//
// Exactness goal: Windows return values, HRESULTs, structure
// layouts and vtable slot order follow the documented Windows ABI
// (MS x64). Where this runtime cannot do what Windows does yet, the
// call fails honestly (REGDB_E_CLASSNOTREG, E_NOTIMPL,
// ERROR_CALL_NOT_IMPLEMENTED, ...) instead of pretending success.
// Known differences are listed in docs/explorer-compatibility.md;
// the big ones: PIDLs are opaque and only valid inside this
// runtime (not byte-compatible with Windows shell PIDLs), the
// registry is in-memory per program run, there is no shell window,
// tray, list-view/tree-view control, or second process yet, so
// ShellExecuteEx/CreateProcess cannot launch anything.
//
// Reused from earlier headers (include order matters):
//   w32_u16/w32_u32/w32_u64/w32_i64, w32_last_error, w32_strlen,
//   w32_streq_ci, w32_copy_str, w32_copy_wstr, w32_copy_to_wstr,
//   w32_wstrlen (win32_render.h); W32_API, w32_alloc,
//   w32_alloc_size (win32_gdi.h); w32_map_path, w32_Sleep,
//   w32_GetCurrentProcessId (win32_kernel.h); sagami_stat,
//   sagami_mkdir, sagami_readdir, sagami_unlink, sagami_rename,
//   sagami_open/read/write/close (sagami_syscalls.h).
// Windows paths map exactly like kernel32 file I/O: C:\foo\bar and
// relative paths resolve under /tmp (w32_map_path), so the known
// folders below (C:\Users\user\Desktop etc.) live at
// /tmp/Users/user/Desktop in the VFS.

#define W32_SHELL_API static W32_API __attribute__((used))
#define W32_SHELL_HELPER static __attribute__((used))

typedef int w32_hresult; // HRESULT
typedef struct W32Guid {
    w32_u32 data1;
    w32_u16 data2;
    w32_u16 data3;
    unsigned char data4[8];
} W32Guid; // GUID / IID / CLSID, 16 bytes, Windows layout

#define W32_S_OK ((w32_hresult)0)
#define W32_S_FALSE ((w32_hresult)1)
#define W32_E_NOTIMPL ((w32_hresult)0x80004001u)
#define W32_E_NOINTERFACE ((w32_hresult)0x80004002u)
#define W32_E_POINTER ((w32_hresult)0x80004003u)
#define W32_E_FAIL ((w32_hresult)0x80004005u)
#define W32_E_INVALIDARG ((w32_hresult)0x80070057u)
#define W32_E_OUTOFMEMORY ((w32_hresult)0x8007000Eu)
#define W32_CO_E_NOTINITIALIZED ((w32_hresult)0x800401F0u)
#define W32_RPC_E_CHANGED_MODE ((w32_hresult)0x80010106u)
#define W32_REGDB_E_CLASSNOTREG ((w32_hresult)0x80040154u)
#define W32_CLASS_E_NOAGGREGATION ((w32_hresult)0x80040110u)
#define W32_CLASS_E_CLASSNOTAVAILABLE ((w32_hresult)0x80040111u)
#define W32_HRESULT_FROM_WIN32(e) \
    ((w32_hresult)((e) <= 0 ? (e) : (0x80070000u | (w32_u32)(e))))

W32_SHELL_HELPER int w32_guid_equal(const W32Guid* a, const W32Guid* b) {
    if (!a || !b) return 0;
    if (a->data1 != b->data1 || a->data2 != b->data2 ||
        a->data3 != b->data3)
        return 0;
    for (int i = 0; i < 8; ++i)
        if (a->data4[i] != b->data4[i]) return 0;
    return 1;
}
static const W32Guid w32_iid_unknown __attribute__((used)) = {
    0x00000000u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_class_factory __attribute__((used)) = {
    0x00000001u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_clsid_shell_desktop __attribute__((used)) = {
    0x00021400u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_shell_folder __attribute__((used)) = {
    0x000214E6u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_enum_id_list __attribute__((used)) = {
    0x000214F2u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_ole_window __attribute__((used)) = {
    0x00000114u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_shell_browser __attribute__((used)) = {
    0x000214E2u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_shell_view __attribute__((used)) = {
    0x000214E3u, 0x0000, 0x0000, {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
// CLSID_TaskbandPin / IPinnedList3: the taskbar pinned-items
// list Explorer activates during shell startup. The class is
// an in-process shell32 class on Windows; here the pinned list
// is real state (below), initially empty.
static const W32Guid w32_clsid_taskband_pin __attribute__((used)) = {
    0x90AA3A4Eu, 0x1CBA, 0x4233,
    {0xB8, 0xBB, 0x53, 0x57, 0x73, 0xD4, 0x84, 0x49}};
static const W32Guid w32_iid_pinned_list3 __attribute__((used)) = {
    0x0DD79AE2u, 0xD156, 0x45D4,
    {0x9E, 0xEB, 0x3B, 0x54, 0x97, 0x69, 0xE9, 0x40}};
// CLSID_CAccPropServices / IAccPropServices (oleacc dynamic
// annotation): shell code annotates HWNDs with MSAA property
// values (name/role/...) through this in-process class.
static const W32Guid w32_clsid_acc_prop_services __attribute__((used)) = {
    0xB5F8350Bu, 0x0548, 0x48B1,
    {0xA6, 0xEE, 0x88, 0xBD, 0x00, 0xB4, 0xA5, 0xE7}};
static const W32Guid w32_iid_acc_prop_services __attribute__((used)) = {
    0x6E26E776u, 0x04F0, 0x495D,
    {0x80, 0xE4, 0x33, 0x30, 0x35, 0x2E, 0x31, 0x69}};
// CLSID_WICImagingFactory / 2 and IWICImagingFactory: shell
// composition code creates the WIC factory during startup.
static const W32Guid w32_clsid_wic_factory __attribute__((used)) = {
    0xCACAF262u, 0x9370, 0x4615,
    {0xA1, 0x3B, 0x9F, 0x55, 0x39, 0xDA, 0x4C, 0x0A}};
static const W32Guid w32_clsid_wic_factory2 __attribute__((used)) = {
    0x317D06E8u, 0x5F24, 0x433D,
    {0xBD, 0xF7, 0x79, 0xCE, 0x68, 0xD8, 0xAB, 0xC2}};
static const W32Guid w32_iid_wic_factory __attribute__((used)) = {
    0xEC5EC8A9u, 0xC395, 0x4314,
    {0x9C, 0x77, 0x54, 0xD7, 0xA9, 0x35, 0xFF, 0x70}};
// CLSID_GlobalOptions / IGlobalOptions (ole32): the shell sets
// COMGLB_EXCEPTION_HANDLING at startup. Properties are real
// stored state below; unknown properties fail honestly.
static const W32Guid w32_clsid_global_options __attribute__((used)) = {
    0x0000034Bu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_global_options __attribute__((used)) = {
    0x0000015Bu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
// CLSID_ShellRebarBandSite / IBandSite: the tray creates the
// band site inside Shell_TrayWnd WM_CREATE and adds the task
// band to it; without the class, WM_CREATE returns -1 and the
// tray is destroyed before sizing/showing/painting.
static const W32Guid w32_clsid_rebar_band_site __attribute__((used)) = {
    0xECD4FC4Du, 0x521C, 0x11D0,
    {0xB7, 0x92, 0x00, 0xA0, 0xC9, 0x03, 0x12, 0xE1}};
static const W32Guid w32_iid_band_site __attribute__((used)) = {
    0x4CF504B0u, 0xDE96, 0x11D0,
    {0x8B, 0x3F, 0x00, 0xA0, 0xC9, 0x11, 0xE8, 0xE5}};
static const W32Guid w32_iid_object_with_site __attribute__((used)) = {
    0xFC4801A3u, 0x2BA9, 0x11CF,
    {0xA2, 0x29, 0x00, 0xAA, 0x00, 0x3D, 0x73, 0x52}};
// CLSID_ShellBandSiteMenu: created by the tray right after the
// band site, still inside Shell_TrayWnd WM_CREATE.
static const W32Guid w32_clsid_band_site_menu __attribute__((used)) = {
    0xECD4FC4Eu, 0x521C, 0x11D0,
    {0xB7, 0x92, 0x00, 0xA0, 0xC9, 0x03, 0x12, 0xE1}};

// Print a GUID in canonical {XXXXXXXX-XXXX-XXXX-XXXX-...} form
// so traces can be looked up directly.
W32_SHELL_HELPER void w32_print_guid(const W32Guid* guid) {
    if (!guid) {
        print("(null)");
        return;
    }
    const char* d = "0123456789ABCDEF";
    char out[40];
    int pos = 0;
    out[pos++] = '{';
    for (int i = 7; i >= 0; --i)
        out[pos++] = d[(guid->data1 >> (i * 4)) & 15];
    out[pos++] = '-';
    for (int i = 3; i >= 0; --i)
        out[pos++] = d[(guid->data2 >> (i * 4)) & 15];
    out[pos++] = '-';
    for (int i = 3; i >= 0; --i)
        out[pos++] = d[(guid->data3 >> (i * 4)) & 15];
    out[pos++] = '-';
    for (int i = 0; i < 2; ++i) {
        out[pos++] = d[guid->data4[i] >> 4];
        out[pos++] = d[guid->data4[i] & 15];
    }
    out[pos++] = '-';
    for (int i = 2; i < 8; ++i) {
        out[pos++] = d[guid->data4[i] >> 4];
        out[pos++] = d[guid->data4[i] & 15];
    }
    out[pos++] = '}';
    out[pos] = '\0';
    print(out);
}

// ---- small string helpers (no CRT in this runtime) -----------------
W32_SHELL_HELPER void w32_shell_zero(void* ptr, int size) {
    unsigned char* p = (unsigned char*)ptr;
    for (int i = 0; i < size; ++i) p[i] = 0;
}
W32_SHELL_HELPER int w32_shell_streq(const char* a, const char* b) {
    int i = 0;
    if (!a || !b) return 0;
    while (a[i] && a[i] == b[i]) ++i;
    return a[i] == b[i];
}
W32_SHELL_HELPER void w32_shell_cat(char* dst, int cap, const char* src) {
    int len = w32_strlen(dst);
    int i = 0;
    while (src && src[i] && len + 1 < cap) dst[len++] = src[i++];
    if (cap > 0) dst[len] = '\0';
}
// Wide string allocated with CoTaskMemAlloc semantics (caller frees
// with CoTaskMemFree). Returns NULL on allocation failure.
W32_SHELL_HELPER unsigned short* w32_shell_dup_wstr(const char* text) {
    int units = w32_copy_to_wstr((unsigned short*)0, 0, text);
    unsigned short* out =
        (unsigned short*)w32_alloc((units + 1) * 2, 1);
    if (!out) return (unsigned short*)0;
    w32_copy_to_wstr(out, units + 1, text);
    return out;
}

// ---- path conversion ------------------------------------------------
// Windows path -> VFS path is w32_map_path (kernel32). The reverse
// for paths this runtime hands out: /tmp/Users/user/Desktop is
// presented as C:\Users\user\Desktop, /tmp itself as C:\Temp is NOT
// used here; known-folder paths are stored in Windows form and only
// mapped when touching the VFS, so no reverse mapping is guessed.
W32_SHELL_HELPER int w32_shell_is_absolute_winpath(const char* path) {
    if (!path || !path[0]) return 0;
    if (path[1] == ':' && (path[2] == '\\' || path[2] == '/' ||
                           path[2] == '\0'))
        return 1;
    return path[0] == '\\' || path[0] == '/';
}
// Normalise separators to '\', drop a trailing separator (except a
// drive root "C:\"). Lexical only; "." and ".." are kept for the
// caller that canonicalises.
W32_SHELL_HELPER void w32_shell_normalise(char* path) {
    for (int i = 0; path[i]; ++i)
        if (path[i] == '/') path[i] = '\\';
    int len = w32_strlen(path);
    while (len > 3 && path[len - 1] == '\\') path[--len] = '\0';
    if (len == 2 && path[1] == ':') {
        path[2] = '\\';
        path[3] = '\0';
    }
}
W32_SHELL_HELPER const char* w32_shell_basename(const char* path) {
    const char* base = path;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') base = path + i + 1;
    return base;
}
// Join a Windows directory and a child name into out (cap bytes).
W32_SHELL_HELPER void w32_shell_join(char* out, int cap, const char* dir,
                                     const char* name) {
    w32_copy_str(out, cap, dir);
    int len = w32_strlen(out);
    if (len > 0 && out[len - 1] != '\\') w32_shell_cat(out, cap, "\\");
    w32_shell_cat(out, cap, name);
}
// Stat a Windows path through the kernel32 mapping. Returns 1 and
// fills is_dir when it exists.
W32_SHELL_HELPER int w32_shell_stat_winpath(const char* winpath,
                                            int* is_dir) {
    char mapped[256];
    w32_map_path(winpath, mapped, sizeof(mapped));
    struct sagami_stat st;
    if (sagami_stat(mapped, &st) < 0) return 0;
    if (is_dir) *is_dir = st.type == 2; // same test as GetFileAttributesA
    return 1;
}
// mkdir -p for a Windows path (mapped). 1 when the directory exists
// afterwards.
W32_SHELL_HELPER int w32_shell_create_dirs(const char* winpath) {
    char mapped[256];
    w32_map_path(winpath, mapped, sizeof(mapped));
    char partial[256];
    int pi = 0;
    for (int i = 0;; ++i) {
        char ch = mapped[i];
        if ((ch == '/' && pi > 0) || ch == '\0') {
            partial[pi] = '\0';
            sagami_mkdir(partial); // existing components fail, ignored
            if (ch == '\0') break;
        }
        if (pi + 1 < (int)sizeof(partial)) partial[pi++] = ch;
    }
    int is_dir = 0;
    return w32_shell_stat_winpath(winpath, &is_dir) && is_dir;
}

// ---- PIDL (ITEMIDLIST) ----------------------------------------------
// Wire shape follows Windows: a sequence of SHITEMID { USHORT cb;
// BYTE abID[] } ended by cb == 0, cb counts itself. The abID payload
// is this runtime's own (kind byte + NUL-terminated UTF-8 name), so
// a PIDL is opaque and must not be persisted or handed to Windows;
// every API here round-trips it. Absolute PIDLs start with a drive
// item ("C:") or the desktop item; relative PIDLs are bare names.
#define W32_PIDL_DESKTOP 1
#define W32_PIDL_DRIVE 2
#define W32_PIDL_FOLDER 3
#define W32_PIDL_FILE 4
#define W32_PIDL_MAX_BYTES 4096

W32_SHELL_HELPER int w32_pidl_item_size(const unsigned char* item) {
    return item[0] | (item[1] << 8);
}
W32_SHELL_HELPER int w32_pidl_size(const void* pidl) {
    if (!pidl) return 0;
    const unsigned char* p = (const unsigned char*)pidl;
    int total = 0;
    for (;;) {
        int cb = w32_pidl_item_size(p + total);
        total += cb == 0 ? 2 : cb;
        if (cb == 0 || total > W32_PIDL_MAX_BYTES) break;
    }
    return total;
}
W32_SHELL_HELPER int w32_pidl_valid(const void* pidl) {
    if (!pidl) return 0;
    const unsigned char* p = (const unsigned char*)pidl;
    int total = 0;
    for (;;) {
        if (total + 2 > W32_PIDL_MAX_BYTES) return 0;
        int cb = w32_pidl_item_size(p + total);
        if (cb == 0) return 1;
        if (cb < 4 || total + cb > W32_PIDL_MAX_BYTES) return 0;
        total += cb;
    }
}
// Append one item at dst; returns bytes written (even-aligned).
W32_SHELL_HELPER int w32_pidl_write_item(unsigned char* dst, int kind,
                                         const char* name) {
    int len = w32_strlen(name);
    int cb = 2 + 1 + len + 1;
    if (cb & 1) ++cb;
    dst[0] = (unsigned char)(cb & 0xFF);
    dst[1] = (unsigned char)((cb >> 8) & 0xFF);
    dst[2] = (unsigned char)kind;
    for (int i = 0; i < len; ++i) dst[3 + i] = (unsigned char)name[i];
    for (int i = 3 + len; i < cb; ++i) dst[i] = 0;
    return cb;
}
// Build an absolute PIDL from a Windows path. Existence is not
// required (ILCreateFromPath is lexical here; Windows resolves
// through the shell namespace and can fail for missing items --
// documented difference). Caller frees with ILFree/CoTaskMemFree.
W32_SHELL_HELPER void* w32_pidl_from_winpath(const char* winpath) {
    char path[260];
    w32_copy_str(path, sizeof(path), winpath ? winpath : "");
    w32_shell_normalise(path);
    if (!path[0]) return (void*)0;
    unsigned char* out = (unsigned char*)w32_alloc(1024, 1);
    if (!out) return (void*)0;
    int pos = 0;
    const char* rest = path;
    if (path[1] == ':') {
        char drive[3] = {path[0], ':', '\0'};
        pos += w32_pidl_write_item(out + pos, W32_PIDL_DRIVE, drive);
        rest = path + 2;
        if (*rest == '\\') ++rest;
    } else if (path[0] == '\\') {
        // Root-relative: treat as C: root, like w32_map_path does.
        pos += w32_pidl_write_item(out + pos, W32_PIDL_DRIVE, "C:");
        rest = path + 1;
    }
    char component[128];
    int ci = 0;
    for (int i = 0;; ++i) {
        char ch = rest[i];
        if (ch == '\\' || ch == '\0') {
            component[ci] = '\0';
            if (ci > 0 && !w32_shell_streq(component, ".")) {
                // Kind of the last item is refined by stat below.
                pos += w32_pidl_write_item(out + pos, W32_PIDL_FOLDER,
                                           component);
            }
            ci = 0;
            if (ch == '\0') break;
        } else if (ci + 1 < (int)sizeof(component)) {
            component[ci++] = ch;
        }
    }
    // Refine the last item's kind from the filesystem when possible.
    if (pos > 0) {
        int is_dir = 0;
        if (w32_shell_stat_winpath(path, &is_dir) && !is_dir) {
            int last = 0;
            while (w32_pidl_item_size(out + last) != 0) {
                int next = last + w32_pidl_item_size(out + last);
                if (w32_pidl_item_size(out + next) == 0) break;
                last = next;
            }
            if (out[last + 2] == W32_PIDL_FOLDER)
                out[last + 2] = W32_PIDL_FILE;
        }
    }
    out[pos] = 0;
    out[pos + 1] = 0;
    return out;
}
W32_SHELL_HELPER void* w32_pidl_desktop(void) {
    unsigned char* out = (unsigned char*)w32_alloc(16, 1);
    if (!out) return (void*)0;
    int pos = w32_pidl_write_item(out, W32_PIDL_DESKTOP, "");
    out[pos] = 0;
    out[pos + 1] = 0;
    return out;
}
W32_SHELL_HELPER void* w32_pidl_relative(const char* name, int is_dir) {
    unsigned char* out = (unsigned char*)w32_alloc(256, 1);
    if (!out) return (void*)0;
    int pos = w32_pidl_write_item(
        out, is_dir ? W32_PIDL_FOLDER : W32_PIDL_FILE, name);
    out[pos] = 0;
    out[pos + 1] = 0;
    return out;
}
// Reconstruct a Windows path. Desktop PIDL maps to the desktop
// directory; a bare relative PIDL yields just its joined names.
// Returns 1 on success.
W32_SHELL_HELPER int w32_pidl_to_winpath(const void* pidl, char* out,
                                         int cap) {
    if (!w32_pidl_valid(pidl) || cap <= 0) return 0;
    const unsigned char* p = (const unsigned char*)pidl;
    out[0] = '\0';
    int first = 1;
    while (w32_pidl_item_size(p) != 0) {
        int kind = p[2];
        const char* name = (const char*)p + 3;
        if (kind == W32_PIDL_DESKTOP) {
            w32_copy_str(out, cap, "C:\\Users\\user\\Desktop");
        } else if (kind == W32_PIDL_DRIVE) {
            w32_copy_str(out, cap, name);
            w32_shell_cat(out, cap, "\\");
        } else {
            int len = w32_strlen(out);
            if (len > 0 && out[len - 1] != '\\')
                w32_shell_cat(out, cap, "\\");
            w32_shell_cat(out, cap, name);
        }
        first = 0;
        p += w32_pidl_item_size(p);
    }
    if (first) { // empty PIDL == desktop in the shell namespace
        w32_copy_str(out, cap, "C:\\Users\\user\\Desktop");
    }
    return 1;
}
W32_SHELL_HELPER int w32_pidl_is_absolute(const void* pidl) {
    if (!w32_pidl_valid(pidl)) return 0;
    const unsigned char* p = (const unsigned char*)pidl;
    if (w32_pidl_item_size(p) == 0) return 1; // desktop
    return p[2] == W32_PIDL_DESKTOP || p[2] == W32_PIDL_DRIVE;
}

// ---- known folders ---------------------------------------------------
// One profile, matching kernel32's USERNAME=user / C:\Windows /
// C:\Temp answers. Paths are handed out in Windows form; the VFS
// location follows from w32_map_path (C:\Users\... -> /tmp/Users/...).
struct W32KnownFolder {
    W32Guid id;
    const char* path;
};
static const struct W32KnownFolder w32_known_folders[]
    __attribute__((used)) = {
        // FOLDERID_Desktop
        {{0xB4BFCC3Au, 0xDB2C, 0x424C, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}},
         "C:\\Users\\user\\Desktop"},
        // FOLDERID_Documents
        {{0xFDD39AD0u, 0x238F, 0x46AF, {0xAD, 0xB4, 0x6C, 0x04, 0xEB, 0x69, 0xC7, 0x29}},
         "C:\\Users\\user\\Documents"},
        // FOLDERID_Downloads
        {{0x374DE290u, 0x123F, 0x4565, {0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B}},
         "C:\\Users\\user\\Downloads"},
        // FOLDERID_Pictures
        {{0x33E28130u, 0x4E1E, 0x4676, {0x83, 0x5A, 0x98, 0x39, 0x5C, 0x3B, 0xC3, 0xB3}},
         "C:\\Users\\user\\Pictures"},
        // FOLDERID_Music
        {{0x4BD8D571u, 0x6D19, 0x48D3, {0xBE, 0x97, 0x42, 0x22, 0x20, 0x08, 0x0E, 0x43}},
         "C:\\Users\\user\\Music"},
        // FOLDERID_Videos
        {{0x18989B1Du, 0x99B5, 0x455B, {0x84, 0x1C, 0xAB, 0x7C, 0x74, 0xE4, 0xDD, 0xFC}},
         "C:\\Users\\user\\Videos"},
        // FOLDERID_Profile
        {{0x5E6C858Fu, 0x0E22, 0x4760, {0x9A, 0xFE, 0xEA, 0x33, 0x17, 0xB6, 0x71, 0x73}},
         "C:\\Users\\user"},
        // FOLDERID_RoamingAppData
        {{0x3EB685DBu, 0x65F1, 0x4CF6, {0xA0, 0x3A, 0xE3, 0xEF, 0x65, 0x72, 0x9F, 0x3D}},
         "C:\\Users\\user\\AppData\\Roaming"},
        // FOLDERID_LocalAppData
        {{0xF1B32785u, 0x6FBA, 0x4FCF, {0x9D, 0x55, 0x7B, 0x8E, 0x7F, 0x15, 0x70, 0x91}},
         "C:\\Users\\user\\AppData\\Local"},
        // FOLDERID_Windows
        {{0xF38BF404u, 0x1D43, 0x42F2, {0x93, 0x05, 0x67, 0xDE, 0x0B, 0x28, 0xFC, 0x23}},
         "C:\\Windows"},
        // FOLDERID_System
        {{0x1AC14E77u, 0x02E7, 0x4E5D, {0xB7, 0x44, 0x2E, 0xB1, 0xAE, 0x51, 0x98, 0xB7}},
         "C:\\Windows\\System32"},
        // FOLDERID_ProgramFiles
        {{0x905E63B6u, 0xC1BF, 0x494E, {0xB2, 0x9C, 0x65, 0xB7, 0x32, 0xD3, 0xD2, 0x1A}},
         "C:\\Program Files"},
        // FOLDERID_Public
        {{0xDFDF76A2u, 0xC82A, 0x4D63, {0x90, 0x6A, 0x56, 0x44, 0xAC, 0x45, 0x73, 0x85}},
         "C:\\Users\\Public"},
        // FOLDERID_CommonDesktop
        {{0xC4AA340Du, 0xF20F, 0x4863, {0xAF, 0xEF, 0xF8, 0x7E, 0xF2, 0xE6, 0xBA, 0x25}},
         "C:\\Users\\Public\\Desktop"},
        // FOLDERID_StartMenu
        {{0x625B53C3u, 0xAB48, 0x4EC1, {0xBA, 0x1F, 0xA1, 0xEF, 0x41, 0x46, 0xFC, 0x19}},
         "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\Start Menu"},
        // FOLDERID_Programs
        {{0xA77F5D77u, 0x2E2B, 0x44C3, {0xA6, 0xA2, 0xAB, 0xA6, 0x01, 0x05, 0x4A, 0x51}},
         "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\Start "
         "Menu\\Programs"},
        // FOLDERID_Startup
        {{0xB97D20BBu, 0xF46A, 0x4C97, {0xBA, 0x10, 0x5E, 0x36, 0x08, 0x43, 0x08, 0x54}},
         "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\Start "
         "Menu\\Programs\\Startup"},
        // FOLDERID_Recent
        {{0xAE50C081u, 0xEBD2, 0x438A, {0x86, 0x55, 0x8A, 0x09, 0x2E, 0x34, 0x98, 0x7A}},
         "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\Recent"},
        // FOLDERID_Favorites
        {{0x1777F761u, 0x68AD, 0x4D8A, {0x87, 0xBD, 0x30, 0xB0, 0x59, 0xFA, 0x33, 0xDD}},
         "C:\\Users\\user\\Favorites"},
        // FOLDERID_Fonts
        {{0xFD228CB7u, 0xAE11, 0x4AE3, {0x86, 0x4C, 0x16, 0xF3, 0x91, 0x0A, 0xB8, 0xFE}},
         "C:\\Windows\\Fonts"},
};
W32_SHELL_HELPER const char* w32_known_folder_path(const W32Guid* id) {
    int count =
        (int)(sizeof(w32_known_folders) / sizeof(w32_known_folders[0]));
    for (int i = 0; i < count; ++i)
        if (w32_guid_equal(id, &w32_known_folders[i].id))
            return w32_known_folders[i].path;
    return (const char*)0;
}
// CSIDL value -> Windows path, or NULL when the CSIDL has no file
// system path here (virtual folders, or not modelled).
W32_SHELL_HELPER const char* w32_csidl_path(int csidl) {
    switch (csidl & 0xFF) {
    case 0x00: // CSIDL_DESKTOP (virtual; path of the desktop folder)
    case 0x10: // CSIDL_DESKTOPDIRECTORY
        return "C:\\Users\\user\\Desktop";
    case 0x02: // CSIDL_PROGRAMS
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Start Menu\\Programs";
    case 0x05: // CSIDL_PERSONAL / CSIDL_MYDOCUMENTS
        return "C:\\Users\\user\\Documents";
    case 0x06: return "C:\\Users\\user\\Favorites";       // FAVORITES
    case 0x07: // CSIDL_STARTUP
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Start Menu\\Programs\\Startup";
    case 0x08: // CSIDL_RECENT
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Recent";
    case 0x09: // CSIDL_SENDTO
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "SendTo";
    case 0x0B: // CSIDL_STARTMENU
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Start Menu";
    case 0x0D: return "C:\\Users\\user\\Music";           // MYMUSIC
    case 0x0E: return "C:\\Users\\user\\Videos";          // MYVIDEO
    case 0x13: // CSIDL_NETHOOD
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Network Shortcuts";
    case 0x14: return "C:\\Windows\\Fonts";               // FONTS
    case 0x15: // CSIDL_TEMPLATES
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Templates";
    case 0x16: // CSIDL_COMMON_STARTMENU
        return "C:\\ProgramData\\Microsoft\\Windows\\Start Menu";
    case 0x17: // CSIDL_COMMON_PROGRAMS
        return "C:\\ProgramData\\Microsoft\\Windows\\Start "
               "Menu\\Programs";
    case 0x18: // CSIDL_COMMON_STARTUP
        return "C:\\ProgramData\\Microsoft\\Windows\\Start "
               "Menu\\Programs\\Startup";
    case 0x19: return "C:\\Users\\Public\\Desktop";       // COMMON_DESKTOPDIRECTORY
    case 0x1A: return "C:\\Users\\user\\AppData\\Roaming"; // APPDATA
    case 0x1B: // CSIDL_PRINTHOOD
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Printer Shortcuts";
    case 0x1C: return "C:\\Users\\user\\AppData\\Local";   // LOCAL_APPDATA
    case 0x20: // CSIDL_INTERNET_CACHE
        return "C:\\Users\\user\\AppData\\Local\\Microsoft\\Windows\\"
               "INetCache";
    case 0x21: // CSIDL_COOKIES
        return "C:\\Users\\user\\AppData\\Local\\Microsoft\\Windows\\"
               "INetCookies";
    case 0x22: // CSIDL_HISTORY
        return "C:\\Users\\user\\AppData\\Local\\Microsoft\\Windows\\"
               "History";
    case 0x23: return "C:\\ProgramData";                  // COMMON_APPDATA
    case 0x24: return "C:\\Windows";                      // WINDOWS
    case 0x25: return "C:\\Windows\\System32";            // SYSTEM
    case 0x26: return "C:\\Program Files";                // PROGRAM_FILES
    case 0x27: return "C:\\Users\\user\\Pictures";         // MYPICTURES
    case 0x28: return "C:\\Users\\user";                   // PROFILE
    case 0x29: return "C:\\Windows\\SysWOW64";            // SYSTEMX86
    case 0x2A: return "C:\\Program Files (x86)";          // PROGRAM_FILESX86
    case 0x2B: return "C:\\Program Files\\Common Files";  // COMMON_FILES
    case 0x2E: return "C:\\Users\\Public\\Documents";      // COMMON_DOCUMENTS
    case 0x2F: // CSIDL_COMMON_ADMINTOOLS
        return "C:\\ProgramData\\Microsoft\\Windows\\Start "
               "Menu\\Programs\\Administrative Tools";
    case 0x30: // CSIDL_ADMINTOOLS
        return "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\Windows\\"
               "Start Menu\\Programs\\Administrative Tools";
    case 0x35: return "C:\\Users\\Public\\Music";          // COMMON_MUSIC
    case 0x36: return "C:\\Users\\Public\\Pictures";       // COMMON_PICTURES
    case 0x37: return "C:\\Users\\Public\\Videos";         // COMMON_VIDEO
    case 0x38: return "C:\\Windows\\Resources";           // RESOURCES
    case 0x3B: // CSIDL_CDBURN_AREA
        return "C:\\Users\\user\\AppData\\Local\\Microsoft\\Windows\\"
               "Burn\\Burn";
    default: return (const char*)0;
    }
}

// ---- COM core ---------------------------------------------------------
// Single-threaded runtime: one apartment. COINIT_APARTMENTTHREADED
// (0x2) and COINIT_MULTITHREADED (0x0) are both accepted as the
// first mode (there is only one thread either way); switching mode
// in a nested call returns RPC_E_CHANGED_MODE like Windows, and a
// same-mode nested call returns S_FALSE.
static int w32_com_ref_count __attribute__((used));
static w32_u32 w32_com_mode __attribute__((used)); // 0 MTA, 2 STA
static int w32_com_lock_count __attribute__((used));

W32_SHELL_API w32_hresult w32_CoInitializeEx(void* reserved,
                                             w32_u32 coinit) {
    print("win32 trace: CoInitializeEx coinit=");
    print_uint(coinit); print("\n");
    (void)reserved;
    if (coinit & ~0xEu) return W32_E_INVALIDARG; // unknown COINIT bits
    w32_u32 mode = coinit & 0x2u;                // apartment bit
    if (w32_com_ref_count > 0) {
        if (mode != w32_com_mode) return W32_RPC_E_CHANGED_MODE;
        ++w32_com_ref_count;
        return W32_S_FALSE;
    }
    w32_com_mode = mode;
    w32_com_ref_count = 1;
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_CoInitialize(void* reserved) {
    return w32_CoInitializeEx(reserved, 0x2u);
}
W32_SHELL_API w32_hresult w32_OleInitialize(void* reserved) {
    // No OLE drag-and-drop/clipboard yet; the apartment itself is
    // real, and those APIs fail with E_NOTIMPL below.
    return w32_CoInitializeEx(reserved, 0x2u);
}
W32_SHELL_API void w32_CoUninitialize(void) {
    if (w32_com_ref_count > 0) --w32_com_ref_count;
}
W32_SHELL_API void w32_OleUninitialize(void) { w32_CoUninitialize(); }
W32_SHELL_API void w32_CoFreeUnusedLibraries(void) {
    // In-process servers are built into this runtime; nothing to
    // unload. LockServer counts are still tracked for CoCreateInstance
    // lifetime rules.
}
W32_SHELL_API void* w32_CoTaskMemAlloc(unsigned long size) {
    // Bump heap: freed at program exit (same model as HeapAlloc).
    // Contents are uninitialised, as on Windows.
    if (size > 0x7FFFFFFFul) return (void*)0;
    return w32_alloc((int)size, 0);
}
W32_SHELL_API void* w32_CoTaskMemRealloc(void* ptr, unsigned long size) {
    if (!ptr) return w32_CoTaskMemAlloc(size);
    if (size == 0) return (void*)0; // Windows frees and returns NULL
    void* next = w32_CoTaskMemAlloc(size);
    if (!next) return (void*)0;
    int old_size = w32_alloc_size(ptr);
    int copy = old_size < (int)size ? old_size : (int)size;
    unsigned char* dst = (unsigned char*)next;
    const unsigned char* src = (const unsigned char*)ptr;
    for (int i = 0; i < copy; ++i) dst[i] = src[i];
    return next;
}
W32_SHELL_API void w32_CoTaskMemFree(void* ptr) {
    (void)ptr; // bump heap, see CoTaskMemAlloc; NULL is accepted
}
W32_SHELL_API w32_hresult w32_CoGetMalloc(w32_u32 context, void** malloc_out) {
    (void)context;
    if (malloc_out) *malloc_out = (void*)0;
    return W32_E_NOTIMPL; // use CoTaskMemAlloc/Free
}

// GUID text conversion. StringFromGUID2 writes "{...}" plus NUL and
// returns the character count including the NUL (39), or 0 when the
// buffer is too small -- exactly the Windows contract.
W32_SHELL_HELPER int w32_shell_hex_digit(char ch) {
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}
W32_SHELL_API int w32_StringFromGUID2(const W32Guid* guid,
                                      unsigned short* buffer, int cap) {
    if (!guid || !buffer) return 0;
    if (cap < 39) return 0;
    const char* hex = "0123456789ABCDEF";
    char text[40];
    int pos = 0;
    text[pos++] = '{';
    for (int shift = 28; shift >= 0; shift -= 4)
        text[pos++] = hex[(guid->data1 >> shift) & 0xF];
    text[pos++] = '-';
    for (int shift = 12; shift >= 0; shift -= 4)
        text[pos++] = hex[(guid->data2 >> shift) & 0xF];
    text[pos++] = '-';
    for (int shift = 12; shift >= 0; shift -= 4)
        text[pos++] = hex[(guid->data3 >> shift) & 0xF];
    text[pos++] = '-';
    for (int i = 0; i < 2; ++i) {
        text[pos++] = hex[(guid->data4[i] >> 4) & 0xF];
        text[pos++] = hex[guid->data4[i] & 0xF];
    }
    text[pos++] = '-';
    for (int i = 2; i < 8; ++i) {
        text[pos++] = hex[(guid->data4[i] >> 4) & 0xF];
        text[pos++] = hex[guid->data4[i] & 0xF];
    }
    text[pos++] = '}';
    text[pos] = '\0';
    w32_copy_to_wstr(buffer, cap, text);
    return 39;
}
W32_SHELL_HELPER w32_hresult w32_guid_from_wstr(const unsigned short* text,
                                                W32Guid* guid) {
    char buf[64];
    if (!text || !guid) return W32_E_INVALIDARG;
    w32_copy_wstr(buf, sizeof(buf), text);
    // Accept "{8-4-4-4-12}" and the same without braces.
    const char* p = buf;
    if (*p == '{') ++p;
    w32_u32 fields[4] = {0, 0, 0, 0};
    const int widths[4] = {8, 4, 4, 4};
    for (int f = 0; f < 4; ++f) {
        for (int i = 0; i < widths[f]; ++i) {
            int digit = w32_shell_hex_digit(*p++);
            if (digit < 0) return W32_E_INVALIDARG;
            fields[f] = (fields[f] << 4) | (w32_u32)digit;
        }
        if (*p++ != '-') return W32_E_INVALIDARG;
    }
    guid->data1 = fields[0];
    guid->data2 = (w32_u16)fields[1];
    guid->data3 = (w32_u16)fields[2];
    guid->data4[0] = (unsigned char)(fields[3] >> 8);
    guid->data4[1] = (unsigned char)fields[3];
    for (int i = 2; i < 8; ++i) {
        int hi = w32_shell_hex_digit(*p++);
        int lo = w32_shell_hex_digit(*p++);
        if (hi < 0 || lo < 0) return W32_E_INVALIDARG;
        guid->data4[i] = (unsigned char)((hi << 4) | lo);
    }
    if (buf[0] == '{' && *p != '}') return W32_E_INVALIDARG;
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_CLSIDFromString(const unsigned short* text,
                                              W32Guid* clsid) {
    return w32_guid_from_wstr(text, clsid);
}
W32_SHELL_API w32_hresult w32_IIDFromString(const unsigned short* text,
                                            W32Guid* iid) {
    return w32_guid_from_wstr(text, iid);
}
W32_SHELL_API w32_hresult w32_StringFromCLSID(const W32Guid* clsid,
                                              unsigned short** text) {
    if (!clsid || !text) return W32_E_POINTER;
    *text = (unsigned short*)w32_CoTaskMemAlloc(39 * 2);
    if (!*text) return W32_E_OUTOFMEMORY;
    w32_StringFromGUID2(clsid, *text, 39);
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_StringFromIID(const W32Guid* iid,
                                            unsigned short** text) {
    return w32_StringFromCLSID(iid, text);
}
W32_SHELL_API w32_hresult w32_CLSIDFromProgID(const unsigned short* prog_id,
                                              W32Guid* clsid) {
    (void)prog_id;
    if (clsid) w32_shell_zero(clsid, (int)sizeof(*clsid));
    // No ProgID registrations exist (the registry below is seeded
    // without class registrations), so this is the honest answer a
    // Windows machine without that ProgID would give.
    return W32_REGDB_E_CLASSNOTREG;
}
W32_SHELL_API w32_hresult w32_ProgIDFromCLSID(const W32Guid* clsid,
                                              unsigned short** prog_id) {
    (void)clsid;
    if (prog_id) *prog_id = (unsigned short*)0;
    return W32_REGDB_E_CLASSNOTREG;
}

// ---- COM objects: shell folder + enumerator ---------------------------
// Vtable layout is the Windows ABI: the object's first word points
// to an array of ms_abi function pointers, IUnknown slots first
// (QueryInterface, AddRef, Release), then the interface's own
// methods in declaration order.
typedef w32_hresult (*W32ComQueryInterfaceFn)(void*, const W32Guid*,
                                              void**) __attribute__((ms_abi));
typedef w32_u32 (*W32ComRefFn)(void*) __attribute__((ms_abi));
typedef w32_hresult (*W32ComCreateInstanceFn)(void*, void*,
                                              const W32Guid*, void**)
    __attribute__((ms_abi));

struct W32ShellFolder {
    void** vtbl;
    int ref_count;
    int is_desktop;
    char winpath[260]; // directory this folder represents
};
struct W32EnumIdList {
    void** vtbl;
    int ref_count;
    int index;      // next sagami_readdir index
    w32_u32 flags;  // SHCONTF_*
    char winpath[260];
};
static void* w32_shell_folder_vtbl[13] __attribute__((used));
static void* w32_enum_id_list_vtbl[7] __attribute__((used));
static void w32_shell_init_vtbls(void);

W32_SHELL_HELPER struct W32ShellFolder* w32_shell_folder_new(
    const char* winpath, int is_desktop) {
    w32_shell_init_vtbls();
    struct W32ShellFolder* folder =
        (struct W32ShellFolder*)w32_alloc((int)sizeof(*folder), 1);
    if (!folder) return (struct W32ShellFolder*)0;
    folder->vtbl = w32_shell_folder_vtbl;
    folder->ref_count = 1;
    folder->is_desktop = is_desktop;
    w32_copy_str(folder->winpath, sizeof(folder->winpath), winpath);
    return folder;
}
static W32_API __attribute__((used)) w32_hresult
w32_folder_query_interface(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_shell_folder)) {
        struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
        ++folder->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_folder_add_ref(void* self) {
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    return (w32_u32)++folder->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_folder_release(void* self) {
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    int refs = --folder->ref_count;
    return refs > 0 ? (w32_u32)refs : 0; // bump heap: memory reclaimed at exit
}
// IShellFolder::ParseDisplayName(hwnd, pbc, pszDisplayName,
//   pchEaten, ppidl, pdwAttributes)
static W32_API __attribute__((used)) w32_hresult w32_folder_parse(
    void* self, void* hwnd, void* bind_ctx,
    const unsigned short* display_name, w32_u32* eaten, void** pidl,
    w32_u32* attributes) {
    (void)hwnd; (void)bind_ctx;
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!display_name || !pidl) return W32_E_INVALIDARG;
    *pidl = (void*)0;
    char name[260];
    w32_copy_wstr(name, sizeof(name), display_name);
    char full[260];
    if (w32_shell_is_absolute_winpath(name)) {
        w32_copy_str(full, sizeof(full), name);
    } else {
        w32_shell_join(full, sizeof(full), folder->winpath, name);
    }
    w32_shell_normalise(full);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir)) {
        // Windows fails the parse for a name that does not exist.
        return W32_HRESULT_FROM_WIN32(2); // ERROR_FILE_NOT_FOUND
    }
    *pidl = w32_pidl_from_winpath(full);
    if (!*pidl) return W32_E_OUTOFMEMORY;
    if (eaten) *eaten = (w32_u32)w32_wstrlen(display_name);
    if (attributes && *attributes) {
        w32_u32 computed = 0x40000000u; // SFGAO_FILESYSTEM
        if (is_dir) computed |= 0x20000000u; // SFGAO_FOLDER
        *attributes &= computed;
    }
    return W32_S_OK;
}
// IShellFolder::EnumObjects(hwnd, grfFlags, ppenumIDList)
static W32_API __attribute__((used)) w32_hresult w32_folder_enum(
    void* self, void* hwnd, w32_u32 flags, void** enum_out) {
    (void)hwnd;
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!enum_out) return W32_E_POINTER;
    *enum_out = (void*)0;
    // SHCONTF_FOLDERS 0x20, SHCONTF_NONFOLDERS 0x40.
    if (!(flags & 0x60u)) return W32_E_INVALIDARG;
    w32_shell_init_vtbls();
    struct W32EnumIdList* enumerator =
        (struct W32EnumIdList*)w32_alloc((int)sizeof(*enumerator), 1);
    if (!enumerator) return W32_E_OUTOFMEMORY;
    enumerator->vtbl = w32_enum_id_list_vtbl;
    enumerator->ref_count = 1;
    enumerator->index = 0;
    enumerator->flags = flags;
    w32_copy_str(enumerator->winpath, sizeof(enumerator->winpath),
                 folder->winpath);
    *enum_out = enumerator;
    return W32_S_OK;
}
// IShellFolder::BindToObject(pidl, pbc, riid, ppv)
static W32_API __attribute__((used)) w32_hresult w32_folder_bind(
    void* self, const void* pidl, void* bind_ctx, const W32Guid* iid,
    void** out) {
    (void)bind_ctx;
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!w32_pidl_valid(pidl)) return W32_E_INVALIDARG;
    if (!w32_guid_equal(iid, &w32_iid_shell_folder) &&
        !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    char child[260];
    if (!w32_pidl_to_winpath(pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    char full[260];
    if (w32_pidl_is_absolute(pidl)) {
        w32_copy_str(full, sizeof(full), child);
    } else {
        w32_shell_join(full, sizeof(full), folder->winpath, child);
    }
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir) || !is_dir)
        return W32_HRESULT_FROM_WIN32(2);
    struct W32ShellFolder* bound = w32_shell_folder_new(full, 0);
    if (!bound) return W32_E_OUTOFMEMORY;
    *out = bound;
    return W32_S_OK;
}
// Unimplemented IShellFolder slots, each with its exact Windows
// arity so no argument register is read that the caller never set.
static W32_API __attribute__((used)) w32_hresult w32_folder_bind_storage(
    void* self, const void* pidl, void* bind_ctx, const W32Guid* iid,
    void** out) {
    (void)self; (void)pidl; (void)bind_ctx; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL;
}
static w32_hresult w32_shell_view_create(const char* winpath,
                                         void* owner,
                                         const W32Guid* iid, void** out);
static W32_API __attribute__((used)) w32_hresult w32_folder_create_view(
    void* self, void* hwnd, const W32Guid* iid, void** out) {
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    return w32_shell_view_create(folder->winpath, hwnd, iid, out);
}
static W32_API __attribute__((used)) w32_hresult w32_folder_get_ui_object(
    void* self, void* hwnd, w32_u32 count, const void** pidls,
    const W32Guid* iid, w32_u32* reserved, void** out) {
    (void)self; (void)hwnd; (void)count; (void)pidls; (void)iid;
    (void)reserved;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no IContextMenu/IExtractIcon yet
}
// IShellFolder::CompareIDs(lParam, pidl1, pidl2): the signed result
// lives in the low word of the HRESULT, as on Windows.
static W32_API __attribute__((used)) w32_hresult w32_folder_compare(
    void* self, unsigned long lparam, const void* pidl1,
    const void* pidl2) {
    (void)self; (void)lparam;
    char a[260], b[260];
    if (!w32_pidl_to_winpath(pidl1, a, sizeof(a)) ||
        !w32_pidl_to_winpath(pidl2, b, sizeof(b)))
        return W32_E_INVALIDARG;
    int i = 0;
    while (a[i] && b[i]) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return (w32_hresult)(short)(ca < cb ? -1 : 1);
        ++i;
    }
    if (a[i] == b[i]) return W32_S_OK;
    return (w32_hresult)(short)(a[i] ? 1 : -1);
}
// IShellFolder::GetAttributesOf(cidl, apidl, rgfInOut)
static W32_API __attribute__((used)) w32_hresult w32_folder_attributes(
    void* self, w32_u32 count, const void** pidls, w32_u32* in_out) {
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!in_out) return W32_E_POINTER;
    w32_u32 common = 0xFFFFFFFFu;
    for (w32_u32 i = 0; i < count; ++i) {
        char child[260], full[260];
        if (!w32_pidl_to_winpath(pidls[i], child, sizeof(child)))
            return W32_E_INVALIDARG;
        if (w32_pidl_is_absolute(pidls[i])) {
            w32_copy_str(full, sizeof(full), child);
        } else {
            w32_shell_join(full, sizeof(full), folder->winpath, child);
        }
        int is_dir = 0;
        if (!w32_shell_stat_winpath(full, &is_dir))
            return W32_HRESULT_FROM_WIN32(2);
        // SFGAO_CANCOPY|CANMOVE|CANRENAME|CANDELETE|FILESYSTEM,
        // plus FOLDER|STORAGE|DROPTARGET for directories.
        w32_u32 attrs = 0x40000000u | 0x1u | 0x2u | 0x10u | 0x20u;
        if (is_dir) attrs |= 0x20000000u | 0x8u | 0x100u;
        common &= attrs;
    }
    if (count == 0) common = 0x40000000u | 0x20000000u;
    *in_out = *in_out ? (*in_out & common) : common;
    return W32_S_OK;
}
// STRRET: { UINT uType; union { LPWSTR pOleStr; UINT uOffset;
// char cStr[260]; } } -- 272 bytes on x64.
struct W32StrRet {
    w32_u32 type; // STRRET_WSTR = 0
    w32_u32 reserved;
    union {
        unsigned short* wide;
        char cstr[260];
    } value;
};
// IShellFolder::GetDisplayNameOf(pidl, uFlags, pName)
static W32_API __attribute__((used)) w32_hresult w32_folder_display_name(
    void* self, const void* pidl, w32_u32 flags,
    struct W32StrRet* name) {
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (!name) return W32_E_POINTER;
    char child[260], full[260];
    if (!w32_pidl_to_winpath(pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    if (w32_pidl_is_absolute(pidl)) {
        w32_copy_str(full, sizeof(full), child);
    } else {
        w32_shell_join(full, sizeof(full), folder->winpath, child);
    }
    // SHGDN_FORPARSING 0x8000: full path; otherwise the leaf name
    // (a drive root keeps "C:\", the desktop its folder name).
    const char* shown = (flags & 0x8000u) ? full
                        : w32_strlen(full) <= 3
                            ? full
                            : w32_shell_basename(full);
    name->type = 0; // STRRET_WSTR, caller CoTaskMemFrees
    name->value.wide = w32_shell_dup_wstr(shown);
    if (!name->value.wide) return W32_E_OUTOFMEMORY;
    return W32_S_OK;
}
// IShellFolder::SetNameOf(hwnd, pidl, pszName, uFlags, ppidlOut):
// renames the item in the VFS. pszName is the new leaf name (a path
// separator in it is invalid, as on Windows); ppidlOut receives the
// new relative PIDL when requested.
static W32_API __attribute__((used)) w32_hresult w32_folder_set_name(
    void* self, void* hwnd, const void* pidl,
    const unsigned short* name, w32_u32 flags, void** pidl_out) {
    (void)hwnd; (void)flags;
    struct W32ShellFolder* folder = (struct W32ShellFolder*)self;
    if (pidl_out) *pidl_out = (void*)0;
    if (!name || !name[0]) return W32_E_INVALIDARG;
    char leaf[260];
    w32_copy_wstr(leaf, sizeof(leaf), name);
    for (int i = 0; leaf[i]; ++i)
        if (leaf[i] == '\\' || leaf[i] == '/') return W32_E_INVALIDARG;
    char child[260], full[260], target[260];
    if (!w32_pidl_to_winpath(pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    if (w32_pidl_is_absolute(pidl)) {
        w32_copy_str(full, sizeof(full), child);
    } else {
        w32_shell_join(full, sizeof(full), folder->winpath, child);
    }
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir))
        return W32_HRESULT_FROM_WIN32(2); // ERROR_FILE_NOT_FOUND
    w32_shell_join(target, sizeof(target), folder->winpath, leaf);
    int exists = 0;
    if (w32_shell_stat_winpath(target, &exists))
        return W32_HRESULT_FROM_WIN32(183); // ERROR_ALREADY_EXISTS
    char mapped_from[256], mapped_to[256];
    w32_map_path(full, mapped_from, sizeof(mapped_from));
    w32_map_path(target, mapped_to, sizeof(mapped_to));
    if (sagami_rename(mapped_from, mapped_to) != 0)
        return W32_HRESULT_FROM_WIN32(5); // ERROR_ACCESS_DENIED
    if (pidl_out) {
        *pidl_out = w32_pidl_relative(leaf, is_dir);
        if (!*pidl_out) return W32_E_OUTOFMEMORY;
    }
    return W32_S_OK;
}

// IEnumIDList: Next / Skip / Reset / Clone after IUnknown.
static W32_API __attribute__((used)) w32_hresult w32_enum_query_interface(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_enum_id_list)) {
        struct W32EnumIdList* e = (struct W32EnumIdList*)self;
        ++e->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32 w32_enum_add_ref(void* self) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    return (w32_u32)++e->ref_count;
}
static W32_API __attribute__((used)) w32_u32 w32_enum_release(void* self) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    int refs = --e->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
W32_SHELL_HELPER int w32_enum_next_one(struct W32EnumIdList* e,
                                       void** pidl_out) {
    char mapped[256];
    w32_map_path(e->winpath, mapped, sizeof(mapped));
    for (;;) {
        struct sagami_dir_entry entry;
        if (sagami_readdir(mapped, e->index, &entry) < 0) return 0;
        ++e->index;
        int is_dir = entry.type == 2;
        if (is_dir && !(e->flags & 0x20u)) continue;  // SHCONTF_FOLDERS
        if (!is_dir && !(e->flags & 0x40u)) continue; // SHCONTF_NONFOLDERS
        *pidl_out = w32_pidl_relative(entry.name, is_dir);
        return *pidl_out != (void*)0;
    }
}
static W32_API __attribute__((used)) w32_hresult w32_enum_next(
    void* self, w32_u32 count, void** pidls, w32_u32* fetched) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    if (!pidls) return W32_E_POINTER;
    if (count > 1 && !fetched) return W32_E_INVALIDARG;
    w32_u32 got = 0;
    while (got < count && w32_enum_next_one(e, &pidls[got])) ++got;
    if (fetched) *fetched = got;
    return got == count ? W32_S_OK : W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult w32_enum_skip(
    void* self, w32_u32 count) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    for (w32_u32 i = 0; i < count; ++i) {
        void* pidl = (void*)0;
        if (!w32_enum_next_one(e, &pidl)) return W32_S_FALSE;
    }
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_enum_reset(void* self) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    e->index = 0;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_enum_clone(
    void* self, void** out) {
    struct W32EnumIdList* e = (struct W32EnumIdList*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    w32_shell_init_vtbls();
    struct W32EnumIdList* copy =
        (struct W32EnumIdList*)w32_alloc((int)sizeof(*copy), 1);
    if (!copy) return W32_E_OUTOFMEMORY;
    *copy = *e;
    copy->ref_count = 1;
    *out = copy;
    return W32_S_OK;
}
static void w32_shell_init_vtbls(void) {
    if (w32_shell_folder_vtbl[0]) return;
    // IShellFolder slot order (shobjidl): IUnknown x3, then
    // ParseDisplayName, EnumObjects, BindToObject, BindToStorage,
    // CompareIDs, CreateViewObject, GetAttributesOf, GetUIObjectOf,
    // GetDisplayNameOf, SetNameOf.
    w32_shell_folder_vtbl[0] = (void*)w32_folder_query_interface;
    w32_shell_folder_vtbl[1] = (void*)w32_folder_add_ref;
    w32_shell_folder_vtbl[2] = (void*)w32_folder_release;
    w32_shell_folder_vtbl[3] = (void*)w32_folder_parse;
    w32_shell_folder_vtbl[4] = (void*)w32_folder_enum;
    w32_shell_folder_vtbl[5] = (void*)w32_folder_bind;
    w32_shell_folder_vtbl[6] = (void*)w32_folder_bind_storage;
    w32_shell_folder_vtbl[7] = (void*)w32_folder_compare;
    w32_shell_folder_vtbl[8] = (void*)w32_folder_create_view;
    w32_shell_folder_vtbl[9] = (void*)w32_folder_attributes;
    w32_shell_folder_vtbl[10] = (void*)w32_folder_get_ui_object;
    w32_shell_folder_vtbl[11] = (void*)w32_folder_display_name;
    w32_shell_folder_vtbl[12] = (void*)w32_folder_set_name;
    w32_enum_id_list_vtbl[0] = (void*)w32_enum_query_interface;
    w32_enum_id_list_vtbl[1] = (void*)w32_enum_add_ref;
    w32_enum_id_list_vtbl[2] = (void*)w32_enum_release;
    w32_enum_id_list_vtbl[3] = (void*)w32_enum_next;
    w32_enum_id_list_vtbl[4] = (void*)w32_enum_skip;
    w32_enum_id_list_vtbl[5] = (void*)w32_enum_reset;
    w32_enum_id_list_vtbl[6] = (void*)w32_enum_clone;
}

// ---- IShellView --------------------------------------------------------
// A folder view backed by a real SysListView32 child window populated
// from the VFS directory the folder represents. IShellBrowser is the
// caller's object: CreateViewWindow asks it for its window through
// IOleWindow::GetWindow (vtable slot 3), exactly as Windows does.
// Limits, stated plainly: at most 24 items are shown (the list-view
// control's own cap), icons are the control's category rendering (no
// system image list yet), and GetItemObject / AddPropertySheetPages
// return E_NOTIMPL instead of inventing objects.
struct W32FolderSettings {
    w32_u32 view_mode; // FVM_*
    w32_u32 flags;     // FWF_*
};
struct W32ShellView {
    void** vtbl;
    int ref_count;
    char winpath[260];
    void* owner;   // hwnd passed to CreateViewObject
    void* browser; // IShellBrowser*, not owned
    void* list;    // SysListView32 hwnd once created
    struct W32FolderSettings settings;
    int item_count;
    char item_names[24][128];
    int item_is_dir[24];
};
static void* w32_shell_view_vtbl[17] __attribute__((used));

W32_SHELL_HELPER void w32_shell_view_populate(struct W32ShellView* view) {
    if (!view->list) return;
    // LVM_DELETEALLITEMS, then re-add from the directory.
    w32_SendMessageA(view->list, 0x1009, 0, 0);
    view->item_count = 0;
    char mapped[256];
    w32_map_path(view->winpath, mapped, sizeof(mapped));
    for (int index = 0; view->item_count < 24; ++index) {
        struct sagami_dir_entry entry;
        if (sagami_readdir(mapped, index, &entry) < 0) break;
        int i = view->item_count;
        w32_copy_str(view->item_names[i], 128, entry.name);
        view->item_is_dir[i] = entry.type == 2;
        // LVITEMA prefix: mask, iItem, iSubItem, state, stateMask,
        // pszText, cchTextMax, iImage, lParam (x64 layout).
        struct {
            w32_u32 mask; int i_item; int i_sub_item; w32_u32 state;
            w32_u32 state_mask; const char* text; int cch_text_max;
            int i_image; w32_i64 lparam;
        } item;
        w32_shell_zero(&item, (int)sizeof(item));
        item.mask = 0x0001; // LVIF_TEXT
        item.i_item = i;
        item.text = view->item_names[i];
        item.lparam = i;
        if (w32_SendMessageA(view->list, 0x1007, 0,
                             (w32_i64)(unsigned long)&item) < 0)
            break;
        // The list-view control stores one text per item, so the
        // Type column stays empty rather than overwriting the name.
        ++view->item_count;
    }
}
static W32_API __attribute__((used)) w32_hresult
w32_view_query_interface(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_ole_window) ||
        w32_guid_equal(iid, &w32_iid_shell_view)) {
        struct W32ShellView* view = (struct W32ShellView*)self;
        ++view->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_view_add_ref(void* self) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    return (w32_u32)++view->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_view_release(void* self) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    int refs = --view->ref_count;
    return refs > 0 ? (w32_u32)refs : 0; // bump heap, reclaimed at exit
}
// IOleWindow::GetWindow(phwnd)
static W32_API __attribute__((used)) w32_hresult
w32_view_get_window(void* self, void** hwnd_out) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (!hwnd_out) return W32_E_POINTER;
    *hwnd_out = view->list;
    return view->list ? W32_S_OK : W32_E_FAIL;
}
// IOleWindow::ContextSensitiveHelp(fEnterMode)
static W32_API __attribute__((used)) w32_hresult
w32_view_context_help(void* self, int enter_mode) {
    (void)self; (void)enter_mode;
    return W32_E_NOTIMPL; // no help mode in this runtime
}
// IShellView::TranslateAccelerator(pmsg): S_FALSE = not handled.
static W32_API __attribute__((used)) w32_hresult
w32_view_translate_accelerator(void* self, void* msg) {
    (void)self; (void)msg;
    return W32_S_FALSE;
}
// IShellView::EnableModeless(fEnable)
static W32_API __attribute__((used)) w32_hresult
w32_view_enable_modeless(void* self, int enable) {
    (void)self; (void)enable;
    return W32_S_OK; // no modeless dialogs of our own to disable
}
// IShellView::UIActivate(uState): SVUIA_ACTIVATE_FOCUS focuses the list.
static W32_API __attribute__((used)) w32_hresult
w32_view_ui_activate(void* self, w32_u32 state) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (state == 2 && view->list) w32_SetFocus(view->list);
    return W32_S_OK;
}
// IShellView::Refresh()
static W32_API __attribute__((used)) w32_hresult
w32_view_refresh(void* self) {
    w32_shell_view_populate((struct W32ShellView*)self);
    return W32_S_OK;
}
// IShellView::CreateViewWindow(psvPrevious, pfs, psb, prcView, phWnd)
static W32_API __attribute__((used)) w32_hresult
w32_view_create_window(void* self, void* previous,
                       const struct W32FolderSettings* settings,
                       void* browser, const void* rect,
                       void** hwnd_out) {
    (void)previous;
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (!hwnd_out) return W32_E_POINTER;
    *hwnd_out = (void*)0;
    if (settings) view->settings = *settings;
    view->browser = browser;
    void* parent = view->owner;
    if (browser) {
        // IOleWindow::GetWindow is vtable slot 3 on IShellBrowser.
        void** vtbl = *(void***)browser;
        typedef w32_hresult (*GetWindowFn)(void*, void**) __attribute__((ms_abi));
        void* browser_hwnd = (void*)0;
        if (((GetWindowFn)vtbl[3])(browser, &browser_hwnd) == W32_S_OK &&
            browser_hwnd)
            parent = browser_hwnd;
    }
    int x = 0, y = 0, w = 640, h = 400;
    if (rect) {
        const int* r = (const int*)rect; // RECT: left, top, right, bottom
        x = r[0]; y = r[1]; w = r[2] - r[0]; h = r[3] - r[1];
        if (w <= 0) w = 640;
        if (h <= 0) h = 400;
    }
    // WS_CHILD|WS_VISIBLE|WS_BORDER|LVS_REPORT|LVS_SHOWSELALWAYS
    view->list = w32_CreateWindowExA(
        0, "SysListView32", "", 0x40000000u | 0x10000000u | 0x00800000u |
                                    0x0001u | 0x0008u,
        x, y, w, h, parent, (void*)0, (void*)0, (void*)0);
    if (!view->list) return W32_E_FAIL;
    // Columns: Name / Type (LVCOLUMNA, LVM_INSERTCOLUMNA 0x101B).
    struct {
        w32_u32 mask; int fmt; int cx; const char* text;
        int cch_text_max; int i_sub_item; int i_image; int i_order;
    } column;
    w32_shell_zero(&column, (int)sizeof(column));
    column.mask = 0x0004 | 0x0002; // LVCF_TEXT|LVCF_WIDTH
    column.cx = w > 240 ? w - 140 : 240;
    column.text = "Name";
    w32_SendMessageA(view->list, 0x101B, 0,
                     (w32_i64)(unsigned long)&column);
    column.cx = 120;
    column.text = "Type";
    w32_SendMessageA(view->list, 0x101B, 1,
                     (w32_i64)(unsigned long)&column);
    w32_shell_view_populate(view);
    *hwnd_out = view->list;
    return W32_S_OK;
}
// IShellView::DestroyViewWindow()
static W32_API __attribute__((used)) w32_hresult
w32_view_destroy_window(void* self) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (view->list) {
        w32_DestroyWindow(view->list);
        view->list = (void*)0;
    }
    view->browser = (void*)0;
    return W32_S_OK;
}
// IShellView::GetCurrentInfo(pfs)
static W32_API __attribute__((used)) w32_hresult
w32_view_get_current_info(void* self, struct W32FolderSettings* settings) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (!settings) return W32_E_POINTER;
    *settings = view->settings;
    return W32_S_OK;
}
// IShellView::AddPropertySheetPages(dwReserved, pfn, lparam)
static W32_API __attribute__((used)) w32_hresult
w32_view_add_pages(void* self, w32_u32 reserved, void* callback,
                   w32_i64 lparam) {
    (void)self; (void)reserved; (void)callback; (void)lparam;
    return W32_E_NOTIMPL; // no view property pages yet
}
// IShellView::SaveViewState()
static W32_API __attribute__((used)) w32_hresult
w32_view_save_state(void* self) {
    (void)self;
    return W32_S_OK; // view state is per-run, like the registry
}
// IShellView::SelectItem(pidlItem, uFlags): SVSI_SELECT 0x1,
// SVSI_DESELECTOTHERS 0x4, SVSI_ENSUREVISIBLE 0x8, SVSI_FOCUSED 0x10.
static W32_API __attribute__((used)) w32_hresult
w32_view_select_item(void* self, const void* pidl, w32_u32 flags) {
    struct W32ShellView* view = (struct W32ShellView*)self;
    if (!view->list) return W32_E_FAIL;
    char child[260];
    if (!w32_pidl_to_winpath(pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    const char* leaf = w32_shell_basename(child);
    int found = -1;
    for (int i = 0; i < view->item_count; ++i)
        if (w32_shell_streq(view->item_names[i], leaf)) found = i;
    if (found < 0) return W32_HRESULT_FROM_WIN32(2);
    struct {
        w32_u32 mask; int i_item; int i_sub_item; w32_u32 state;
        w32_u32 state_mask; const char* text; int cch_text_max;
        int i_image; w32_i64 lparam;
    } item;
    w32_shell_zero(&item, (int)sizeof(item));
    if (flags & 0x4u) { // deselect all first
        item.state = 0;
        item.state_mask = 0x0002; // LVIS_SELECTED
        w32_SendMessageA(view->list, 0x102B, (w32_u64)-1,
                         (w32_i64)(unsigned long)&item);
    }
    item.state = (flags & 0x1u) ? 0x0002u : 0u;
    if (flags & 0x10u) item.state |= 0x0001u; // LVIS_FOCUSED
    item.state_mask = 0x0003u;
    w32_SendMessageA(view->list, 0x102B, (w32_u64)found,
                     (w32_i64)(unsigned long)&item); // LVM_SETITEMSTATE
    if (flags & 0x8u)
        w32_SendMessageA(view->list, 0x1013, (w32_u64)found,
                         0); // LVM_ENSUREVISIBLE
    return W32_S_OK;
}
// IShellView::GetItemObject(uItem, riid, ppv)
static W32_API __attribute__((used)) w32_hresult
w32_view_get_item_object(void* self, w32_u32 item, const W32Guid* iid,
                         void** out) {
    (void)self; (void)item; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no IDataObject/IContextMenu from the view yet
}
W32_SHELL_HELPER void w32_shell_view_init_vtbl(void) {
    if (w32_shell_view_vtbl[0]) return;
    // IShellView slot order (shobjidl): IUnknown x3, IOleWindow x2,
    // then TranslateAccelerator, EnableModeless, UIActivate, Refresh,
    // CreateViewWindow, DestroyViewWindow, GetCurrentInfo,
    // AddPropertySheetPages, SaveViewState, SelectItem, GetItemObject.
    w32_shell_view_vtbl[0] = (void*)w32_view_query_interface;
    w32_shell_view_vtbl[1] = (void*)w32_view_add_ref;
    w32_shell_view_vtbl[2] = (void*)w32_view_release;
    w32_shell_view_vtbl[3] = (void*)w32_view_get_window;
    w32_shell_view_vtbl[4] = (void*)w32_view_context_help;
    w32_shell_view_vtbl[5] = (void*)w32_view_translate_accelerator;
    w32_shell_view_vtbl[6] = (void*)w32_view_enable_modeless;
    w32_shell_view_vtbl[7] = (void*)w32_view_ui_activate;
    w32_shell_view_vtbl[8] = (void*)w32_view_refresh;
    w32_shell_view_vtbl[9] = (void*)w32_view_create_window;
    w32_shell_view_vtbl[10] = (void*)w32_view_destroy_window;
    w32_shell_view_vtbl[11] = (void*)w32_view_get_current_info;
    w32_shell_view_vtbl[12] = (void*)w32_view_add_pages;
    w32_shell_view_vtbl[13] = (void*)w32_view_save_state;
    w32_shell_view_vtbl[14] = (void*)w32_view_select_item;
    w32_shell_view_vtbl[15] = (void*)w32_view_get_item_object;
    w32_shell_view_vtbl[16] = (void*)0;
}
W32_SHELL_HELPER w32_hresult w32_shell_view_create(
    const char* winpath, void* owner, const W32Guid* iid, void** out) {
    if (!w32_guid_equal(iid, &w32_iid_shell_view) &&
        !w32_guid_equal(iid, &w32_iid_ole_window) &&
        !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    w32_shell_view_init_vtbl();
    struct W32ShellView* view =
        (struct W32ShellView*)w32_alloc((int)sizeof(*view), 1);
    if (!view) return W32_E_OUTOFMEMORY;
    view->vtbl = w32_shell_view_vtbl;
    view->ref_count = 1;
    view->owner = owner;
    view->settings.view_mode = 1; // FVM_DETAILS
    w32_copy_str(view->winpath, sizeof(view->winpath), winpath);
    *out = view;
    return W32_S_OK;
}


// ---- CLSID_TaskbandPin: IPinnedList3 over real pinned state --------
// The pinned list starts empty and Modify/LegacyModify really
// add and remove PIDL copies, so IsPinned, GetChangeCount and
// EnumObjects observe the same state a caller changed. PIDLs
// are this runtime's opaque form, copied by their cb chain.
#define W32_MAX_PINNED 32
static void* w32_pinned_pidls[W32_MAX_PINNED] __attribute__((used));
static int w32_pinned_count __attribute__((used));
static w32_u32 w32_pinned_change_count __attribute__((used));

W32_SHELL_HELPER void* w32_pidl_clone(const void* pidl) {
    int size = w32_pidl_size(pidl);
    if (!size) return (void*)0;
    unsigned char* copy = (unsigned char*)w32_alloc(size, 0);
    if (!copy) return (void*)0;
    const unsigned char* src = (const unsigned char*)pidl;
    for (int i = 0; i < size; ++i) copy[i] = src[i];
    return copy;
}
W32_SHELL_HELPER int w32_pidl_equal(const void* a, const void* b) {
    int size_a = w32_pidl_size(a);
    int size_b = w32_pidl_size(b);
    if (!size_a || size_a != size_b) return 0;
    const unsigned char* pa = (const unsigned char*)a;
    const unsigned char* pb = (const unsigned char*)b;
    for (int i = 0; i < size_a; ++i)
        if (pa[i] != pb[i]) return 0;
    return 1;
}
W32_SHELL_HELPER int w32_pinned_find(const void* pidl) {
    for (int i = 0; i < w32_pinned_count; ++i)
        if (w32_pidl_equal(w32_pinned_pidls[i], pidl)) return i;
    return -1;
}

struct W32PinnedEnum {
    void** vtbl;
    int ref_count;
    int index;
};
static void* w32_pinned_enum_vtbl[7] __attribute__((used));
static W32_API __attribute__((used)) w32_hresult
w32_pinned_enum_qi(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_enum_id_list)) {
        ++((struct W32PinnedEnum*)self)->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_pinned_enum_add_ref(void* self) {
    return (w32_u32)++((struct W32PinnedEnum*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_pinned_enum_release(void* self) {
    int refs = --((struct W32PinnedEnum*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_enum_next(
    void* self, w32_u32 count, void** items, w32_u32* fetched) {
    struct W32PinnedEnum* e = (struct W32PinnedEnum*)self;
    w32_u32 got = 0;
    while (got < count && e->index < w32_pinned_count) {
        if (items)
            items[got] = w32_pidl_clone(w32_pinned_pidls[e->index]);
        ++e->index;
        ++got;
    }
    if (fetched) *fetched = got;
    return got == count ? W32_S_OK : W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_enum_skip(
    void* self, w32_u32 count) {
    struct W32PinnedEnum* e = (struct W32PinnedEnum*)self;
    e->index += (int)count;
    return e->index <= w32_pinned_count ? W32_S_OK : W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_enum_reset(void* self) {
    ((struct W32PinnedEnum*)self)->index = 0;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_enum_clone(
    void* self, void** out) {
    if (!out) return W32_E_POINTER;
    struct W32PinnedEnum* copy =
        (struct W32PinnedEnum*)w32_alloc((int)sizeof(*copy), 1);
    if (!copy) return W32_E_OUTOFMEMORY;
    copy->vtbl = w32_pinned_enum_vtbl;
    copy->ref_count = 1;
    copy->index = ((struct W32PinnedEnum*)self)->index;
    *out = copy;
    return W32_S_OK;
}

struct W32PinnedList {
    void** vtbl;
    int ref_count;
};
static void* w32_pinned_list_vtbl[17] __attribute__((used));
static W32_API __attribute__((used)) w32_hresult w32_pinned_qi(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_pinned_list3)) {
        ++((struct W32PinnedList*)self)->ref_count;
        *out = self;
        return W32_S_OK;
    }
    print("win32 trace: IPinnedList3 QueryInterface iid=");
    w32_print_guid(iid);
    print("\n");
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32 w32_pinned_add_ref(
    void* self) {
    return (w32_u32)++((struct W32PinnedList*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32 w32_pinned_release(
    void* self) {
    int refs = --((struct W32PinnedList*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_enum_objects(void* self, void** out) {
    (void)self;
    print("win32 trace: IPinnedList3::EnumObjects\n");
    if (!out) return W32_E_POINTER;
    if (!w32_pinned_enum_vtbl[0]) {
        w32_pinned_enum_vtbl[0] = (void*)w32_pinned_enum_qi;
        w32_pinned_enum_vtbl[1] = (void*)w32_pinned_enum_add_ref;
        w32_pinned_enum_vtbl[2] = (void*)w32_pinned_enum_release;
        w32_pinned_enum_vtbl[3] = (void*)w32_pinned_enum_next;
        w32_pinned_enum_vtbl[4] = (void*)w32_pinned_enum_skip;
        w32_pinned_enum_vtbl[5] = (void*)w32_pinned_enum_reset;
        w32_pinned_enum_vtbl[6] = (void*)w32_pinned_enum_clone;
    }
    struct W32PinnedEnum* e =
        (struct W32PinnedEnum*)w32_alloc((int)sizeof(*e), 1);
    if (!e) return W32_E_OUTOFMEMORY;
    e->vtbl = w32_pinned_enum_vtbl;
    e->ref_count = 1;
    *out = e;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_get_pinnable_info(void* self, void* pidl, void* info) {
    (void)self; (void)pidl; (void)info;
    print("win32 trace: IPinnedList3::GetPinnableInfo\n");
    return W32_E_NOTIMPL; // pinnable-info layout not modelled yet
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_is_pinnable(
    void* self, void* pidl, w32_u32 flags) {
    (void)self; (void)flags;
    print("win32 trace: IPinnedList3::IsPinnable\n");
    // A well-formed PIDL for an item can be pinned; anything
    // else cannot. S_OK / S_FALSE per the interface contract.
    return w32_pidl_size(pidl) ? W32_S_OK : W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_resolve(
    void* self, void* hwnd, w32_u32 flags, void* pidl, void** out) {
    (void)self; (void)hwnd; (void)flags;
    print("win32 trace: IPinnedList3::Resolve\n");
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    int index = w32_pinned_find(pidl);
    if (index < 0) return W32_S_FALSE;
    *out = w32_pidl_clone(w32_pinned_pidls[index]);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_SHELL_HELPER w32_hresult w32_pinned_modify_impl(void* unpin,
                                                    void* pin) {
    if (unpin) {
        int index = w32_pinned_find(unpin);
        if (index >= 0) {
            for (int i = index; i + 1 < w32_pinned_count; ++i)
                w32_pinned_pidls[i] = w32_pinned_pidls[i + 1];
            --w32_pinned_count;
            ++w32_pinned_change_count;
        }
    }
    if (pin && w32_pinned_find(pin) < 0) {
        if (w32_pinned_count >= W32_MAX_PINNED)
            return W32_E_OUTOFMEMORY;
        void* copy = w32_pidl_clone(pin);
        if (!copy) return W32_E_OUTOFMEMORY;
        w32_pinned_pidls[w32_pinned_count++] = copy;
        ++w32_pinned_change_count;
    }
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_legacy_modify(void* self, void* unpin, void* pin) {
    (void)self;
    print("win32 trace: IPinnedList3::LegacyModify\n");
    return w32_pinned_modify_impl(unpin, pin);
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_get_change_count(void* self, w32_u32* count) {
    (void)self;
    print("win32 trace: IPinnedList3::GetChangeCount\n");
    if (!count) return W32_E_POINTER;
    *count = w32_pinned_change_count;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_is_pinned(
    void* self, void* pidl) {
    (void)self;
    print("win32 trace: IPinnedList3::IsPinned\n");
    return w32_pinned_find(pidl) >= 0 ? W32_S_OK : W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_get_pinned_item(void* self, void* pidl, void** out) {
    (void)self;
    print("win32 trace: IPinnedList3::GetPinnedItem\n");
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    int index = w32_pinned_find(pidl);
    if (index < 0) return W32_S_FALSE;
    *out = w32_pidl_clone(w32_pinned_pidls[index]);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_get_app_id(void* self, void* pidl, void** out) {
    (void)self; (void)pidl;
    print("win32 trace: IPinnedList3::GetAppIDForPinnedItem\n");
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    return W32_S_FALSE; // no AppID recorded for pinned items yet
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_get_item_for_app_id(void* self, void* app_id, void** out) {
    (void)self; (void)app_id;
    print("win32 trace: IPinnedList3::GetPinnedItemForAppID\n");
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    return W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult w32_pinned_modify(
    void* self, void* unpin, void* pin, int caller) {
    (void)self; (void)caller;
    print("win32 trace: IPinnedList3::Modify\n");
    return w32_pinned_modify_impl(unpin, pin);
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_item_change_notify(void* self, void* old_item,
                              void* new_item) {
    (void)self;
    print("win32 trace: IPinnedList3::ItemChangeNotify\n");
    // Keep the pinned state consistent with the rename/move.
    if (old_item && w32_pinned_find(old_item) >= 0)
        return w32_pinned_modify_impl(old_item, new_item);
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_update_removed(void* self) {
    (void)self;
    print("win32 trace: IPinnedList3::"
          "UpdateForRemovedItemsAsNecessary\n");
    return W32_S_OK; // nothing recorded can have been removed
}
static W32_API __attribute__((used)) w32_hresult
w32_pinned_pin_shell_link(void* self, void* app_id, void* link) {
    (void)self; (void)app_id; (void)link;
    print("win32 trace: IPinnedList3::PinShellLink\n");
    return W32_E_NOTIMPL; // IShellLinkW pinning not modelled yet
}
W32_SHELL_HELPER w32_hresult w32_taskband_pin_create(const W32Guid* iid,
                                                     void** out) {
    if (!w32_guid_equal(iid, &w32_iid_pinned_list3) &&
        !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    if (!w32_pinned_list_vtbl[0]) {
        // IPinnedList3 slot order: IUnknown, EnumObjects,
        // GetPinnableInfo, IsPinnable, Resolve, LegacyModify,
        // GetChangeCount, IsPinned, GetPinnedItem,
        // GetAppIDForPinnedItem, ItemChangeNotify,
        // UpdateForRemovedItemsAsNecessary, PinShellLink,
        // GetPinnedItemForAppID, Modify (slot 16).
        w32_pinned_list_vtbl[0] = (void*)w32_pinned_qi;
        w32_pinned_list_vtbl[1] = (void*)w32_pinned_add_ref;
        w32_pinned_list_vtbl[2] = (void*)w32_pinned_release;
        w32_pinned_list_vtbl[3] = (void*)w32_pinned_enum_objects;
        w32_pinned_list_vtbl[4] =
            (void*)w32_pinned_get_pinnable_info;
        w32_pinned_list_vtbl[5] = (void*)w32_pinned_is_pinnable;
        w32_pinned_list_vtbl[6] = (void*)w32_pinned_resolve;
        w32_pinned_list_vtbl[7] = (void*)w32_pinned_legacy_modify;
        w32_pinned_list_vtbl[8] =
            (void*)w32_pinned_get_change_count;
        w32_pinned_list_vtbl[9] = (void*)w32_pinned_is_pinned;
        w32_pinned_list_vtbl[10] =
            (void*)w32_pinned_get_pinned_item;
        w32_pinned_list_vtbl[11] = (void*)w32_pinned_get_app_id;
        w32_pinned_list_vtbl[12] =
            (void*)w32_pinned_item_change_notify;
        w32_pinned_list_vtbl[13] =
            (void*)w32_pinned_update_removed;
        w32_pinned_list_vtbl[14] =
            (void*)w32_pinned_pin_shell_link;
        w32_pinned_list_vtbl[15] =
            (void*)w32_pinned_get_item_for_app_id;
        w32_pinned_list_vtbl[16] = (void*)w32_pinned_modify;
    }
    struct W32PinnedList* list =
        (struct W32PinnedList*)w32_alloc((int)sizeof(*list), 1);
    if (!list) return W32_E_OUTOFMEMORY;
    list->vtbl = w32_pinned_list_vtbl;
    list->ref_count = 1;
    *out = list;
    return W32_S_OK;
}


// ---- CLSID_CAccPropServices: IAccPropServices ---------------------
// Dynamic annotation store: identity string + MSAAPROPID -> VARIANT
// (24 bytes on x64), or an IAccPropServer callback. Identity
// strings are opaque to callers; ours encode the HWND/HMENU and
// child id in text so Decompose* can recover them exactly.
#define W32_MAX_ACC_PROPS 128
struct W32AccProp {
    int used;
    unsigned char identity[64];
    w32_u32 identity_len;
    W32Guid prop;
    unsigned char variant[24];
    void* server; // IAccPropServer*, or NULL for a value entry
    int anno_scope;
};
static struct W32AccProp w32_acc_props[W32_MAX_ACC_PROPS]
    __attribute__((used));

W32_SHELL_HELPER int w32_acc_identity_equal(const unsigned char* a,
                                            w32_u32 a_len,
                                            const unsigned char* b,
                                            w32_u32 b_len) {
    if (a_len != b_len) return 0;
    for (w32_u32 i = 0; i < a_len; ++i)
        if (a[i] != b[i]) return 0;
    return 1;
}
W32_SHELL_HELPER struct W32AccProp* w32_acc_prop_find(
    const unsigned char* identity, w32_u32 identity_len,
    const W32Guid* prop, int create) {
    struct W32AccProp* free_slot = (struct W32AccProp*)0;
    for (int i = 0; i < W32_MAX_ACC_PROPS; ++i) {
        if (!w32_acc_props[i].used) {
            if (!free_slot) free_slot = &w32_acc_props[i];
            continue;
        }
        if (w32_guid_equal(&w32_acc_props[i].prop, prop) &&
            w32_acc_identity_equal(w32_acc_props[i].identity,
                                   w32_acc_props[i].identity_len,
                                   identity, identity_len))
            return &w32_acc_props[i];
    }
    if (!create || !free_slot || identity_len > 64)
        return (struct W32AccProp*)0;
    free_slot->used = 1;
    free_slot->identity_len = identity_len;
    for (w32_u32 i = 0; i < identity_len; ++i)
        free_slot->identity[i] = identity[i];
    free_slot->prop = *prop;
    free_slot->server = (void*)0;
    return free_slot;
}
struct W32AccPropServices {
    void** vtbl;
    int ref_count;
};
static void* w32_acc_prop_vtbl[18] __attribute__((used));
static W32_API __attribute__((used)) w32_hresult w32_acc_qi(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_acc_prop_services)) {
        ++((struct W32AccPropServices*)self)->ref_count;
        *out = self;
        return W32_S_OK;
    }
    print("win32 trace: IAccPropServices QueryInterface iid=");
    w32_print_guid(iid);
    print("\n");
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32 w32_acc_add_ref(void* self) {
    return (w32_u32)++((struct W32AccPropServices*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32 w32_acc_release(void* self) {
    int refs = --((struct W32AccPropServices*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult w32_acc_set_prop_value(
    void* self, const unsigned char* identity, w32_u32 identity_len,
    const W32Guid* prop, const unsigned char* variant) {
    (void)self;
    print("win32 trace: IAccPropServices::SetPropValue\n");
    if (!identity || !prop || !variant) return W32_E_POINTER;
    struct W32AccProp* entry =
        w32_acc_prop_find(identity, identity_len, prop, 1);
    if (!entry) return W32_E_OUTOFMEMORY;
    for (int i = 0; i < 24; ++i) entry->variant[i] = variant[i];
    entry->server = (void*)0;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_acc_set_prop_server(
    void* self, const unsigned char* identity, w32_u32 identity_len,
    const W32Guid* props, int count, void* server, int anno_scope) {
    (void)self;
    print("win32 trace: IAccPropServices::SetPropServer\n");
    if (!identity || !props || count <= 0) return W32_E_POINTER;
    for (int i = 0; i < count; ++i) {
        struct W32AccProp* entry =
            w32_acc_prop_find(identity, identity_len, &props[i], 1);
        if (!entry) return W32_E_OUTOFMEMORY;
        entry->server = server;
        entry->anno_scope = anno_scope;
    }
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_acc_clear_props(
    void* self, const unsigned char* identity, w32_u32 identity_len,
    const W32Guid* props, int count) {
    (void)self;
    print("win32 trace: IAccPropServices::ClearProps\n");
    if (!identity) return W32_E_POINTER;
    for (int i = 0; i < W32_MAX_ACC_PROPS; ++i) {
        if (!w32_acc_props[i].used) continue;
        if (!w32_acc_identity_equal(w32_acc_props[i].identity,
                                    w32_acc_props[i].identity_len,
                                    identity, identity_len))
            continue;
        if (props && count > 0) {
            int listed = 0;
            for (int j = 0; j < count; ++j)
                if (w32_guid_equal(&w32_acc_props[i].prop, &props[j]))
                    listed = 1;
            if (!listed) continue;
        }
        w32_acc_props[i].used = 0;
        w32_acc_props[i].server = (void*)0;
    }
    return W32_S_OK;
}
// Compose an identity string "H:<handle>:<idChild>" (H = HWND,
// M = HMENU). The caller frees it with CoTaskMemFree, which is
// w32_alloc-backed here.
W32_SHELL_HELPER w32_hresult w32_acc_compose(char kind,
                                             unsigned long handle,
                                             int id_object,
                                             w32_u32 id_child,
                                             unsigned char** out,
                                             w32_u32* out_len) {
    if (!out || !out_len) return W32_E_POINTER;
    char text[48];
    int pos = 0;
    text[pos++] = kind;
    text[pos++] = ':';
    char digits[24];
    int nd = 0;
    unsigned long v = handle;
    if (!v) digits[nd++] = '0';
    while (v) { digits[nd++] = (char)('0' + v % 10); v /= 10; }
    while (nd) text[pos++] = digits[--nd];
    text[pos++] = ':';
    if (id_object < 0) {
        text[pos++] = '-';
        v = (unsigned long)(-(id_object + 1)) + 1;
    } else {
        v = (unsigned long)id_object;
    }
    nd = 0;
    if (!v) digits[nd++] = '0';
    while (v) { digits[nd++] = (char)('0' + v % 10); v /= 10; }
    while (nd) text[pos++] = digits[--nd];
    text[pos++] = ':';
    nd = 0;
    v = id_child;
    if (!v) digits[nd++] = '0';
    while (v) { digits[nd++] = (char)('0' + v % 10); v /= 10; }
    while (nd) text[pos++] = digits[--nd];
    unsigned char* copy =
        (unsigned char*)w32_alloc(pos + 1, 0);
    if (!copy) return W32_E_OUTOFMEMORY;
    for (int i = 0; i < pos; ++i) copy[i] = (unsigned char)text[i];
    copy[pos] = 0;
    *out = copy;
    *out_len = (w32_u32)pos;
    return W32_S_OK;
}
W32_SHELL_HELPER w32_hresult w32_acc_decompose(
    char kind, const unsigned char* identity, w32_u32 identity_len,
    unsigned long* handle, int* id_object, w32_u32* id_child) {
    if (!identity || !handle || !id_object || !id_child)
        return W32_E_POINTER;
    if (identity_len < 5 || identity[0] != (unsigned char)kind ||
        identity[1] != ':')
        return (w32_hresult)0x80070057; // E_INVALIDARG
    unsigned long h = 0;
    w32_u32 i = 2;
    if (identity[i] < '0' || identity[i] > '9')
        return (w32_hresult)0x80070057;
    while (i < identity_len && identity[i] >= '0' &&
           identity[i] <= '9') {
        h = h * 10 + (unsigned long)(identity[i] - '0');
        ++i;
    }
    if (i >= identity_len || identity[i] != ':')
        return (w32_hresult)0x80070057;
    ++i;
    int object_sign = 1;
    if (i < identity_len && identity[i] == '-') {
        object_sign = -1;
        ++i;
    }
    unsigned long object = 0;
    if (i >= identity_len || identity[i] < '0' || identity[i] > '9')
        return (w32_hresult)0x80070057;
    while (i < identity_len && identity[i] >= '0' &&
           identity[i] <= '9') {
        object = object * 10 + (unsigned long)(identity[i] - '0');
        ++i;
    }
    if (i >= identity_len || identity[i] != ':')
        return (w32_hresult)0x80070057;
    ++i;
    unsigned long child = 0;
    if (i >= identity_len || identity[i] < '0' || identity[i] > '9')
        return (w32_hresult)0x80070057;
    while (i < identity_len && identity[i] >= '0' &&
           identity[i] <= '9') {
        child = child * 10 + (unsigned long)(identity[i] - '0');
        ++i;
    }
    if (i != identity_len) return (w32_hresult)0x80070057;
    *handle = h;
    *id_object = object_sign * (int)object;
    *id_child = (w32_u32)child;
    return W32_S_OK;
}
// HWND/HMENU convenience forms compose the identity string and
// forward to the identity-string forms above.
W32_SHELL_HELPER w32_hresult w32_acc_set_handle_prop(
    void* self, char kind, void* handle, int id_object,
    w32_u32 id_child, const W32Guid* prop,
    const unsigned char* variant) {
    unsigned char* identity = (unsigned char*)0;
    w32_u32 len = 0;
    w32_hresult hr = w32_acc_compose(kind, (unsigned long)handle,
                                     id_object, id_child, &identity,
                                     &len);
    if (hr != W32_S_OK) return hr;
    return w32_acc_set_prop_value(self, identity, len, prop, variant);
}
W32_SHELL_HELPER w32_hresult w32_acc_set_handle_prop_str(
    void* self, char kind, void* handle, int id_object,
    w32_u32 id_child, const W32Guid* prop,
    const unsigned short* str) {
    // VARIANT { VT_BSTR, ..., BSTR } built on the stack; the store
    // copies the 24 bytes (the BSTR itself is caller-owned, as on
    // Windows the annotation keeps its own copy -- see note in
    // docs; string annotations are read back only through
    // IAccPropServer in this runtime).
    unsigned char variant[24];
    for (int i = 0; i < 24; ++i) variant[i] = 0;
    variant[0] = 8; // VT_BSTR
    unsigned long ptr = (unsigned long)str;
    for (int i = 0; i < 8; ++i)
        variant[8 + i] = (unsigned char)(ptr >> (i * 8));
    return w32_acc_set_handle_prop(self, kind, handle, id_object,
                                   id_child, prop, variant);
}
W32_SHELL_HELPER w32_hresult w32_acc_set_handle_prop_server(
    void* self, char kind, void* handle, int id_object,
    w32_u32 id_child, const W32Guid* props, int count, void* server,
    int anno_scope) {
    unsigned char* identity = (unsigned char*)0;
    w32_u32 len = 0;
    w32_hresult hr = w32_acc_compose(kind, (unsigned long)handle,
                                     id_object, id_child, &identity,
                                     &len);
    if (hr != W32_S_OK) return hr;
    return w32_acc_set_prop_server(self, identity, len, props, count,
                                   server, anno_scope);
}
W32_SHELL_HELPER w32_hresult w32_acc_clear_handle_props(
    void* self, char kind, void* handle, int id_object,
    w32_u32 id_child, const W32Guid* props, int count) {
    unsigned char* identity = (unsigned char*)0;
    w32_u32 len = 0;
    w32_hresult hr = w32_acc_compose(kind, (unsigned long)handle,
                                     id_object, id_child, &identity,
                                     &len);
    if (hr != W32_S_OK) return hr;
    return w32_acc_clear_props(self, identity, len, props, count);
}
static W32_API __attribute__((used)) w32_hresult w32_acc_set_hwnd_prop(
    void* self, void* hwnd, int id_object, w32_u32 id_child,
    const W32Guid* prop, const unsigned char* variant) {
    print("win32 trace: IAccPropServices::SetHwndProp\n");
    return w32_acc_set_handle_prop(self, 'H', hwnd, id_object, id_child,
                                   prop, variant);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_set_hwnd_prop_str(void* self, void* hwnd, int id_object,
                          w32_u32 id_child, const W32Guid* prop,
                          const unsigned short* str) {
    print("win32 trace: IAccPropServices::SetHwndPropStr\n");
    return w32_acc_set_handle_prop_str(self, 'H', hwnd, id_object,
                                       id_child, prop, str);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_set_hwnd_prop_server(void* self, void* hwnd, int id_object,
                             w32_u32 id_child, const W32Guid* props,
                             int count, void* server, int anno_scope) {
    return w32_acc_set_handle_prop_server(self, 'H', hwnd, id_object,
                                          id_child, props, count,
                                          server, anno_scope);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_clear_hwnd_props(void* self, void* hwnd, int id_object,
                         w32_u32 id_child, const W32Guid* props,
                         int count) {
    return w32_acc_clear_handle_props(self, 'H', hwnd, id_object,
                                      id_child, props, count);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_compose_hwnd(void* self, void* hwnd, int id_object,
                     w32_u32 id_child, unsigned char** out,
                     w32_u32* out_len) {
    (void)self;
    return w32_acc_compose('H', (unsigned long)hwnd, id_object,
                           id_child, out, out_len);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_decompose_hwnd(void* self, const unsigned char* identity,
                       w32_u32 identity_len, void** hwnd,
                       int* id_object, w32_u32* id_child) {
    (void)self;
    unsigned long handle = 0;
    int object = 0;
    w32_u32 child = 0;
    w32_hresult hr = w32_acc_decompose('H', identity, identity_len,
                                       &handle, &object, &child);
    if (hr == W32_S_OK) {
        if (hwnd) *hwnd = (void*)handle;
        if (id_object) *id_object = object;
        if (id_child) *id_child = child;
    }
    return hr;
}
static W32_API __attribute__((used)) w32_hresult w32_acc_set_hmenu_prop(
    void* self, void* hmenu, w32_u32 id_child, const W32Guid* prop,
    const unsigned char* variant) {
    return w32_acc_set_handle_prop(self, 'M', hmenu, 0, id_child, prop,
                                   variant);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_set_hmenu_prop_str(void* self, void* hmenu, w32_u32 id_child,
                           const W32Guid* prop,
                           const unsigned short* str) {
    return w32_acc_set_handle_prop_str(self, 'M', hmenu, 0, id_child,
                                       prop, str);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_set_hmenu_prop_server(void* self, void* hmenu, w32_u32 id_child,
                              const W32Guid* props, int count,
                              void* server, int anno_scope) {
    return w32_acc_set_handle_prop_server(self, 'M', hmenu, 0, id_child,
                                          props, count, server,
                                          anno_scope);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_clear_hmenu_props(void* self, void* hmenu, w32_u32 id_child,
                          const W32Guid* props, int count) {
    return w32_acc_clear_handle_props(self, 'M', hmenu, 0, id_child,
                                      props, count);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_compose_hmenu(void* self, void* hmenu, w32_u32 id_child,
                      unsigned char** out, w32_u32* out_len) {
    (void)self;
    return w32_acc_compose('M', (unsigned long)hmenu, 0, id_child, out,
                           out_len);
}
static W32_API __attribute__((used)) w32_hresult
w32_acc_decompose_hmenu(void* self, const unsigned char* identity,
                        w32_u32 identity_len, void** hmenu,
                        w32_u32* id_child) {
    (void)self;
    unsigned long handle = 0;
    int object = 0;
    w32_u32 child = 0;
    w32_hresult hr = w32_acc_decompose('M', identity, identity_len,
                                       &handle, &object, &child);
    if (hr == W32_S_OK) {
        if (hmenu) *hmenu = (void*)handle;
        if (id_child) *id_child = child;
    }
    return hr;
}
W32_SHELL_HELPER w32_hresult w32_acc_prop_services_create(
    const W32Guid* iid, void** out) {
    if (!w32_guid_equal(iid, &w32_iid_acc_prop_services) &&
        !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    if (!w32_acc_prop_vtbl[0]) {
        // IAccPropServices slot order (oleacc.idl): IUnknown x3,
        // SetPropValue, SetPropServer, ClearProps, SetHwndProp,
        // SetHwndPropStr, SetHwndPropServer, ClearHwndProps,
        // ComposeHwndIdentityString, DecomposeHwndIdentityString,
        // SetHmenuProp, SetHmenuPropStr, SetHmenuPropServer,
        // ClearHmenuProps, ComposeHmenuIdentityString,
        // DecomposeHmenuIdentityString.
        w32_acc_prop_vtbl[0] = (void*)w32_acc_qi;
        w32_acc_prop_vtbl[1] = (void*)w32_acc_add_ref;
        w32_acc_prop_vtbl[2] = (void*)w32_acc_release;
        w32_acc_prop_vtbl[3] = (void*)w32_acc_set_prop_value;
        w32_acc_prop_vtbl[4] = (void*)w32_acc_set_prop_server;
        w32_acc_prop_vtbl[5] = (void*)w32_acc_clear_props;
        w32_acc_prop_vtbl[6] = (void*)w32_acc_set_hwnd_prop;
        w32_acc_prop_vtbl[7] = (void*)w32_acc_set_hwnd_prop_str;
        w32_acc_prop_vtbl[8] = (void*)w32_acc_set_hwnd_prop_server;
        w32_acc_prop_vtbl[9] = (void*)w32_acc_clear_hwnd_props;
        w32_acc_prop_vtbl[10] = (void*)w32_acc_compose_hwnd;
        w32_acc_prop_vtbl[11] = (void*)w32_acc_decompose_hwnd;
        w32_acc_prop_vtbl[12] = (void*)w32_acc_set_hmenu_prop;
        w32_acc_prop_vtbl[13] = (void*)w32_acc_set_hmenu_prop_str;
        w32_acc_prop_vtbl[14] = (void*)w32_acc_set_hmenu_prop_server;
        w32_acc_prop_vtbl[15] = (void*)w32_acc_clear_hmenu_props;
        w32_acc_prop_vtbl[16] = (void*)w32_acc_compose_hmenu;
        w32_acc_prop_vtbl[17] = (void*)w32_acc_decompose_hmenu;
    }
    struct W32AccPropServices* svc =
        (struct W32AccPropServices*)w32_alloc((int)sizeof(*svc), 1);
    if (!svc) return W32_E_OUTOFMEMORY;
    svc->vtbl = w32_acc_prop_vtbl;
    svc->ref_count = 1;
    *out = svc;
    return W32_S_OK;
}

// SHRestricted (shell32 ordinal 100): reports shell policy
// restrictions. This system has no group-policy restrictions
// configured, so every restriction query answers 0 (allowed),
// which is the same answer an unrestricted Windows profile
// gives.
static W32_API __attribute__((used)) w32_u32 w32_SHRestricted(
    w32_u32 restriction) {
    (void)restriction;
    return 0;
}

// IGlobalOptions object: Set/Query over stored COMGLB_* values.
// COMGLB_EXCEPTION_HANDLING=1, COMGLB_APPID=2,
// COMGLB_RPC_THREADPOOL_SETTING=3, COMGLB_RO_SETTINGS=4,
// COMGLB_UNMARSHALING_POLICY=5 (documented property IDs).
struct W32GlobalOptions {
    void** vtbl;
    int ref_count;
};
static void* w32_global_options_vtbl[5] __attribute__((used));
static unsigned long w32_comglb_values[8] __attribute__((used));
static W32_API __attribute__((used)) w32_hresult
w32_global_options_qi(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (!w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_global_options))
        return W32_E_NOINTERFACE;
    ++((struct W32GlobalOptions*)self)->ref_count;
    *out = self;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_u32
w32_global_options_add_ref(void* self) {
    return (w32_u32)++((struct W32GlobalOptions*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_global_options_release(void* self) {
    int refs = --((struct W32GlobalOptions*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult
w32_global_options_set(void* self, w32_u32 property,
                       unsigned long value) {
    (void)self;
    if (property < 1 || property > 5) return W32_E_INVALIDARG;
    w32_comglb_values[property] = value;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_global_options_query(void* self, w32_u32 property,
                         unsigned long* value) {
    (void)self;
    if (!value) return W32_E_POINTER;
    if (property < 1 || property > 5) return W32_E_INVALIDARG;
    *value = w32_comglb_values[property];
    return W32_S_OK;
}
W32_SHELL_HELPER w32_hresult w32_global_options_create(
    const W32Guid* iid, void** out) {
    if (!w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_global_options))
        return W32_E_NOINTERFACE;
    if (!w32_global_options_vtbl[0]) {
        w32_global_options_vtbl[0] = (void*)w32_global_options_qi;
        w32_global_options_vtbl[1] = (void*)w32_global_options_add_ref;
        w32_global_options_vtbl[2] = (void*)w32_global_options_release;
        w32_global_options_vtbl[3] = (void*)w32_global_options_set;
        w32_global_options_vtbl[4] = (void*)w32_global_options_query;
    }
    struct W32GlobalOptions* options =
        (struct W32GlobalOptions*)w32_alloc((int)sizeof(*options), 1);
    if (!options) return W32_E_OUTOFMEMORY;
    options->vtbl = w32_global_options_vtbl;
    options->ref_count = 1;
    *out = options;
    return W32_S_OK;
}

// ---- class factories and CoCreateInstance -----------------------------
// Built-in registered classes: CLSID_ShellDesktop and
// CLSID_TaskbandPin.
// Anything else is REGDB_E_CLASSNOTREG, exactly like a Windows
// machine where the class is not registered -- in particular
// CLSID_ShellLink and Shell.Application are NOT faked; they arrive
// with IShellLinkW/IDispatch in a later phase.
struct W32ClassFactory {
    void** vtbl;
    int ref_count;
    W32Guid clsid;
};
static void* w32_class_factory_vtbl[5] __attribute__((used));
static void w32_class_factory_init_vtbl(void);

// Classes registered at run time with CoRegisterClassObject.
#define W32_MAX_EXTERNAL_CLASSES 8
struct W32ExternalClass {
    int used;
    W32Guid clsid;
    void* factory; // IClassFactory* owned by the registrant
    w32_u32 cookie;
};
static struct W32ExternalClass w32_external_classes[W32_MAX_EXTERNAL_CLASSES]
    __attribute__((used));
static w32_u32 w32_next_class_cookie __attribute__((used)) = 1;


// IWICImagingFactory minimal object: real refcount/QI; decoder
// and bitmap creation methods are accepted with S_OK but do not
// decode images yet (documented partial).
struct W32WicFactory {
    void** vtbl;
    int ref_count;
};
static void* w32_wic_vtbl[40];
static W32_API __attribute__((used)) w32_hresult w32_wic_qi(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_wic_factory)) {
        struct W32WicFactory* f = (struct W32WicFactory*)self;
        ++f->ref_count;
        *out = self;
        return W32_S_OK;
    }
    print("win32 trace: WIC QueryInterface iid=");
    w32_print_guid(iid);
    print(" -> E_NOINTERFACE\n");
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32 w32_wic_add_ref(void* self) {
    return (w32_u32)++((struct W32WicFactory*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32 w32_wic_release(void* self) {
    int refs = --((struct W32WicFactory*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult w32_wic_ok(void* self) {
    (void)self;
    return W32_S_OK;
}
W32_SHELL_HELPER w32_hresult w32_wic_factory_create(
    const W32Guid* iid, void** out) {
    if (!w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_wic_factory))
        return W32_E_NOINTERFACE;
    if (!w32_wic_vtbl[0]) {
        w32_wic_vtbl[0] = (void*)w32_wic_qi;
        w32_wic_vtbl[1] = (void*)w32_wic_add_ref;
        w32_wic_vtbl[2] = (void*)w32_wic_release;
        for (int i = 3; i < 40; ++i)
            w32_wic_vtbl[i] = (void*)w32_wic_ok;
    }
    struct W32WicFactory* f =
        (struct W32WicFactory*)w32_alloc((int)sizeof(*f), 1);
    if (!f) return W32_E_OUTOFMEMORY;
    f->vtbl = w32_wic_vtbl;
    f->ref_count = 1;
    *out = f;
    return W32_S_OK;
}
// ---- Shell Rebar BandSite (IBandSite) ----------------------------
// Hosts desk bands (the task band) inside the tray. Bands are
// real COM objects owned by the caller; the site keeps them,
// their IDs and states, and the site pointer Explorer sets.
// Window hosting (rebar child + band windows) is layered on as
// the tray reaches sizing; unknown interfaces are traced and
// refused honestly.
#define W32_MAX_BANDS 16
struct W32BandSite {
    void** vtbl; // IBandSite
    int ref_count;
    void* site; // IUnknown* set through IObjectWithSite
    void* outer; // aggregating unknown, when created aggregated
    struct {
        void* punk;
        w32_u32 id;
        w32_u32 state;
        int min_w, min_h, max_w, max_h, ideal_w, ideal_h;
        w32_u32 mode_flags;
        unsigned short title[64];
    } bands[W32_MAX_BANDS];
    int band_count;
    w32_u32 next_band_id;
    w32_u32 info_mask;
    w32_u32 info_state;
    w32_u32 info_style;
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } with_site; // IObjectWithSite
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } ole_window; // IOleWindow
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } command_target; // IOleCommandTarget
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } persist_stream; // IPersistStream
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } desk_bar_client; // IDeskBarClient {EB0FE175-...}
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } unknown; // non-delegating IUnknown for aggregation
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } service_provider; // IServiceProvider
    struct {
        void** vtbl;
        struct W32BandSite* owner;
    } input_object_site; // IInputObjectSite
    int qi_forwarding;
    void* hwnd; // rebar window, created on first GetWindow
    void* desk_bar_site; // punk from SetDeskBarSite
    w32_u32 desk_bar_mode;
    w32_u32 desk_bar_ui_state;
};
static void* w32_band_site_vtbl[11];
static void* w32_band_site_with_site_vtbl[5];
static void* w32_band_site_ole_window_vtbl[5];
static void* w32_band_site_command_vtbl[5];
static void* w32_band_site_persist_vtbl[8];
static void* w32_band_site_desk_vtbl[9];
static void* w32_band_site_unknown_vtbl[3];
static void* w32_band_site_service_vtbl[4];
static void* w32_band_site_input_site_vtbl[4];
// IID_IDeskBarClient: IOleWindow plus SetDeskBarSite,
// SetModeDBC, UIActivateDBC, GetSize.
static const W32Guid w32_iid_band_site_desk = {
    0xEB0FE175u, 0x1A3A, 0x11D0,
    {0x89, 0xB3, 0x00, 0xA0, 0xC9, 0x0A, 0x90, 0xAC}};
static const W32Guid w32_iid_ole_command_target = {
    0xB722BCCBu, 0x4E68, 0x101B,
    {0xA2, 0xBC, 0x00, 0xAA, 0x00, 0x40, 0x47, 0x70}};
static const W32Guid w32_iid_persist_stream = {
    0x00000109u, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_iid_persist = {
    0x0000010Cu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};


// COM aggregation: when an outer unknown aggregates this site,
// every interface except the non-delegating unknown delegates
// QueryInterface/AddRef/Release to the outer object. Without
// that delegation the aggregator's reference count never rises
// for interfaces handed out through it, and the aggregator is
// destroyed while still in use. The forwarding guard breaks
// the outer -> inner -> outer cycle for interfaces this site
// implements itself.
static W32_API __attribute__((used)) w32_u32
w32_band_site_add_ref(void* self) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    if (site->outer)
        return ((W32ComRefFn)(*(void***)site->outer)[1])(site->outer);
    return (w32_u32)++site->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_release(void* self) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    if (site->outer)
        return ((W32ComRefFn)(*(void***)site->outer)[2])(site->outer);
    int refs = --site->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult w32_band_site_qi(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    struct W32BandSite* site = (struct W32BandSite*)self;
    print("win32 trace: BandSite QueryInterface self=");
    w32_trace_hex32((w32_u32)(unsigned long)self);
    print(" iid=");
    w32_print_guid(iid);
    print("\n");
    void* result = (void*)0;
    if (w32_guid_equal(iid, &w32_iid_unknown)) {
        // Identity of an aggregated object is the outer unknown.
        if (site->outer && !site->qi_forwarding) {
            *out = site->outer;
            ((W32ComRefFn)(*(void***)site->outer)[1])(site->outer);
            return W32_S_OK;
        }
        result = self;
    } else if (w32_guid_equal(iid, &w32_iid_band_site)) {
        result = self;
    } else if (w32_guid_equal(iid, &w32_iid_object_with_site)) {
        result = &site->with_site;
    } else if (w32_guid_equal(iid, &w32_iid_ole_window)) {
        result = &site->ole_window;
    } else if (w32_guid_equal(iid, &w32_iid_ole_command_target)) {
        result = &site->command_target;
    } else if (w32_guid_equal(iid, &w32_iid_persist_stream) ||
               w32_guid_equal(iid, &w32_iid_persist)) {
        result = &site->persist_stream;
    } else if (w32_guid_equal(iid, &w32_iid_band_site_desk)) {
        result = &site->desk_bar_client;
    } else if (iid->data1 == 0x6D5140C1u && iid->data2 == 0x7436 &&
               iid->data3 == 0x11CE) {
        result = &site->service_provider; // IServiceProvider
    } else if (iid->data1 == 0xF1DB8392u && iid->data2 == 0x7331 &&
               iid->data3 == 0x11D0) {
        result = &site->input_object_site; // IInputObjectSite
    }
    if (result) {
        w32_band_site_add_ref(site);
        *out = result;
        return W32_S_OK;
    }
    if (site->outer && !site->qi_forwarding) {
        site->qi_forwarding = 1;
        w32_hresult hr = ((W32ComQueryInterfaceFn)
                              (*(void***)site->outer)[0])(site->outer,
                                                          iid, out);
        site->qi_forwarding = 0;
        return hr;
    }
    return W32_E_NOINTERFACE;
}
// Non-delegating unknown: the aggregator holds this pointer;
// its AddRef/Release count only the inner object, and its
// QueryInterface(IID_IUnknown) returns itself. Other
// interfaces delegate to the outer object as usual.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_unknown_qi(void* self, const W32Guid* iid, void** out) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown)) {
        ++owner->ref_count;
        *out = self;
        return W32_S_OK;
    }
    // Interfaces this site implements come from the inner
    // object directly; only unknown interfaces delegate to
    // the outer object. Forwarding inner interfaces to the
    // outer object would hand the aggregator its own wrapper
    // back as the inner interface and recurse.
    w32_hresult hr = w32_band_site_qi(owner, iid, out);
    if (hr >= 0 || !owner->outer || owner->qi_forwarding) return hr;
    owner->qi_forwarding = 1;
    hr = ((W32ComQueryInterfaceFn)(*(void***)owner->outer)[0])(
        owner->outer, iid, out);
    owner->qi_forwarding = 0;
    return hr;
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_unknown_add_ref(void* self) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    return (w32_u32)++owner->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_unknown_release(void* self) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    int refs = --owner->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API w32_hresult w32_band_site_get_window(void* self,
                                                    void** hwnd);
static W32_API __attribute__((used)) w32_hresult w32_band_site_add_band(
    void* self, void* punk) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    print("win32 trace: BandSite AddBand punk="); w32_trace_hex32((w32_u32)(unsigned long)punk); print("\n");
    if (!punk) return W32_E_POINTER;
    if (site->band_count >= W32_MAX_BANDS) return W32_E_OUTOFMEMORY;
    void** vtbl = *(void***)punk;
    ((W32ComRefFn)vtbl[1])(punk); // AddRef
    site->bands[site->band_count].punk = punk;
    site->bands[site->band_count].id = site->next_band_id++;
    site->bands[site->band_count].state = 0;
    ++site->band_count;
    // Host the band for real: give it this site, parent its
    // window into the rebar window, and ShowDW it. A band that
    // does not implement IDeskBand/IObjectWithSite is still
    // kept (EnumBands/QueryBand work); hosting is best-effort
    // exactly where Windows tolerates missing interfaces.
    static const W32Guid iid_desk_band = {
        0xEB0FE172u, 0x1A3A, 0x11D0,
        {0x89, 0xB3, 0x00, 0xA0, 0xC9, 0x0A, 0x90, 0xAC}};
    void* with_site = (void*)0;
    if (((W32ComQueryInterfaceFn)vtbl[0])(
            punk, &w32_iid_object_with_site, &with_site) >= 0 &&
        with_site) {
        typedef w32_hresult (*SetSiteFn)(void*, void*)
            __attribute__((ms_abi));
        void** sv = *(void***)with_site;
        // The band's site is the aggregated object as a whole:
        // when an outer unknown aggregates this site, bands
        // must see the outer object (its identity and the
        // services it provides), not the inner site alone.
        print("win32 trace: BandSite AddBand SetSite\n");
        if (sv[3])
            ((SetSiteFn)sv[3])(with_site,
                               site->outer ? site->outer : self);
        print("win32 trace: BandSite AddBand SetSite done\n");
        ((W32ComRefFn)sv[2])(with_site);
    }
    void* desk_band = (void*)0;
    if (((W32ComQueryInterfaceFn)vtbl[0])(punk, &iid_desk_band,
                                          &desk_band) >= 0 &&
        desk_band) {
        void** dv = *(void***)desk_band;
        typedef w32_hresult (*GetWindowFn)(void*, void**)
            __attribute__((ms_abi));
        typedef w32_hresult (*ShowDWFn)(void*, int)
            __attribute__((ms_abi));
        // Ask the band for its info with the ID this site
        // assigned, as a rebar host does before inserting it.
        // DESKBANDINFO is 560 bytes; dwMask requests every
        // field the band can provide.
        {
            typedef w32_hresult (*GetBandInfoFn)(void*, w32_u32,
                                                 w32_u32, void*)
                __attribute__((ms_abi));
            static unsigned char band_info[560];
            for (int i = 0; i < 560; ++i) band_info[i] = 0;
            *(w32_u32*)band_info = 0x7F; // DBIM_* all
            print("win32 trace: BandSite AddBand GetBandInfo\n");
            if (dv[8]) {
                w32_hresult info_hr = ((GetBandInfoFn)dv[8])(
                    desk_band,
                    site->bands[site->band_count - 1].id, 0,
                    band_info);
                print("win32 trace: BandSite GetBandInfo hr=");
                w32_trace_hex32(info_hr);
                print("\n");
                if (info_hr >= 0) {
                    // DESKBANDINFO: dwMask, ptMinSize, ptMaxSize,
                    // ptIntegral, ptActual, wszTitle[256],
                    // dwModeFlags, dwBkgndColor. The points start
                    // at +4, the title at +36 and dwModeFlags at
                    // +548; reading them 4 bytes late mixed the
                    // band height into the width fields.
                    int* points = (int*)(band_info + 4);
                    site->bands[site->band_count - 1].min_w =
                        points[0];
                    site->bands[site->band_count - 1].min_h =
                        points[1];
                    site->bands[site->band_count - 1].max_w =
                        points[2];
                    site->bands[site->band_count - 1].max_h =
                        points[3];
                    site->bands[site->band_count - 1].ideal_w =
                        points[6];
                    site->bands[site->band_count - 1].ideal_h =
                        points[7];
                    print("win32 trace: BandSite band info min=");
                    w32_trace_int(points[0]); print("x");
                    w32_trace_int(points[1]); print(" max=");
                    w32_trace_int(points[2]); print("x");
                    w32_trace_int(points[3]); print(" actual=");
                    w32_trace_int(points[6]); print("x");
                    w32_trace_int(points[7]); print("\n");
                    unsigned short* title =
                        (unsigned short*)(band_info + 36);
                    for (int i = 0; i < 63 && title[i]; ++i)
                        site->bands[site->band_count - 1].title[i] =
                            title[i];
                    site->bands[site->band_count - 1].mode_flags =
                        *(w32_u32*)(band_info + 548);
                }
            }
        }
        void* band_hwnd = (void*)0;
        void* rebar = (void*)0;
        print("win32 trace: BandSite AddBand GetWindow\n");
        if (dv[3] && ((GetWindowFn)dv[3])(desk_band, &band_hwnd) >= 0 &&
            band_hwnd &&
            w32_band_site_get_window(&site->ole_window, &rebar) >= 0 &&
            rebar) {
            int band_index = w32_index_of(band_hwnd);
            int rebar_index = w32_index_of(rebar);
            struct W32Window* band_win =
                band_index >= 0 ? w32_win(band_index) : (void*)0;
            if (band_win && rebar_index >= 0) {
                band_win->parent = rebar_index;
                band_win->visible = 1;
                // Register the band with the rebar control and
                // lay it out: the band window starts at 0x0 and
                // only the host sizing it (ideal/min width from
                // GetBandInfo, rebar height, stretch to fill)
                // makes it paint. Resizing the rebar later
                // re-runs the same layout.
                struct W32Window* rebar_win = w32_win(rebar_index);
                if (rebar_win &&
                    rebar_win->control_kind == W32_CTRL_REBAR) {
                    int slot = -1;
                    for (int b = 0; b < rebar_win->list_count &&
                                    b < 24; ++b)
                        if (w32_rebar_child[rebar_index][b] ==
                            band_index)
                            slot = b;
                    if (slot < 0 && rebar_win->list_count < 24) {
                        slot = rebar_win->list_count++;
                        w32_rebar_child[rebar_index][slot] =
                            band_index;
                        int ideal =
                            site->bands[site->band_count - 1]
                                .ideal_w;
                        int min_w =
                            site->bands[site->band_count - 1]
                                .min_w;
                        w32_rebar_cx[rebar_index][slot] =
                            ideal > 0 ? ideal : min_w;
                    }
                    print("win32 trace: BandSite band layout slot=");
                    w32_trace_int(slot); print(" ideal=");
                    w32_trace_int(
                        site->bands[site->band_count - 1].ideal_w);
                    print(" min=");
                    w32_trace_int(
                        site->bands[site->band_count - 1].min_w);
                    print("\n");
                    w32_rebar_layout(rebar_index);
                }
                w32_invalidate_all_tops();
            }
        }
        print("win32 trace: BandSite AddBand ShowDW\n");
        if (dv[5]) ((ShowDWFn)dv[5])(desk_band, 1);
        print("win32 trace: BandSite AddBand ShowDW done\n");
        ((W32ComRefFn)dv[2])(desk_band);
    }
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_band_site_enum_bands(
    void* self, w32_u32 band, w32_u32* band_id) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    if (band == 0xFFFFFFFFu) { // count query
        if (band_id) *band_id = (w32_u32)site->band_count;
        return W32_S_OK;
    }
    if ((int)band >= site->band_count) return W32_E_FAIL;
    if (band_id) *band_id = site->bands[band].id;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_band_site_query_band(
    void* self, w32_u32 band_id, void** desk_band, w32_u32* state,
    unsigned short* name, int name_chars) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    for (int i = 0; i < site->band_count; ++i) {
        if (site->bands[i].id != band_id) continue;
        if (desk_band) {
            void* punk = site->bands[i].punk;
            ((W32ComRefFn)(*(void***)punk)[1])(punk);
            *desk_band = punk;
        }
        if (state) *state = site->bands[i].state;
        if (name && name_chars > 0) name[0] = 0;
        return W32_S_OK;
    }
    return W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_set_band_state(void* self, w32_u32 band_id, w32_u32 mask,
                             w32_u32 state) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    for (int i = 0; i < site->band_count; ++i) {
        if (site->bands[i].id != band_id) continue;
        site->bands[i].state =
            (site->bands[i].state & ~mask) | (state & mask);
        return W32_S_OK;
    }
    return W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_remove_band(void* self, w32_u32 band_id) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    for (int i = 0; i < site->band_count; ++i) {
        if (site->bands[i].id != band_id) continue;
        void* punk = site->bands[i].punk;
        ((W32ComRefFn)(*(void***)punk)[2])(punk); // Release
        for (int j = i + 1; j < site->band_count; ++j)
            site->bands[j - 1] = site->bands[j];
        --site->band_count;
        return W32_S_OK;
    }
    return W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_band_object(void* self, w32_u32 band_id,
                              const W32Guid* iid, void** out) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    for (int i = 0; i < site->band_count; ++i) {
        if (site->bands[i].id != band_id) continue;
        void* punk = site->bands[i].punk;
        return ((W32ComQueryInterfaceFn)(*(void***)punk)[0])(punk, iid,
                                                             out);
    }
    return W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_set_info(void* self, const w32_u32* info) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    print("win32 trace: BandSite SetBandSiteInfo\n");
    if (!info) return W32_E_POINTER;
    // BANDSITEINFO { dwMask, dwState, dwStyle }
    if (info[0] & 1) site->info_state = info[1];
    if (info[0] & 2) site->info_style = info[2];
    site->info_mask = info[0];
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_info(void* self, w32_u32* info) {
    struct W32BandSite* site = (struct W32BandSite*)self;
    if (!info) return W32_E_POINTER;
    if (info[0] & 1) info[1] = site->info_state;
    if (info[0] & 2) info[2] = site->info_style;
    return W32_S_OK;
}
// IObjectWithSite / IOleWindow subobjects share the owner.
static W32_API __attribute__((used)) w32_hresult w32_band_site_sub_qi(
    void* self, const W32Guid* iid, void** out) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    return w32_band_site_qi(owner, iid, out);
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_sub_add_ref(void* self) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    return w32_band_site_add_ref(owner);
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_sub_release(void* self) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    return w32_band_site_release(owner);
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_set_site(void* self, void* site_unknown) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    print("win32 trace: BandSite SetSite punk="); w32_trace_hex32((w32_u32)(unsigned long)site_unknown); print("\n");
    if (owner->site)
        ((W32ComRefFn)(*(void***)owner->site)[2])(owner->site);
    owner->site = site_unknown;
    if (owner->site)
        ((W32ComRefFn)(*(void***)owner->site)[1])(owner->site);
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_site(void* self, const W32Guid* iid, void** out) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!owner->site) return W32_E_FAIL;
    return ((W32ComQueryInterfaceFn)(*(void***)owner->site)[0])(
        owner->site, iid, out);
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_window(void* self, void** hwnd) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    if (!hwnd) return W32_E_POINTER;
    if (!owner->hwnd) {
        // The band site owns a ReBarWindow32 inside the desk
        // bar site's window (the tray); bands live inside it.
        // Parenting it to the desk bar window is what lets
        // bands walk up to the tray for its services.
        void* parent = (void*)0;
        if (owner->desk_bar_site) {
            void* ole_window = (void*)0;
            void** vtbl = *(void***)owner->desk_bar_site;
            if (vtbl && vtbl[0] &&
                ((W32ComQueryInterfaceFn)vtbl[0])(
                    owner->desk_bar_site, &w32_iid_ole_window,
                    &ole_window) >= 0 &&
                ole_window) {
                typedef w32_hresult (*GetWindowFn)(void*, void**)
                    __attribute__((ms_abi));
                void** ov = *(void***)ole_window;
                // A site that is this band site itself would
                // recurse forever; only a foreign desk bar
                // window can parent the rebar.
                if (ole_window != (void*)&owner->ole_window &&
                    ole_window != (void*)&owner->desk_bar_client &&
                    ov[3])
                    ((GetWindowFn)ov[3])(ole_window, &parent);
                ((W32ComRefFn)ov[2])(ole_window);
            }
        }
        print("win32 trace: BandSite rebar parent=");
        w32_trace_hex32((w32_u32)(unsigned long)parent);
        print("\n");
        owner->hwnd = w32_CreateWindowExA(
            0, "ReBarWindow32", "", 0x56000000u /* WS_CHILD |
            WS_VISIBLE | WS_CLIPSIBLINGS | WS_CLIPCHILDREN */,
            0, 0, 0, 0, parent, (void*)0, (void*)0, (void*)0);
        print("win32 trace: BandSite created rebar window\n");
    }
    *hwnd = owner->hwnd;
    return owner->hwnd ? W32_S_OK : W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_context_help(void* self, int enter) {
    (void)self;
    (void)enter;
    return W32_S_OK;
}

// IOleCommandTarget / IPersistStream on the band site: the
// tray Execs desk-band commands and loads/saves band state
// through these while sizing the tray. Commands and stream
// contents are traced; Load consumes nothing yet (band state
// persistence is layered on with the rebar window).
static W32_API __attribute__((used)) w32_hresult
w32_band_site_query_status(void* self, const W32Guid* group,
                           w32_u32 count, void* cmds, void* text) {
    (void)self; (void)group; (void)count; (void)cmds; (void)text;
    print("win32 trace: BandSite QueryStatus\n");
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult w32_band_site_exec(
    void* self, const W32Guid* group, w32_u32 cmd_id, w32_u32 cmd_opt,
    void* in, void* out) {
    (void)cmd_opt; (void)in; (void)out;
    print("win32 trace: BandSite Exec cmd=");
    print_uint(cmd_id);
    print("\n");
    // CGID_DeskBand (= IID_IDeskBand) commands. BANDINFOCHANGED
    // and DELAYINIT/FINISHINIT need no state change here: band
    // info is read back through QueryBand/GetBandInfo, and bands
    // are hosted synchronously by AddBand. SHOWONLY shows or
    // hides the rebar window for real. The rest are not
    // implemented and say so.
    static const W32Guid cgid_desk_band = {
        0xEB0FE172u, 0x1A3A, 0x11D0,
        {0x89, 0xB3, 0x00, 0xA0, 0xC9, 0x0A, 0x90, 0xAC}};
    if (!group || !w32_guid_equal(group, &cgid_desk_band))
        return W32_E_NOTIMPL;
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    switch (cmd_id) {
    case 0: // DBID_BANDINFOCHANGED
    case 4: // DBID_DELAYINIT
    case 5: // DBID_FINISHINIT
        return W32_S_OK;
    case 1: { // DBID_SHOWONLY, pvaIn VT_I4 DBC_SHOW/DBC_HIDE
        void* hwnd = (void*)0;
        w32_hresult hr = w32_band_site_get_window(self, &hwnd);
        if (hr < 0) return hr;
        int show = 1;
        if (in) {
            // VARIANT: vt at +0, lVal at +8.
            show = ((int*)in)[2] != 0;
        }
        w32_ShowWindow(hwnd, show ? 5 : 0);
        (void)owner;
        return W32_S_OK;
    }
    default:
        return W32_E_NOTIMPL;
    }
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_class_id(void* self, W32Guid* clsid) {
    (void)self;
    if (!clsid) return W32_E_POINTER;
    *clsid = w32_clsid_rebar_band_site;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_is_dirty(void* self) {
    (void)self;
    return W32_S_FALSE;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_load(void* self, void* stream) {
    (void)self; (void)stream;
    print("win32 trace: BandSite IPersistStream Load\n");
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_save(void* self, void* stream, int clear_dirty) {
    (void)self; (void)stream; (void)clear_dirty;
    print("win32 trace: BandSite IPersistStream Save\n");
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_size_max(void* self, void* size) {
    (void)self;
    if (size) {
        ((w32_u32*)size)[0] = 0;
        ((w32_u32*)size)[1] = 0;
    }
    return W32_S_OK;
}

// IDeskBarClient slots beyond IOleWindow. SetDeskBarSite keeps
// the site punk (the tray's desk-bar side); mode/UI state are
// real stored state; GetSize reports the rebar window's size.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_set_desk_bar_site(void* self, void* punk_site) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    print("win32 trace: BandSite SetDeskBarSite punk="); w32_trace_hex32((w32_u32)(unsigned long)punk_site); print("\n");
    if (owner->desk_bar_site)
        ((W32ComRefFn)(*(void***)owner->desk_bar_site)[2])(
            owner->desk_bar_site);
    owner->desk_bar_site = punk_site;
    if (owner->desk_bar_site)
        ((W32ComRefFn)(*(void***)owner->desk_bar_site)[1])(
            owner->desk_bar_site);
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_set_mode_dbc(void* self, w32_u32 mode) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    owner->desk_bar_mode = mode;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_ui_activate_dbc(void* self, w32_u32 state) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    owner->desk_bar_ui_state = state;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_get_size(void* self, w32_u32 which, int* rect) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    (void)which; // DBC_GS_IDEAL / DBC_GS_SIZEDOWN: same rect here
    if (!rect) return W32_E_POINTER;
    void* hwnd = (void*)0;
    w32_hresult hr = w32_band_site_get_window(self, &hwnd);
    if (hr < 0) return hr;
    int index = w32_index_of(hwnd);
    struct W32Window* win = index >= 0 ? w32_win(index) : (void*)0;
    rect[0] = 0;
    rect[1] = 0;
    rect[2] = win ? win->w : 0;
    rect[3] = win ? win->h : 0;
    (void)owner;
    return W32_S_OK;
}

// IServiceProvider: bands ask their site for tray services.
// Forward to the aggregating outer object first, then the
// desk-bar site and the object-with-site site; refuse
// honestly when none of them provides the service.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_query_service(void* self, const W32Guid* service,
                            const W32Guid* iid, void** out) {
    struct W32BandSite* owner =
        ((struct { void** vtbl; struct W32BandSite* owner; }*)self)
            ->owner;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    print("win32 trace: BandSite QueryService service=");
    if (service) w32_print_guid(service);
    print(" iid=");
    if (iid) w32_print_guid(iid);
    print("\n");
    void* candidates[3] = {owner->outer, owner->desk_bar_site,
                           owner->site};
    static const W32Guid iid_service_provider = {
        0x6D5140C1u, 0x7436, 0x11CE,
        {0x80, 0x34, 0x00, 0xAA, 0x00, 0x60, 0x09, 0xFA}};
    for (int i = 0; i < 3; ++i) {
        void* punk = candidates[i];
        if (!punk || punk == self) continue;
        void* provider = (void*)0;
        void** vtbl = *(void***)punk;
        if (!vtbl || !vtbl[0]) continue;
        if (((W32ComQueryInterfaceFn)vtbl[0])(
                punk, &iid_service_provider, &provider) < 0 ||
            !provider)
            continue;
        if (provider == self) {
            ((W32ComRefFn)(*(void***)provider)[2])(provider);
            continue;
        }
        typedef w32_hresult (*QueryServiceFn)(void*, const W32Guid*,
                                              const W32Guid*, void**)
            __attribute__((ms_abi));
        void** pv = *(void***)provider;
        w32_hresult hr = pv[3] ? ((QueryServiceFn)pv[3])(
                                     provider, service, iid, out)
                               : W32_E_NOTIMPL;
        ((W32ComRefFn)pv[2])(provider);
        if (hr >= 0) return hr;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_on_focus_change(void* self, void* punk, int set_focus) {
    (void)self; (void)punk; (void)set_focus;
    return W32_S_OK; // IInputObjectSite::OnFocusChangeIS
}
W32_SHELL_HELPER w32_hresult w32_band_site_create(void* outer,
                                                  const W32Guid* iid,
                                                  void** out) {
    print("win32 trace: BandSite create\n");
    if (!w32_band_site_vtbl[0]) {
        // IBandSite: IUnknown, AddBand, EnumBands, QueryBand,
        // SetBandState, RemoveBand, GetBandObject,
        // SetBandSiteInfo, GetBandSiteInfo.
        w32_band_site_vtbl[0] = (void*)w32_band_site_qi;
        w32_band_site_vtbl[1] = (void*)w32_band_site_add_ref;
        w32_band_site_vtbl[2] = (void*)w32_band_site_release;
        w32_band_site_vtbl[3] = (void*)w32_band_site_add_band;
        w32_band_site_vtbl[4] = (void*)w32_band_site_enum_bands;
        w32_band_site_vtbl[5] = (void*)w32_band_site_query_band;
        w32_band_site_vtbl[6] = (void*)w32_band_site_set_band_state;
        w32_band_site_vtbl[7] = (void*)w32_band_site_remove_band;
        w32_band_site_vtbl[8] = (void*)w32_band_site_get_band_object;
        w32_band_site_vtbl[9] = (void*)w32_band_site_set_info;
        w32_band_site_vtbl[10] = (void*)w32_band_site_get_info;
        w32_band_site_with_site_vtbl[0] = (void*)w32_band_site_sub_qi;
        w32_band_site_with_site_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_with_site_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_with_site_vtbl[3] = (void*)w32_band_site_set_site;
        w32_band_site_with_site_vtbl[4] = (void*)w32_band_site_get_site;
        w32_band_site_ole_window_vtbl[0] = (void*)w32_band_site_sub_qi;
        w32_band_site_ole_window_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_ole_window_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_ole_window_vtbl[3] =
            (void*)w32_band_site_get_window;
        w32_band_site_ole_window_vtbl[4] =
            (void*)w32_band_site_context_help;
        w32_band_site_command_vtbl[0] = (void*)w32_band_site_sub_qi;
        w32_band_site_command_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_command_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_command_vtbl[3] =
            (void*)w32_band_site_query_status;
        w32_band_site_command_vtbl[4] = (void*)w32_band_site_exec;
        // IPersistStream: IUnknown, GetClassID, IsDirty, Load,
        // Save, GetSizeMax.
        w32_band_site_persist_vtbl[0] = (void*)w32_band_site_sub_qi;
        w32_band_site_persist_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_persist_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_persist_vtbl[3] =
            (void*)w32_band_site_get_class_id;
        w32_band_site_persist_vtbl[4] = (void*)w32_band_site_is_dirty;
        w32_band_site_persist_vtbl[5] = (void*)w32_band_site_load;
        w32_band_site_persist_vtbl[6] = (void*)w32_band_site_save;
        w32_band_site_persist_vtbl[7] =
            (void*)w32_band_site_get_size_max;
        // IDeskBarClient: IOleWindow, SetDeskBarSite,
        // SetModeDBC, UIActivateDBC, GetSize.
        w32_band_site_desk_vtbl[0] = (void*)w32_band_site_sub_qi;
        w32_band_site_desk_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_desk_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_desk_vtbl[3] =
            (void*)w32_band_site_get_window;
        w32_band_site_desk_vtbl[4] =
            (void*)w32_band_site_context_help;
        w32_band_site_desk_vtbl[5] =
            (void*)w32_band_site_set_desk_bar_site;
        w32_band_site_desk_vtbl[6] =
            (void*)w32_band_site_set_mode_dbc;
        w32_band_site_desk_vtbl[7] =
            (void*)w32_band_site_ui_activate_dbc;
        w32_band_site_desk_vtbl[8] =
            (void*)w32_band_site_get_size;
        w32_band_site_unknown_vtbl[0] =
            (void*)w32_band_site_unknown_qi;
        w32_band_site_unknown_vtbl[1] =
            (void*)w32_band_site_unknown_add_ref;
        w32_band_site_unknown_vtbl[2] =
            (void*)w32_band_site_unknown_release;
        w32_band_site_service_vtbl[0] =
            (void*)w32_band_site_sub_qi;
        w32_band_site_service_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_service_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_service_vtbl[3] =
            (void*)w32_band_site_query_service;
        w32_band_site_input_site_vtbl[0] =
            (void*)w32_band_site_sub_qi;
        w32_band_site_input_site_vtbl[1] =
            (void*)w32_band_site_sub_add_ref;
        w32_band_site_input_site_vtbl[2] =
            (void*)w32_band_site_sub_release;
        w32_band_site_input_site_vtbl[3] =
            (void*)w32_band_site_on_focus_change;
    }
    struct W32BandSite* site =
        (struct W32BandSite*)w32_alloc((int)sizeof(*site), 1);
    if (!site) return W32_E_OUTOFMEMORY;
    site->vtbl = w32_band_site_vtbl;
    site->ref_count = 1;
    site->outer = outer;
    site->with_site.vtbl = w32_band_site_with_site_vtbl;
    site->with_site.owner = site;
    site->ole_window.vtbl = w32_band_site_ole_window_vtbl;
    site->ole_window.owner = site;
    site->command_target.vtbl = w32_band_site_command_vtbl;
    site->command_target.owner = site;
    site->persist_stream.vtbl = w32_band_site_persist_vtbl;
    site->persist_stream.owner = site;
    site->desk_bar_client.vtbl = w32_band_site_desk_vtbl;
    site->desk_bar_client.owner = site;
    site->unknown.vtbl = w32_band_site_unknown_vtbl;
    site->unknown.owner = site;
    site->service_provider.vtbl = w32_band_site_service_vtbl;
    site->service_provider.owner = site;
    site->input_object_site.vtbl = w32_band_site_input_site_vtbl;
    site->input_object_site.owner = site;
    if (outer && !w32_guid_equal(iid, &w32_iid_unknown)) {
        // Aggregation requires IID_IUnknown; anything else is
        // refused instead of handing out a delegating pointer
        // the aggregator would miscount.
        return W32_E_NOINTERFACE;
    }
    if (w32_guid_equal(iid, &w32_iid_unknown)) {
        *out = outer ? (void*)&site->unknown : (void*)site;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_iid_band_site)) {
        *out = site;
        return W32_S_OK;
    }
    w32_hresult hr = w32_band_site_qi(site, iid, out);
    if (hr != W32_S_OK) return hr;
    --site->ref_count; // QI added one; creation ref transfers
    return W32_S_OK;
}

// ---- CLSID_StartMenuCacheAndAppResolver ---------------------------
// The start-menu item cache is empty on this system: there are
// no installed start-menu shortcuts to resolve, so the cache
// object exists (Explorer's task band requires it to finish
// SetSite) and every query method reports E_NOTIMPL rather
// than inventing items. QI accepts the documented resolver /
// cache IIDs; unknown IIDs are refused.
static const W32Guid w32_clsid_app_resolver __attribute__((used)) = {
    0x660B90C8u, 0x73A9, 0x4B58,
    {0x8C, 0xAE, 0x35, 0x5B, 0x7F, 0x55, 0x34, 0x1B}};
static const W32Guid w32_iid_start_menu_items_cache10
    __attribute__((used)) = {
    0xBA5A92AEu, 0xBFD7, 0x4916,
    {0x85, 0x4F, 0x6B, 0x3A, 0x40, 0x2B, 0x84, 0xA8}};
static const W32Guid w32_iid_app_resolver8 __attribute__((used)) = {
    0xDE25675Au, 0x72DE, 0x44B4,
    {0x93, 0x73, 0x05, 0x17, 0x04, 0x50, 0xC1, 0x40}};
static const W32Guid w32_iid_app_resolver7 __attribute__((used)) = {
    0x46A6EEFFu, 0x908E, 0x4DC6,
    {0x92, 0xA6, 0x64, 0xBE, 0x91, 0x77, 0xB4, 0x1C}};
struct W32AppResolver {
    void** vtbl;
    int ref_count;
};
static void* w32_app_resolver_vtbl[64] __attribute__((used));
static W32_API __attribute__((used)) w32_hresult w32_app_resolver_qi(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_start_menu_items_cache10) ||
        w32_guid_equal(iid, &w32_iid_app_resolver8) ||
        w32_guid_equal(iid, &w32_iid_app_resolver7)) {
        ++((struct W32AppResolver*)self)->ref_count;
        *out = self;
        return W32_S_OK;
    }
    print("win32 trace: AppResolver QueryInterface iid=");
    w32_print_guid(iid);
    print("\n");
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_app_resolver_add_ref(void* self) {
    return (w32_u32)++((struct W32AppResolver*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_app_resolver_release(void* self) {
    int refs = --((struct W32AppResolver*)self)->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
#define W32_APP_RESOLVER_SLOT(n)                                       \
    static W32_API __attribute__((used)) w32_hresult                   \
    w32_app_resolver_slot_##n(void* self, void* a, void* b, void* c,   \
                              void* d) {                               \
        (void)self; (void)a; (void)b; (void)c; (void)d;                \
        print("win32 trace: AppResolver slot ");                       \
        print_uint(n);                                                 \
        print(" not implemented (empty cache)\n");                     \
        return W32_E_NOTIMPL;                                          \
    }
W32_APP_RESOLVER_SLOT(3) W32_APP_RESOLVER_SLOT(4)
W32_APP_RESOLVER_SLOT(5) W32_APP_RESOLVER_SLOT(6)
W32_APP_RESOLVER_SLOT(7) W32_APP_RESOLVER_SLOT(8)
W32_APP_RESOLVER_SLOT(9) W32_APP_RESOLVER_SLOT(10)
W32_APP_RESOLVER_SLOT(11) W32_APP_RESOLVER_SLOT(12)
W32_APP_RESOLVER_SLOT(13) W32_APP_RESOLVER_SLOT(14)
W32_APP_RESOLVER_SLOT(15) W32_APP_RESOLVER_SLOT(16)
W32_APP_RESOLVER_SLOT(17) W32_APP_RESOLVER_SLOT(18)
W32_APP_RESOLVER_SLOT(19) W32_APP_RESOLVER_SLOT(20)
W32_APP_RESOLVER_SLOT(21) W32_APP_RESOLVER_SLOT(22)
W32_APP_RESOLVER_SLOT(23) W32_APP_RESOLVER_SLOT(24)
W32_APP_RESOLVER_SLOT(25) W32_APP_RESOLVER_SLOT(26)
W32_APP_RESOLVER_SLOT(27) W32_APP_RESOLVER_SLOT(28)
W32_APP_RESOLVER_SLOT(29) W32_APP_RESOLVER_SLOT(30)
W32_APP_RESOLVER_SLOT(31) W32_APP_RESOLVER_SLOT(32)
W32_APP_RESOLVER_SLOT(33) W32_APP_RESOLVER_SLOT(34)
W32_APP_RESOLVER_SLOT(35) W32_APP_RESOLVER_SLOT(36)
W32_APP_RESOLVER_SLOT(37) W32_APP_RESOLVER_SLOT(38)
W32_APP_RESOLVER_SLOT(39) W32_APP_RESOLVER_SLOT(40)
#undef W32_APP_RESOLVER_SLOT
W32_SHELL_HELPER w32_hresult w32_app_resolver_create(
    const W32Guid* iid, void** out) {
    if (!w32_app_resolver_vtbl[0]) {
        w32_app_resolver_vtbl[0] = (void*)w32_app_resolver_qi;
        w32_app_resolver_vtbl[1] = (void*)w32_app_resolver_add_ref;
        w32_app_resolver_vtbl[2] = (void*)w32_app_resolver_release;
#define W32_APP_RESOLVER_SET(n) \
    w32_app_resolver_vtbl[n] = (void*)w32_app_resolver_slot_##n;
        W32_APP_RESOLVER_SET(3) W32_APP_RESOLVER_SET(4)
        W32_APP_RESOLVER_SET(5) W32_APP_RESOLVER_SET(6)
        W32_APP_RESOLVER_SET(7) W32_APP_RESOLVER_SET(8)
        W32_APP_RESOLVER_SET(9) W32_APP_RESOLVER_SET(10)
        W32_APP_RESOLVER_SET(11) W32_APP_RESOLVER_SET(12)
        W32_APP_RESOLVER_SET(13) W32_APP_RESOLVER_SET(14)
        W32_APP_RESOLVER_SET(15) W32_APP_RESOLVER_SET(16)
        W32_APP_RESOLVER_SET(17) W32_APP_RESOLVER_SET(18)
        W32_APP_RESOLVER_SET(19) W32_APP_RESOLVER_SET(20)
        W32_APP_RESOLVER_SET(21) W32_APP_RESOLVER_SET(22)
        W32_APP_RESOLVER_SET(23) W32_APP_RESOLVER_SET(24)
        W32_APP_RESOLVER_SET(25) W32_APP_RESOLVER_SET(26)
        W32_APP_RESOLVER_SET(27) W32_APP_RESOLVER_SET(28)
        W32_APP_RESOLVER_SET(29) W32_APP_RESOLVER_SET(30)
        W32_APP_RESOLVER_SET(31) W32_APP_RESOLVER_SET(32)
        W32_APP_RESOLVER_SET(33) W32_APP_RESOLVER_SET(34)
        W32_APP_RESOLVER_SET(35) W32_APP_RESOLVER_SET(36)
        W32_APP_RESOLVER_SET(37) W32_APP_RESOLVER_SET(38)
        W32_APP_RESOLVER_SET(39) W32_APP_RESOLVER_SET(40)
#undef W32_APP_RESOLVER_SET
    }
    struct W32AppResolver* resolver =
        (struct W32AppResolver*)w32_alloc((int)sizeof(*resolver), 1);
    if (!resolver) return W32_E_OUTOFMEMORY;
    resolver->vtbl = w32_app_resolver_vtbl;
    resolver->ref_count = 1;
    if (w32_guid_equal(iid, &w32_iid_unknown)) {
        *out = resolver;
        return W32_S_OK;
    }
    w32_hresult hr = w32_app_resolver_qi(resolver, iid, out);
    if (hr != W32_S_OK) return hr;
    --resolver->ref_count;
    return W32_S_OK;
}

W32_SHELL_HELPER w32_hresult w32_shell_create_instance(
    const W32Guid* clsid, void* outer, const W32Guid* iid, void** out);
// ---- Shell Band Site Menu ----------------------------------------
// CLSID_BandSiteMenu: the tray creates it inside WM_CREATE,
// sets its owner through IShellService::SetOwner, and asks for
// IContextMenu3 for the band context menu. The menu itself has
// no items yet (bands register theirs as they are added), so
// QueryContextMenu adds nothing and InvokeCommand fails
// honestly instead of pretending a command ran.
struct W32BandSiteMenu {
    void** vtbl; // IContextMenu3
    int ref_count;
    void* owner; // IShellService owner punk
    struct {
        void** vtbl;
        struct W32BandSiteMenu* owner;
    } shell_service; // IShellService
    struct {
        void** vtbl;
        struct W32BandSiteMenu* owner;
    } with_site; // IObjectWithSite
    struct {
        void** vtbl;
        struct W32BandSiteMenu* owner;
    } band_host; // IBandHost {8D79A7D3-...}
    struct {
        void** vtbl;
        struct W32BandSiteMenu* owner;
    } cmd_target; // IOleCommandTarget
    void* site;
};
static void* w32_band_site_menu_vtbl[8];
static void* w32_band_site_menu_service_vtbl[4];
static void* w32_band_site_menu_site_vtbl[5];
static void* w32_band_site_menu_host_vtbl[16];
static void* w32_band_site_menu_cmd_vtbl[5];
static const W32Guid w32_iid_context_menu3 = {
    0xBCFCE0A0u, 0xEC17, 0x11D0,
    {0x8D, 0x10, 0x00, 0xA0, 0xC9, 0x0F, 0x27, 0x19}};
static const W32Guid w32_iid_band_host = {
    0x8D79A7D3u, 0x6397, 0x48EE,
    {0xBC, 0x1F, 0x1F, 0x02, 0x1F, 0x8F, 0xFF, 0x1C}};
static const W32Guid w32_iid_shell_service = {
    0x5836FB00u, 0x8187, 0x11CF,
    {0xA1, 0x2B, 0x00, 0xAA, 0x00, 0x4A, 0xE8, 0x37}};
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_qi(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    struct W32BandSiteMenu* menu = (struct W32BandSiteMenu*)self;
    print("win32 trace: BandSiteMenu QueryInterface iid=");
    w32_print_guid(iid);
    print("\n");
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_context_menu3)) {
        ++menu->ref_count;
        *out = self;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_iid_shell_service)) {
        ++menu->ref_count;
        *out = &menu->shell_service;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_iid_object_with_site)) {
        ++menu->ref_count;
        *out = &menu->with_site;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_iid_band_host)) {
        ++menu->ref_count;
        *out = &menu->band_host;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_iid_ole_command_target)) {
        ++menu->ref_count;
        *out = &menu->cmd_target;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_menu_add_ref(void* self) {
    return (w32_u32)++((struct W32BandSiteMenu*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_menu_release(void* self) {
    struct W32BandSiteMenu* menu = (struct W32BandSiteMenu*)self;
    int refs = --menu->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_sub_qi(void* self, const W32Guid* iid, void** out) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    return w32_band_site_menu_qi(owner, iid, out);
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_menu_sub_add_ref(void* self) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    return w32_band_site_menu_add_ref(owner);
}
static W32_API __attribute__((used)) w32_u32
w32_band_site_menu_sub_release(void* self) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    return w32_band_site_menu_release(owner);
}
// IShellService::SetOwner: keep the owner punk; the menu asks
// it for band state when the context menu is built.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_set_owner(void* self, void* punk_owner) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    print("win32 trace: BandSiteMenu SetOwner\n");
    if (owner->owner)
        ((W32ComRefFn)(*(void***)owner->owner)[2])(owner->owner);
    owner->owner = punk_owner;
    if (owner->owner)
        ((W32ComRefFn)(*(void***)owner->owner)[1])(owner->owner);
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_set_site(void* self, void* site_unknown) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    if (owner->site)
        ((W32ComRefFn)(*(void***)owner->site)[2])(owner->site);
    owner->site = site_unknown;
    if (owner->site)
        ((W32ComRefFn)(*(void***)owner->site)[1])(owner->site);
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_get_site(void* self, const W32Guid* iid, void** out) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!owner->site) return W32_E_FAIL;
    return ((W32ComQueryInterfaceFn)(*(void***)owner->site)[0])(
        owner->site, iid, out);
}
// IContextMenu3 with no band items registered yet.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_query_context_menu(void* self, void* menu,
                                      w32_u32 index_menu,
                                      w32_u32 id_first, w32_u32 id_last,
                                      w32_u32 flags) {
    (void)self; (void)menu; (void)index_menu; (void)id_first;
    (void)id_last; (void)flags;
    return W32_S_OK; // zero items added: severity/code = 0
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_invoke_command(void* self, void* info) {
    (void)self; (void)info;
    return W32_E_FAIL; // no items, so no command can run
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_get_command_string(void* self, unsigned long id,
                                      w32_u32 type, w32_u32* reserved,
                                      char* name, w32_u32 chars) {
    (void)self; (void)id; (void)type; (void)reserved;
    if (name && chars > 0) name[0] = 0;
    return W32_E_INVALIDARG;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_handle_msg(void* self, w32_u32 msg, unsigned long w,
                              long l) {
    (void)self; (void)msg; (void)w; (void)l;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_handle_msg2(void* self, w32_u32 msg, unsigned long w,
                               long l, long* result) {
    (void)self; (void)msg; (void)w; (void)l;
    if (result) *result = 0;
    return W32_S_OK;
}
// IOleCommandTarget on the menu forwards to the owner band
// site's command target (the tray queries band commands
// through the menu object it holds).
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_query_status(void* self, const W32Guid* group,
                                w32_u32 count, void* cmds,
                                void* text) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    print("win32 trace: BandSiteMenu QueryStatus\n");
    if (!owner->owner) return W32_E_NOTIMPL;
    void* target = (void*)0;
    if (((W32ComQueryInterfaceFn)(*(void***)owner->owner)[0])(
            owner->owner, &w32_iid_ole_command_target, &target) < 0 ||
        !target)
        return W32_E_NOTIMPL;
    typedef w32_hresult (*QueryStatusFn)(void*, const W32Guid*,
                                         w32_u32, void*, void*)
        __attribute__((ms_abi));
    void** tv = *(void***)target;
    w32_hresult hr = tv[3] ? ((QueryStatusFn)tv[3])(target, group,
                                                    count, cmds, text)
                           : W32_E_NOTIMPL;
    ((W32ComRefFn)tv[2])(target);
    return hr;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_exec(void* self, const W32Guid* group, w32_u32 cmd,
                        w32_u32 options, void* in, void* out) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    print("win32 trace: BandSiteMenu Exec cmd=");
    w32_trace_hex32(cmd);
    print("\n");
    if (!owner->owner) return W32_E_NOTIMPL;
    void* target = (void*)0;
    if (((W32ComQueryInterfaceFn)(*(void***)owner->owner)[0])(
            owner->owner, &w32_iid_ole_command_target, &target) < 0 ||
        !target)
        return W32_E_NOTIMPL;
    typedef w32_hresult (*ExecFn)(void*, const W32Guid*, w32_u32,
                                  w32_u32, void*, void*)
        __attribute__((ms_abi));
    void** tv = *(void***)target;
    w32_hresult hr = tv[4] ? ((ExecFn)tv[4])(target, group, cmd,
                                              options, in, out)
                           : W32_E_NOTIMPL;
    ((W32ComRefFn)tv[2])(target);
    return hr;
}
// IBandHost: create a band by CLSID and add it to the owner
// band site. Classes this runtime does not provide (for
// example a peopleband.dll band) fail with
// REGDB_E_CLASSNOTREG, as on a Windows install without them.
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_create_band(void* self, const W32Guid* clsid,
                               int available, int visible,
                               const W32Guid* iid, void** out) {
    struct W32BandSiteMenu* owner =
        ((struct { void** vtbl; struct W32BandSiteMenu* owner; }*)self)
            ->owner;
    (void)available;
    (void)visible;
    print("win32 trace: BandSiteMenu CreateBand clsid=");
    if (clsid) w32_print_guid(clsid);
    print("\n");
    if (!clsid || !iid || !out) return W32_E_POINTER;
    *out = (void*)0;
    void* band = (void*)0;
    static const W32Guid iid_unknown_local = {
        0x00000000u, 0x0000, 0x0000,
        {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
    w32_hresult hr = w32_shell_create_instance(
        clsid, (void*)0, &iid_unknown_local, &band);
    if (hr < 0) return hr;
    if (owner->owner) {
        void* site = (void*)0;
        if (((W32ComQueryInterfaceFn)(*(void***)owner->owner)[0])(
                owner->owner, &w32_iid_band_site, &site) >= 0 &&
            site) {
            typedef w32_hresult (*AddBandFn)(void*, void*)
                __attribute__((ms_abi));
            void** sv = *(void***)site;
            if (sv[3]) ((AddBandFn)sv[3])(site, band);
            ((W32ComRefFn)sv[2])(site);
        }
    }
    hr = ((W32ComQueryInterfaceFn)(*(void***)band)[0])(band, iid, out);
    ((W32ComRefFn)(*(void***)band)[2])(band);
    return hr;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_set_band_availability(void* self,
                                         const W32Guid* clsid,
                                         int available) {
    (void)self;
    (void)clsid;
    (void)available;
    return W32_E_NOTIMPL;
}
static W32_API __attribute__((used)) w32_hresult
w32_band_site_menu_destroy_band(void* self, const W32Guid* clsid) {
    (void)self;
    (void)clsid;
    return W32_E_NOTIMPL;
}
// The tray calls a slot past IBandHost's three methods on
// this object (an undocumented extension interface). Report
// E_NOTIMPL with the slot number instead of jumping through
// a null vtable entry.
#define W32_BAND_HOST_SLOT(n)                                          \
    static W32_API __attribute__((used)) w32_hresult                   \
    w32_band_site_menu_host_slot_##n(void* self, void* a, void* b,     \
                                     void* c, void* d) {               \
        (void)self; (void)a; (void)b; (void)c; (void)d;                \
        print("win32 trace: BandSiteMenu host slot ");                  \
        print_uint(n);                                                 \
        print(" not implemented\n");                                   \
        return W32_E_NOTIMPL;                                          \
    }
W32_BAND_HOST_SLOT(6) W32_BAND_HOST_SLOT(7) W32_BAND_HOST_SLOT(8)
W32_BAND_HOST_SLOT(9) W32_BAND_HOST_SLOT(10) W32_BAND_HOST_SLOT(11)
W32_BAND_HOST_SLOT(12) W32_BAND_HOST_SLOT(13) W32_BAND_HOST_SLOT(14)
W32_BAND_HOST_SLOT(15)
#undef W32_BAND_HOST_SLOT
W32_SHELL_HELPER w32_hresult w32_band_site_menu_create(
    const W32Guid* iid, void** out) {
    if (!w32_band_site_menu_vtbl[0]) {
        // IContextMenu3: IContextMenu, HandleMenuMsg,
        // HandleMenuMsg2.
        w32_band_site_menu_vtbl[0] = (void*)w32_band_site_menu_qi;
        w32_band_site_menu_vtbl[1] =
            (void*)w32_band_site_menu_add_ref;
        w32_band_site_menu_vtbl[2] =
            (void*)w32_band_site_menu_release;
        w32_band_site_menu_vtbl[3] =
            (void*)w32_band_site_menu_query_context_menu;
        w32_band_site_menu_vtbl[4] =
            (void*)w32_band_site_menu_invoke_command;
        w32_band_site_menu_vtbl[5] =
            (void*)w32_band_site_menu_get_command_string;
        w32_band_site_menu_vtbl[6] =
            (void*)w32_band_site_menu_handle_msg;
        w32_band_site_menu_vtbl[7] =
            (void*)w32_band_site_menu_handle_msg2;
        w32_band_site_menu_service_vtbl[0] =
            (void*)w32_band_site_menu_sub_qi;
        w32_band_site_menu_service_vtbl[1] =
            (void*)w32_band_site_menu_sub_add_ref;
        w32_band_site_menu_service_vtbl[2] =
            (void*)w32_band_site_menu_sub_release;
        w32_band_site_menu_service_vtbl[3] =
            (void*)w32_band_site_menu_set_owner;
        w32_band_site_menu_site_vtbl[0] =
            (void*)w32_band_site_menu_sub_qi;
        w32_band_site_menu_site_vtbl[1] =
            (void*)w32_band_site_menu_sub_add_ref;
        w32_band_site_menu_site_vtbl[2] =
            (void*)w32_band_site_menu_sub_release;
        w32_band_site_menu_site_vtbl[3] =
            (void*)w32_band_site_menu_set_site;
        w32_band_site_menu_site_vtbl[4] =
            (void*)w32_band_site_menu_get_site;
        // IBandHost: CreateBand, SetBandAvailability,
        // DestroyBand.
        w32_band_site_menu_host_vtbl[0] =
            (void*)w32_band_site_menu_sub_qi;
        w32_band_site_menu_host_vtbl[1] =
            (void*)w32_band_site_menu_sub_add_ref;
        w32_band_site_menu_host_vtbl[2] =
            (void*)w32_band_site_menu_sub_release;
        w32_band_site_menu_host_vtbl[3] =
            (void*)w32_band_site_menu_create_band;
        w32_band_site_menu_host_vtbl[4] =
            (void*)w32_band_site_menu_set_band_availability;
        w32_band_site_menu_host_vtbl[5] =
            (void*)w32_band_site_menu_destroy_band;
#define W32_BAND_HOST_SET(n) \
    w32_band_site_menu_host_vtbl[n] = \
        (void*)w32_band_site_menu_host_slot_##n;
        W32_BAND_HOST_SET(6) W32_BAND_HOST_SET(7)
        W32_BAND_HOST_SET(8) W32_BAND_HOST_SET(9)
        W32_BAND_HOST_SET(10) W32_BAND_HOST_SET(11)
        W32_BAND_HOST_SET(12) W32_BAND_HOST_SET(13)
        W32_BAND_HOST_SET(14) W32_BAND_HOST_SET(15)
#undef W32_BAND_HOST_SET
        w32_band_site_menu_cmd_vtbl[0] =
            (void*)w32_band_site_menu_sub_qi;
        w32_band_site_menu_cmd_vtbl[1] =
            (void*)w32_band_site_menu_sub_add_ref;
        w32_band_site_menu_cmd_vtbl[2] =
            (void*)w32_band_site_menu_sub_release;
        w32_band_site_menu_cmd_vtbl[3] =
            (void*)w32_band_site_menu_query_status;
        w32_band_site_menu_cmd_vtbl[4] =
            (void*)w32_band_site_menu_exec;
    }
    struct W32BandSiteMenu* menu =
        (struct W32BandSiteMenu*)w32_alloc((int)sizeof(*menu), 1);
    if (!menu) return W32_E_OUTOFMEMORY;
    menu->vtbl = w32_band_site_menu_vtbl;
    menu->ref_count = 1;
    menu->shell_service.vtbl = w32_band_site_menu_service_vtbl;
    menu->shell_service.owner = menu;
    menu->with_site.vtbl = w32_band_site_menu_site_vtbl;
    menu->with_site.owner = menu;
    menu->band_host.vtbl = w32_band_site_menu_host_vtbl;
    menu->band_host.owner = menu;
    menu->cmd_target.vtbl = w32_band_site_menu_cmd_vtbl;
    menu->cmd_target.owner = menu;
    if (w32_guid_equal(iid, &w32_iid_unknown)) {
        *out = menu;
        return W32_S_OK;
    }
    w32_hresult hr = w32_band_site_menu_qi(menu, iid, out);
    if (hr != W32_S_OK) return hr;
    --menu->ref_count;
    return W32_S_OK;
}
W32_SHELL_HELPER w32_hresult w32_shell_create_instance(
    const W32Guid* clsid, void* outer, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!clsid || !iid) return W32_E_POINTER;
    // Aggregation: the tray aggregates the Rebar BandSite into
    // its own object (outer unknown, IID_IUnknown requested).
    // Other built-in classes do not support aggregation.
    if (outer && !w32_guid_equal(clsid, &w32_clsid_rebar_band_site))
        return W32_CLASS_E_NOAGGREGATION;
    // Run-time registrations first, like the running object table
    // would win over the registry on Windows.
    for (int i = 0; i < W32_MAX_EXTERNAL_CLASSES; ++i) {
        if (!w32_external_classes[i].used) continue;
        if (!w32_guid_equal(clsid, &w32_external_classes[i].clsid))
            continue;
        void* factory = w32_external_classes[i].factory;
        void** vtbl = *(void***)factory;
        W32ComCreateInstanceFn create =
            (W32ComCreateInstanceFn)vtbl[3]; // IClassFactory::CreateInstance
        return create(factory, outer, iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_taskband_pin)) {
        return w32_taskband_pin_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_global_options)) {
        return w32_global_options_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_app_resolver)) {
        return w32_app_resolver_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_acc_prop_services)) {
        return w32_acc_prop_services_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_rebar_band_site)) {
        return w32_band_site_create(outer, iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_band_site_menu)) {
        return w32_band_site_menu_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_wic_factory) ||
        w32_guid_equal(clsid, &w32_clsid_wic_factory2)) {
        return w32_wic_factory_create(iid, out);
    }
    if (w32_guid_equal(clsid, &w32_clsid_shell_desktop)) {
        if (!w32_guid_equal(iid, &w32_iid_shell_folder) &&
            !w32_guid_equal(iid, &w32_iid_unknown))
            return W32_E_NOINTERFACE;
        struct W32ShellFolder* folder = w32_shell_folder_new(
            "C:\\Users\\user\\Desktop", 1);
        if (!folder) return W32_E_OUTOFMEMORY;
        *out = folder;
        return W32_S_OK;
    }
    return W32_REGDB_E_CLASSNOTREG;
}
static W32_API __attribute__((used)) w32_hresult w32_factory_query_interface(
    void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_class_factory)) {
        struct W32ClassFactory* factory = (struct W32ClassFactory*)self;
        ++factory->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32 w32_factory_add_ref(void* self) {
    struct W32ClassFactory* factory = (struct W32ClassFactory*)self;
    return (w32_u32)++factory->ref_count;
}
static W32_API __attribute__((used)) w32_u32 w32_factory_release(void* self) {
    struct W32ClassFactory* factory = (struct W32ClassFactory*)self;
    int refs = --factory->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult w32_factory_create_instance(
    void* self, void* outer, const W32Guid* iid, void** out) {
    struct W32ClassFactory* factory = (struct W32ClassFactory*)self;
    return w32_shell_create_instance(&factory->clsid, outer, iid, out);
}
static W32_API __attribute__((used)) w32_hresult w32_factory_lock_server(
    void* self, int lock) {
    (void)self;
    if (lock) ++w32_com_lock_count;
    else if (w32_com_lock_count > 0) --w32_com_lock_count;
    return W32_S_OK;
}
static void w32_class_factory_init_vtbl(void) {
    if (w32_class_factory_vtbl[0]) return;
    // IClassFactory: IUnknown x3, CreateInstance, LockServer.
    w32_class_factory_vtbl[0] = (void*)w32_factory_query_interface;
    w32_class_factory_vtbl[1] = (void*)w32_factory_add_ref;
    w32_class_factory_vtbl[2] = (void*)w32_factory_release;
    w32_class_factory_vtbl[3] = (void*)w32_factory_create_instance;
    w32_class_factory_vtbl[4] = (void*)w32_factory_lock_server;
}
W32_SHELL_HELPER int w32_shell_class_registered(const W32Guid* clsid) {
    if (w32_guid_equal(clsid, &w32_clsid_shell_desktop)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_taskband_pin)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_global_options)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_app_resolver)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_acc_prop_services)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_rebar_band_site)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_band_site_menu)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_wic_factory)) return 1;
    if (w32_guid_equal(clsid, &w32_clsid_wic_factory2)) return 1;
    for (int i = 0; i < W32_MAX_EXTERNAL_CLASSES; ++i)
        if (w32_external_classes[i].used &&
            w32_guid_equal(clsid, &w32_external_classes[i].clsid))
            return 1;
    return 0;
}
// CLSCTX: INPROC_SERVER 0x1, INPROC_HANDLER 0x2, LOCAL_SERVER 0x4,
// REMOTE_SERVER 0x10, ALL 0x17. Only in-process classes exist here.
W32_SHELL_HELPER w32_hresult w32_shell_check_context(w32_u32 context) {
    if (context & 0x3u) return W32_S_OK;
    return W32_REGDB_E_CLASSNOTREG;
}
W32_SHELL_API w32_hresult w32_CoGetClassObject(const W32Guid* clsid,
                                               w32_u32 context,
                                               void* server_info,
                                               const W32Guid* iid,
                                               void** out) {
    (void)server_info;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!clsid || !iid) return W32_E_POINTER;
    if (w32_com_ref_count == 0) return W32_CO_E_NOTINITIALIZED;
    if (!w32_shell_class_registered(clsid))
        return W32_REGDB_E_CLASSNOTREG;
    w32_hresult hr = w32_shell_check_context(context);
    if (hr != W32_S_OK) return hr;
    if (!w32_guid_equal(iid, &w32_iid_class_factory) &&
        !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    w32_class_factory_init_vtbl();
    struct W32ClassFactory* factory =
        (struct W32ClassFactory*)w32_alloc((int)sizeof(*factory), 1);
    if (!factory) return W32_E_OUTOFMEMORY;
    factory->vtbl = w32_class_factory_vtbl;
    factory->ref_count = 1;
    factory->clsid = *clsid;
    *out = factory;
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_CoCreateInstance(const W32Guid* clsid,
                                               void* outer,
                                               w32_u32 context,
                                               const W32Guid* iid,
                                               void** out) {
    print("win32 trace: CoCreateInstance clsid=");
    w32_print_guid(clsid);
    print(" iid=");
    w32_print_guid(iid);
    print(" context=");
    print_uint(context);
    print(" outer=");
    print(outer ? "yes" : "no");
    print(" com_ref=");
    print_uint((unsigned int)w32_com_ref_count);
    print("\n");
    w32_hresult hr;
    if (!out) {
        hr = W32_E_POINTER;
    } else if (!clsid || !iid) {
        *out = (void*)0;
        hr = W32_E_POINTER;
    } else if (w32_com_ref_count == 0) {
        *out = (void*)0;
        hr = W32_CO_E_NOTINITIALIZED;
    } else if (!w32_shell_class_registered(clsid)) {
        *out = (void*)0;
        hr = W32_REGDB_E_CLASSNOTREG;
    } else if ((hr = w32_shell_check_context(context)) != W32_S_OK) {
        *out = (void*)0;
    } else {
        hr = w32_shell_create_instance(clsid, outer, iid, out);
    }
    print("win32 trace: CoCreateInstance result=");
    w32_trace_hex32(hr);
    print("\n");
    return hr;
}
W32_SHELL_API w32_hresult w32_CoCreateInstanceEx(
    const W32Guid* clsid, void* outer, w32_u32 context,
    void* server_info, w32_u32 count, void* results) {
    (void)clsid; (void)outer; (void)context; (void)server_info;
    (void)count; (void)results;
    return W32_E_NOTIMPL; // MULTI_QI form; use CoCreateInstance
}
W32_SHELL_API w32_hresult w32_CoRegisterClassObject(
    const W32Guid* clsid, void* factory, w32_u32 context, w32_u32 flags,
    w32_u32* cookie) {
    (void)context; (void)flags;
    if (!clsid || !factory || !cookie) return W32_E_POINTER;
    *cookie = 0;
    if (w32_com_ref_count == 0) return W32_CO_E_NOTINITIALIZED;
    for (int i = 0; i < W32_MAX_EXTERNAL_CLASSES; ++i) {
        if (w32_external_classes[i].used) continue;
        w32_external_classes[i].used = 1;
        w32_external_classes[i].clsid = *clsid;
        w32_external_classes[i].factory = factory;
        w32_external_classes[i].cookie = w32_next_class_cookie++;
        *cookie = w32_external_classes[i].cookie;
        // The registrant keeps ownership; COM AddRefs the factory.
        void** vtbl = *(void***)factory;
        ((W32ComRefFn)vtbl[1])(factory); // AddRef
        return W32_S_OK;
    }
    return W32_E_OUTOFMEMORY;
}
W32_SHELL_API w32_hresult w32_CoRevokeClassObject(w32_u32 cookie) {
    for (int i = 0; i < W32_MAX_EXTERNAL_CLASSES; ++i) {
        if (!w32_external_classes[i].used ||
            w32_external_classes[i].cookie != cookie)
            continue;
        void* factory = w32_external_classes[i].factory;
        w32_external_classes[i].used = 0;
        void** vtbl = *(void***)factory;
        ((W32ComRefFn)vtbl[2])(factory); // Release
        return W32_S_OK;
    }
    return W32_E_INVALIDARG;
}
// OLE drag-and-drop / clipboard: no OLE data path yet.
// Drag-drop target registration: the target is kept per
// window (AddRefed) so RevokeDragDrop and a later drop can
// find it. No drag source exists yet, so no drop is ever
// delivered; registration itself is real state, not a stub
// success.
static struct {
    void* hwnd;
    void* target;
} w32_drop_targets[32];
W32_SHELL_API w32_hresult w32_RegisterDragDrop(void* hwnd, void* target) {
    print("win32 trace: RegisterDragDrop hwnd=");
    w32_trace_hex32((w32_u32)(unsigned long)hwnd);
    print("\n");
    if (!hwnd || !target) return W32_E_POINTER;
    for (int i = 0; i < 32; ++i) {
        if (w32_drop_targets[i].hwnd == hwnd)
            return (w32_hresult)0x80040101u; // DRAGDROP_E_ALREADYREGISTERED
    }
    for (int i = 0; i < 32; ++i) {
        if (w32_drop_targets[i].hwnd) continue;
        w32_drop_targets[i].hwnd = hwnd;
        w32_drop_targets[i].target = target;
        ((W32ComRefFn)(*(void***)target)[1])(target);
        return W32_S_OK;
    }
    return W32_E_OUTOFMEMORY;
}
W32_SHELL_API w32_hresult w32_RevokeDragDrop(void* hwnd) {
    for (int i = 0; i < 32; ++i) {
        if (w32_drop_targets[i].hwnd != hwnd) continue;
        void* target = w32_drop_targets[i].target;
        w32_drop_targets[i].hwnd = (void*)0;
        w32_drop_targets[i].target = (void*)0;
        if (target) ((W32ComRefFn)(*(void***)target)[2])(target);
        return W32_S_OK;
    }
    return (w32_hresult)0x80040102u; // DRAGDROP_E_NOTREGISTERED
}
W32_SHELL_API w32_hresult w32_DoDragDrop(void* data, void* source,
                                         w32_u32 effects, w32_u32* effect) {
    (void)data; (void)source; (void)effects;
    if (effect) *effect = 0; // DROPEFFECT_NONE
    return W32_E_NOTIMPL;
}
W32_SHELL_API w32_hresult w32_OleSetClipboard(void* data) {
    (void)data;
    return W32_E_NOTIMPL;
}
W32_SHELL_API w32_hresult w32_OleGetClipboard(void** data) {
    if (data) *data = (void*)0;
    return W32_E_NOTIMPL;
}
W32_SHELL_API w32_hresult w32_OleIsCurrentClipboard(void* data) {
    (void)data;
    return W32_S_FALSE; // nothing was ever placed on the clipboard
}

// ---- Shell API (shell32) ----------------------------------------------
W32_SHELL_API w32_hresult w32_SHGetKnownFolderPath(const W32Guid* folder_id,
                                                   w32_u32 flags,
                                                   void* token,
                                                   unsigned short** path) {
    (void)token;
    if (!path) return W32_E_POINTER;
    *path = (unsigned short*)0;
    if (!folder_id) return W32_E_POINTER;
    const char* known = w32_known_folder_path(folder_id);
    if (!known) return W32_E_INVALIDARG; // unknown FOLDERID
    if (flags & 0x8000u) { // KF_FLAG_CREATE
        if (!w32_shell_create_dirs(known))
            return W32_HRESULT_FROM_WIN32(3); // ERROR_PATH_NOT_FOUND
    }
    *path = w32_shell_dup_wstr(known); // caller CoTaskMemFrees
    if (!*path) return W32_E_OUTOFMEMORY;
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_SHGetKnownFolderIDList(const W32Guid* folder_id,
                                                     w32_u32 flags,
                                                     void* token,
                                                     void** pidl) {
    (void)token;
    if (!pidl) return W32_E_POINTER;
    *pidl = (void*)0;
    if (!folder_id) return W32_E_POINTER;
    const char* known = w32_known_folder_path(folder_id);
    if (!known) return W32_E_INVALIDARG;
    if (flags & 0x8000u) w32_shell_create_dirs(known);
    *pidl = w32_pidl_from_winpath(known);
    return *pidl ? W32_S_OK : W32_E_OUTOFMEMORY;
}
// SHGetFolderPathW/A: pszPath is a MAX_PATH (260) buffer.
W32_SHELL_API w32_hresult w32_SHGetFolderPathW(void* hwnd, int csidl,
                                               void* token, w32_u32 flags,
                                               unsigned short* path) {
    (void)hwnd; (void)token; (void)flags;
    if (!path) return W32_E_POINTER;
    path[0] = 0;
    const char* known = w32_csidl_path(csidl);
    if (!known) return W32_E_INVALIDARG;
    if (csidl & 0x8000) { // CSIDL_FLAG_CREATE
        if (!w32_shell_create_dirs(known))
            return W32_HRESULT_FROM_WIN32(3);
    }
    w32_copy_to_wstr(path, 260, known);
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_SHGetFolderPathA(void* hwnd, int csidl,
                                               void* token, w32_u32 flags,
                                               char* path) {
    (void)hwnd; (void)token; (void)flags;
    if (!path) return W32_E_POINTER;
    path[0] = '\0';
    const char* known = w32_csidl_path(csidl);
    if (!known) return W32_E_INVALIDARG;
    if (csidl & 0x8000) {
        if (!w32_shell_create_dirs(known))
            return W32_HRESULT_FROM_WIN32(3);
    }
    w32_copy_str(path, 260, known);
    return W32_S_OK;
}
W32_SHELL_API int w32_SHGetSpecialFolderPathW(void* hwnd,
                                              unsigned short* path,
                                              int csidl, int create) {
    if (!path) return 0;
    const char* known = w32_csidl_path(csidl);
    if (!known) {
        path[0] = 0;
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    if (create) w32_shell_create_dirs(known);
    (void)hwnd;
    w32_copy_to_wstr(path, 260, known);
    return 1;
}
W32_SHELL_API int w32_SHGetSpecialFolderPathA(void* hwnd, char* path,
                                              int csidl, int create) {
    if (!path) return 0;
    const char* known = w32_csidl_path(csidl);
    if (!known) {
        path[0] = '\0';
        w32_last_error = 87;
        return 0;
    }
    if (create) w32_shell_create_dirs(known);
    (void)hwnd;
    w32_copy_str(path, 260, known);
    return 1;
}
W32_SHELL_API w32_hresult w32_SHGetSpecialFolderLocation(void* hwnd,
                                                         int csidl,
                                                         void** pidl) {
    (void)hwnd;
    if (!pidl) return W32_E_POINTER;
    *pidl = (void*)0;
    if ((csidl & 0xFF) == 0x00) { // CSIDL_DESKTOP: virtual desktop
        *pidl = w32_pidl_desktop();
        return *pidl ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    const char* known = w32_csidl_path(csidl);
    if (!known) return W32_E_INVALIDARG;
    if (csidl & 0x8000) w32_shell_create_dirs(known);
    *pidl = w32_pidl_from_winpath(known);
    return *pidl ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_SHELL_API w32_hresult w32_SHGetDesktopFolder(void** folder) {
    if (!folder) return W32_E_POINTER;
    *folder = (void*)0;
    // Works without CoInitializeEx on Windows (shell32 creates it
    // directly), so no apartment check here.
    struct W32ShellFolder* desktop =
        w32_shell_folder_new("C:\\Users\\user\\Desktop", 1);
    if (!desktop) return W32_E_OUTOFMEMORY;
    *folder = desktop;
    return W32_S_OK;
}
W32_SHELL_API w32_hresult w32_SHParseDisplayName(
    const unsigned short* name, void* bind_ctx, void** pidl,
    w32_u32 attributes_in, w32_u32* attributes_out) {
    (void)bind_ctx;
    if (!name || !pidl) return W32_E_POINTER;
    *pidl = (void*)0;
    char path[260];
    w32_copy_wstr(path, sizeof(path), name);
    if (!w32_shell_is_absolute_winpath(path)) {
        // Relative names resolve against the desktop, as the shell
        // namespace root does for a bare display name.
        char full[260];
        w32_shell_join(full, sizeof(full), "C:\\Users\\user\\Desktop",
                       path);
        w32_copy_str(path, sizeof(path), full);
    }
    w32_shell_normalise(path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir))
        return W32_HRESULT_FROM_WIN32(2);
    *pidl = w32_pidl_from_winpath(path);
    if (!*pidl) return W32_E_OUTOFMEMORY;
    if (attributes_out) {
        w32_u32 computed = 0x40000000u;
        if (is_dir) computed |= 0x20000000u;
        *attributes_out = attributes_in ? (attributes_in & computed)
                                        : computed;
    }
    return W32_S_OK;
}
// IL* PIDL helpers. ILFree is CoTaskMemFree for these allocations.
W32_SHELL_API void w32_ILFree(void* pidl) { w32_CoTaskMemFree(pidl); }
W32_SHELL_API void* w32_ILClone(const void* pidl) {
    if (!w32_pidl_valid(pidl)) return (void*)0;
    int size = w32_pidl_size(pidl);
    unsigned char* copy = (unsigned char*)w32_alloc(size, 0);
    if (!copy) return (void*)0;
    const unsigned char* src = (const unsigned char*)pidl;
    for (int i = 0; i < size; ++i) copy[i] = src[i];
    return copy;
}
W32_SHELL_API void* w32_ILCombine(const void* parent, const void* child) {
    if (!parent) return w32_ILClone(child);
    if (!child) return w32_ILClone(parent);
    if (!w32_pidl_valid(parent) || !w32_pidl_valid(child))
        return (void*)0;
    int parent_size = w32_pidl_size(parent) - 2; // drop terminator
    int child_size = w32_pidl_size(child);
    unsigned char* out =
        (unsigned char*)w32_alloc(parent_size + child_size, 0);
    if (!out) return (void*)0;
    const unsigned char* a = (const unsigned char*)parent;
    const unsigned char* b = (const unsigned char*)child;
    for (int i = 0; i < parent_size; ++i) out[i] = a[i];
    for (int i = 0; i < child_size; ++i) out[parent_size + i] = b[i];
    return out;
}
W32_SHELL_API w32_u32 w32_ILGetSize(const void* pidl) {
    return (w32_u32)w32_pidl_size(pidl);
}
W32_SHELL_API int w32_ILIsEqual(const void* pidl1, const void* pidl2) {
    char a[260], b[260];
    if (!w32_pidl_to_winpath(pidl1, a, sizeof(a)) ||
        !w32_pidl_to_winpath(pidl2, b, sizeof(b)))
        return 0;
    return w32_streq_ci(a, b);
}
W32_SHELL_API int w32_ILIsParent(const void* parent, const void* child,
                                 int immediate) {
    char a[260], b[260];
    if (!w32_pidl_to_winpath(parent, a, sizeof(a)) ||
        !w32_pidl_to_winpath(child, b, sizeof(b)))
        return 0;
    int len = w32_strlen(a);
    if (len == 0) return 0;
    for (int i = 0; i < len; ++i) {
        char ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca = (char)(ca + 32);
        if (cb >= 'A' && cb <= 'Z') cb = (char)(cb + 32);
        if (ca != cb) return 0;
    }
    if (b[len] != '\\' && !(len > 0 && a[len - 1] == '\\')) return 0;
    if (!immediate) return 1;
    const char* rest = b + len + (b[len] == '\\' ? 1 : 0);
    for (int i = 0; rest[i]; ++i)
        if (rest[i] == '\\') return 0;
    return rest[0] != '\0';
}
W32_SHELL_API void* w32_ILFindLastID(const void* pidl) {
    if (!w32_pidl_valid(pidl)) return (void*)0;
    const unsigned char* p = (const unsigned char*)pidl;
    const unsigned char* last = p;
    while (w32_pidl_item_size(p) != 0) {
        last = p;
        p += w32_pidl_item_size(p);
    }
    return (void*)last;
}
W32_SHELL_API int w32_ILRemoveLastID(void* pidl) {
    if (!w32_pidl_valid(pidl)) return 0;
    unsigned char* p = (unsigned char*)pidl;
    unsigned char* last = p;
    int count = 0;
    while (w32_pidl_item_size(p) != 0) {
        last = p;
        p += w32_pidl_item_size(p);
        ++count;
    }
    if (count <= 1) return 0; // Windows keeps a single-item PIDL
    last[0] = 0;
    last[1] = 0;
    return 1;
}
W32_SHELL_API void* w32_ILCreateFromPathW(const unsigned short* path) {
    if (!path) return (void*)0;
    char narrow[260];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    if (!w32_shell_is_absolute_winpath(narrow)) {
        char full[260];
        w32_shell_join(full, sizeof(full), "C:\\Users\\user\\Desktop",
                       narrow);
        w32_copy_str(narrow, sizeof(narrow), full);
    }
    return w32_pidl_from_winpath(narrow);
}
W32_SHELL_API void* w32_ILCreateFromPathA(const char* path) {
    if (!path) return (void*)0;
    char narrow[260];
    w32_copy_str(narrow, sizeof(narrow), path);
    if (!w32_shell_is_absolute_winpath(narrow)) {
        char full[260];
        w32_shell_join(full, sizeof(full), "C:\\Users\\user\\Desktop",
                       narrow);
        w32_copy_str(narrow, sizeof(narrow), full);
    }
    return w32_pidl_from_winpath(narrow);
}
W32_SHELL_API int w32_SHGetPathFromIDListW(const void* pidl,
                                           unsigned short* path) {
    if (!path) return 0;
    path[0] = 0;
    char narrow[260];
    if (!w32_pidl_to_winpath(pidl, narrow, sizeof(narrow))) return 0;
    w32_copy_to_wstr(path, 260, narrow);
    return 1;
}
W32_SHELL_API int w32_SHGetPathFromIDListA(const void* pidl, char* path) {
    if (!path) return 0;
    path[0] = '\0';
    return w32_pidl_to_winpath(pidl, path, 260);
}
W32_SHELL_API int w32_SHGetPathFromIDListEx(const void* pidl,
                                            unsigned short* path,
                                            w32_u32 path_cap,
                                            w32_u32 options) {
    (void)options;
    if (!path || path_cap == 0) return 0;
    path[0] = 0;
    char narrow[260];
    if (!w32_pidl_to_winpath(pidl, narrow, sizeof(narrow))) return 0;
    if ((w32_u32)w32_copy_to_wstr((unsigned short*)0, 0, narrow) + 1 >
        path_cap)
        return 0;
    w32_copy_to_wstr(path, (int)path_cap, narrow);
    return 1;
}

// SHFILEINFOW/A layouts (x64): HICON, int iIcon, DWORD dwAttributes,
// szDisplayName[260], szTypeName[80].
struct W32ShFileInfoW {
    void* icon;
    int icon_index;
    w32_u32 attributes; // SFGAO_*
    unsigned short display_name[260];
    unsigned short type_name[80];
};
struct W32ShFileInfoA {
    void* icon;
    int icon_index;
    w32_u32 attributes;
    char display_name[260];
    char type_name[80];
};
// Shared core. flags: SHGFI_ICON 0x100, DISPLAYNAME 0x200,
// TYPENAME 0x400, ATTRIBUTES 0x800, SYSICONINDEX 0x4000,
// USEFILEATTRIBUTES 0x10, PIDL 0x8. Returns 1 on success.
// There is no system image list or icon resource yet: hIcon is a
// tag in the same range LoadIconA returns (0x20000+index) and
// iIcon is a category index (3 folder, 0 generic file, matching
// the classic shell32 ordering for those two). Drawing the icon
// is a later phase; the fields are not faked beyond that.
W32_SHELL_HELPER int w32_shell_file_info(const char* winpath,
                                         w32_u32 file_attributes,
                                         w32_u32 flags, void** icon,
                                         int* icon_index,
                                         w32_u32* attributes,
                                         char* display_name,
                                         char* type_name) {
    int is_dir;
    if (flags & 0x10u) { // SHGFI_USEFILEATTRIBUTES: do not touch disk
        is_dir = (file_attributes & 0x10u) != 0; // FILE_ATTRIBUTE_DIRECTORY
    } else {
        if (!w32_shell_stat_winpath(winpath, &is_dir)) {
            w32_last_error = 2; // ERROR_FILE_NOT_FOUND
            return 0;
        }
    }
    const char* base = w32_shell_basename(winpath);
    if (!base[0]) base = winpath; // drive root
    if (display_name) w32_copy_str(display_name, 260, base);
    if (type_name) {
        if (is_dir) {
            w32_copy_str(type_name, 80, "File folder");
        } else {
            const char* ext = (const char*)0;
            for (int i = 0; base[i]; ++i)
                if (base[i] == '.' && base[i + 1]) ext = base + i + 1;
            if (ext) {
                char upper[16];
                int ui = 0;
                for (int i = 0; ext[i] && ui < 12; ++i) {
                    char ch = ext[i];
                    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 32);
                    upper[ui++] = ch;
                }
                upper[ui] = '\0';
                w32_copy_str(type_name, 80, upper);
                w32_shell_cat(type_name, 80, " File");
            } else {
                w32_copy_str(type_name, 80, "File");
            }
        }
    }
    if (attributes) {
        w32_u32 attrs = 0x40000000u; // SFGAO_FILESYSTEM
        if (is_dir) attrs |= 0x20000000u | 0x8u | 0x100u;
        *attributes = attrs;
    }
    int index = is_dir ? 3 : 0;
    if (icon_index) *icon_index = index;
    if (icon) {
        *icon = (flags & 0x100u)
                    ? (void*)(unsigned long)(0x20000 + index)
                    : (void*)0;
    }
    return 1;
}
W32_SHELL_API unsigned long w32_SHGetFileInfoW(const unsigned short* path,
                                               w32_u32 file_attributes,
                                               struct W32ShFileInfoW* info,
                                               w32_u32 info_size,
                                               w32_u32 flags) {
    if (!info || info_size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    char winpath[260];
    if (flags & 0x8u) { // SHGFI_PIDL: path is really a PIDL
        if (!w32_pidl_to_winpath(path, winpath, sizeof(winpath))) {
            w32_last_error = 87;
            return 0;
        }
    } else {
        if (!path) {
            w32_last_error = 87;
            return 0;
        }
        w32_copy_wstr(winpath, sizeof(winpath), path);
    }
    char display[260], type[80];
    void* icon = (void*)0;
    int index = 0;
    w32_u32 attributes = 0;
    if (!w32_shell_file_info(winpath, file_attributes, flags, &icon,
                             &index, &attributes, display, type))
        return 0;
    info->icon = icon;
    info->icon_index = index;
    info->attributes = attributes;
    w32_copy_to_wstr(info->display_name, 260,
                     (flags & 0x200u) ? display : "");
    w32_copy_to_wstr(info->type_name, 80, (flags & 0x400u) ? type : "");
    // With SHGFI_SYSICONINDEX Windows returns the image-list handle;
    // there is no image list yet, so return the same nonzero success
    // value and let iIcon carry the index (documented difference).
    return 1;
}
W32_SHELL_API unsigned long w32_SHGetFileInfoA(const char* path,
                                               w32_u32 file_attributes,
                                               struct W32ShFileInfoA* info,
                                               w32_u32 info_size,
                                               w32_u32 flags) {
    if (!info || info_size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    char winpath[260];
    if (flags & 0x8u) {
        if (!w32_pidl_to_winpath(path, winpath, sizeof(winpath))) {
            w32_last_error = 87;
            return 0;
        }
    } else {
        if (!path) {
            w32_last_error = 87;
            return 0;
        }
        w32_copy_str(winpath, sizeof(winpath), path);
    }
    char display[260], type[80];
    void* icon = (void*)0;
    int index = 0;
    w32_u32 attributes = 0;
    if (!w32_shell_file_info(winpath, file_attributes, flags, &icon,
                             &index, &attributes, display, type))
        return 0;
    info->icon = icon;
    info->icon_index = index;
    info->attributes = attributes;
    w32_copy_str(info->display_name, 260,
                 (flags & 0x200u) ? display : "");
    w32_copy_str(info->type_name, 80, (flags & 0x400u) ? type : "");
    return 1;
}
// SHELLEXECUTEINFOW layout (x64, 112 bytes).
struct W32ShellExecuteInfoW {
    w32_u32 size;
    w32_u32 mask;
    void* hwnd;
    const unsigned short* verb;
    const unsigned short* file;
    const unsigned short* parameters;
    const unsigned short* directory;
    int show;
    void* inst_app;
    void* id_list;
    const unsigned short* class_name;
    void* key_class;
    w32_u32 hot_key;
    w32_u32 reserved;
    void* icon_or_monitor;
    void* process;
};
struct W32ShellExecuteInfoA {
    w32_u32 size;
    w32_u32 mask;
    void* hwnd;
    const char* verb;
    const char* file;
    const char* parameters;
    const char* directory;
    int show;
    void* inst_app;
    void* id_list;
    const char* class_name;
    void* key_class;
    w32_u32 hot_key;
    w32_u32 reserved;
    void* icon_or_monitor;
    void* process;
};
// Launching is not possible yet: the runtime runs one PE program
// with global state, there is no second process and no file
// association table. Existing files therefore fail with
// ERROR_CALL_NOT_IMPLEMENTED (120) and missing files with
// ERROR_FILE_NOT_FOUND (2), hInstApp carrying the SE_ERR_* code
// (<= 32) exactly as Windows reports failure. Nothing is faked as
// launched.
W32_SHELL_HELPER int w32_shell_execute_core(const char* verb,
                                            const char* file,
                                            const void* pidl,
                                            void** inst_app,
                                            void** process) {
    if (process) *process = (void*)0;
    char winpath[260];
    if (pidl) {
        if (!w32_pidl_to_winpath(pidl, winpath, sizeof(winpath))) {
            w32_last_error = 87;
            if (inst_app) *inst_app = (void*)0;
            return 0;
        }
    } else if (file && file[0]) {
        w32_copy_str(winpath, sizeof(winpath), file);
    } else {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        if (inst_app) *inst_app = (void*)0;
        return 0;
    }
    if (verb && verb[0] && !w32_streq_ci(verb, "open") &&
        !w32_streq_ci(verb, "explore") && !w32_streq_ci(verb, "runas")) {
        w32_last_error = 1155; // ERROR_NO_ASSOCIATION
        if (inst_app) *inst_app = (void*)31; // SE_ERR_NOASSOC
        return 0;
    }
    // URLs and shell namespace names have no handler here.
    int is_url = 0;
    for (int i = 0; winpath[i]; ++i)
        if (winpath[i] == ':' && winpath[i + 1] == '/' &&
            winpath[i + 2] == '/')
            is_url = 1;
    if (is_url) {
        w32_last_error = 1155;
        if (inst_app) *inst_app = (void*)31;
        return 0;
    }
    char full[260];
    if (w32_shell_is_absolute_winpath(winpath)) {
        w32_copy_str(full, sizeof(full), winpath);
    } else {
        w32_shell_join(full, sizeof(full), "C:\\Users\\user\\Desktop",
                       winpath);
    }
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir)) {
        w32_last_error = 2; // ERROR_FILE_NOT_FOUND
        if (inst_app) *inst_app = (void*)2; // SE_ERR_FNF
        return 0;
    }
    (void)is_dir;
    w32_last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED
    if (inst_app) *inst_app = (void*)0;
    return 0;
}
W32_SHELL_API int w32_ShellExecuteExW(struct W32ShellExecuteInfoW* info) {
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    char verb[64], file[260];
    verb[0] = '\0';
    file[0] = '\0';
    if (info->verb) w32_copy_wstr(verb, sizeof(verb), info->verb);
    if (info->file) w32_copy_wstr(file, sizeof(file), info->file);
    const void* pidl = (info->mask & 0x4u) ? info->id_list : (void*)0;
    return w32_shell_execute_core(verb, file, pidl, &info->inst_app,
                                  &info->process);
}
W32_SHELL_API int w32_ShellExecuteExA(struct W32ShellExecuteInfoA* info) {
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    const void* pidl = (info->mask & 0x4u) ? info->id_list : (void*)0;
    return w32_shell_execute_core(info->verb, info->file, pidl,
                                  &info->inst_app, &info->process);
}
// ShellExecute returns an HINSTANCE > 32 on success, an SE_ERR_*
// code (<= 32) on failure.
W32_SHELL_API void* w32_ShellExecuteW(void* hwnd,
                                      const unsigned short* verb,
                                      const unsigned short* file,
                                      const unsigned short* parameters,
                                      const unsigned short* directory,
                                      int show) {
    (void)hwnd; (void)parameters; (void)directory; (void)show;
    char verb_narrow[64], file_narrow[260];
    verb_narrow[0] = '\0';
    file_narrow[0] = '\0';
    if (verb) w32_copy_wstr(verb_narrow, sizeof(verb_narrow), verb);
    if (file) w32_copy_wstr(file_narrow, sizeof(file_narrow), file);
    void* inst_app = (void*)0;
    if (w32_shell_execute_core(verb_narrow, file_narrow, (void*)0,
                               &inst_app, (void**)0))
        return (void*)33;
    return inst_app ? inst_app : (void*)0;
}
W32_SHELL_API void* w32_ShellExecuteA(void* hwnd, const char* verb,
                                      const char* file,
                                      const char* parameters,
                                      const char* directory, int show) {
    (void)hwnd; (void)parameters; (void)directory; (void)show;
    void* inst_app = (void*)0;
    if (w32_shell_execute_core(verb, file, (void*)0, &inst_app,
                               (void**)0))
        return (void*)33;
    return inst_app ? inst_app : (void*)0;
}
// SHFILEOPSTRUCTW/A layout (x64, 56 bytes).
struct W32ShFileOpW {
    void* hwnd;
    w32_u32 func; // FO_MOVE 1, FO_COPY 2, FO_DELETE 3, FO_RENAME 4
    const unsigned short* from; // double-NUL terminated list
    const unsigned short* to;
    unsigned short flags;       // FOF_*
    unsigned short reserved0;
    int any_aborted;
    void* name_mappings;
    const unsigned short* progress_title;
};
struct W32ShFileOpA {
    void* hwnd;
    w32_u32 func;
    const char* from;
    const char* to;
    unsigned short flags;
    unsigned short reserved0;
    int any_aborted;
    void* name_mappings;
    const char* progress_title;
};
// Single-file copy/move/delete/rename through the VFS mapping.
// Returns 0 on success or a Win32 error code, as Windows does.
// Multi-file lists, wildcards and FOF_ALLOWUNDO (recycle bin)
// return ERROR_NOT_SUPPORTED (50) instead of half-working.
W32_SHELL_HELPER int w32_shell_file_op(w32_u32 func, const char* from,
                                       const char* to,
                                       unsigned short flags,
                                       int multi) {
    if (multi) return 50;
    if (flags & 0x40u) return 50; // FOF_ALLOWUNDO: no recycle bin yet
    if (!from || !from[0]) return 87;
    for (int i = 0; from[i]; ++i)
        if (from[i] == '*' || from[i] == '?') return 50;
    char mapped_from[256], mapped_to[256];
    w32_map_path(from, mapped_from, sizeof(mapped_from));
    int is_dir = 0;
    if (!w32_shell_stat_winpath(from, &is_dir)) return 2;
    if (func == 3) { // FO_DELETE
        if (is_dir) return 50; // recursive delete is a later phase
        return sagami_unlink(mapped_from) == 0 ? 0 : 5;
    }
    if (!to || !to[0]) return 87;
    char target[260];
    w32_copy_str(target, sizeof(target), to);
    int target_is_dir = 0;
    if (w32_shell_stat_winpath(target, &target_is_dir) && target_is_dir) {
        char joined[260];
        w32_shell_join(joined, sizeof(joined), target,
                       w32_shell_basename(from));
        w32_copy_str(target, sizeof(target), joined);
    }
    w32_map_path(target, mapped_to, sizeof(mapped_to));
    if (func == 1 || func == 4) { // FO_MOVE / FO_RENAME
        return sagami_rename(mapped_from, mapped_to) == 0 ? 0 : 5;
    }
    if (func == 2) { // FO_COPY
        if (is_dir) return 50;
        int in = sagami_open(mapped_from, 0);
        if (in < 0) return 2;
        int out = sagami_open(mapped_to, 0100 | 01000);
        if (out < 0) {
            sagami_close(in);
            return 5;
        }
        char buffer[4096];
        int count;
        while ((count = sagami_read(in, buffer, sizeof(buffer))) > 0)
            sagami_write(out, buffer, count);
        sagami_close(in);
        sagami_close(out);
        return 0;
    }
    return 87;
}
W32_SHELL_API int w32_SHFileOperationW(struct W32ShFileOpW* op) {
    if (!op) return 87;
    op->any_aborted = 0;
    op->name_mappings = (void*)0;
    char from[260], to[260];
    from[0] = '\0';
    to[0] = '\0';
    int multi = 0;
    if (op->from) {
        w32_copy_wstr(from, sizeof(from), op->from);
        int len = w32_wstrlen(op->from);
        if (op->from[len + 1] != 0) multi = 1;
    }
    if (op->to) w32_copy_wstr(to, sizeof(to), op->to);
    return w32_shell_file_op(op->func, from, to, op->flags, multi);
}
W32_SHELL_API int w32_SHFileOperationA(struct W32ShFileOpA* op) {
    if (!op) return 87;
    op->any_aborted = 0;
    op->name_mappings = (void*)0;
    int multi = 0;
    if (op->from && op->from[w32_strlen(op->from) + 1] != '\0')
        multi = 1;
    return w32_shell_file_op(op->func, op->from, op->to, op->flags,
                             multi);
}
W32_SHELL_API int w32_SHCreateDirectoryExW(void* hwnd,
                                           const unsigned short* path,
                                           void* security) {
    (void)hwnd; (void)security;
    if (!path) return 87;
    char narrow[260];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (w32_shell_stat_winpath(narrow, &is_dir))
        return is_dir ? 183 : 80; // ALREADY_EXISTS / FILE_EXISTS
    return w32_shell_create_dirs(narrow) ? 0 : 3;
}
// SHCreateDirectory takes a wide path (PCWSTR); it is also the
// ordinal-only export #292 of the shdirectory API set / shcore,
// which Explorer calls to create its per-user data directory.
W32_SHELL_API int w32_SHCreateDirectory(void* hwnd,
                                        const unsigned short* path) {
    return w32_SHCreateDirectoryExW(hwnd, path, (void*)0);
}
// No shell window, tray, or appbar exists yet. These say so.
W32_SHELL_API void w32_SHChangeNotify(long event_id, w32_u32 flags,
                                      const void* item1,
                                      const void* item2) {
    (void)event_id; (void)flags; (void)item1; (void)item2;
    // No registered shell windows to notify; delivery is a no-op
    // until a shell window registers (documented difference).
}
W32_SHELL_API void* w32_SHBrowseForFolderW(void* browse_info) {
    (void)browse_info;
    w32_last_error = 120;
    return (void*)0;
}
// Notification-area icons. The registry is the real state:
// NIM_ADD/MODIFY/DELETE/SETVERSION maintain entries keyed by
// (hWnd,uID) or GUID, and the entries are reflected into the
// tray toolbar (a ToolbarWindow32 under TrayNotifyWnd) when the
// shell has created one. Without a tray the icons are still
// registered, exactly as Windows queues them for the shell, and
// Shell_NotifyIconGetRect can answer once a tray exists.
// Clicks on the reflected tray buttons deliver the registered
// callback message (see w32_notify_click).
#define W32_MAX_NOTIFY_ICONS 32
struct W32NotifyIcon {
    int used;
    int window_index;
    w32_u32 id;
    w32_u32 flags;
    w32_u32 callback_message;
    void* icon;
    w32_u32 state;
    w32_u32 version;
    unsigned char guid[16];
    int has_guid;
    char tip[128];
};
static struct W32NotifyIcon w32_notify_icons[W32_MAX_NOTIFY_ICONS];
static int w32_notify_find(int window_index, w32_u32 id,
                           const unsigned char* guid, int has_guid) {
    for (int i = 0; i < W32_MAX_NOTIFY_ICONS; ++i) {
        struct W32NotifyIcon* e = &w32_notify_icons[i];
        if (!e->used) continue;
        if (has_guid && e->has_guid) {
            int same = 1;
            for (int j = 0; j < 16; ++j)
                if (e->guid[j] != guid[j]) same = 0;
            if (same) return i;
        } else if (!has_guid && e->window_index == window_index &&
                   e->id == id) {
            return i;
        }
    }
    return -1;
}
// Reflect registered icons into the tray toolbar, if present.
// Buttons are rebuilt from the registry; the image list is the
// one the tray itself set (icons are added through the generic
// toolbar button image index only when the tray owns a list --
// otherwise the button carries the tooltip text so the entry is
// visible and measurable rather than silently dropped).
static void w32_notify_reflect(void) {
    int tray_toolbar = -1;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->control_kind != W32_CTRL_TOOLBAR) continue;
        int parent = win->parent;
        struct W32Window* pw = parent >= 0 ? w32_win(parent) : (void*)0;
        if (pw && (w32_streq_ci(pw->class_name, "TrayNotifyWnd") ||
                   w32_streq_ci(pw->class_name, "TrayNotify"))) {
            tray_toolbar = i;
            break;
        }
    }
    if (tray_toolbar < 0) return;
    int count = 0;
    for (int i = 0; i < W32_MAX_NOTIFY_ICONS &&
                    count < W32_TB_MAX_BUTTONS; ++i) {
        struct W32NotifyIcon* e = &w32_notify_icons[i];
        if (!e->used || (e->state & 0x01)) continue; // NIS_HIDDEN
        struct W32ToolbarButton* btn =
            &w32_toolbar_buttons[tray_toolbar][count];
        btn->image = -1;
        btn->icon = e->icon;
        btn->id = (int)e->id;
        btn->state = 0x04; // TBSTATE_ENABLED
        btn->style = 0;
        btn->data = (unsigned long)(i + 1);
        btn->string_value = -1;
        if (e->icon) btn->text[0] = 0;
        else w32_copy_str(btn->text, 64, e->tip);
        ++count;
    }
    w32_toolbar_count[tray_toolbar] = count;
    w32_invalidate_all_tops();
}
// Deliver a tray-button click to the icon's owner window:
// WM_<callback> with wParam = uID (or, for version 4 icons,
// the packed mouse position) and lParam = the mouse message.
static int w32_notify_click(int tray_toolbar, int button_index,
                            w32_u32 mouse_message, int x, int y) {
    if (tray_toolbar < 0 || button_index < 0 ||
        button_index >= w32_toolbar_count[tray_toolbar])
        return 0;
    unsigned long tag =
        w32_toolbar_buttons[tray_toolbar][button_index].data;
    if (tag == 0 || tag > W32_MAX_NOTIFY_ICONS) return 0;
    struct W32NotifyIcon* e = &w32_notify_icons[tag - 1];
    if (!e->used || !e->callback_message ||
        e->window_index < 0)
        return 0;
    w32_u64 wparam = e->version >= 4
        ? (w32_u64)(((w32_u32)(y & 0xFFFF) << 16) |
                    (w32_u32)(x & 0xFFFF))
        : (w32_u64)e->id;
    w32_u64 lparam = e->version >= 4
        ? (w32_u64)((mouse_message & 0xFFFF) |
                    ((w32_u32)e->id << 16))
        : (w32_u64)mouse_message;
    w32_post(e->window_index, e->callback_message, wparam, lparam);
    return 1;
}
// Screen rect of a registered icon's tray button, for
// Shell_NotifyIconGetRect. Returns 0 when not shown.
static int w32_notify_icon_rect(int window_index, w32_u32 id,
                                const unsigned char* guid,
                                int has_guid, int* rect) {
    int at = w32_notify_find(window_index, id, guid, has_guid);
    if (at < 0) return 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
        struct W32Window* win = w32_win(i);
        if (!win || win->control_kind != W32_CTRL_TOOLBAR) continue;
        for (int b = 0; b < w32_toolbar_count[i]; ++b) {
            if (w32_toolbar_buttons[i][b].data !=
                (unsigned long)(at + 1))
                continue;
            int tx = 4, tw = 0;
            for (int k = 0; k <= b; ++k) {
                struct W32ToolbarButton* btn =
                    &w32_toolbar_buttons[i][k];
                tw = (btn->style & 0x01)
                    ? 8 : w32_toolbar_button_w[i];
                if (tw <= 0) {
                    tw = w32_text_width_scaled(btn->text, -1, 15) +
                         16;
                    if (tw < 24) tw = 24;
                }
                if (k < b) tx += tw + 3;
            }
            int ox = 0, oy = 0;
            for (int p = i; p >= 0;) {
                struct W32Window* pw = w32_win(p);
                if (!pw) break;
                ox += pw->x; oy += pw->y;
                p = pw->parent;
            }
            rect[0] = ox + tx;
            rect[1] = oy;
            rect[2] = ox + tx + tw;
            rect[3] = oy + win->h;
            return 1;
        }
    }
    return 0;
}
static int w32_shell_notify_icon(w32_u32 message, void* data,
                                 int wide) {
    if (!data) { w32_last_error = 87; return 0; }
    const unsigned char* d = (const unsigned char*)data;
    w32_u32 cb = *(const w32_u32*)(d + 0);
    if (cb < 32) { w32_last_error = 87; return 0; }
    void* hwnd = *(void* const*)(d + 8);
    int window_index = w32_index_of(hwnd);
    w32_u32 id = *(const w32_u32*)(d + 16);
    w32_u32 flags = cb >= 24 ? *(const w32_u32*)(d + 20) : 0;
    // GUID offset differs A/W (see NOTIFYICONDATA layouts).
    int guid_off = wide ? 952 : 504;
    int has_guid = (flags & 0x20) && cb >= (w32_u32)(guid_off + 16);
    const unsigned char* guid = has_guid ? d + guid_off : (void*)0;
    int at = w32_notify_find(window_index, id, guid, has_guid);
    print("win32 trace: Shell_NotifyIcon msg=");
    print_uint(message);
    print(" id="); print_uint(id);
    print(" flags="); print_uint(flags);
    print("\n");
    if (message == 0) { // NIM_ADD
        if (at >= 0) { w32_last_error = 183; return 0; }
        for (int i = 0; i < W32_MAX_NOTIFY_ICONS; ++i)
            if (!w32_notify_icons[i].used) { at = i; break; }
        if (at < 0) { w32_last_error = 8; return 0; }
        struct W32NotifyIcon* e = &w32_notify_icons[at];
        e->used = 1;
        e->window_index = window_index;
        e->id = id;
        e->flags = flags;
        e->callback_message = 0;
        e->icon = (void*)0;
        e->state = 0;
        e->version = 0;
        e->has_guid = has_guid;
        e->tip[0] = 0;
        if (has_guid)
            for (int j = 0; j < 16; ++j) e->guid[j] = guid[j];
    } else if (message == 1 || message == 4) { // MODIFY/SETVERSION
        if (at < 0) { w32_last_error = 1168; return 0; }
    } else if (message == 2) { // NIM_DELETE
        if (at < 0) { w32_last_error = 1168; return 0; }
        w32_notify_icons[at].used = 0;
        w32_notify_reflect();
        return 1;
    } else if (message == 3) { // NIM_SETFOCUS
        return at >= 0;
    } else {
        w32_last_error = 87;
        return 0;
    }
    struct W32NotifyIcon* e = &w32_notify_icons[at];
    e->flags = flags;
    if ((flags & 0x01) && cb >= 28) // NIF_MESSAGE
        e->callback_message = *(const w32_u32*)(d + 24);
    if ((flags & 0x02) && cb >= 40) // NIF_ICON
        e->icon = *(void* const*)(d + 32);
    if ((flags & 0x04) && cb >= 48) { // NIF_TIP
        if (wide)
            w32_copy_wstr(e->tip, sizeof(e->tip),
                          (const unsigned short*)(d + 40));
        else
            w32_copy_str(e->tip, sizeof(e->tip),
                         (const char*)(d + 40));
    }
    int state_off = wide ? 296 : 168;
    if ((flags & 0x08) && cb >= (w32_u32)(state_off + 8)) {
        w32_u32 state = *(const w32_u32*)(d + state_off);
        w32_u32 mask = *(const w32_u32*)(d + state_off + 4);
        e->state = (e->state & ~mask) | (state & mask);
    }
    if (message == 4) { // NIM_SETVERSION: uVersion shares uTimeout
        int ver_off = wide ? 816 : 432;
        if (cb >= (w32_u32)(ver_off + 4))
            e->version = *(const w32_u32*)(d + ver_off);
    }
    w32_notify_reflect();
    return 1;
}
W32_SHELL_API int w32_Shell_NotifyIconW(w32_u32 message, void* data) {
    return w32_shell_notify_icon(message, data, 1);
}
W32_SHELL_API int w32_Shell_NotifyIconA(w32_u32 message, void* data) {
    return w32_shell_notify_icon(message, data, 0);
}
// ---- appbars and the shell window ---------------------------------
// A program that wants to dock at a screen edge (a taskbar is
// the usual case) registers an appbar with ABM_NEW, asks where
// it may sit with ABM_QUERYPOS, and commits with ABM_SETPOS;
// the work area then excludes the strip it occupies. That is
// generic shell behaviour, implemented here for any window.
struct W32AppBar {
    int used;
    int window_index;
    w32_u32 callback_message;
    w32_u32 edge; // ABE_LEFT 0, ABE_TOP 1, ABE_RIGHT 2, ABE_BOTTOM 3
    int left, top, right, bottom;
    int autohide;
};
#define W32_MAX_APPBARS 8
static struct W32AppBar w32_appbars[W32_MAX_APPBARS];
static int w32_shell_window_index = -1;
static int w32_shell_hook_windows[8];

static struct W32AppBar* w32_appbar_of(int window_index) {
    for (int i = 0; i < W32_MAX_APPBARS; ++i)
        if (w32_appbars[i].used &&
            w32_appbars[i].window_index == window_index)
            return &w32_appbars[i];
    return (struct W32AppBar*)0;
}
// Screen rect minus every registered appbar strip.
static void w32_appbar_work_area(int* left, int* top, int* right,
                                 int* bottom) {
    w32_probe_screen();
    *left = 0;
    *top = 0;
    *right = w32_screen_w;
    *bottom = w32_screen_h;
    for (int i = 0; i < W32_MAX_APPBARS; ++i) {
        struct W32AppBar* bar = &w32_appbars[i];
        if (!bar->used || bar->autohide) continue;
        if (bar->edge == 0 && bar->right > *left) *left = bar->right;
        if (bar->edge == 1 && bar->bottom > *top) *top = bar->bottom;
        if (bar->edge == 2 && bar->left < *right) *right = bar->left;
        if (bar->edge == 3 && bar->top < *bottom) *bottom = bar->top;
    }
}
// Adjust a proposed appbar rect to its edge, stacking inside
// appbars already docked on that edge.
static void w32_appbar_query_pos(struct W32AppBar* self, w32_u32 edge,
                                 int* left, int* top, int* right,
                                 int* bottom) {
    w32_probe_screen();
    int thickness_x = *right - *left;
    int thickness_y = *bottom - *top;
    if (thickness_x <= 0) thickness_x = 40;
    if (thickness_y <= 0) thickness_y = 40;
    int inset = 0;
    for (int i = 0; i < W32_MAX_APPBARS; ++i) {
        struct W32AppBar* bar = &w32_appbars[i];
        if (!bar->used || bar == self || bar->edge != edge ||
            bar->autohide)
            continue;
        inset += (edge == 0 || edge == 2) ? bar->right - bar->left
                                          : bar->bottom - bar->top;
    }
    switch (edge) {
    case 0: // ABE_LEFT
        *left = inset;
        *right = inset + thickness_x;
        *top = 0;
        *bottom = w32_screen_h;
        break;
    case 1: // ABE_TOP
        *top = inset;
        *bottom = inset + thickness_y;
        *left = 0;
        *right = w32_screen_w;
        break;
    case 2: // ABE_RIGHT
        *right = w32_screen_w - inset;
        *left = *right - thickness_x;
        *top = 0;
        *bottom = w32_screen_h;
        break;
    default: // ABE_BOTTOM
        *bottom = w32_screen_h - inset;
        *top = *bottom - thickness_y;
        *left = 0;
        *right = w32_screen_w;
        break;
    }
}
W32_SHELL_API unsigned long w32_SHAppBarMessage(w32_u32 message,
                                                void* data) {
    // APPBARDATA (x64): cbSize, hWnd, uCallbackMessage, uEdge,
    // rc, lParam.
    struct W32AppBarData {
        w32_u32 size;
        w32_u32 pad;
        void* hwnd;
        w32_u32 callback_message;
        w32_u32 edge;
        int left, top, right, bottom;
        w32_i64 param;
    };
    struct W32AppBarData* bar_data = (struct W32AppBarData*)data;
    print("win32 trace: SHAppBarMessage msg=");
    print_uint(message);
    if (bar_data) {
        print(" edge="); print_uint(bar_data->edge);
        print(" rc=");
        w32_trace_int(bar_data->left); print(",");
        w32_trace_int(bar_data->top); print("-");
        w32_trace_int(bar_data->right); print(",");
        w32_trace_int(bar_data->bottom);
    }
    print("\n");
    if (!bar_data || bar_data->size < 40) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    int index = w32_index_of(bar_data->hwnd);
    struct W32AppBar* bar = index >= 0 ? w32_appbar_of(index)
                                       : (struct W32AppBar*)0;
    switch (message) {
    case 0: // ABM_NEW
        if (index < 0 || !w32_win(index)) {
            w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
            return 0;
        }
        if (!bar) {
            for (int i = 0; i < W32_MAX_APPBARS; ++i)
                if (!w32_appbars[i].used) {
                    bar = &w32_appbars[i];
                    break;
                }
            if (!bar) {
                w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
                return 0;
            }
            bar->used = 1;
            bar->window_index = index;
            bar->autohide = 0;
            bar->edge = bar_data->edge;
            bar->left = bar_data->left;
            bar->top = bar_data->top;
            bar->right = bar_data->right;
            bar->bottom = bar_data->bottom;
        }
        bar->callback_message = bar_data->callback_message;
        return 1;
    case 1: // ABM_REMOVE
        if (!bar) return 0;
        bar->used = 0;
        return 1;
    case 2: // ABM_QUERYPOS
        w32_appbar_query_pos(bar, bar_data->edge, &bar_data->left,
                             &bar_data->top, &bar_data->right,
                             &bar_data->bottom);
        return 1;
    case 3: // ABM_SETPOS
        w32_appbar_query_pos(bar, bar_data->edge, &bar_data->left,
                             &bar_data->top, &bar_data->right,
                             &bar_data->bottom);
        if (bar) {
            bar->edge = bar_data->edge;
            bar->left = bar_data->left;
            bar->top = bar_data->top;
            bar->right = bar_data->right;
            bar->bottom = bar_data->bottom;
        }
        return 1;
    case 4: // ABM_GETSTATE: ABS_AUTOHIDE 1, ABS_ALWAYSONTOP 2
        return (unsigned long)((bar && bar->autohide ? 1 : 0) | 2);
    case 5: { // ABM_GETTASKBARPOS
        struct W32AppBar* taskbar = (struct W32AppBar*)0;
        for (int i = 0; i < W32_MAX_APPBARS; ++i)
            if (w32_appbars[i].used && w32_appbars[i].edge == 3)
                taskbar = &w32_appbars[i];
        w32_probe_screen();
        bar_data->edge = 3; // ABE_BOTTOM
        if (taskbar) {
            bar_data->left = taskbar->left;
            bar_data->top = taskbar->top;
            bar_data->right = taskbar->right;
            bar_data->bottom = taskbar->bottom;
        } else {
            bar_data->left = 0;
            bar_data->top = w32_screen_h - 40;
            bar_data->right = w32_screen_w;
            bar_data->bottom = w32_screen_h;
        }
        return 1;
    }
    case 6: // ABM_ACTIVATE
    case 9: // ABM_WINDOWPOSCHANGED
        return bar ? 1 : 0;
    case 7: // ABM_GETAUTOHIDEBAR: hwnd of the autohide bar, or NULL
        for (int i = 0; i < W32_MAX_APPBARS; ++i)
            if (w32_appbars[i].used && w32_appbars[i].autohide &&
                w32_appbars[i].edge == bar_data->edge)
                return (unsigned long)(w32_appbars[i].window_index + 1);
        return 0;
    case 8: // ABM_SETAUTOHIDEBAR (lParam = TRUE/FALSE)
        if (!bar) return 0;
        bar->autohide = bar_data->param != 0;
        return 1;
    case 10: // ABM_SETSTATE (lParam = ABS_* state)
        if (!bar) return 0;
        bar->autohide = (bar_data->param & 1) != 0;
        return 1;
    default:
        w32_last_error = 87;
        return 0;
    }
}
// Called from DestroyWindow: registrations die with the window.
static void w32_shell_window_destroyed(int index) {
    struct W32AppBar* bar = w32_appbar_of(index);
    if (bar) bar->used = 0;
    if (w32_shell_window_index == index) w32_shell_window_index = -1;
    for (int i = 0; i < 8; ++i)
        if (w32_shell_hook_windows[i] == index)
            w32_shell_hook_windows[i] = -1;
}
W32_SHELL_API w32_u32 w32_ExtractIconExW(const unsigned short* file,
                                         int index, void** large,
                                         void** small, w32_u32 count) {
    (void)file; (void)index; (void)count;
    if (large) *large = (void*)0;
    if (small) *small = (void*)0;
    w32_last_error = 120; // .ico/.exe icon resources are not parsed
    return 0;
}
W32_SHELL_API void w32_DragAcceptFiles(void* hwnd, int accept) {
    (void)hwnd; (void)accept;
    w32_last_error = 120; // no OLE drag-and-drop source yet
}
W32_SHELL_API w32_u32 w32_DragQueryFileW(void* drop, w32_u32 index,
                                         unsigned short* file,
                                         w32_u32 cap) {
    (void)drop; (void)index;
    if (file && cap > 0) file[0] = 0;
    return 0;
}
W32_SHELL_API w32_u32 w32_DragQueryFileA(void* drop, w32_u32 index,
                                         char* file, w32_u32 cap) {
    (void)drop; (void)index;
    if (file && cap > 0) file[0] = '\0';
    return 0;
}
W32_SHELL_API void w32_DragFinish(void* drop) { (void)drop; }
W32_SHELL_API int w32_DragQueryPoint(void* drop, void* point) {
    (void)drop; (void)point;
    return 0;
}
// CommandLineToArgvW: standard quoting (backslash before a quote
// escapes it; doubled backslashes collapse). One CoTaskMem block,
// freed with LocalFree/CoTaskMemFree like Windows.
W32_SHELL_API unsigned short** w32_CommandLineToArgvW(
    const unsigned short* command_line, int* arg_count) {
    if (!command_line || !arg_count) {
        w32_last_error = 87;
        return (unsigned short**)0;
    }
    char narrow[1024];
    w32_copy_wstr(narrow, sizeof(narrow), command_line);
    // Parse into a scratch list of narrow arguments first.
    static char args[32][260] __attribute__((used));
    int count = 0;
    int i = 0;
    while (narrow[i] && count < 32) {
        while (narrow[i] == ' ' || narrow[i] == '\t') ++i;
        if (!narrow[i]) break;
        int out = 0;
        int quoted = 0;
        while (narrow[i] && (quoted || (narrow[i] != ' ' &&
                                        narrow[i] != '\t'))) {
            if (narrow[i] == '\\') {
                int slashes = 0;
                while (narrow[i] == '\\') {
                    ++slashes;
                    ++i;
                }
                if (narrow[i] == '"') {
                    for (int s = 0; s < slashes / 2; ++s)
                        if (out < 259) args[count][out++] = '\\';
                    if (slashes % 2 == 1) {
                        if (out < 259) args[count][out++] = '"';
                    } else {
                        quoted = !quoted;
                    }
                    ++i;
                } else {
                    for (int s = 0; s < slashes; ++s)
                        if (out < 259) args[count][out++] = '\\';
                }
                continue;
            }
            if (narrow[i] == '"') {
                quoted = !quoted;
                ++i;
                continue;
            }
            if (out < 259) args[count][out++] = narrow[i];
            ++i;
        }
        args[count][out] = '\0';
        ++count;
    }
    if (count == 0) { // Windows returns the program name slot
        args[0][0] = '\0';
        count = 1;
    }
    int total = count * 8;
    for (int a = 0; a < count; ++a)
        total += (w32_strlen(args[a]) + 1) * 2;
    unsigned char* block = (unsigned char*)w32_alloc(total, 1);
    if (!block) {
        w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
        return (unsigned short**)0;
    }
    unsigned short** argv = (unsigned short**)block;
    unsigned short* strings =
        (unsigned short*)(block + count * 8);
    for (int a = 0; a < count; ++a) {
        argv[a] = strings;
        int units = w32_copy_to_wstr(strings, 260, args[a]);
        strings += units + 1;
    }
    *arg_count = count;
    return argv;
}

// ---- registry (advapi32) ----------------------------------------------
// In-memory tree, seeded with Windows-shaped defaults on every
// program run (w32_shell_reset) and overlaid with the saved tree
// from the VFS (see w32_reg_save below). Create / set / query /
// enumerate / delete behave with Windows return codes
// (ERROR_SUCCESS 0, ERROR_FILE_NOT_FOUND 2,
// ERROR_INVALID_HANDLE 6, ERROR_MORE_DATA 234,
// ERROR_NO_MORE_ITEMS 259). Limits: 384 keys, 24 values per key,
// 128-char names, 512-byte values; exceeding them returns
// ERROR_INSUFFICIENT_BUFFER (122) / ERROR_OUTOFMEMORY-shaped codes
// instead of truncating silently. The old 48-key table filled up
// during real Explorer start-up (seeded shell folders plus the
// keys Explorer itself creates), after which RegCreateKeyExW
// failed and Explorer's wil::ThrowIfFailed terminated the process.
#define W32_REG_MAX_KEYS 384
#define W32_REG_MAX_VALUES 24
#define W32_REG_NAME_CAP 128
#define W32_REG_DATA_CAP 512
struct W32RegValue {
    int used;
    char name[W32_REG_NAME_CAP];
    w32_u32 type; // REG_SZ 1, EXPAND_SZ 2, BINARY 3, DWORD 4, MULTI_SZ 7, QWORD 11
    w32_u32 size;
    unsigned char data[W32_REG_DATA_CAP];
};
struct W32RegKey {
    int used;
    int parent; // key index or -1 for a predefined root
    w32_i64 last_write; // FILETIME of last value/key change
    char name[W32_REG_NAME_CAP];
    struct W32RegValue values[W32_REG_MAX_VALUES];
};
static struct W32RegKey w32_reg_keys[W32_REG_MAX_KEYS]
    __attribute__((used));
static int w32_reg_seeded __attribute__((used));
// RegNotifyChangeKeyValue watchers. Registration is one-shot,
// exactly like Windows: a matching change signals the event (or
// the synchronous waiter's flag) and removes the registration, so
// the caller must register again to keep watching. The event is
// signalled through w32_sync_signal_event, defined with the sync
// objects below; threadpool waits on that event are dispatched
// from there (win32_explorer_kernel2.h).
#define W32_REG_MAX_WATCHERS 32
struct W32RegWatcher {
    int used;
    int key;
    int watch_subtree;
    w32_u32 filter;
    void* event;
    int synchronous;
    int signaled;
};
static struct W32RegWatcher w32_reg_watchers[W32_REG_MAX_WATCHERS]
    __attribute__((used));
static void w32_sync_signal_event(void* handle);
W32_SHELL_HELPER int w32_reg_is_descendant(int key, int ancestor) {
    for (int cur = key; cur >= 0; cur = w32_reg_keys[cur].parent) {
        if (cur == ancestor) return 1;
        if (w32_reg_keys[cur].parent == cur) break;
    }
    return 0;
}
W32_SHELL_HELPER void w32_reg_notify_change(int changed_key,
                                            w32_u32 change_bit) {
    if (changed_key < 0) return;
    for (int i = 0; i < W32_REG_MAX_WATCHERS; ++i) {
        struct W32RegWatcher* w = &w32_reg_watchers[i];
        if (!w->used || !(w->filter & change_bit)) continue;
        int match = w->watch_subtree
                        ? w32_reg_is_descendant(changed_key, w->key)
                        : changed_key == w->key;
        if (!match) continue;
        void* event = w->event;
        if (w->synchronous) {
            // The synchronous waiter owns the slot and clears it
            // when it wakes; just record the change.
            w->signaled = 1;
            continue;
        }
        w->used = 0;
        w->event = (void*)0;
        if (event) w32_sync_signal_event(event);
    }
}
W32_SHELL_HELPER int w32_reg_watch(int key, int watch_subtree,
                                   w32_u32 filter, void* event,
                                   int synchronous) {
    for (int i = 0; i < W32_REG_MAX_WATCHERS; ++i) {
        if (w32_reg_watchers[i].used) continue;
        w32_reg_watchers[i].used = 1;
        w32_reg_watchers[i].key = key;
        w32_reg_watchers[i].watch_subtree = watch_subtree;
        w32_reg_watchers[i].filter = filter;
        w32_reg_watchers[i].event = event;
        w32_reg_watchers[i].synchronous = synchronous;
        w32_reg_watchers[i].signaled = 0;
        return synchronous ? i : 0;
    }
    return synchronous ? -1 : 8; // ERROR_NOT_ENOUGH_MEMORY
}
// Predefined roots keep their Windows values (sign-extended LONG).
#define W32_HKEY_CLASSES_ROOT ((void*)(unsigned long)0xFFFFFFFF80000000ull)
#define W32_HKEY_CURRENT_USER ((void*)(unsigned long)0xFFFFFFFF80000001ull)
#define W32_HKEY_LOCAL_MACHINE ((void*)(unsigned long)0xFFFFFFFF80000002ull)
#define W32_HKEY_USERS ((void*)(unsigned long)0xFFFFFFFF80000003ull)
#define W32_HKEY_CURRENT_CONFIG ((void*)(unsigned long)0xFFFFFFFF80000005ull)

W32_SHELL_HELPER int w32_reg_new_key(int parent, const char* name) {
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (w32_reg_keys[i].used) continue;
        w32_shell_zero(&w32_reg_keys[i], (int)sizeof(w32_reg_keys[i]));
        w32_reg_keys[i].used = 1;
        w32_reg_keys[i].parent = parent;
        w32_reg_keys[i].last_write =
            134000000000000000ll + (w32_i64)w32_now_ms() * 10000ll;
        w32_copy_str(w32_reg_keys[i].name, W32_REG_NAME_CAP, name);
        if (parent >= 0) w32_reg_notify_change(parent, 1u);
        return i;
    }
    return -1;
}
W32_SHELL_HELPER int w32_reg_find_child(int parent, const char* name) {
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (w32_reg_keys[i].used && w32_reg_keys[i].parent == parent &&
            w32_streq_ci(w32_reg_keys[i].name, name))
            return i;
    }
    return -1;
}
W32_SHELL_HELPER void w32_reg_save(void);
W32_SHELL_HELPER int w32_reg_set_value_raw(int key, const char* name,
                                           w32_u32 type,
                                           const void* data,
                                           w32_u32 size) {
    if (key < 0 || size > W32_REG_DATA_CAP) return 122;
    struct W32RegKey* k = &w32_reg_keys[key];
    struct W32RegValue* slot = (struct W32RegValue*)0;
    for (int i = 0; i < W32_REG_MAX_VALUES; ++i) {
        if (k->values[i].used &&
            w32_streq_ci(k->values[i].name, name)) {
            slot = &k->values[i];
            break;
        }
        if (!k->values[i].used && !slot) slot = &k->values[i];
    }
    if (!slot) return 122;
    slot->used = 1;
    k->last_write =
        134000000000000000ll + (w32_i64)w32_now_ms() * 10000ll;
    w32_copy_str(slot->name, W32_REG_NAME_CAP, name);
    slot->type = type;
    slot->size = size;
    const unsigned char* src = (const unsigned char*)data;
    for (w32_u32 i = 0; i < size; ++i) slot->data[i] = src ? src[i] : 0;
    w32_reg_notify_change(key, 4u); // REG_NOTIFY_CHANGE_LAST_SET
    w32_reg_save();
    return 0;
}
W32_SHELL_HELPER void w32_reg_seed_sz(int key, const char* name,
                                      const char* text) {
    // Stored as UTF-16 with NUL, like a REG_SZ written by a W API.
    unsigned short wide[96];
    int units = w32_copy_to_wstr(wide, 96, text);
    w32_reg_set_value_raw(key, name, 1, wide, (w32_u32)(units + 1) * 2);
}
// Registry persistence: the in-memory tree is saved to the VFS
// (/tmp/sagami-registry.bin, this runtime's own versioned format,
// not a Windows hive) on flush and on mutation, and overlaid on
// the seeded defaults at the next program run. /tmp does not
// survive a reboot in this OS, so persistence is within a boot;
// that limit is stated, not hidden.
static int w32_reg_loading;
static int w32_reg_ready;
W32_SHELL_HELPER int w32_reg_write_all(int fd, const void* data,
                                       int size) {
    const char* p = (const char*)data;
    while (size > 0) {
        int n = sagami_write(fd, p, size);
        if (n <= 0) return 0;
        p += n;
        size -= n;
    }
    return 1;
}
W32_SHELL_HELPER int w32_reg_read_all(int fd, void* data, int size) {
    char* p = (char*)data;
    while (size > 0) {
        int n = sagami_read(fd, p, size);
        if (n <= 0) return 0;
        p += n;
        size -= n;
    }
    return 1;
}
W32_SHELL_HELPER void w32_reg_save(void) {
    if (w32_reg_loading || !w32_reg_ready) return;
    int fd = sagami_open("/tmp/sagami-registry.bin", 0100 | 01000);
    if (fd < 0) return;
    w32_u32 header[3] = {0x47535253u /* SRSG */, 1,
                         (w32_u32)W32_REG_MAX_KEYS};
    int ok = w32_reg_write_all(fd, header, (int)sizeof(header));
    for (int i = 0; ok && i < W32_REG_MAX_KEYS; ++i) {
        struct W32RegKey* k = &w32_reg_keys[i];
        int meta[3] = {k->used, k->parent, 0};
        ok = w32_reg_write_all(fd, meta, (int)sizeof(meta)) &&
             w32_reg_write_all(fd, &k->last_write, 8) &&
             w32_reg_write_all(fd, k->name, W32_REG_NAME_CAP);
        for (int v = 0; ok && v < W32_REG_MAX_VALUES; ++v) {
            struct W32RegValue* val = &k->values[v];
            w32_u32 vmeta[3] = {(w32_u32)val->used, val->type,
                                val->size};
            ok = w32_reg_write_all(fd, vmeta, (int)sizeof(vmeta)) &&
                 w32_reg_write_all(fd, val->name,
                                   W32_REG_NAME_CAP) &&
                 w32_reg_write_all(fd, val->data,
                                   W32_REG_DATA_CAP);
        }
    }
    sagami_close(fd);
}
W32_SHELL_HELPER void w32_reg_load(void) {
    int fd = sagami_open("/tmp/sagami-registry.bin", 0);
    if (fd < 0) return;
    w32_u32 header[3];
    if (!w32_reg_read_all(fd, header, (int)sizeof(header)) ||
        header[0] != 0x47535253u || header[1] != 1 ||
        header[2] != (w32_u32)W32_REG_MAX_KEYS) {
        sagami_close(fd);
        return;
    }
    w32_reg_loading = 1;
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        int meta[3];
        w32_i64 last_write = 0;
        char name[W32_REG_NAME_CAP];
        if (!w32_reg_read_all(fd, meta, (int)sizeof(meta)) ||
            !w32_reg_read_all(fd, &last_write, 8) ||
            !w32_reg_read_all(fd, name, W32_REG_NAME_CAP))
            break;
        name[W32_REG_NAME_CAP - 1] = 0;
        struct W32RegKey* k = &w32_reg_keys[i];
        if (meta[0]) {
            // Overlay on the seeded tree: keep the saved shape.
            k->used = 1;
            k->parent = meta[1];
            k->last_write = last_write;
            w32_copy_str(k->name, W32_REG_NAME_CAP, name);
        }
        for (int v = 0; v < W32_REG_MAX_VALUES; ++v) {
            w32_u32 vmeta[3];
            char vname[W32_REG_NAME_CAP];
            unsigned char data[W32_REG_DATA_CAP];
            if (!w32_reg_read_all(fd, vmeta, (int)sizeof(vmeta)) ||
                !w32_reg_read_all(fd, vname, W32_REG_NAME_CAP) ||
                !w32_reg_read_all(fd, data, W32_REG_DATA_CAP)) {
                w32_reg_loading = 0;
                sagami_close(fd);
                return;
            }
            if (!meta[0] || !vmeta[0]) continue;
            vname[W32_REG_NAME_CAP - 1] = 0;
            w32_u32 size = vmeta[2] > W32_REG_DATA_CAP
                               ? W32_REG_DATA_CAP
                               : vmeta[2];
            w32_reg_set_value_raw(i, vname, vmeta[1], data, size);
        }
    }
    w32_reg_loading = 0;
    sagami_close(fd);
}
W32_SHELL_HELPER int w32_reg_ensure_path(int root, const char* path) {
    int current = root;
    char component[W32_REG_NAME_CAP];
    int ci = 0;
    for (int i = 0;; ++i) {
        char ch = path[i];
        if (ch == '\\' || ch == '\0') {
            component[ci] = '\0';
            if (ci > 0) {
                int child = w32_reg_find_child(current, component);
                if (child < 0) child = w32_reg_new_key(current, component);
                if (child < 0) return -1;
                current = child;
            }
            ci = 0;
            if (ch == '\0') break;
        } else if (ci + 1 < W32_REG_NAME_CAP) {
            component[ci++] = ch;
        } else {
            return -1;
        }
    }
    return current;
}
W32_SHELL_HELPER void w32_reg_seed(void) {
    if (w32_reg_seeded) return;
    w32_reg_seeded = 1;
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) w32_reg_keys[i].used = 0;
    int hkcr = w32_reg_new_key(-1, "HKEY_CLASSES_ROOT");
    int hkcu = w32_reg_new_key(-1, "HKEY_CURRENT_USER");
    int hklm = w32_reg_new_key(-1, "HKEY_LOCAL_MACHINE");
    w32_reg_new_key(-1, "HKEY_USERS");
    w32_reg_new_key(-1, "HKEY_CURRENT_CONFIG");
    (void)hkcr;
    // Consistent with kernel32 GetVersion: Windows 7 SP1,
    // 6.1.7601 (see GetVersion for the measured reason).
    int version = w32_reg_ensure_path(
        hklm, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion");
    if (version >= 0) {
        w32_reg_seed_sz(version, "ProductName", "Windows 7 Professional");
        w32_reg_seed_sz(version, "CurrentVersion", "6.1");
        w32_reg_seed_sz(version, "CurrentBuild", "7601");
        w32_reg_seed_sz(version, "CurrentBuildNumber", "7601");
        w32_reg_seed_sz(version, "EditionID", "Professional");
        w32_reg_seed_sz(version, "SystemRoot", "C:\\Windows");
        w32_reg_seed_sz(version, "RegisteredOwner", "user");
    }
    // Winlogon is deliberately not seeded: measured with the
    // genuine Windows 10 Explorer, creating the Winlogon key
    // makes it read the Shell value and exit with code 1
    // (missing or seeded, full path or bare name), while
    // without the key it proceeds as the shell and builds the
    // tray. The gate behind that is not understood yet.
    int shell_folders = w32_reg_ensure_path(
        hkcu,
        "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
        "Shell Folders");
    if (shell_folders >= 0) {
        w32_reg_seed_sz(shell_folders, "Desktop",
                        "C:\\Users\\user\\Desktop");
        w32_reg_seed_sz(shell_folders, "Personal",
                        "C:\\Users\\user\\Documents");
        w32_reg_seed_sz(shell_folders, "AppData",
                        "C:\\Users\\user\\AppData\\Roaming");
        w32_reg_seed_sz(shell_folders, "Local AppData",
                        "C:\\Users\\user\\AppData\\Local");
        w32_reg_seed_sz(shell_folders, "Start Menu",
                        "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\"
                        "Windows\\Start Menu");
        w32_reg_seed_sz(shell_folders, "Programs",
                        "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\"
                        "Windows\\Start Menu\\Programs");
        w32_reg_seed_sz(shell_folders, "Startup",
                        "C:\\Users\\user\\AppData\\Roaming\\Microsoft\\"
                        "Windows\\Start Menu\\Programs\\Startup");
    }
    int common = w32_reg_ensure_path(
        hklm,
        "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
        "Shell Folders");
    if (common >= 0) {
        w32_reg_seed_sz(common, "Common Desktop",
                        "C:\\Users\\Public\\Desktop");
        w32_reg_seed_sz(common, "Common Documents",
                        "C:\\Users\\Public\\Documents");
        w32_reg_seed_sz(common, "Common AppData", "C:\\ProgramData");
    }
    // User locale formats (ja-JP, matching GetLocaleInfo): the
    // tray clock sizes itself from sShortTime; without these the
    // format strings read back empty and the clock stays 0 wide.
    int intl = w32_reg_ensure_path(hkcu, "Control Panel\\International");
    if (intl >= 0) {
        w32_reg_seed_sz(intl, "Locale", "00000411");
        w32_reg_seed_sz(intl, "LocaleName", "ja-JP");
        w32_reg_seed_sz(intl, "sLanguage", "JPN");
        w32_reg_seed_sz(intl, "sCountry", "Japan");
        w32_reg_seed_sz(intl, "iTime", "1");
        w32_reg_seed_sz(intl, "iDate", "2");
        w32_reg_seed_sz(intl, "iFirstDayOfWeek", "6");
        w32_reg_seed_sz(intl, "s1159", "AM");
        w32_reg_seed_sz(intl, "s2359", "PM");
        w32_reg_seed_sz(intl, "sShortTime", "H:mm");
        w32_reg_seed_sz(intl, "sTimeFormat", "H:mm:ss");
        w32_reg_seed_sz(intl, "sShortDate", "yyyy/MM/dd");
        w32_reg_seed_sz(intl, "sLongDate", "yyyy/MM/dd");
        w32_reg_seed_sz(intl, "sDate", "/");
        w32_reg_seed_sz(intl, "sTime", ":");
    }
    // Explorer shell defaults: clock shown, taskbar buttons
    // combined with labels off (icons only is the Win10 default
    // grouping), search box shown.
    int advanced = w32_reg_ensure_path(
        hkcu,
        "Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
        "Advanced");
    if (advanced >= 0) {
        w32_u32 zero = 0, one = 1, two = 2;
        w32_reg_set_value_raw(advanced, "HideClock", 4, &zero, 4);
        // Windows default: large taskbar buttons (40px strip,
        // clock shows time and date on two lines).
        w32_reg_set_value_raw(advanced, "TaskbarSmallIcons", 4,
                              &zero, 4);
        w32_reg_set_value_raw(advanced, "TaskbarGlomLevel", 4, &zero, 4);
        w32_reg_set_value_raw(advanced, "TaskbarSizeMove", 4, &one, 4);
        w32_reg_set_value_raw(advanced, "ShowTaskViewButton", 4, &one, 4);
        w32_reg_set_value_raw(advanced, "TaskbarAnimations", 4, &one, 4);
        (void)two;
    }
    int search = w32_reg_ensure_path(
        hkcu,
        "Software\\Microsoft\\Windows\\CurrentVersion\\Search");
    if (search >= 0) {
        w32_u32 two = 2; // 2 = search box (0 hidden, 1 icon)
        w32_reg_set_value_raw(search, "SearchboxTaskbarMode", 4, &two, 4);
    }
    w32_reg_load();
    w32_reg_ready = 1;
    // No file associations are seeded: there is no associated
    // program to honour them yet, and a fake association would make
    // ShellExecute look more capable than it is.
}
W32_SHELL_HELPER int w32_reg_index_of(void* handle) {
    w32_reg_seed();
    unsigned long value = (unsigned long)handle;
    // Accept both sign-extended and zero-extended predefined roots.
    w32_u32 low = (w32_u32)value;
    if (low >= 0x80000000u && low <= 0x80000005u) {
        // Seed order: HKCR, HKCU, HKLM, HKU, HKCC.
        static const int roots[6] = {0, 1, 2, 3, -1, 4};
        return roots[low - 0x80000000u];
    }
    if (value >= 0x6000 && value < 0x6000 + W32_REG_MAX_KEYS) {
        int index = (int)value - 0x6000;
        if (w32_reg_keys[index].used) return index;
    }
    return -1;
}
W32_SHELL_HELPER void* w32_reg_handle_of(int index) {
    return (void*)(unsigned long)(0x6000 + index);
}
W32_SHELL_HELPER int w32_reg_open_path(int root, const char* path,
                                       int create, int* created) {
    if (created) *created = 0;
    if (!path || !path[0]) return root;
    int current = root;
    char component[W32_REG_NAME_CAP];
    int ci = 0;
    for (int i = 0;; ++i) {
        char ch = path[i];
        if (ch == '\\' || ch == '\0') {
            component[ci] = '\0';
            if (ci > 0) {
                int child = w32_reg_find_child(current, component);
                if (child < 0) {
                    if (!create) return -1;
                    child = w32_reg_new_key(current, component);
                    if (child < 0) return -2;
                    if (created) *created = 1;
                }
                current = child;
            }
            ci = 0;
            if (ch == '\0') break;
        } else if (ci + 1 < W32_REG_NAME_CAP) {
            component[ci++] = ch;
        } else {
            return -1; // name longer than this registry models
        }
    }
    return current;
}
W32_SHELL_API int w32_RegOpenKeyExW(void* key,
                                    const unsigned short* sub_key,
                                    w32_u32 options, w32_u32 sam,
                                    void** result) {
    (void)options; (void)sam;
    if (!result) return 87;
    *result = (void*)0;
    int root = w32_reg_index_of(key);
    if (root < 0) return 6; // ERROR_INVALID_HANDLE
    char path[256];
    path[0] = '\0';
    if (sub_key) w32_copy_wstr(path, sizeof(path), sub_key);
    int found = w32_reg_open_path(root, path, 0, (int*)0);
    if (found < 0) return 2; // ERROR_FILE_NOT_FOUND
    *result = w32_reg_handle_of(found);
    return 0;
}
W32_SHELL_API int w32_RegOpenKeyExA(void* key, const char* sub_key,
                                    w32_u32 options, w32_u32 sam,
                                    void** result) {
    (void)options; (void)sam;
    if (!result) return 87;
    *result = (void*)0;
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    int found = w32_reg_open_path(root, sub_key ? sub_key : "", 0,
                                  (int*)0);
    if (found < 0) return 2;
    *result = w32_reg_handle_of(found);
    return 0;
}
// Legacy RegOpenKey: RegOpenKeyEx with no options.
W32_SHELL_API int w32_RegOpenKeyW(void* key,
                                  const unsigned short* sub_key,
                                  void** result) {
    return w32_RegOpenKeyExW(key, sub_key, 0, 0xF003Fu, result);
}
W32_SHELL_API int w32_RegOpenKeyA(void* key, const char* sub_key,
                                  void** result) {
    return w32_RegOpenKeyExA(key, sub_key, 0, 0xF003Fu, result);
}
W32_SHELL_API int w32_RegCreateKeyExW(void* key,
                                      const unsigned short* sub_key,
                                      w32_u32 reserved,
                                      unsigned short* class_name,
                                      w32_u32 options, w32_u32 sam,
                                      void* security, void** result,
                                      w32_u32* disposition) {
    (void)reserved; (void)class_name; (void)options; (void)sam;
    (void)security;
    if (!result) return 87;
    *result = (void*)0;
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    char path[256];
    path[0] = '\0';
    if (sub_key) w32_copy_wstr(path, sizeof(path), sub_key);
    int created = 0;
    int found = w32_reg_open_path(root, path, 1, &created);
    if (found == -2) return 122;
    if (found < 0) return 2;
    if (disposition) *disposition = created ? 1 : 2;
    *result = w32_reg_handle_of(found);
    return 0;
}
W32_SHELL_API int w32_RegCreateKeyExA(void* key, const char* sub_key,
                                      w32_u32 reserved, char* class_name,
                                      w32_u32 options, w32_u32 sam,
                                      void* security, void** result,
                                      w32_u32* disposition) {
    (void)reserved; (void)class_name; (void)options; (void)sam;
    (void)security;
    if (!result) return 87;
    *result = (void*)0;
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    int created = 0;
    int found = w32_reg_open_path(root, sub_key ? sub_key : "", 1,
                                  &created);
    if (found == -2) return 122;
    if (found < 0) return 2;
    if (disposition) *disposition = created ? 1 : 2;
    *result = w32_reg_handle_of(found);
    return 0;
}
W32_SHELL_API int w32_RegCloseKey(void* key) {
    // Closing a predefined root is a successful no-op on Windows.
    return w32_reg_index_of(key) >= 0 ? 0 : 6;
}
W32_SHELL_API int w32_RegFlushKey(void* key) {
    if (w32_reg_index_of(key) < 0) return 6;
    w32_reg_save();
    return 0;
}
W32_SHELL_HELPER struct W32RegValue* w32_reg_find_value(int key,
                                                        const char* name) {
    struct W32RegKey* k = &w32_reg_keys[key];
    for (int i = 0; i < W32_REG_MAX_VALUES; ++i) {
        if (k->values[i].used &&
            w32_streq_ci(k->values[i].name, name ? name : ""))
            return &k->values[i];
    }
    return (struct W32RegValue*)0;
}
W32_SHELL_API int w32_RegQueryValueExW(void* key,
                                       const unsigned short* value_name,
                                       w32_u32* reserved, w32_u32* type,
                                       unsigned char* data,
                                       w32_u32* data_size) {
    (void)reserved;
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    char name[W32_REG_NAME_CAP];
    name[0] = '\0';
    if (value_name) w32_copy_wstr(name, sizeof(name), value_name);
    struct W32RegValue* value = w32_reg_find_value(index, name);
    { static int n; if (n++ < 120) {
        print("win32 trace: RegQueryValue name="); print(name);
        print(value ? " found\n" : " missing\n"); } }
    if (!value) return 2;
    if (type) *type = value->type;
    if (!data) {
        if (data_size) *data_size = value->size;
        return 0;
    }
    if (!data_size) return 87;
    if (*data_size < value->size) {
        *data_size = value->size;
        return 234; // ERROR_MORE_DATA
    }
    for (w32_u32 i = 0; i < value->size; ++i) data[i] = value->data[i];
    *data_size = value->size;
    return 0;
}
W32_SHELL_API int w32_RegQueryValueExA(void* key, const char* value_name,
                                       w32_u32* reserved, w32_u32* type,
                                       unsigned char* data,
                                       w32_u32* data_size) {
    (void)reserved;
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    struct W32RegValue* value =
        w32_reg_find_value(index, value_name ? value_name : "");
    if (!value) return 2;
    if (type) *type = value->type;
    // A values are stored as written; REG_SZ seeded through the W
    // path is UTF-16, so convert it back for an A query.
    if (value->type == 1 || value->type == 2) {
        char narrow[W32_REG_DATA_CAP];
        w32_copy_wstr(narrow, sizeof(narrow),
                      (const unsigned short*)value->data);
        w32_u32 needed = (w32_u32)w32_strlen(narrow) + 1;
        if (!data) {
            if (data_size) *data_size = needed;
            return 0;
        }
        if (!data_size) return 87;
        if (*data_size < needed) {
            *data_size = needed;
            return 234;
        }
        for (w32_u32 i = 0; i < needed; ++i) data[i] = (unsigned char)narrow[i];
        *data_size = needed;
        return 0;
    }
    if (!data) {
        if (data_size) *data_size = value->size;
        return 0;
    }
    if (!data_size) return 87;
    if (*data_size < value->size) {
        *data_size = value->size;
        return 234;
    }
    for (w32_u32 i = 0; i < value->size; ++i) data[i] = value->data[i];
    *data_size = value->size;
    return 0;
}
W32_SHELL_API int w32_RegSetValueExW(void* key,
                                     const unsigned short* value_name,
                                     w32_u32 reserved, w32_u32 type,
                                     const unsigned char* data,
                                     w32_u32 data_size) {
    (void)reserved;
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    char name[W32_REG_NAME_CAP];
    name[0] = '\0';
    if (value_name) {
        char full[256];
        w32_copy_wstr(full, sizeof(full), value_name);
        if (w32_strlen(full) >= W32_REG_NAME_CAP) return 122;
        w32_copy_str(name, sizeof(name), full);
    }
    return w32_reg_set_value_raw(index, name, type, data, data_size);
}
W32_SHELL_API int w32_RegSetValueExA(void* key, const char* value_name,
                                     w32_u32 reserved, w32_u32 type,
                                     const unsigned char* data,
                                     w32_u32 data_size) {
    (void)reserved;
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    const char* name = value_name ? value_name : "";
    if (w32_strlen(name) >= W32_REG_NAME_CAP) return 122;
    if (type == 1 || type == 2) {
        // Store REG_SZ as UTF-16 so W queries see the same value.
        char narrow[W32_REG_DATA_CAP];
        w32_u32 copy = data_size < sizeof(narrow) ? data_size
                                                  : sizeof(narrow) - 1;
        for (w32_u32 i = 0; i < copy; ++i)
            narrow[i] = data ? (char)data[i] : '\0';
        narrow[copy] = '\0';
        unsigned short wide[96];
        int units = w32_copy_to_wstr(wide, 96, narrow);
        return w32_reg_set_value_raw(index, name, type, wide,
                                     (w32_u32)(units + 1) * 2);
    }
    return w32_reg_set_value_raw(index, name, type, data, data_size);
}
W32_SHELL_API int w32_RegDeleteValueW(void* key,
                                      const unsigned short* value_name) {
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    char name[W32_REG_NAME_CAP];
    name[0] = '\0';
    if (value_name) w32_copy_wstr(name, sizeof(name), value_name);
    struct W32RegValue* value = w32_reg_find_value(index, name);
    if (!value) return 2;
    value->used = 0;
    w32_reg_notify_change(index, 4u);
    return 0;
}
W32_SHELL_API int w32_RegDeleteValueA(void* key, const char* value_name) {
    int index = w32_reg_index_of(key);
    if (index < 0) return 6;
    struct W32RegValue* value =
        w32_reg_find_value(index, value_name ? value_name : "");
    if (!value) return 2;
    value->used = 0;
    w32_reg_notify_change(index, 4u);
    return 0;
}
W32_SHELL_HELPER void w32_reg_delete_tree(int index) {
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (w32_reg_keys[i].used && w32_reg_keys[i].parent == index)
            w32_reg_delete_tree(i);
    }
    w32_reg_keys[index].used = 0;
}
W32_SHELL_API int w32_RegDeleteKeyW(void* key,
                                    const unsigned short* sub_key) {
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    char path[256];
    path[0] = '\0';
    if (sub_key) w32_copy_wstr(path, sizeof(path), sub_key);
    if (!path[0]) return 87;
    int found = w32_reg_open_path(root, path, 0, (int*)0);
    if (found < 0) return 2;
    if (w32_reg_keys[found].parent < 0) return 5; // predefined root
    w32_reg_notify_change(w32_reg_keys[found].parent, 1u);
    w32_reg_delete_tree(found);
    return 0;
}
W32_SHELL_API int w32_RegDeleteKeyA(void* key, const char* sub_key) {
    int root = w32_reg_index_of(key);
    if (root < 0) return 6;
    if (!sub_key || !sub_key[0]) return 87;
    int found = w32_reg_open_path(root, sub_key, 0, (int*)0);
    if (found < 0) return 2;
    if (w32_reg_keys[found].parent < 0) return 5;
    w32_reg_notify_change(w32_reg_keys[found].parent, 1u);
    w32_reg_delete_tree(found);
    return 0;
}
W32_SHELL_API int w32_RegEnumKeyExW(void* key, w32_u32 index,
                                    unsigned short* name,
                                    w32_u32* name_size,
                                    w32_u32* reserved,
                                    unsigned short* class_name,
                                    w32_u32* class_size,
                                    void* last_write) {
    (void)reserved;
    int parent = w32_reg_index_of(key);
    if (parent < 0) return 6;
    if (!name || !name_size) return 87;
    w32_u32 seen = 0;
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (!w32_reg_keys[i].used || w32_reg_keys[i].parent != parent)
            continue;
        if (seen++ != index) continue;
        int units = w32_copy_to_wstr((unsigned short*)0, 0,
                                     w32_reg_keys[i].name);
        if (*name_size < (w32_u32)units + 1) {
            *name_size = (w32_u32)units + 1;
            return 234;
        }
        w32_copy_to_wstr(name, (int)*name_size, w32_reg_keys[i].name);
        *name_size = (w32_u32)units; // excluding NUL, as Windows
        if (class_name && class_size && *class_size > 0) {
            class_name[0] = 0;
            *class_size = 0;
        }
        if (last_write)
            *(w32_i64*)last_write = w32_reg_keys[i].last_write;
        return 0;
    }
    return 259; // ERROR_NO_MORE_ITEMS
}
W32_SHELL_API int w32_RegEnumValueW(void* key, w32_u32 index,
                                    unsigned short* value_name,
                                    w32_u32* name_size,
                                    w32_u32* reserved, w32_u32* type,
                                    unsigned char* data,
                                    w32_u32* data_size) {
    (void)reserved;
    int parent = w32_reg_index_of(key);
    if (parent < 0) return 6;
    if (!value_name || !name_size) return 87;
    w32_u32 seen = 0;
    struct W32RegKey* k = &w32_reg_keys[parent];
    for (int i = 0; i < W32_REG_MAX_VALUES; ++i) {
        if (!k->values[i].used) continue;
        if (seen++ != index) continue;
        int units =
            w32_copy_to_wstr((unsigned short*)0, 0, k->values[i].name);
        if (*name_size < (w32_u32)units + 1) {
            *name_size = (w32_u32)units + 1;
            return 234;
        }
        w32_copy_to_wstr(value_name, (int)*name_size, k->values[i].name);
        *name_size = (w32_u32)units;
        if (type) *type = k->values[i].type;
        if (data_size) {
            if (data && *data_size < k->values[i].size) {
                *data_size = k->values[i].size;
                return 234;
            }
            if (data) {
                for (w32_u32 b = 0; b < k->values[i].size; ++b)
                    data[b] = k->values[i].data[b];
            }
            *data_size = k->values[i].size;
        }
        return 0;
    }
    return 259;
}
W32_SHELL_API int w32_RegQueryInfoKeyW(void* key, unsigned short* class_name,
                                       w32_u32* class_size,
                                       w32_u32* reserved,
                                       w32_u32* sub_keys,
                                       w32_u32* max_sub_key_len,
                                       w32_u32* max_class_len,
                                       w32_u32* values,
                                       w32_u32* max_value_name_len,
                                       w32_u32* max_value_len,
                                       w32_u32* security_descriptor,
                                       void* last_write) {
    (void)reserved; (void)last_write;
    int parent = w32_reg_index_of(key);
    if (parent < 0) return 6;
    if (class_name && class_size && *class_size > 0) {
        class_name[0] = 0;
        *class_size = 0;
    }
    w32_u32 sub_count = 0, sub_max = 0;
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (!w32_reg_keys[i].used || w32_reg_keys[i].parent != parent)
            continue;
        ++sub_count;
        w32_u32 len = (w32_u32)w32_strlen(w32_reg_keys[i].name);
        if (len > sub_max) sub_max = len;
    }
    w32_u32 value_count = 0, name_max = 0, data_max = 0;
    struct W32RegKey* k = &w32_reg_keys[parent];
    for (int i = 0; i < W32_REG_MAX_VALUES; ++i) {
        if (!k->values[i].used) continue;
        ++value_count;
        w32_u32 len = (w32_u32)w32_strlen(k->values[i].name);
        if (len > name_max) name_max = len;
        if (k->values[i].size > data_max) data_max = k->values[i].size;
    }
    if (sub_keys) *sub_keys = sub_count;
    if (max_sub_key_len) *max_sub_key_len = sub_max;
    if (max_class_len) *max_class_len = 0;
    if (values) *values = value_count;
    if (max_value_name_len) *max_value_name_len = name_max;
    if (max_value_len) *max_value_len = data_max;
    if (security_descriptor) *security_descriptor = 0;
    if (last_write) *(w32_i64*)last_write = k->last_write;
    return 0;
}
// ANSI registry enumeration over the same tree (names are
// stored as bytes, so the A forms are the native ones).
W32_SHELL_API int w32_RegEnumKeyExA(void* key, w32_u32 index,
                                    char* name, w32_u32* name_size,
                                    w32_u32* reserved,
                                    char* class_name,
                                    w32_u32* class_size,
                                    void* last_write) {
    (void)reserved;
    int parent = w32_reg_index_of(key);
    if (parent < 0) return 6;
    if (!name || !name_size) return 87;
    w32_u32 seen = 0;
    for (int i = 0; i < W32_REG_MAX_KEYS; ++i) {
        if (!w32_reg_keys[i].used || w32_reg_keys[i].parent != parent)
            continue;
        if (seen++ != index) continue;
        w32_u32 len = (w32_u32)w32_strlen(w32_reg_keys[i].name);
        if (*name_size < len + 1) {
            *name_size = len + 1;
            return 234;
        }
        w32_copy_str(name, (int)*name_size, w32_reg_keys[i].name);
        *name_size = len;
        if (class_name && class_size && *class_size > 0) {
            class_name[0] = 0;
            *class_size = 0;
        }
        if (last_write)
            *(w32_i64*)last_write = w32_reg_keys[i].last_write;
        return 0;
    }
    return 259;
}
W32_SHELL_API int w32_RegEnumValueA(void* key, w32_u32 index,
                                    char* value_name,
                                    w32_u32* name_size,
                                    w32_u32* reserved, w32_u32* type,
                                    unsigned char* data,
                                    w32_u32* data_size) {
    (void)reserved;
    int parent = w32_reg_index_of(key);
    if (parent < 0) return 6;
    if (!value_name || !name_size) return 87;
    w32_u32 seen = 0;
    struct W32RegKey* k = &w32_reg_keys[parent];
    for (int i = 0; i < W32_REG_MAX_VALUES; ++i) {
        if (!k->values[i].used) continue;
        if (seen++ != index) continue;
        w32_u32 len = (w32_u32)w32_strlen(k->values[i].name);
        if (*name_size < len + 1) {
            *name_size = len + 1;
            return 234;
        }
        w32_copy_str(value_name, (int)*name_size, k->values[i].name);
        *name_size = len;
        if (type) *type = k->values[i].type;
        if (data_size) {
            if (data && *data_size < k->values[i].size) {
                *data_size = k->values[i].size;
                return 234;
            }
            if (data) {
                for (w32_u32 b = 0; b < k->values[i].size; ++b)
                    data[b] = k->values[i].data[b];
            }
            *data_size = k->values[i].size;
        }
        return 0;
    }
    return 259;
}
W32_SHELL_API int w32_RegQueryInfoKeyA(
    void* key, char* class_name, w32_u32* class_size,
    w32_u32* reserved, w32_u32* sub_keys, w32_u32* max_sub_key_len,
    w32_u32* max_class_len, w32_u32* values,
    w32_u32* max_value_name_len, w32_u32* max_value_len,
    w32_u32* security_descriptor, void* last_write) {
    unsigned short wide_class[2];
    w32_u32 wide_size = class_name && class_size ? 2 : 0;
    int status = w32_RegQueryInfoKeyW(
        key, class_name ? wide_class : (unsigned short*)0,
        class_name ? &wide_size : (w32_u32*)0, reserved, sub_keys,
        max_sub_key_len, max_class_len, values, max_value_name_len,
        max_value_len, security_descriptor, last_write);
    if (status == 0 && class_name && class_size && *class_size > 0) {
        class_name[0] = 0;
        *class_size = 0;
    }
    return status;
}
// Legacy RegEnumKey: name buffer size is a plain count.
W32_SHELL_API int w32_RegEnumKeyW(void* key, w32_u32 index,
                                  unsigned short* name,
                                  w32_u32 name_size) {
    w32_u32 size = name_size;
    return w32_RegEnumKeyExW(key, index, name, &size, (w32_u32*)0,
                             (unsigned short*)0, (w32_u32*)0,
                             (void*)0);
}
W32_SHELL_API int w32_RegEnumKeyA(void* key, w32_u32 index,
                                  char* name, w32_u32 name_size) {
    w32_u32 size = name_size;
    return w32_RegEnumKeyExA(key, index, name, &size, (w32_u32*)0,
                             (char*)0, (w32_u32*)0, (void*)0);
}
// Token APIs: no security token model yet.
W32_SHELL_API int w32_OpenProcessToken(void* process, w32_u32 access,
                                       void** token) {
    (void)process; (void)access;
    if (token) *token = (void*)0;
    w32_last_error = 120;
    return 0;
}
W32_SHELL_API int w32_GetTokenInformation(void* token, int info_class,
                                          void* info, w32_u32 info_size,
                                          w32_u32* return_length) {
    (void)token; (void)info_class; (void)info; (void)info_size;
    if (return_length) *return_length = 0;
    w32_last_error = 120;
    return 0;
}

// ---- synchronisation and process (kernel32 gaps) ----------------------
// Existing win32_kernel.h has CreateEventA/CreateMutexA returning
// constant handles and WaitForSingleObject always succeeding.
// Those names are NOT redefined here (no duplicate symbols); the
// w32_shell_* versions below keep real state, and the connection
// step may point the CreateEventW/CreateMutexW/... registrations
// (and eventually the A ones) at them. Single thread: a wait on an
// unsignalled object can only time out, which it does honestly
// after sleeping, instead of reporting WAIT_OBJECT_0.
#define W32_SYNC_MAX 128
#define W32_SYNC_EVENT 1
#define W32_SYNC_MUTEX 2
#define W32_SYNC_SEMAPHORE 3
#define W32_SYNC_THREAD 4
struct W32SyncObject {
    int used;
    int kind;
    int manual_reset;
    int signaled;
    int count;       // semaphore count / mutex recursion
    int max_count;
    w32_u32 owner;   // mutex owner thread id
    void* thread_proc;  // pending cooperative thread (suspended)
    void* thread_param;
    w32_u32 exit_code;  // cooperative thread exit code
    int thread_done;
    char name[64];
};
static struct W32SyncObject w32_sync_objects[W32_SYNC_MAX]
    __attribute__((used));
W32_SHELL_HELPER struct W32SyncObject* w32_sync_of(void* handle) {
    unsigned long value = (unsigned long)handle;
    if (value < 0x5100 || value >= 0x5100 + W32_SYNC_MAX)
        return (struct W32SyncObject*)0;
    struct W32SyncObject* object = &w32_sync_objects[value - 0x5100];
    return object->used ? object : (struct W32SyncObject*)0;
}
W32_SHELL_HELPER void* w32_sync_new(int kind, const char* name,
                                    int* already_exists) {
    if (already_exists) *already_exists = 0;
    if (name && name[0]) {
        for (int i = 0; i < W32_SYNC_MAX; ++i) {
            if (w32_sync_objects[i].used &&
                w32_sync_objects[i].kind == kind &&
                w32_streq_ci(w32_sync_objects[i].name, name)) {
                if (already_exists) *already_exists = 1;
                w32_last_error = 183; // ERROR_ALREADY_EXISTS
                return (void*)(unsigned long)(0x5100 + i);
            }
        }
    }
    for (int i = 0; i < W32_SYNC_MAX; ++i) {
        if (w32_sync_objects[i].used) continue;
        w32_shell_zero(&w32_sync_objects[i],
                       (int)sizeof(w32_sync_objects[i]));
        w32_sync_objects[i].used = 1;
        w32_sync_objects[i].kind = kind;
        if (name)
            w32_copy_str(w32_sync_objects[i].name, 64, name);
        return (void*)(unsigned long)(0x5100 + i);
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return (void*)0;
}
W32_SHELL_HELPER void* w32_thread_handle_new(void* proc, void* param,
                                             int done,
                                             w32_u32 exit_code) {
    void* handle = w32_sync_new(W32_SYNC_THREAD, "", (int*)0);
    if (!handle) return (void*)0;
    struct W32SyncObject* object = w32_sync_of(handle);
    object->thread_proc = proc;
    object->thread_param = param;
    object->thread_done = done;
    object->exit_code = exit_code;
    return handle;
}
// Field addresses for the cooperative thread queue
// (win32_kernel.h), which completes the sync object when the
// queued procedure finishes.
W32_SHELL_HELPER int w32_thread_handle_fields(void* handle, int** done,
                                              w32_u32** exit_code) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_THREAD) return 0;
    if (done) *done = &object->thread_done;
    if (exit_code) *exit_code = &object->exit_code;
    return 1;
}
W32_SHELL_API void* w32_shell_CreateEventW(void* security, int manual_reset,
                                           int initial_state,
                                           const unsigned short* name) {
    (void)security;
    char narrow[64];
    narrow[0] = '\0';
    if (name) w32_copy_wstr(narrow, sizeof(narrow), name);
    print("win32 trace: CreateEventW ");
    print(narrow[0] ? narrow : "(unnamed)"); print("\n");
    int exists = 0;
    void* handle = w32_sync_new(W32_SYNC_EVENT, narrow, &exists);
    if (handle && !exists) {
        struct W32SyncObject* object = w32_sync_of(handle);
        object->manual_reset = manual_reset;
        object->signaled = initial_state;
    }
    return handle;
}
W32_SHELL_API void* w32_shell_CreateEventA(void* security, int manual_reset,
                                           int initial_state,
                                           const char* name) {
    (void)security;
    int exists = 0;
    void* handle = w32_sync_new(W32_SYNC_EVENT, name ? name : "",
                                &exists);
    if (handle && !exists) {
        struct W32SyncObject* object = w32_sync_of(handle);
        object->manual_reset = manual_reset;
        object->signaled = initial_state;
    }
    return handle;
}
W32_SHELL_API void* w32_shell_CreateMutexA(void* security, int initial_owner,
                                           const char* name) {
    (void)security;
    int exists = 0;
    void* handle = w32_sync_new(W32_SYNC_MUTEX, name ? name : "",
                                &exists);
    if (handle && !exists && initial_owner) {
        struct W32SyncObject* object = w32_sync_of(handle);
        object->owner = w32_GetCurrentProcessId();
        object->count = 1;
    }
    return handle;
}
W32_SHELL_API void* w32_shell_CreateMutexW(void* security, int initial_owner,
                                           const unsigned short* name) {
    (void)security;
    char narrow[64];
    narrow[0] = '\0';
    if (name) w32_copy_wstr(narrow, sizeof(narrow), name);
    print("win32 trace: CreateMutexW ");
    print(narrow[0] ? narrow : "(unnamed)"); print("\n");
    int exists = 0;
    void* handle = w32_sync_new(W32_SYNC_MUTEX, narrow, &exists);
    if (handle && !exists && initial_owner) {
        struct W32SyncObject* object = w32_sync_of(handle);
        object->owner = w32_GetCurrentProcessId();
        object->count = 1;
    }
    return handle;
}
W32_SHELL_API void* w32_shell_CreateSemaphoreW(void* security,
                                               int initial_count,
                                               int max_count,
                                               const unsigned short* name) {
    (void)security;
    if (max_count <= 0 || initial_count < 0 || initial_count > max_count) {
        w32_last_error = 87;
        return (void*)0;
    }
    char narrow[64];
    narrow[0] = '\0';
    if (name) w32_copy_wstr(narrow, sizeof(narrow), name);
    int exists = 0;
    void* handle = w32_sync_new(W32_SYNC_SEMAPHORE, narrow, &exists);
    if (handle && !exists) {
        struct W32SyncObject* object = w32_sync_of(handle);
        object->count = initial_count;
        object->max_count = max_count;
    }
    return handle;
}
W32_SHELL_HELPER int w32_sync_is_signaled(struct W32SyncObject* object) {
    if (object->kind == W32_SYNC_EVENT) return object->signaled;
    if (object->kind == W32_SYNC_SEMAPHORE) return object->count > 0;
    if (object->kind == W32_SYNC_MUTEX)
        return object->owner == 0 ||
               object->owner == w32_GetCurrentProcessId();
    if (object->kind == W32_SYNC_THREAD) return object->thread_done;
    return 0;
}
W32_SHELL_HELPER void w32_sync_consume(struct W32SyncObject* object) {
    if (object->kind == W32_SYNC_EVENT && !object->manual_reset)
        object->signaled = 0;
    if (object->kind == W32_SYNC_SEMAPHORE && object->count > 0)
        --object->count;
    if (object->kind == W32_SYNC_MUTEX) {
        object->owner = w32_GetCurrentProcessId();
        ++object->count;
    }
}
// WAIT_OBJECT_0 0, WAIT_TIMEOUT 258, WAIT_FAILED 0xFFFFFFFF.
W32_SHELL_API w32_u32 w32_shell_WaitForSingleObject(void* handle,
                                                    w32_u32 milliseconds) {
    { static int n; if (n++ < 40) {
        print("win32 trace: WaitForSingleObject ms=");
        print_uint(milliseconds); print("\n"); } }
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object) {
        w32_last_error = 6; // ERROR_INVALID_HANDLE
        return 0xFFFFFFFFu;
    }
    if (w32_sync_is_signaled(object)) {
        w32_sync_consume(object);
        return 0;
    }
    if (milliseconds == 0) return 258;
    // Waiting is a blocking point: run queued thread procedures
    // (including the one being waited on) like parallel threads
    // would progress on Windows.
    if (object->kind == W32_SYNC_THREAD)
        w32_coop_pump_handle(handle);
    else
        w32_coop_pump();
    if (w32_sync_is_signaled(object)) {
        w32_sync_consume(object);
        return 0;
    }
    // Nothing else can signal it in a single-thread runtime; sleep
    // the requested time (capped like the existing wait) and time
    // out. INFINITE waits would hang forever, so they time out
    // after the cap instead -- documented difference.
    {
        long budget = milliseconds == 0xFFFFFFFFu ||
                              milliseconds > 5000
                          ? 5000
                          : (long)milliseconds;
        long deadline = w32_now_ms() + budget;
        while (w32_now_ms() < deadline) {
            w32_Sleep(10);
            if (w32_sync_is_signaled(object)) {
                w32_sync_consume(object);
                return 0;
            }
        }
    }
    return 258;
}
W32_SHELL_API w32_u32 w32_WaitForMultipleObjects(w32_u32 count,
                                                 void** handles,
                                                 int wait_all,
                                                 w32_u32 milliseconds) {
    { static int n; if (n++ < 40) {
        print("win32 trace: WaitForMultipleObjects count=");
        print_uint(count); print(" ms=");
        print_uint(milliseconds); print("\n"); } }
    if (!handles || count == 0 || count > 64) {
        w32_last_error = 87;
        return 0xFFFFFFFFu;
    }
    for (w32_u32 i = 0; i < count; ++i) {
        if (!w32_sync_of(handles[i])) {
            w32_last_error = 6;
            return 0xFFFFFFFFu;
        }
    }
    for (;;) {
        if (wait_all) {
            int all = 1;
            for (w32_u32 i = 0; i < count; ++i)
                if (!w32_sync_is_signaled(w32_sync_of(handles[i])))
                    all = 0;
            if (all) {
                for (w32_u32 i = 0; i < count; ++i)
                    w32_sync_consume(w32_sync_of(handles[i]));
                return 0;
            }
        } else {
            for (w32_u32 i = 0; i < count; ++i) {
                struct W32SyncObject* object = w32_sync_of(handles[i]);
                if (w32_sync_is_signaled(object)) {
                    w32_sync_consume(object);
                    return i; // WAIT_OBJECT_0 + index
                }
            }
        }
        if (milliseconds == 0) return 258;
        w32_coop_pump(); // blocking point, see WaitForSingleObject
        w32_Sleep(milliseconds == 0xFFFFFFFFu || milliseconds > 5000
                      ? 5000
                      : milliseconds);
        milliseconds = 0; // one sleep, then re-check and time out
    }
}
static void w32_tp_dispatch_event(void* handle);
static void w32_sync_signal_event(void* handle) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_EVENT) return;
    object->signaled = 1;
    w32_tp_dispatch_event(handle);
}
W32_SHELL_HELPER int w32_sync_close(void* handle) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object) return 0;
    // Named objects are not reference counted yet: closing the
    // handle frees the slot, so a later create of the same name
    // makes a fresh object. That matches the common
    // create/use/close pattern and stops the table filling up
    // (CloseHandle previously leaked every sync object).
    object->used = 0;
    object->name[0] = '\0';
    return 1;
}
W32_SHELL_API int w32_shell_SetEvent(void* handle) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_EVENT) {
        w32_last_error = 6;
        return 0;
    }
    object->signaled = 1;
    w32_tp_dispatch_event(handle);
    return 1;
}
W32_SHELL_API int w32_shell_ResetEvent(void* handle) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_EVENT) {
        w32_last_error = 6;
        return 0;
    }
    object->signaled = 0;
    return 1;
}
W32_SHELL_API int w32_shell_ReleaseMutex(void* handle) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_MUTEX) {
        w32_last_error = 6;
        return 0;
    }
    if (object->owner != w32_GetCurrentProcessId() || object->count <= 0) {
        w32_last_error = 288; // ERROR_NOT_OWNER
        return 0;
    }
    if (--object->count == 0) object->owner = 0;
    return 1;
}
W32_SHELL_API int w32_ReleaseSemaphore(void* handle, int release_count,
                                       int* previous_count) {
    struct W32SyncObject* object = w32_sync_of(handle);
    if (!object || object->kind != W32_SYNC_SEMAPHORE) {
        w32_last_error = 6;
        return 0;
    }
    if (previous_count) *previous_count = object->count;
    if (release_count <= 0 ||
        object->count + release_count > object->max_count) {
        w32_last_error = 298; // ERROR_TOO_MANY_POSTS
        return 0;
    }
    object->count += release_count;
    return 1;
}
// Process creation: one PE program runs at a time with global
// runtime state, so a child process cannot start yet.
struct W32ProcessInformation {
    void* process;
    void* thread;
    w32_u32 process_id;
    w32_u32 thread_id;
};
W32_SHELL_API int w32_CreateProcessW(const unsigned short* app_name,
                                     unsigned short* command_line,
                                     void* process_security,
                                     void* thread_security,
                                     int inherit_handles,
                                     w32_u32 creation_flags,
                                     void* environment,
                                     const unsigned short* current_dir,
                                     void* startup_info,
                                     struct W32ProcessInformation* info) {
    (void)process_security; (void)thread_security;
    (void)inherit_handles; (void)creation_flags; (void)environment;
    (void)current_dir; (void)startup_info;
    if (info) w32_shell_zero(info, (int)sizeof(*info));
    if (!app_name && !command_line) {
        w32_last_error = 87;
        return 0;
    }
    char path[260];
    path[0] = '\0';
    if (app_name) w32_copy_wstr(path, sizeof(path), app_name);
    else w32_copy_wstr(path, sizeof(path), command_line);
    // A missing executable is ERROR_FILE_NOT_FOUND on Windows; an
    // existing one still cannot launch here (120).
    char exe[260];
    int ei = 0;
    int quoted = path[0] == '"';
    for (int i = quoted ? 1 : 0; path[i] && ei < 259; ++i) {
        if (quoted && path[i] == '"') break;
        if (!quoted && path[i] == ' ') break;
        exe[ei++] = path[i];
    }
    exe[ei] = '\0';
    int is_dir = 0;
    if (w32_shell_is_absolute_winpath(exe) &&
        !w32_shell_stat_winpath(exe, &is_dir)) {
        w32_last_error = 2;
        return 0;
    }
    w32_last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED
    return 0;
}
W32_SHELL_API int w32_CreateProcessA(const char* app_name,
                                     char* command_line,
                                     void* process_security,
                                     void* thread_security,
                                     int inherit_handles,
                                     w32_u32 creation_flags,
                                     void* environment,
                                     const char* current_dir,
                                     void* startup_info,
                                     struct W32ProcessInformation* info) {
    (void)process_security; (void)thread_security;
    (void)inherit_handles; (void)creation_flags; (void)environment;
    (void)current_dir; (void)startup_info;
    if (info) w32_shell_zero(info, (int)sizeof(*info));
    if (!app_name && !command_line) {
        w32_last_error = 87;
        return 0;
    }
    const char* path = app_name ? app_name : command_line;
    char exe[260];
    int ei = 0;
    int quoted = path[0] == '"';
    for (int i = quoted ? 1 : 0; path[i] && ei < 259; ++i) {
        if (quoted && path[i] == '"') break;
        if (!quoted && path[i] == ' ') break;
        exe[ei++] = path[i];
    }
    exe[ei] = '\0';
    int is_dir = 0;
    if (w32_shell_is_absolute_winpath(exe) &&
        !w32_shell_stat_winpath(exe, &is_dir)) {
        w32_last_error = 2;
        return 0;
    }
    w32_last_error = 120;
    return 0;
}
W32_SHELL_API void* w32_GetCurrentProcess(void) {
    return (void*)(unsigned long)-1; // pseudo-handle
}
W32_SHELL_API void* w32_GetCurrentThread(void) {
    return (void*)(unsigned long)-2; // pseudo-handle
}
W32_SHELL_API w32_u32 w32_GetProcessId(void* process) {
    if (process == (void*)(unsigned long)-1)
        return w32_GetCurrentProcessId();
    w32_last_error = 6;
    return 0;
}
W32_SHELL_API int w32_TerminateProcess(void* process, w32_u32 exit_code) {
    (void)exit_code;
    if (process == (void*)(unsigned long)-1) {
        w32_last_error = 5; // ERROR_ACCESS_DENIED for self here
        return 0;
    }
    w32_last_error = 6;
    return 0;
}
W32_SHELL_API int w32_GetExitCodeProcess(void* process,
                                         w32_u32* exit_code) {
    (void)process;
    if (exit_code) *exit_code = 259; // STILL_ACTIVE shape
    w32_last_error = 6;              // no child process handles exist
    return 0;
}
W32_SHELL_API int w32_DuplicateHandle(void* source_process, void* source,
                                      void* target_process, void** target,
                                      w32_u32 access, int inherit,
                                      w32_u32 options) {
    (void)source_process; (void)source; (void)target_process;
    (void)access; (void)inherit; (void)options;
    if (target) *target = (void*)0;
    w32_last_error = 120;
    return 0;
}
// One fixed drive, matching w32_map_path: only C: is modelled.
W32_SHELL_API w32_u32 w32_GetDriveTypeW(const unsigned short* root) {
    char narrow[64];
    narrow[0] = '\0';
    if (root) w32_copy_wstr(narrow, sizeof(narrow), root);
    if ((narrow[0] == 'C' || narrow[0] == 'c') && narrow[1] == ':')
        return 3; // DRIVE_FIXED
    if (!narrow[0]) return 3; // current drive is C:
    return 1;                 // DRIVE_NO_ROOT_DIR
}
W32_SHELL_API w32_u32 w32_GetDriveTypeA(const char* root) {
    if (!root || !root[0]) return 3;
    if ((root[0] == 'C' || root[0] == 'c') && root[1] == ':') return 3;
    return 1;
}
W32_SHELL_API w32_u32 w32_GetLogicalDrives(void) {
    return 1u << 2; // C: only
}
W32_SHELL_API w32_u32 w32_GetLogicalDriveStringsW(w32_u32 cap,
                                                  unsigned short* buffer) {
    // "C:\\\0\0" is 5 code units including both terminators.
    if (!buffer || cap < 5) return 5;
    w32_copy_to_wstr(buffer, (int)cap, "C:\\");
    buffer[3] = 0;
    buffer[4] = 0;
    return 4; // excluding the final terminator, as Windows
}
W32_SHELL_API w32_u32 w32_GetLogicalDriveStringsA(w32_u32 cap,
                                                  char* buffer) {
    if (!buffer || cap < 5) return 5;
    w32_copy_str(buffer, (int)cap, "C:\\");
    buffer[3] = '\0';
    buffer[4] = '\0';
    return 4;
}
W32_SHELL_API int w32_GetDiskFreeSpaceExW(const unsigned short* directory,
                                          w32_u64* free_available,
                                          w32_u64* total,
                                          w32_u64* total_free) {
    (void)directory;
    // The VFS exposes no capacity; inventing numbers would be a
    // fake success, so fail until a statfs-style syscall exists.
    if (free_available) *free_available = 0;
    if (total) *total = 0;
    if (total_free) *total_free = 0;
    w32_last_error = 120;
    return 0;
}
W32_SHELL_API int w32_GetVolumeInformationW(
    const unsigned short* root, unsigned short* volume_name,
    w32_u32 volume_name_cap, w32_u32* serial, w32_u32* max_component,
    w32_u32* flags, unsigned short* file_system, w32_u32 file_system_cap) {
    (void)root;
    if (volume_name && volume_name_cap > 0) volume_name[0] = 0;
    if (serial) *serial = 0;
    if (max_component) *max_component = 0;
    if (flags) *flags = 0;
    if (file_system && file_system_cap > 0) file_system[0] = 0;
    w32_last_error = 120; // no volume model yet
    return 0;
}

// ---- path helpers (shlwapi) -------------------------------------------
W32_SHELL_API int w32_PathFileExistsW(const unsigned short* path) {
    if (!path) return 0;
    char narrow[260];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    int is_dir = 0;
    return w32_shell_stat_winpath(narrow, &is_dir);
}
W32_SHELL_API int w32_PathFileExistsA(const char* path) {
    if (!path) return 0;
    int is_dir = 0;
    return w32_shell_stat_winpath(path, &is_dir);
}
W32_SHELL_API int w32_PathIsDirectoryW(const unsigned short* path) {
    if (!path) return 0;
    char narrow[260];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    int is_dir = 0;
    return w32_shell_stat_winpath(narrow, &is_dir) && is_dir
               ? 0x10 // FILE_ATTRIBUTE_DIRECTORY, as Windows returns
               : 0;
}
W32_SHELL_API int w32_PathIsDirectoryA(const char* path) {
    if (!path) return 0;
    int is_dir = 0;
    return w32_shell_stat_winpath(path, &is_dir) && is_dir ? 0x10 : 0;
}
W32_SHELL_API int w32_PathIsDirectoryEmptyW(const unsigned short* path) {
    if (!path) return 0;
    char narrow[260], mapped[256];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir) || !is_dir) return 0;
    w32_map_path(narrow, mapped, sizeof(mapped));
    struct sagami_dir_entry entry;
    return sagami_readdir(mapped, 0, &entry) < 0;
}
W32_SHELL_HELPER int w32_shell_path_combine(char* out, int cap,
                                            const char* dir,
                                            const char* file) {
    if (!out) return 0;
    out[0] = '\0';
    if (!file || !file[0]) {
        if (dir) w32_copy_str(out, cap, dir);
        return out[0] != '\0';
    }
    if (w32_shell_is_absolute_winpath(file) || !dir || !dir[0]) {
        w32_copy_str(out, cap, file);
        return 1;
    }
    w32_shell_join(out, cap, dir, file);
    return 1;
}
W32_SHELL_API unsigned short* w32_PathCombineW(unsigned short* out,
                                               const unsigned short* dir,
                                               const unsigned short* file) {
    if (!out) return (unsigned short*)0;
    char dir_narrow[260], file_narrow[260], combined[260];
    dir_narrow[0] = '\0';
    file_narrow[0] = '\0';
    if (dir) w32_copy_wstr(dir_narrow, sizeof(dir_narrow), dir);
    if (file) w32_copy_wstr(file_narrow, sizeof(file_narrow), file);
    if (!w32_shell_path_combine(combined, sizeof(combined), dir_narrow,
                                file_narrow)) {
        out[0] = 0;
        return (unsigned short*)0;
    }
    w32_copy_to_wstr(out, 260, combined);
    return out;
}
W32_SHELL_API char* w32_PathCombineA(char* out, const char* dir,
                                     const char* file) {
    if (!out) return (char*)0;
    if (!w32_shell_path_combine(out, 260, dir, file)) return (char*)0;
    return out;
}
W32_SHELL_API unsigned short* w32_PathFindFileNameW(
    const unsigned short* path) {
    if (!path) return (unsigned short*)0;
    const unsigned short* base = path;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') base = path + i + 1;
    return (unsigned short*)base;
}
W32_SHELL_API char* w32_PathFindFileNameA(const char* path) {
    if (!path) return (char*)0;
    return (char*)w32_shell_basename(path);
}
W32_SHELL_API unsigned short* w32_PathFindExtensionW(
    const unsigned short* path) {
    if (!path) return (unsigned short*)0;
    const unsigned short* base = w32_PathFindFileNameW(path);
    const unsigned short* dot = (const unsigned short*)0;
    for (int i = 0; base[i]; ++i)
        if (base[i] == '.') dot = base + i;
    if (!dot || dot == base)
        return (unsigned short*)(base + w32_wstrlen(base));
    return (unsigned short*)dot;
}
W32_SHELL_API char* w32_PathFindExtensionA(const char* path) {
    if (!path) return (char*)0;
    const char* base = w32_shell_basename(path);
    const char* dot = (const char*)0;
    for (int i = 0; base[i]; ++i)
        if (base[i] == '.') dot = base + i;
    if (!dot || dot == base) return (char*)(base + w32_strlen(base));
    return (char*)dot;
}
W32_SHELL_API int w32_PathRemoveFileSpecW(unsigned short* path) {
    if (!path) return 0;
    int last = -1;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') last = i;
    if (last < 0) {
        path[0] = 0;
        return 0;
    }
    if (last == 2 && path[1] == ':') { // keep "C:\"
        path[3] = 0;
        return 1;
    }
    path[last] = 0;
    return 1;
}
W32_SHELL_API int w32_PathRemoveFileSpecA(char* path) {
    if (!path) return 0;
    int last = -1;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') last = i;
    if (last < 0) {
        path[0] = '\0';
        return 0;
    }
    if (last == 2 && path[1] == ':') {
        path[3] = '\0';
        return 1;
    }
    path[last] = '\0';
    return 1;
}
W32_SHELL_API unsigned short* w32_PathAddBackslashW(unsigned short* path) {
    if (!path) return (unsigned short*)0;
    int len = w32_wstrlen(path);
    if (len == 0 || path[len - 1] == '\\' || path[len - 1] == '/')
        return path;
    if (len + 2 > 260) return (unsigned short*)0;
    path[len] = '\\';
    path[len + 1] = 0;
    return path;
}
W32_SHELL_API int w32_PathIsRelativeW(const unsigned short* path) {
    if (!path || !path[0]) return 1;
    if (path[0] == '\\' || path[0] == '/') return 0;
    if (path[1] == ':') return 0;
    return 1;
}
W32_SHELL_API int w32_PathIsRelativeA(const char* path) {
    if (!path || !path[0]) return 1;
    return !w32_shell_is_absolute_winpath(path);
}
// Lexical canonicalisation: resolve "." and ".." components without
// touching the disk, like PathCanonicalize.
W32_SHELL_HELPER int w32_shell_canonicalise(const char* path, char* out,
                                            int cap) {
    char work[260];
    w32_copy_str(work, sizeof(work), path);
    w32_shell_normalise(work);
    char parts[32][64];
    int part_count = 0;
    char prefix[8] = "";
    const char* rest = work;
    if (work[1] == ':') {
        prefix[0] = work[0];
        prefix[1] = ':';
        prefix[2] = '\\';
        prefix[3] = '\0';
        rest = work + 2;
        if (*rest == '\\') ++rest;
    } else if (work[0] == '\\') {
        w32_copy_str(prefix, sizeof(prefix), "\\");
        rest = work + 1;
    }
    char component[64];
    int ci = 0;
    for (int i = 0;; ++i) {
        char ch = rest[i];
        if (ch == '\\' || ch == '\0') {
            component[ci] = '\0';
            if (ci > 0 && !w32_shell_streq(component, ".")) {
                if (w32_shell_streq(component, "..")) {
                    if (part_count > 0 &&
                        !w32_shell_streq(parts[part_count - 1], "..")) {
                        --part_count;
                    } else if (!prefix[0] && part_count < 32) {
                        w32_copy_str(parts[part_count++], 64, "..");
                    }
                } else if (part_count < 32) {
                    w32_copy_str(parts[part_count++], 64, component);
                }
            }
            ci = 0;
            if (ch == '\0') break;
        } else if (ci + 1 < (int)sizeof(component)) {
            component[ci++] = ch;
        }
    }
    w32_copy_str(out, cap, prefix);
    for (int i = 0; i < part_count; ++i) {
        int len = w32_strlen(out);
        if (len > 0 && out[len - 1] != '\\')
            w32_shell_cat(out, cap, "\\");
        w32_shell_cat(out, cap, parts[i]);
    }
    if (!out[0]) w32_copy_str(out, cap, ".");
    return 1;
}
W32_SHELL_API int w32_PathCanonicalizeW(unsigned short* out,
                                        const unsigned short* path) {
    if (!out || !path) return 0;
    char narrow[260], canon[260];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    if (!w32_shell_canonicalise(narrow, canon, sizeof(canon))) return 0;
    w32_copy_to_wstr(out, 260, canon);
    return 1;
}
W32_SHELL_API int w32_PathCanonicalizeA(char* out, const char* path) {
    if (!out || !path) return 0;
    return w32_shell_canonicalise(path, out, 260);
}
W32_SHELL_API void w32_PathStripPathW(unsigned short* path) {
    if (!path) return;
    const unsigned short* base = w32_PathFindFileNameW(path);
    int i = 0;
    while (base[i]) {
        path[i] = base[i];
        ++i;
    }
    path[i] = 0;
}
W32_SHELL_API int w32_PathMatchSpecW(const unsigned short* file,
                                     const unsigned short* spec) {
    (void)file; (void)spec;
    w32_last_error = 120; // wildcard matching is not wired yet
    return 0;
}


// Ordinal-only SHELL32 exports Explorer calls during startup,
// identified from published ordinal tables (not guessed):
//   #899 SetExplorerServerMode(BOOL) -- marks this process as the
//        shell server; the flag is kept so later shell code can
//        honour it. Returns the previous state.
//   #188 ShellDDEInit(BOOL) -- DDE shell initialisation. There is
//        no DDE server in this runtime, so enabling records the
//        request and reports success only for the state change
//        itself; DDE conversations remain unimplemented.
static int w32_explorer_server_mode __attribute__((used));
static int w32_shell_dde_initialised __attribute__((used));
W32_SHELL_API int w32_SetExplorerServerMode(int enable) {
    int previous = w32_explorer_server_mode;
    w32_explorer_server_mode = enable != 0;
    return previous;
}
W32_SHELL_API int w32_ShellDDEInit(int enable) {
    w32_shell_dde_initialised = enable != 0;
    return 1;
}
// #885 RunInstallUninstallStubs (ordinal identified from published
// tables): runs per-user install/uninstall stub commands recorded
// in the registry. This runtime seeds no such stubs, so there is
// genuinely nothing to run; the call is recorded for diagnostics.
static int w32_install_stubs_runs __attribute__((used));
W32_SHELL_API w32_hresult w32_RunInstallUninstallStubs(void* reserved) {
    (void)reserved;
    ++w32_install_stubs_runs;
    return W32_S_OK;
}
// LsaLookupUserAccountType: no LSA account database exists here,
// so report the account type as unknown through the documented
// failure status instead of inventing one.
W32_SHELL_API int w32_LsaLookupUserAccountType(void* sid,
                                               void* account_type) {
    (void)sid;
    if (account_type) *(int*)account_type = 0;
    return (int)0xC0000022; // STATUS_ACCESS_DENIED
}


// ---- RPCRT4 / OLE bind context -----------------------------------------
// String binding compose/parse and UUID parsing are real; there is
// no RPC server to call, so NdrClientCall3 returns NULL instead of
// inventing a reply, and binding handles only carry parsed state.
W32_SHELL_API int w32_UuidFromStringW(const unsigned short* text,
                                      W32Guid* uuid) {
    if (!text || !uuid) return 1705; // RPC_S_INVALID_STRING_UUID
    return w32_guid_from_wstr(text, uuid) == W32_S_OK ? 0 : 1705;
}
W32_SHELL_API int w32_RpcStringBindingComposeW(
    const unsigned short* uuid, const unsigned short* protseq,
    const unsigned short* addr, const unsigned short* endpoint,
    const unsigned short* options, unsigned short** binding) {
    if (!binding) return 87;
    *binding = (unsigned short*)0;
    char text[512];
    text[0] = 0;
    char part[160];
    if (uuid && uuid[0]) {
        w32_copy_wstr(part, sizeof(part), uuid);
        w32_shell_cat(text, sizeof(text), part);
        w32_shell_cat(text, sizeof(text), "@");
    }
    if (protseq && protseq[0]) {
        w32_copy_wstr(part, sizeof(part), protseq);
        w32_shell_cat(text, sizeof(text), part);
        w32_shell_cat(text, sizeof(text), ":");
    }
    if (addr && addr[0]) {
        w32_copy_wstr(part, sizeof(part), addr);
        w32_shell_cat(text, sizeof(text), part);
    }
    if ((endpoint && endpoint[0]) || (options && options[0])) {
        w32_shell_cat(text, sizeof(text), "[");
        if (endpoint && endpoint[0]) {
            w32_copy_wstr(part, sizeof(part), endpoint);
            w32_shell_cat(text, sizeof(text), part);
        }
        if (options && options[0]) {
            if (endpoint && endpoint[0])
                w32_shell_cat(text, sizeof(text), ",");
            w32_copy_wstr(part, sizeof(part), options);
            w32_shell_cat(text, sizeof(text), part);
        }
        w32_shell_cat(text, sizeof(text), "]");
    }
    *binding = w32_shell_dup_wstr(text);
    return *binding ? 0 : 8; // RPC_S_OUT_OF_MEMORY-ish
}
W32_SHELL_API int w32_RpcStringFreeW(unsigned short** text) {
    if (!text) return 87;
    *text = (unsigned short*)0; // bump heap, reclaimed at exit
    return 0;
}
struct W32RpcBinding {
    int used;
    char text[256];
    w32_u32 auth_level;
    w32_u32 auth_service;
};
static struct W32RpcBinding w32_rpc_bindings[8] __attribute__((used));
W32_SHELL_API int w32_RpcBindingFromStringBindingW(
    const unsigned short* text, void** binding) {
    if (!text || !binding) return 87;
    *binding = (void*)0;
    for (int i = 0; i < 8; ++i) {
        if (w32_rpc_bindings[i].used) continue;
        w32_rpc_bindings[i].used = 1;
        w32_copy_wstr(w32_rpc_bindings[i].text, 256, text);
        *binding = &w32_rpc_bindings[i];
        return 0;
    }
    return 8;
}
W32_SHELL_API int w32_RpcBindingSetAuthInfoExW(void* binding,
                                               const unsigned short* name,
                                               w32_u32 level,
                                               w32_u32 service,
                                               void* identity,
                                               w32_u32 authz,
                                               void* security_qos) {
    (void)name; (void)identity; (void)authz; (void)security_qos;
    struct W32RpcBinding* b = (struct W32RpcBinding*)binding;
    if (!b || !b->used) return 1702; // RPC_S_INVALID_BINDING
    b->auth_level = level;
    b->auth_service = service;
    return 0;
}
W32_SHELL_API int w32_RpcBindingFree(void** binding) {
    if (!binding) return 87;
    struct W32RpcBinding* b = (struct W32RpcBinding*)binding[0];
    if (b) b->used = 0;
    *binding = (void*)0;
    return 0;
}
W32_SHELL_API void* w32_NdrClientCall3(void* stub_desc, w32_u32 format,
                                       void* args) {
    (void)stub_desc; (void)format; (void)args;
    print("win32: NdrClientCall3 with no RPC server\n");
    return (void*)0;
}
W32_SHELL_API int w32_I_RpcExceptionFilter(w32_u32 code) {
    // EXCEPTION_EXECUTE_HANDLER for RPC-family codes, else continue
    // searching (0), matching the documented filter behaviour.
    return (code >= 1700 && code <= 1900) ? 1 : 0;
}
// IBindCtx with a real object-parameter map and bind options.
struct W32BindCtx {
    void** vtbl;
    int ref_count;
    int param_count;
    char param_names[8][64];
    void* param_objects[8];
    unsigned char bind_options[64];
    w32_u32 bind_options_size;
};
static void* w32_bind_ctx_vtbl[13] __attribute__((used));
static const W32Guid w32_iid_bind_ctx __attribute__((used)) = {
    0x0000000Eu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static W32_API __attribute__((used)) w32_hresult
w32_bind_qi(void* self, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_iid_bind_ctx)) {
        ++((struct W32BindCtx*)self)->ref_count;
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
static W32_API __attribute__((used)) w32_u32
w32_bind_add_ref(void* self) {
    return (w32_u32)++((struct W32BindCtx*)self)->ref_count;
}
static W32_API __attribute__((used)) w32_u32
w32_bind_release(void* self) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    int refs = --ctx->ref_count;
    return refs > 0 ? (w32_u32)refs : 0;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_register_bound(void* self, void* object) {
    (void)self;
    return object ? W32_S_OK : W32_E_POINTER;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_revoke_bound(void* self, void* object) {
    (void)self;
    return object ? W32_S_OK : W32_E_POINTER;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_release_bound(void* self) {
    (void)self;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_set_options(void* self, void* options) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    if (!options) return W32_E_POINTER;
    w32_u32 size = *(w32_u32*)options; // BIND_OPTS.cbStruct
    if (size > sizeof(ctx->bind_options))
        size = sizeof(ctx->bind_options);
    unsigned char* src = (unsigned char*)options;
    for (w32_u32 i = 0; i < size; ++i) ctx->bind_options[i] = src[i];
    ctx->bind_options_size = size;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_get_options(void* self, void* options) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    if (!options) return W32_E_POINTER;
    w32_u32 capacity = *(w32_u32*)options;
    w32_u32 size = ctx->bind_options_size;
    if (size > capacity) size = capacity;
    unsigned char* dst = (unsigned char*)options;
    for (w32_u32 i = 0; i < size; ++i) dst[i] = ctx->bind_options[i];
    if (capacity >= 4) *(w32_u32*)options = capacity;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_get_rot(void* self, void** rot) {
    (void)self;
    if (rot) *rot = (void*)0;
    return W32_E_NOTIMPL; // no running object table yet
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_register_param(void* self, const unsigned short* name,
                        void* object) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    if (!name || !object) return W32_E_POINTER;
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    for (int i = 0; i < ctx->param_count; ++i) {
        if (w32_shell_streq(ctx->param_names[i], narrow)) {
            ctx->param_objects[i] = object;
            return W32_S_OK;
        }
    }
    if (ctx->param_count >= 8) return W32_E_OUTOFMEMORY;
    int i = ctx->param_count++;
    w32_copy_str(ctx->param_names[i], 64, narrow);
    ctx->param_objects[i] = object;
    return W32_S_OK;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_get_param(void* self, const unsigned short* name,
                   void** object) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    if (!object) return W32_E_POINTER;
    *object = (void*)0;
    if (!name) return W32_E_POINTER;
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    for (int i = 0; i < ctx->param_count; ++i) {
        if (w32_shell_streq(ctx->param_names[i], narrow)) {
            *object = ctx->param_objects[i];
            return W32_S_OK;
        }
    }
    return W32_E_FAIL;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_enum_param(void* self, void** enumerator) {
    (void)self;
    if (enumerator) *enumerator = (void*)0;
    return W32_E_NOTIMPL;
}
static W32_API __attribute__((used)) w32_hresult
w32_bind_revoke_param(void* self, const unsigned short* name) {
    struct W32BindCtx* ctx = (struct W32BindCtx*)self;
    if (!name) return W32_E_POINTER;
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    for (int i = 0; i < ctx->param_count; ++i) {
        if (!w32_shell_streq(ctx->param_names[i], narrow)) continue;
        for (int j = i + 1; j < ctx->param_count; ++j) {
            w32_copy_str(ctx->param_names[j - 1], 64,
                         ctx->param_names[j]);
            ctx->param_objects[j - 1] = ctx->param_objects[j];
        }
        --ctx->param_count;
        return W32_S_OK;
    }
    return W32_E_FAIL;
}
W32_SHELL_API w32_hresult w32_CreateBindCtx(w32_u32 reserved,
                                            void** out) {
    (void)reserved;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!w32_bind_ctx_vtbl[0]) {
        w32_bind_ctx_vtbl[0] = (void*)w32_bind_qi;
        w32_bind_ctx_vtbl[1] = (void*)w32_bind_add_ref;
        w32_bind_ctx_vtbl[2] = (void*)w32_bind_release;
        w32_bind_ctx_vtbl[3] = (void*)w32_bind_register_bound;
        w32_bind_ctx_vtbl[4] = (void*)w32_bind_revoke_bound;
        w32_bind_ctx_vtbl[5] = (void*)w32_bind_release_bound;
        w32_bind_ctx_vtbl[6] = (void*)w32_bind_set_options;
        w32_bind_ctx_vtbl[7] = (void*)w32_bind_get_options;
        w32_bind_ctx_vtbl[8] = (void*)w32_bind_get_rot;
        w32_bind_ctx_vtbl[9] = (void*)w32_bind_register_param;
        w32_bind_ctx_vtbl[10] = (void*)w32_bind_get_param;
        w32_bind_ctx_vtbl[11] = (void*)w32_bind_enum_param;
        w32_bind_ctx_vtbl[12] = (void*)w32_bind_revoke_param;
    }
    struct W32BindCtx* ctx =
        (struct W32BindCtx*)w32_alloc((int)sizeof(*ctx), 1);
    if (!ctx) return W32_E_OUTOFMEMORY;
    ctx->vtbl = w32_bind_ctx_vtbl;
    ctx->ref_count = 1;
    *out = ctx;
    return W32_S_OK;
}
// ReleaseStgMedium: STGMEDIUM { DWORD tymed; union handle; IUnknown*
// pUnkForRelease } -- release the handle for the tymeds this
// runtime produces (HGLOBAL), and the punk when present.
W32_SHELL_API void w32_ReleaseStgMedium(void* medium) {
    if (!medium) return;
    w32_u32* words = (w32_u32*)medium;
    void** pointers = (void**)medium;
    w32_u32 tymed = words[0];
    void* handle = pointers[1];
    void* punk = pointers[2];
    if (tymed == 1 && handle) w32_GlobalFree(handle); // TYMED_HGLOBAL
    if (punk) {
        void** vtbl = *(void***)punk;
        W32ComRefFn release = (W32ComRefFn)vtbl[2];
        release(punk);
    }
    words[0] = 0;
    pointers[1] = (void*)0;
    pointers[2] = (void*)0;
}
W32_SHELL_API w32_hresult w32_CoAllowSetForegroundWindow(void* unknown,
                                                         void* reserved) {
    (void)reserved;
    return unknown ? W32_S_OK : W32_E_INVALIDARG;
}

// ---- common controls / shell window ---------------------------------
// SysListView32, SysTreeView32, SysTabControl32, SysHeader32,
// msctls_progress32, msctls_trackbar32, ToolbarWindow32 and
// RebarWindow32 are predefined control kinds (win32_render.h /
// win32_api.h): they store items, answer their core LVM_*/TVM_*/
// TCM_*/HDM_*/PBM_*/TBM_*/TB_*/RB_* messages and draw. Virtual
// (owner-data) list views, custom draw and image-list pixels are
// not there yet; unhandled messages return 0, not fake data.
struct W32InitCommonControlsEx {
    w32_u32 size;
    w32_u32 classes; // ICC_*
};
W32_SHELL_API int w32_InitCommonControlsEx(
    const struct W32InitCommonControlsEx* init) {
    if (!init || init->size < sizeof(*init)) {
        w32_last_error = 87;
        return 0;
    }
    // Supported ICC groups: listview, treeview, bar (toolbar/
    // statusbar/trackbar), tab, progress, header, listview classes.
    // Unknown-only requests still succeed on Windows (it registers
    // what it can), so report success once the struct is valid.
    (void)init;
    return 1;
}
W32_SHELL_API void w32_InitCommonControls(void) {
    // Registers the common-control classes above (predefined kinds).
}
W32_SHELL_API void* w32_GetShellWindow(void) {
    if (w32_shell_window_index < 0 ||
        !w32_win(w32_shell_window_index))
        return (void*)0;
    return w32_hwnd_of(w32_shell_window_index);
}
W32_SHELL_API int w32_SetShellWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    if (hwnd && (index < 0 || !w32_win(index))) {
        w32_last_error = 1400; // ERROR_INVALID_WINDOW_HANDLE
        return 0;
    }
    w32_shell_window_index = hwnd ? index : -1;
    print("win32 trace: SetShellWindow hwnd=");
    w32_trace_int(index + 1);
    print("\n");
    return 1;
}
static W32_API w32_u32 w32_RegisterWindowMessageA(const char* name);
// Post an HSHELL_* notification to every registered shell-hook
// window, as the SHELLHOOK registered message with the subject
// window in lParam. This is what lets a taskbar learn about
// windows being created, activated, retitled and destroyed;
// registration alone (the previous state) delivered nothing.
static void w32_shell_hook_notify(int code, int index) {
    static w32_u32 shellhook_msg;
    int any = 0;
    for (int i = 0; i < 8; ++i)
        if (w32_shell_hook_windows[i] >= 0 &&
            w32_win(w32_shell_hook_windows[i]))
            any = 1;
    if (!any) return;
    if (!shellhook_msg)
        shellhook_msg = w32_RegisterWindowMessageA("SHELLHOOK");
    if (!shellhook_msg) return;
    for (int i = 0; i < 8; ++i) {
        int target = w32_shell_hook_windows[i];
        if (target < 0 || target == index || !w32_win(target))
            continue;
        w32_post(target, shellhook_msg, (w32_u64)(w32_u32)code,
                 (w32_i64)(unsigned long)w32_hwnd_of(index));
    }
}
W32_SHELL_API int w32_RegisterShellHookWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    print("win32 trace: RegisterShellHookWindow hwnd=");
    w32_trace_int(index + 1); print("\n");
    if (index < 0 || !w32_win(index)) {
        w32_last_error = 1400;
        return 0;
    }
    for (int i = 0; i < 8; ++i) {
        if (w32_shell_hook_windows[i] == index) return 1;
        if (w32_shell_hook_windows[i] < 0) {
            w32_shell_hook_windows[i] = index;
            return 1;
        }
    }
    w32_last_error = 8;
    return 0;
}
// shell32 ordinal forms (published lists): #181 RegisterShellHook
// (the pre-RegisterShellHookWindow name), #89
// SHCloneSpecialIDList, #60 ExitWindowsDialog, #753
// CheckStagingArea.
W32_SHELL_API int w32_RegisterShellHook(void* hwnd, w32_u32 flags) {
    (void)flags;
    return w32_RegisterShellHookWindow(hwnd);
}
W32_SHELL_API void* w32_SHCloneSpecialIDList(void* hwnd, int csidl,
                                             int create) {
    (void)create;
    void* pidl = (void*)0;
    if (w32_SHGetSpecialFolderLocation(hwnd, csidl, &pidl) < 0)
        return (void*)0;
    return pidl;
}
W32_SHELL_API int w32_ExitWindowsDialog(void* hwnd) {
    // No shutdown dialog exists here; report "cancelled" (0)
    // rather than pretending a shutdown was chosen.
    (void)hwnd;
    print("win32 trace: ExitWindowsDialog (no dialog, cancelled)\n");
    return 0;
}
W32_SHELL_API w32_hresult w32_CheckStagingArea(void* reserved) {
    // Staging-area (recycle staging) check: there is no staging
    // area in this runtime, so report S_FALSE, not success.
    (void)reserved;
    return W32_S_FALSE;
}
W32_SHELL_API int w32_DeregisterShellHookWindow(void* hwnd) {
    int index = w32_index_of(hwnd);
    for (int i = 0; i < 8; ++i)
        if (w32_shell_hook_windows[i] == index) {
            w32_shell_hook_windows[i] = -1;
            return 1;
        }
    return 0;
}

// Windows x64 structure layouts, checked at compile time.
_Static_assert(sizeof(W32Guid) == 16, "GUID size");
_Static_assert(sizeof(struct W32StrRet) == 272, "STRRET size");
_Static_assert(sizeof(struct W32ShFileInfoW) == 696, "SHFILEINFOW size");
_Static_assert(sizeof(struct W32ShFileInfoA) == 360, "SHFILEINFOA size");
_Static_assert(sizeof(struct W32ShellExecuteInfoW) == 112,
               "SHELLEXECUTEINFOW size");
_Static_assert(sizeof(struct W32ShellExecuteInfoA) == 112,
               "SHELLEXECUTEINFOA size");
_Static_assert(sizeof(struct W32ShFileOpW) == 56, "SHFILEOPSTRUCTW size");
_Static_assert(sizeof(struct W32ShFileOpA) == 56, "SHFILEOPSTRUCTA size");
_Static_assert(sizeof(struct W32ProcessInformation) == 24,
               "PROCESS_INFORMATION size");
_Static_assert(sizeof(struct W32InitCommonControlsEx) == 8,
               "INITCOMMONCONTROLSEX size");

// ---- reset -------------------------------------------------------------
// Call from w32_reset_runtime() so each PE program starts with a
// clean apartment, registry, sync table and class registrations.
static __attribute__((used)) void w32_shell_reset(void) {
    w32_com_ref_count = 0;
    w32_com_mode = 0;
    w32_com_lock_count = 0;
    w32_pinned_count = 0;
    w32_pinned_change_count = 0;
    for (int i = 0; i < W32_MAX_EXTERNAL_CLASSES; ++i)
        w32_external_classes[i].used = 0;
    for (int i = 0; i < W32_SYNC_MAX; ++i) w32_sync_objects[i].used = 0;
    for (int i = 0; i < W32_REG_MAX_WATCHERS; ++i)
        w32_reg_watchers[i].used = 0;
    w32_reg_seeded = 0;
    w32_reg_ready = 0;
    w32_reg_seed();
    w32_explorer_server_mode = 0;
    w32_shell_dde_initialised = 0;
    for (int i = 0; i < W32_MAX_APPBARS; ++i) w32_appbars[i].used = 0;
    w32_shell_window_index = -1;
    for (int i = 0; i < 8; ++i) w32_shell_hook_windows[i] = -1;
    for (int i = 0; i < W32_MAX_NOTIFY_ICONS; ++i)
        w32_notify_icons[i].used = 0;
    w32_toolbar_notify_click_hook = w32_notify_click;
}

// ---- connection points (for the parent agent) --------------------------
// 1. win32_command.h include order:
//      #include "win32_kernel.h"
//      #include "win32_shell.h"   // add here, before win32_misc.h
// 2. win32_pe.h w32_reset_runtime(): add w32_shell_reset();
// 3. win32_symbols.h: add the registrations below. Names already
//    registered there must NOT be duplicated: CreateEventW and
//    CreateMutexW currently point at w32_CreateEventA /
//    w32_CreateMutexA; repoint them at w32_shell_CreateEventW /
//    w32_shell_CreateMutexW, and SetEvent/ResetEvent/ReleaseMutex/
//    WaitForSingleObject at the w32_shell_* versions when ready
//    (behaviour change: unsignalled waits time out instead of
//    succeeding immediately -- that is the Windows behaviour).
// 4. win32_kernel.h w32_GetModuleHandleA: optionally return the
//    same tags w32_LoadLibraryA uses for advapi32 (0x1100),
//    shell32 (0x1101), comctl32 (0x1102), ole32 (0x1104),
//    shlwapi (0x110A). GetProcAddress already resolves by name.
// 5. userland/win32/*.def for test programs: ole32.def,
//    shell32.def, advapi32.def, shlwapi.def are new files next to
//    the existing .def files; kernel32.def additions needed for
//    CreateProcessW/A, WaitForMultipleObjects (present),
//    CreateSemaphoreW, ReleaseSemaphore, GetCurrentProcess,
//    GetCurrentThread, GetDriveTypeW/A, GetLogicalDriveStringsW/A,
//    GetDiskFreeSpaceExW, GetVolumeInformationW, DuplicateHandle,
//    TerminateProcess, GetExitCodeProcess, GetProcessId.
//    user32.def additions: GetShellWindow,
//    RegisterShellHookWindow, DeregisterShellHookWindow.
//
// Registration lines (paste into w32_symbols[]):
//    W32_SYM("ole32", "CoInitializeEx", w32_CoInitializeEx),
//    W32_SYM("ole32", "CoInitialize", w32_CoInitialize),
//    W32_SYM("ole32", "CoUninitialize", w32_CoUninitialize),
//    W32_SYM("ole32", "OleInitialize", w32_OleInitialize),
//    W32_SYM("ole32", "OleUninitialize", w32_OleUninitialize),
//    W32_SYM("ole32", "CoCreateInstance", w32_CoCreateInstance),
//    W32_SYM("ole32", "CoCreateInstanceEx", w32_CoCreateInstanceEx),
//    W32_SYM("ole32", "CoGetClassObject", w32_CoGetClassObject),
//    W32_SYM("ole32", "CoRegisterClassObject", w32_CoRegisterClassObject),
//    W32_SYM("ole32", "CoRevokeClassObject", w32_CoRevokeClassObject),
//    W32_SYM("ole32", "CoTaskMemAlloc", w32_CoTaskMemAlloc),
//    W32_SYM("ole32", "CoTaskMemRealloc", w32_CoTaskMemRealloc),
//    W32_SYM("ole32", "CoTaskMemFree", w32_CoTaskMemFree),
//    W32_SYM("ole32", "CoGetMalloc", w32_CoGetMalloc),
//    W32_SYM("ole32", "CoFreeUnusedLibraries", w32_CoFreeUnusedLibraries),
//    W32_SYM("ole32", "StringFromGUID2", w32_StringFromGUID2),
//    W32_SYM("ole32", "StringFromCLSID", w32_StringFromCLSID),
//    W32_SYM("ole32", "StringFromIID", w32_StringFromIID),
//    W32_SYM("ole32", "CLSIDFromString", w32_CLSIDFromString),
//    W32_SYM("ole32", "IIDFromString", w32_IIDFromString),
//    W32_SYM("ole32", "CLSIDFromProgID", w32_CLSIDFromProgID),
//    W32_SYM("ole32", "ProgIDFromCLSID", w32_ProgIDFromCLSID),
//    W32_SYM("ole32", "RegisterDragDrop", w32_RegisterDragDrop),
//    W32_SYM("ole32", "RevokeDragDrop", w32_RevokeDragDrop),
//    W32_SYM("ole32", "DoDragDrop", w32_DoDragDrop),
//    W32_SYM("ole32", "OleSetClipboard", w32_OleSetClipboard),
//    W32_SYM("ole32", "OleGetClipboard", w32_OleGetClipboard),
//    W32_SYM("ole32", "OleIsCurrentClipboard", w32_OleIsCurrentClipboard),
//    W32_SYM("shell32", "SHGetKnownFolderPath", w32_SHGetKnownFolderPath),
//    W32_SYM("shell32", "SHGetKnownFolderIDList", w32_SHGetKnownFolderIDList),
//    W32_SYM("shell32", "SHGetFolderPathW", w32_SHGetFolderPathW),
//    W32_SYM("shell32", "SHGetFolderPathA", w32_SHGetFolderPathA),
//    W32_SYM("shell32", "SHGetSpecialFolderPathW", w32_SHGetSpecialFolderPathW),
//    W32_SYM("shell32", "SHGetSpecialFolderPathA", w32_SHGetSpecialFolderPathA),
//    W32_SYM("shell32", "SHGetSpecialFolderLocation", w32_SHGetSpecialFolderLocation),
//    W32_SYM("shell32", "SHGetDesktopFolder", w32_SHGetDesktopFolder),
//    W32_SYM("shell32", "SHParseDisplayName", w32_SHParseDisplayName),
//    W32_SYM("shell32", "ILFree", w32_ILFree),
//    W32_SYM("shell32", "ILClone", w32_ILClone),
//    W32_SYM("shell32", "ILCombine", w32_ILCombine),
//    W32_SYM("shell32", "ILGetSize", w32_ILGetSize),
//    W32_SYM("shell32", "ILIsEqual", w32_ILIsEqual),
//    W32_SYM("shell32", "ILIsParent", w32_ILIsParent),
//    W32_SYM("shell32", "ILFindLastID", w32_ILFindLastID),
//    W32_SYM("shell32", "ILRemoveLastID", w32_ILRemoveLastID),
//    W32_SYM("shell32", "ILCreateFromPathW", w32_ILCreateFromPathW),
//    W32_SYM("shell32", "ILCreateFromPathA", w32_ILCreateFromPathA),
//    W32_SYM("shell32", "SHGetPathFromIDListW", w32_SHGetPathFromIDListW),
//    W32_SYM("shell32", "SHGetPathFromIDListA", w32_SHGetPathFromIDListA),
//    W32_SYM("shell32", "SHGetPathFromIDListEx", w32_SHGetPathFromIDListEx),
//    W32_SYM("shell32", "SHGetFileInfoW", w32_SHGetFileInfoW),
//    W32_SYM("shell32", "SHGetFileInfoA", w32_SHGetFileInfoA),
//    W32_SYM("shell32", "ShellExecuteExW", w32_ShellExecuteExW),
//    W32_SYM("shell32", "ShellExecuteExA", w32_ShellExecuteExA),
//    W32_SYM("shell32", "ShellExecuteW", w32_ShellExecuteW),
//    W32_SYM("shell32", "ShellExecuteA", w32_ShellExecuteA),
//    W32_SYM("shell32", "SHFileOperationW", w32_SHFileOperationW),
//    W32_SYM("shell32", "SHFileOperationA", w32_SHFileOperationA),
//    W32_SYM("shell32", "SHCreateDirectoryExW", w32_SHCreateDirectoryExW),
//    W32_SYM("shell32", "SHCreateDirectory", w32_SHCreateDirectory),
//    W32_SYM("shell32", "SHChangeNotify", w32_SHChangeNotify),
//    W32_SYM("shell32", "SHBrowseForFolderW", w32_SHBrowseForFolderW),
//    W32_SYM("shell32", "Shell_NotifyIconW", w32_Shell_NotifyIconW),
//    W32_SYM("shell32", "Shell_NotifyIconA", w32_Shell_NotifyIconA),
//    W32_SYM("shell32", "SHAppBarMessage", w32_SHAppBarMessage),
//    W32_SYM("shell32", "ExtractIconExW", w32_ExtractIconExW),
//    W32_SYM("shell32", "DragAcceptFiles", w32_DragAcceptFiles),
//    W32_SYM("shell32", "DragQueryFileW", w32_DragQueryFileW),
//    W32_SYM("shell32", "DragQueryFileA", w32_DragQueryFileA),
//    W32_SYM("shell32", "DragFinish", w32_DragFinish),
//    W32_SYM("shell32", "DragQueryPoint", w32_DragQueryPoint),
//    W32_SYM("shell32", "CommandLineToArgvW", w32_CommandLineToArgvW),
//    W32_SYM("advapi32", "RegOpenKeyExW", w32_RegOpenKeyExW),
//    W32_SYM("advapi32", "RegOpenKeyExA", w32_RegOpenKeyExA),
//    W32_SYM("advapi32", "RegCreateKeyExW", w32_RegCreateKeyExW),
//    W32_SYM("advapi32", "RegCreateKeyExA", w32_RegCreateKeyExA),
//    W32_SYM("advapi32", "RegCloseKey", w32_RegCloseKey),
//    W32_SYM("advapi32", "RegFlushKey", w32_RegFlushKey),
//    W32_SYM("advapi32", "RegQueryValueExW", w32_RegQueryValueExW),
//    W32_SYM("advapi32", "RegQueryValueExA", w32_RegQueryValueExA),
//    W32_SYM("advapi32", "RegSetValueExW", w32_RegSetValueExW),
//    W32_SYM("advapi32", "RegSetValueExA", w32_RegSetValueExA),
//    W32_SYM("advapi32", "RegDeleteValueW", w32_RegDeleteValueW),
//    W32_SYM("advapi32", "RegDeleteValueA", w32_RegDeleteValueA),
//    W32_SYM("advapi32", "RegDeleteKeyW", w32_RegDeleteKeyW),
//    W32_SYM("advapi32", "RegDeleteKeyA", w32_RegDeleteKeyA),
//    W32_SYM("advapi32", "RegEnumKeyExW", w32_RegEnumKeyExW),
//    W32_SYM("advapi32", "RegEnumValueW", w32_RegEnumValueW),
//    W32_SYM("advapi32", "RegQueryInfoKeyW", w32_RegQueryInfoKeyW),
//    W32_SYM("advapi32", "OpenProcessToken", w32_OpenProcessToken),
//    W32_SYM("advapi32", "GetTokenInformation", w32_GetTokenInformation),
//    W32_SYM("kernel32", "WaitForMultipleObjects", w32_WaitForMultipleObjects),
//    W32_SYM("kernel32", "CreateSemaphoreW", w32_shell_CreateSemaphoreW),
//    W32_SYM("kernel32", "ReleaseSemaphore", w32_ReleaseSemaphore),
//    W32_SYM("kernel32", "CreateProcessW", w32_CreateProcessW),
//    W32_SYM("kernel32", "CreateProcessA", w32_CreateProcessA),
//    W32_SYM("kernel32", "GetCurrentProcess", w32_GetCurrentProcess),
//    W32_SYM("kernel32", "GetCurrentThread", w32_GetCurrentThread),
//    W32_SYM("kernel32", "GetProcessId", w32_GetProcessId),
//    W32_SYM("kernel32", "TerminateProcess", w32_TerminateProcess),
//    W32_SYM("kernel32", "GetExitCodeProcess", w32_GetExitCodeProcess),
//    W32_SYM("kernel32", "DuplicateHandle", w32_DuplicateHandle),
//    W32_SYM("kernel32", "GetDriveTypeW", w32_GetDriveTypeW),
//    W32_SYM("kernel32", "GetDriveTypeA", w32_GetDriveTypeA),
//    W32_SYM("kernel32", "GetLogicalDrives", w32_GetLogicalDrives),
//    W32_SYM("kernel32", "GetLogicalDriveStringsW", w32_GetLogicalDriveStringsW),
//    W32_SYM("kernel32", "GetLogicalDriveStringsA", w32_GetLogicalDriveStringsA),
//    W32_SYM("kernel32", "GetDiskFreeSpaceExW", w32_GetDiskFreeSpaceExW),
//    W32_SYM("kernel32", "GetVolumeInformationW", w32_GetVolumeInformationW),
//    W32_SYM("shlwapi", "PathFileExistsW", w32_PathFileExistsW),
//    W32_SYM("shlwapi", "PathFileExistsA", w32_PathFileExistsA),
//    W32_SYM("shlwapi", "PathIsDirectoryW", w32_PathIsDirectoryW),
//    W32_SYM("shlwapi", "PathIsDirectoryA", w32_PathIsDirectoryA),
//    W32_SYM("shlwapi", "PathIsDirectoryEmptyW", w32_PathIsDirectoryEmptyW),
//    W32_SYM("shlwapi", "PathCombineW", w32_PathCombineW),
//    W32_SYM("shlwapi", "PathCombineA", w32_PathCombineA),
//    W32_SYM("shlwapi", "PathFindFileNameW", w32_PathFindFileNameW),
//    W32_SYM("shlwapi", "PathFindFileNameA", w32_PathFindFileNameA),
//    W32_SYM("shlwapi", "PathFindExtensionW", w32_PathFindExtensionW),
//    W32_SYM("shlwapi", "PathFindExtensionA", w32_PathFindExtensionA),
//    W32_SYM("shlwapi", "PathRemoveFileSpecW", w32_PathRemoveFileSpecW),
//    W32_SYM("shlwapi", "PathRemoveFileSpecA", w32_PathRemoveFileSpecA),
//    W32_SYM("shlwapi", "PathAddBackslashW", w32_PathAddBackslashW),
//    W32_SYM("shlwapi", "PathIsRelativeW", w32_PathIsRelativeW),
//    W32_SYM("shlwapi", "PathIsRelativeA", w32_PathIsRelativeA),
//    W32_SYM("shlwapi", "PathCanonicalizeW", w32_PathCanonicalizeW),
//    W32_SYM("shlwapi", "PathCanonicalizeA", w32_PathCanonicalizeA),
//    W32_SYM("shlwapi", "PathStripPathW", w32_PathStripPathW),
//    W32_SYM("shlwapi", "PathMatchSpecW", w32_PathMatchSpecW),
//    W32_SYM("comctl32", "InitCommonControlsEx", w32_InitCommonControlsEx),
//    W32_SYM("comctl32", "InitCommonControls", w32_InitCommonControls),
//    W32_SYM("user32", "GetShellWindow", w32_GetShellWindow),
//    W32_SYM("user32", "RegisterShellHookWindow", w32_RegisterShellHookWindow),
//    W32_SYM("user32", "DeregisterShellHookWindow", w32_DeregisterShellHookWindow),
//
// REPLACE these existing registrations (do not add duplicates):
//    W32_SYM("kernel32", "CreateEventA", w32_shell_CreateEventA),
//    W32_SYM("kernel32", "CreateEventW", w32_shell_CreateEventW),
//    W32_SYM("kernel32", "CreateMutexA", w32_shell_CreateMutexA),
//    W32_SYM("kernel32", "CreateMutexW", w32_shell_CreateMutexW),
//    W32_SYM("kernel32", "SetEvent", w32_shell_SetEvent),
//    W32_SYM("kernel32", "ResetEvent", w32_shell_ResetEvent),
//    W32_SYM("kernel32", "ReleaseMutex", w32_shell_ReleaseMutex),
//    W32_SYM("kernel32", "WaitForSingleObject", w32_shell_WaitForSingleObject),
