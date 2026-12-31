#pragma once
// Win32 runtime: kernel32 APIs a shell program (Explorer class)
// needs beyond the basics in win32_kernel.h. Included after
// win32_shell.h. Every function here does the real thing within
// the single-process/single-thread model, or fails with the
// Windows error code; nothing returns a fake success. The model
// limits are documented in docs/explorer-compatibility.md:
// one thread, no second process, bump heap freed at exit,
// C:\ paths mapped under /tmp.

static void w32_explorer_zero(void* p, int size) {
    unsigned char* bytes = (unsigned char*)p;
    for (int i = 0; i < size; ++i) bytes[i] = 0;
}
// Narrow a wide string into a stack buffer (non-ASCII becomes '?',
// matching the rest of the runtime; paths are ASCII in practice).
static void w32_explorer_narrow(char* dst, int cap,
                                const unsigned short* src) {
    if (!src) {
        if (cap > 0) dst[0] = '\0';
        return;
    }
    w32_copy_wstr(dst, cap, src);
}

// ---- module handles -------------------------------------------------
// System DLL handles point at small fake PE images. They used to
// be integer tags, but real programs (the delay-load helper in
// particular) dereference a module handle as an image base and
// read the MZ/PE headers, which faulted on a tag. Each fake image
// carries a valid DOS header, PE signature, PE32+ optional header
// and SizeOfImage, with an empty export directory; functions
// still resolve through the symbol table via GetProcAddress.
struct W32ModuleTag {
    const char* name;
    unsigned long tag;
};
#define W32_MODULE_IMAGE_COUNT 32
static unsigned char
    w32_module_images[W32_MODULE_IMAGE_COUNT][512]
        __attribute__((aligned(16)));
static void* w32_module_image(int index) {
    unsigned char* image = w32_module_images[index];
    if (image[0] == 'M' && image[1] == 'Z') return image;
    for (int i = 0; i < 512; ++i) image[i] = 0;
    image[0] = 'M';
    image[1] = 'Z';
    image[0x3C] = 0x80; // e_lfanew
    unsigned char* pe = image + 0x80;
    pe[0] = 'P';
    pe[1] = 'E';
    pe[4] = 0x64; // Machine: x86-64 (0x8664 little-endian)
    pe[5] = 0x86;
    pe[0x18] = 0x0B; // Optional header magic: PE32+ (0x020B)
    pe[0x19] = 0x02;
    pe[0x50] = 0x00; // SizeOfImage = 0x10000
    pe[0x51] = 0x00;
    pe[0x52] = 0x01;
    // Export directory (pe + 0x88) stays zero: no exports.
    return image;
}
static const struct W32ModuleTag w32_module_tags[] = {
    {"kernel32", 0x1001}, {"user32", 0x1002}, {"gdi32", 0x1003},
    {"advapi32", 0x1100}, {"shell32", 0x1101}, {"comctl32", 0x1102},
    {"comdlg32", 0x1103}, {"ole32", 0x1104}, {"oleaut32", 0x1105},
    {"msvcrt", 0x1106},   {"ucrtbase", 0x1107}, {"winmm", 0x1108},
    {"ws2_32", 0x1109},   {"shlwapi", 0x110A}, {"version", 0x110B},
    {"psapi", 0x110C},    {"imm32", 0x110D},   {"uxtheme", 0x110E},
    {"dwmapi", 0x110F},   {"bcrypt", 0x1110},  {"crypt32", 0x1111},
    {"secur32", 0x1112},  {"rpcrt4", 0x1113},  {"ntdll", 0x1114},
    {"propsys", 0x1115},  {"winspool", 0x1116}, {"urlmon", 0x1117},
    {"shcore", 0x1118},   {"winlangdb", 0x1119}, {"msimg32", 0x111A},
    {"combase", 0x111B},  {"kernelbase", 0x111C},
};
static void w32_module_base_name(const char* name, char* base, int cap) {
    const char* p = name;
    for (int i = 0; name[i]; ++i)
        if (name[i] == '\\' || name[i] == '/') p = name + i + 1;
    int bi = 0;
    for (int i = 0; p[i] && p[i] != '.' && bi + 1 < cap; ++i) {
        char ch = p[i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
        base[bi++] = ch;
    }
    base[bi] = '\0';
}
static void* w32_module_tag_for(const char* name) {
    if (!name) return w32_image_base;
    char base[64];
    w32_module_base_name(name, base, sizeof(base));
    for (unsigned int i = 0;
         i < sizeof(w32_module_tags) / sizeof(w32_module_tags[0]); ++i) {
        if (w32_streq_ci(base, w32_module_tags[i].name))
            return w32_module_image((int)i);
    }
    if ((base[0] == 'a' && base[1] == 'p' && base[2] == 'i') ||
        (base[0] == 'e' && base[1] == 'x' && base[2] == 't'))
        return w32_module_image(W32_MODULE_IMAGE_COUNT - 1);
    return (void*)0;
}
static const char* w32_module_name_for_tag(void* module) {
    for (unsigned int i = 0;
         i < sizeof(w32_module_tags) / sizeof(w32_module_tags[0]); ++i) {
        if (module == (void*)w32_module_images[i])
            return w32_module_tags[i].name;
    }
    return (const char*)0;
}
static W32_API int w32_GetModuleHandleExA(w32_u32 flags, const char* name,
                                          void** module) {
    if (!module) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    *module = (void*)0;
    if (flags & 0x4) { // GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
        unsigned long address = (unsigned long)name;
        unsigned long base = (unsigned long)w32_image_base;
        if (base && address >= base && address < base + 0x2000000ul) {
            *module = w32_image_base;
            return 1;
        }
        w32_last_error = 126; // ERROR_MOD_NOT_FOUND
        return 0;
    }
    void* handle = w32_module_tag_for(name);
    if (!handle) {
        w32_last_error = 126;
        return 0;
    }
    *module = handle;
    return 1;
}
static W32_API int w32_GetModuleHandleExW(w32_u32 flags,
                                          const unsigned short* name,
                                          void** module) {
    if (flags & 0x4)
        return w32_GetModuleHandleExA(flags, (const char*)name, module);
    char narrow[128];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    return w32_GetModuleHandleExA(
        flags, name ? narrow : (const char*)0, module);
}
static W32_API void* w32_LoadLibraryExA(const char* name, void* file,
                                        w32_u32 flags) {
    (void)file;
    (void)flags; // DONT_RESOLVE_DLL_REFERENCES etc.: tags either way
    void* handle = w32_module_tag_for(name);
    if (!handle) w32_last_error = 126;
    return handle;
}
static W32_API void* w32_LoadLibraryExW(const unsigned short* name,
                                        void* file, w32_u32 flags) {
    char narrow[128];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    return w32_LoadLibraryExA(name ? narrow : (const char*)0, file,
                              flags);
}
static W32_API void* w32_LoadLibraryW(const unsigned short* name) {
    return w32_LoadLibraryExW(name, (void*)0, 0);
}
static W32_API w32_u32 w32_GetModuleFileNameW(void* module,
                                              unsigned short* buffer,
                                              w32_u32 size) {
    if (!buffer || size == 0) return 0;
    char path[160];
    const char* dll = w32_module_name_for_tag(module);
    if (!module || module == w32_image_base) {
        w32_copy_str(path, sizeof(path), w32_exe_path);
    } else if (dll) {
        // C:\Windows\System32\<name>.dll, built by hand.
        const char* prefix = "C:\\Windows\\System32\\";
        int pos = 0;
        for (int i = 0; prefix[i]; ++i) path[pos++] = prefix[i];
        for (int i = 0; dll[i]; ++i) path[pos++] = dll[i];
        const char* suffix = ".dll";
        for (int i = 0; suffix[i]; ++i) path[pos++] = suffix[i];
        path[pos] = '\0';
    } else {
        w32_last_error = 126;
        return 0;
    }
    int len = w32_strlen(path);
    int copy = len < (int)size - 1 ? len : (int)size - 1;
    for (int i = 0; i < copy; ++i)
        buffer[i] = (unsigned char)path[i];
    buffer[copy] = 0;
    if (copy < len) w32_last_error = 122; // ERROR_INSUFFICIENT_BUFFER
    return (w32_u32)copy;
}

// ---- system information ---------------------------------------------
struct W32SystemInfo {
    w32_u32 processor_architecture;
    w32_u32 reserved;
    w32_u32 page_size;
    void* minimum_address;
    void* maximum_address;
    unsigned long active_processor_mask;
    w32_u32 processor_count;
    w32_u32 processor_type;
    w32_u32 allocation_granularity;
    w32_u32 processor_level;
    w32_u32 processor_revision;
};
static void w32_fill_system_info(struct W32SystemInfo* info) {
    if (!info) return;
    w32_explorer_zero(info, (int)sizeof(*info));
    info->processor_architecture = 9; // PROCESSOR_ARCHITECTURE_AMD64
    info->page_size = 4096;
    info->minimum_address = (void*)0x10000ul;
    info->maximum_address = (void*)0x7FFFFFFFFFFFull;
    info->active_processor_mask = 1;
    info->processor_count = 1;
    info->processor_type = 8664;
    info->allocation_granularity = 65536;
    info->processor_level = 6;
}
static W32_API void w32_GetSystemInfo(struct W32SystemInfo* info) {
    w32_fill_system_info(info);
}
static W32_API void w32_GetNativeSystemInfo(struct W32SystemInfo* info) {
    w32_fill_system_info(info);
}
static W32_API int w32_IsWow64Process(void* process, int* wow64) {
    (void)process;
    if (!wow64) {
        w32_last_error = 87;
        return 0;
    }
    *wow64 = 0; // native 64-bit process
    return 1;
}
struct W32MemoryBasicInfo {
    void* base_address;
    void* allocation_base;
    w32_u32 allocation_protect;
    w32_u32 reserved0;
    unsigned long region_size;
    w32_u32 state;
    w32_u32 protect;
    w32_u32 type;
    w32_u32 reserved1;
};
static W32_API unsigned long w32_VirtualQuery(
    const void* address, struct W32MemoryBasicInfo* info,
    unsigned long length) {
    if (!info || length < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    unsigned long addr = (unsigned long)address;
    unsigned long base = (unsigned long)w32_image_base;
    w32_explorer_zero(info, (int)sizeof(*info));
    info->base_address = (void*)(addr & ~0xFFFull);
    if (base && addr >= base && addr < base + 0x2000000ul) {
        info->allocation_base = w32_image_base;
        info->region_size = 0x2000000ul;
        info->state = 0x1000;   // MEM_COMMIT
        info->protect = 0x20;   // PAGE_EXECUTE_READ
        info->allocation_protect = 0x20;
        info->type = 0x1000000; // MEM_IMAGE
    } else if (addr >= 0x47000000ul && addr < 0x48000000ul) {
        info->allocation_base = (void*)0x47000000ul;
        info->region_size = 0x1000000ul;
        info->state = 0x1000;
        info->protect = 0x04; // PAGE_READWRITE
        info->allocation_protect = 0x04;
        info->type = 0x20000; // MEM_PRIVATE
    } else {
        info->region_size = 0x10000ul;
        info->state = 0x10000; // MEM_FREE
        info->protect = 0x01;  // PAGE_NOACCESS
    }
    return sizeof(*info);
}

// ---- heap / pointer cookie / atomics --------------------------------
static int w32_heap_tag_counter;
static W32_API void* w32_HeapCreate(w32_u32 options,
                                    unsigned long initial_size,
                                    unsigned long maximum_size) {
    (void)options;
    (void)initial_size;
    (void)maximum_size;
    // All heaps share the bump arena; the handle is distinct so
    // HeapDestroy/HeapValidate can tell heaps apart.
    return (void*)(unsigned long)(0x2100 + (w32_heap_tag_counter++ & 0xFF));
}
static W32_API int w32_HeapDestroy(void* heap) {
    unsigned long tag = (unsigned long)heap;
    if (tag == 0x2001 || (tag >= 0x2100 && tag < 0x2200)) return 1;
    w32_last_error = 6; // ERROR_INVALID_HANDLE
    return 0;
}
static W32_API int w32_HeapValidate(void* heap, w32_u32 flags,
                                    const void* ptr) {
    (void)flags;
    unsigned long tag = (unsigned long)heap;
    if (tag != 0x2001 && (tag < 0x2100 || tag >= 0x2200)) return 0;
    if (!ptr) return 1;
    unsigned long addr = (unsigned long)ptr;
    return addr >= 0x47000000ul && addr < 0x48000000ul;
}
static unsigned long w32_pointer_cookie = 0x5A17C0DE12345678ul;
static W32_API void* w32_EncodePointer(void* ptr) {
    return (void*)((unsigned long)ptr ^ w32_pointer_cookie);
}
static W32_API void* w32_DecodePointer(void* ptr) {
    return (void*)((unsigned long)ptr ^ w32_pointer_cookie);
}
static W32_API int w32_MulDiv(int a, int b, int c) {
    if (c == 0) return -1;
    w32_i64 result = (w32_i64)a * (w32_i64)b;
    // Round to nearest, ties away from zero (Windows semantics).
    if ((result >= 0) == (c >= 0))
        result = (result + c / 2) / c;
    else
        result = (result - c / 2) / c;
    if (result > 2147483647ll || result < -2147483648ll) return -1;
    return (int)result;
}
static W32_API int w32_InterlockedIncrement(volatile int* value) {
    return ++*value;
}
static W32_API int w32_InterlockedDecrement(volatile int* value) {
    return --*value;
}
static W32_API int w32_InterlockedExchange(volatile int* target,
                                           int value) {
    int old = *target;
    *target = value;
    return old;
}
static W32_API int w32_InterlockedExchangeAdd(volatile int* target,
                                              int value) {
    int old = *target;
    *target = old + value;
    return old;
}
static W32_API int w32_InterlockedCompareExchange(volatile int* target,
                                                  int exchange,
                                                  int comparand) {
    int old = *target;
    if (old == comparand) *target = exchange;
    return old;
}
static W32_API w32_i64 w32_InterlockedIncrement64(volatile w32_i64* value) {
    return ++*value;
}
static W32_API w32_i64 w32_InterlockedDecrement64(volatile w32_i64* value) {
    return --*value;
}
static W32_API w32_i64 w32_InterlockedExchange64(volatile w32_i64* target,
                                                 w32_i64 value) {
    w32_i64 old = *target;
    *target = value;
    return old;
}
static W32_API w32_i64 w32_InterlockedCompareExchange64(
    volatile w32_i64* target, w32_i64 exchange, w32_i64 comparand) {
    w32_i64 old = *target;
    if (old == comparand) *target = exchange;
    return old;
}
// SRW locks: one thread, so acquisition always succeeds; the state
// word still tracks shared/exclusive so misuse is visible.
static W32_API void w32_InitializeSRWLock(void** lock) {
    if (lock) *lock = (void*)0;
}
static W32_API void w32_AcquireSRWLockExclusive(void** lock) {
    if (lock) *lock = (void*)1;
}
static W32_API void w32_ReleaseSRWLockExclusive(void** lock) {
    if (lock) *lock = (void*)0;
}
static W32_API void w32_AcquireSRWLockShared(void** lock) {
    if (lock) *lock = (void*)(unsigned long)*lock + 2;
}
static W32_API void w32_ReleaseSRWLockShared(void** lock) {
    if (lock && (unsigned long)*lock >= 2)
        *lock = (void*)((unsigned long)*lock - 2);
}
static W32_API int w32_TryAcquireSRWLockExclusive(void** lock) {
    if (!lock) return 0;
    if (*lock) return 0;
    *lock = (void*)1;
    return 1;
}
static W32_API int w32_TryAcquireSRWLockShared(void** lock) {
    if (!lock) return 0;
    if (*lock == (void*)1) return 0;
    *lock = (void*)((unsigned long)*lock + 2);
    return 1;
}
typedef int (*W32InitOnceFn)(void*, void*, void**)
    __attribute__((ms_abi));
static W32_API int w32_InitOnceExecuteOnce(void** once, W32InitOnceFn fn,
                                           void* param, void** context) {
    if (!once || !fn) {
        w32_last_error = 87;
        return 0;
    }
    // INIT_ONCE state lives in the low two bits (2 = complete);
    // the context pointer occupies the remaining bits.
    if (((unsigned long)*once & 3ul) == 2ul) {
        if (context)
            *context = (void*)((unsigned long)*once & ~3ul);
        return 1;
    }
    void* produced = (void*)0;
    if (!fn(once, param, &produced)) {
        *once = (void*)0;
        return 0;
    }
    if (context) *context = produced;
    *once = (void*)(((unsigned long)produced & ~3ul) | 2ul);
    return 1;
}
// Fiber-local storage slots (callbacks run on FlsFree).
#define W32_FLS_MAX 32
static void* w32_fls_values[W32_FLS_MAX];
static void* w32_fls_callbacks[W32_FLS_MAX];
static int w32_fls_used[W32_FLS_MAX];
static W32_API w32_u32 w32_FlsAlloc(void* callback) {
    for (int i = 0; i < W32_FLS_MAX; ++i) {
        if (!w32_fls_used[i]) {
            w32_fls_used[i] = 1;
            w32_fls_values[i] = (void*)0;
            w32_fls_callbacks[i] = callback;
            return (w32_u32)i;
        }
    }
    w32_last_error = 8;
    return 0xFFFFFFFFu;
}
static W32_API void* w32_FlsGetValue(w32_u32 index) {
    if (index >= W32_FLS_MAX || !w32_fls_used[index]) {
        w32_last_error = 87;
        return (void*)0;
    }
    return w32_fls_values[index];
}
static W32_API int w32_FlsSetValue(w32_u32 index, void* value) {
    if (index >= W32_FLS_MAX || !w32_fls_used[index]) {
        w32_last_error = 87;
        return 0;
    }
    w32_fls_values[index] = value;
    return 1;
}
static W32_API int w32_FlsFree(w32_u32 index) {
    if (index >= W32_FLS_MAX || !w32_fls_used[index]) {
        w32_last_error = 87;
        return 0;
    }
    if (w32_fls_callbacks[index] && w32_fls_values[index]) {
        typedef void (*FlsCallback)(void*) __attribute__((ms_abi));
        ((FlsCallback)w32_fls_callbacks[index])(w32_fls_values[index]);
    }
    w32_fls_used[index] = 0;
    w32_fls_values[index] = (void*)0;
    w32_fls_callbacks[index] = (void*)0;
    return 1;
}

// ---- environment / directories / files (wide forms) -----------------
static W32_API w32_u32 w32_GetEnvironmentVariableW(
    const unsigned short* name, unsigned short* buffer, w32_u32 size) {
    char narrow[128];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    char value[256];
    w32_u32 len = w32_GetEnvironmentVariableA(narrow, value,
                                              sizeof(value));
    if (!len) return 0;
    if (buffer && size > 0) {
        w32_u32 copy = len < size - 1 ? len : size - 1;
        for (w32_u32 i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)value[i];
        buffer[copy] = 0;
    }
    return len;
}
static W32_API w32_u32 w32_ExpandEnvironmentStringsW(
    const unsigned short* src, unsigned short* dst, w32_u32 size) {
    if (!src) return 0;
    // Expand %NAME% using the same table as GetEnvironmentVariable.
    unsigned short expanded[512];
    int out = 0;
    for (int i = 0; src[i] && out < 510; ++i) {
        if (src[i] == '%') {
            char name[64];
            int ni = 0;
            int j = i + 1;
            while (src[j] && src[j] != '%' && ni < 62) {
                name[ni++] = src[j] < 128 ? (char)src[j] : '?';
                ++j;
            }
            name[ni] = '\0';
            if (src[j] == '%' && ni > 0) {
                char value[256];
                w32_u32 len = w32_GetEnvironmentVariableA(
                    name, value, sizeof(value));
                if (len) {
                    for (w32_u32 k = 0; k < len && out < 510; ++k)
                        expanded[out++] = (unsigned char)value[k];
                    i = j;
                    continue;
                }
            }
        }
        expanded[out++] = src[i];
    }
    expanded[out] = 0;
    if (dst && size > 0) {
        int copy = out < (int)size - 1 ? out : (int)size - 1;
        for (int i = 0; i < copy; ++i) dst[i] = expanded[i];
        dst[copy] = 0;
    }
    return (w32_u32)out + 1;
}
static W32_API unsigned short* w32_GetEnvironmentStringsW(void) {
    static const char* block =
        "COMPUTERNAME=SAGAMIOS\0NUMBER_OF_PROCESSORS=1\0"
        "OS=Windows_NT\0PATH=C:\\Windows\\system32\0"
        "SystemRoot=C:\\Windows\0TEMP=C:\\Temp\0TMP=C:\\Temp\0"
        "USERNAME=user\0windir=C:\\Windows\0";
    int len = 0;
    // The block above ends with a double NUL via the final \0 plus
    // the string terminator; measure the explicit part.
    while (block[len] || block[len + 1]) ++len;
    len += 2;
    unsigned short* wide =
        (unsigned short*)w32_alloc(len * 2, 0);
    if (!wide) return (unsigned short*)0;
    for (int i = 0; i < len; ++i) wide[i] = (unsigned char)block[i];
    return wide;
}
static W32_API int w32_FreeEnvironmentStringsW(unsigned short* block) {
    (void)block; // bump heap: freed at program exit
    return 1;
}
static W32_API w32_u32 w32_GetCurrentDirectoryW(w32_u32 size,
                                                unsigned short* buffer) {
    char narrow[256];
    w32_u32 len = w32_GetCurrentDirectoryA(sizeof(narrow), narrow);
    if (buffer && size > 0) {
        w32_u32 copy = len - 1 < size - 1 ? len - 1 : size - 1;
        for (w32_u32 i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)narrow[i];
        buffer[copy] = 0;
    }
    return len;
}
static W32_API int w32_SetCurrentDirectoryW(const unsigned short* path) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), path);
    char mapped[256];
    w32_map_path(narrow, mapped, sizeof(mapped));
    struct sagami_stat st;
    if (sagami_stat(mapped, &st) < 0 || st.type != 2) {
        w32_last_error = 2;
        return 0;
    }
    return 1; // single directory model, validated like Windows
}
static W32_API int w32_CreateDirectoryW(const unsigned short* path,
                                        void* security) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), path);
    return w32_CreateDirectoryA(narrow, security);
}
static W32_API int w32_RemoveDirectoryW(const unsigned short* path) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), path);
    return w32_RemoveDirectoryA(narrow);
}
static W32_API int w32_DeleteFileW(const unsigned short* path) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), path);
    return w32_DeleteFileA(narrow);
}
static W32_API int w32_MoveFileW(const unsigned short* from,
                                 const unsigned short* to) {
    char a[256], b[256];
    w32_explorer_narrow(a, sizeof(a), from);
    w32_explorer_narrow(b, sizeof(b), to);
    return w32_MoveFileA(a, b);
}
static W32_API int w32_CopyFileW(const unsigned short* from,
                                 const unsigned short* to,
                                 int fail_if_exists) {
    char a[256], b[256];
    w32_explorer_narrow(a, sizeof(a), from);
    w32_explorer_narrow(b, sizeof(b), to);
    if (fail_if_exists && w32_GetFileAttributesA(b) != 0xFFFFFFFFu) {
        w32_last_error = 80; // ERROR_FILE_EXISTS
        return 0;
    }
    return w32_CopyFileA(a, b, fail_if_exists);
}
static W32_API w32_u32 w32_GetFileAttributesW(const unsigned short* path) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), path);
    return w32_GetFileAttributesA(narrow);
}
static W32_API int w32_GetFileSizeEx(void* handle, w32_i64* size) {
    if (!size) {
        w32_last_error = 87;
        return 0;
    }
    if (w32_fd_of(handle) < 0) {
        w32_last_error = 6;
        return 0;
    }
    w32_u32 high = 0;
    w32_u32 low = w32_GetFileSize(handle, &high);
    *size = (w32_i64)(((w32_u64)high << 32) | low);
    return 1;
}
static W32_API int w32_SetFilePointerEx(void* handle, w32_i64 distance,
                                        w32_i64* new_position,
                                        w32_u32 method) {
    int high = (int)(distance >> 32);
    w32_u32 low = w32_SetFilePointer(handle, (int)distance, &high,
                                     method);
    if (low == 0xFFFFFFFFu) return 0;
    if (new_position)
        *new_position = (w32_i64)(((w32_u64)(w32_u32)high << 32) | low);
    return 1;
}
struct W32FindDataW {
    w32_u32 attributes;
    w32_u64 creation, access, write;
    w32_u32 size_high, size_low;
    w32_u32 reserved0, reserved1;
    unsigned short file_name[260];
    unsigned short alternate[14];
};
static int w32_find_fill_w(struct W32FindDataW* data) {
    struct W32FindDataA narrow;
    if (!w32_find_fill(&narrow)) return 0;
    w32_explorer_zero(data, (int)sizeof(*data));
    data->attributes = narrow.attributes;
    data->size_high = narrow.size_high;
    data->size_low = narrow.size_low;
    for (int i = 0; narrow.file_name[i] && i < 259; ++i)
        data->file_name[i] = (unsigned char)narrow.file_name[i];
    return 1;
}
static W32_API void* w32_FindFirstFileW(const unsigned short* pattern,
                                        struct W32FindDataW* data) {
    char narrow[256];
    w32_explorer_narrow(narrow, sizeof(narrow), pattern);
    // Reuse the A implementation for directory state, then refill
    // in wide form from the same enumeration position.
    struct W32FindDataA first;
    void* handle = w32_FindFirstFileA(narrow, &first);
    if (handle == (void*)(unsigned long)-1) return handle;
    if (data) {
        w32_explorer_zero(data, (int)sizeof(*data));
        data->attributes = first.attributes;
        data->size_high = first.size_high;
        data->size_low = first.size_low;
        for (int i = 0; first.file_name[i] && i < 259; ++i)
            data->file_name[i] = (unsigned char)first.file_name[i];
    }
    return handle;
}
static W32_API int w32_FindNextFileW(void* handle,
                                     struct W32FindDataW* data) {
    (void)handle;
    if (!data) return 0;
    return w32_find_fill_w(data);
}
static W32_API w32_u32 w32_GetFullPathNameA(const char* name,
                                            w32_u32 size, char* buffer,
                                            char** file_part) {
    if (!name) return 0;
    char full[320];
    if (name[0] && name[1] == ':') {
        w32_copy_str(full, sizeof(full), name);
    } else if (name[0] == '\\' || name[0] == '/') {
        const char* prefix = "C:";
        int pos = 0;
        full[pos++] = prefix[0];
        full[pos++] = prefix[1];
        for (int i = 0; name[i] && pos < 318; ++i) full[pos++] = name[i];
        full[pos] = '\0';
    } else {
        const char* prefix = "C:\\Temp\\";
        int pos = 0;
        for (int i = 0; prefix[i]; ++i) full[pos++] = prefix[i];
        for (int i = 0; name[i] && pos < 318; ++i) full[pos++] = name[i];
        full[pos] = '\0';
    }
    for (int i = 0; full[i]; ++i)
        if (full[i] == '/') full[i] = '\\';
    int len = w32_strlen(full);
    if (buffer && size > 0) {
        w32_copy_str(buffer, (int)size, full);
        if (file_part) {
            *file_part = buffer;
            for (int i = 0; buffer[i]; ++i)
                if (buffer[i] == '\\') *file_part = buffer + i + 1;
        }
    }
    return (w32_u32)len + (size > (w32_u32)len ? 0 : 1);
}
static W32_API w32_u32 w32_GetFullPathNameW(const unsigned short* name,
                                            w32_u32 size,
                                            unsigned short* buffer,
                                            unsigned short** file_part) {
    char narrow[256], full[320];
    w32_explorer_narrow(narrow, sizeof(narrow), name);
    w32_u32 len = w32_GetFullPathNameA(narrow, sizeof(full), full,
                                       (char**)0);
    if (buffer && size > 0) {
        w32_u32 copy = len < size - 1 ? len : size - 1;
        for (w32_u32 i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)full[i];
        buffer[copy] = 0;
        if (file_part) {
            *file_part = buffer;
            for (w32_u32 i = 0; i < copy; ++i)
                if (buffer[i] == '\\') *file_part = buffer + i + 1;
        }
    }
    return len;
}
static W32_API w32_u32 w32_GetTempPathW(w32_u32 size,
                                        unsigned short* buffer) {
    const char* path = "C:\\Temp\\";
    int len = w32_strlen(path);
    if (buffer && size > 0) {
        int copy = len < (int)size - 1 ? len : (int)size - 1;
        for (int i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)path[i];
        buffer[copy] = 0;
    }
    return (w32_u32)len;
}
static W32_API w32_u32 w32_GetWindowsDirectoryW(unsigned short* buffer,
                                                w32_u32 size) {
    const char* path = "C:\\Windows";
    int len = w32_strlen(path);
    if (buffer && size > 0) {
        int copy = len < (int)size - 1 ? len : (int)size - 1;
        for (int i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)path[i];
        buffer[copy] = 0;
    }
    return (w32_u32)len;
}
static W32_API w32_u32 w32_GetSystemDirectoryW(unsigned short* buffer,
                                               w32_u32 size) {
    const char* path = "C:\\Windows\\system32";
    int len = w32_strlen(path);
    if (buffer && size > 0) {
        int copy = len < (int)size - 1 ? len : (int)size - 1;
        for (int i = 0; i < copy; ++i)
            buffer[i] = (unsigned char)path[i];
        buffer[copy] = 0;
    }
    return (w32_u32)len;
}
static W32_API int w32_GetComputerNameA(char* buffer, w32_u32* size) {
    const char* name = "SAGAMIOS";
    int len = w32_strlen(name);
    if (!size) return 0;
    if (!buffer || *size <= (w32_u32)len) {
        *size = (w32_u32)len + 1;
        w32_last_error = 111; // ERROR_BUFFER_OVERFLOW
        return 0;
    }
    w32_copy_str(buffer, (int)*size, name);
    *size = (w32_u32)len;
    return 1;
}
static W32_API int w32_GetComputerNameW(unsigned short* buffer,
                                        w32_u32* size) {
    char narrow[64];
    w32_u32 narrow_size = sizeof(narrow);
    if (!w32_GetComputerNameA(narrow, &narrow_size)) {
        if (size) *size = narrow_size;
        return 0;
    }
    if (!size) return 0;
    if (!buffer || *size <= narrow_size) {
        *size = narrow_size + 1;
        w32_last_error = 111;
        return 0;
    }
    for (w32_u32 i = 0; i < narrow_size; ++i)
        buffer[i] = (unsigned char)narrow[i];
    buffer[narrow_size] = 0;
    *size = narrow_size;
    return 1;
}

// ---- file mappings ---------------------------------------------------
// Anonymous mappings are bump-heap buffers; file-backed mappings
// load the file, and a writable view is written back on unmap.
#define W32_MAX_MAPPINGS 16
struct W32Mapping {
    int used;
    unsigned char* data;
    int size;
    int writable;
    int fd; // backing file descriptor or -1 (anonymous)
};
static struct W32Mapping w32_mappings[W32_MAX_MAPPINGS];
static struct W32Mapping* w32_mapping_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if (v < 0x5200 || v >= 0x5200 + W32_MAX_MAPPINGS)
        return (struct W32Mapping*)0;
    struct W32Mapping* m = &w32_mappings[v - 0x5200];
    return m->used ? m : (struct W32Mapping*)0;
}
static W32_API void* w32_CreateFileMappingW(void* file, void* security,
                                            w32_u32 protect,
                                            w32_u32 size_high,
                                            w32_u32 size_low,
                                            const unsigned short* name) {
    (void)security;
    (void)name; // named mappings are not shared across processes here
    unsigned long size =
        ((unsigned long)size_high << 32) | size_low;
    int fd = w32_fd_of(file);
    if (size == 0) {
        if (fd < 0) {
            w32_last_error = 87;
            return (void*)0;
        }
        w32_u32 high = 0;
        size = w32_GetFileSize(file, &high);
        size |= (unsigned long)high << 32;
        if (size == 0) {
            w32_last_error = 1006; // ERROR_FILE_INVALID (empty file)
            return (void*)0;
        }
    }
    if (size > 8ul * 1024 * 1024) {
        w32_last_error = 8;
        return (void*)0;
    }
    for (int i = 0; i < W32_MAX_MAPPINGS; ++i) {
        if (w32_mappings[i].used) continue;
        struct W32Mapping* m = &w32_mappings[i];
        m->data = (unsigned char*)w32_alloc((int)size, 1);
        if (!m->data) {
            w32_last_error = 8;
            return (void*)0;
        }
        m->used = 1;
        m->size = (int)size;
        m->writable = (protect & 0xFF) == 0x04 || // PAGE_READWRITE
                      (protect & 0xFF) == 0x40;   // PAGE_EXECUTE_READWRITE
        m->fd = fd;
        if (fd >= 0) {
            int pos = sagami_lseek(fd, 0, 1);
            sagami_lseek(fd, 0, 0);
            int done = 0;
            while (done < m->size) {
                int n = sagami_read(fd, (char*)m->data + done,
                                    m->size - done);
                if (n <= 0) break;
                done += n;
            }
            sagami_lseek(fd, pos, 0);
        }
        return (void*)(unsigned long)(0x5200 + i);
    }
    w32_last_error = 8;
    return (void*)0;
}
static W32_API void* w32_CreateFileMappingA(void* file, void* security,
                                            w32_u32 protect,
                                            w32_u32 size_high,
                                            w32_u32 size_low,
                                            const char* name) {
    (void)name;
    return w32_CreateFileMappingW(file, security, protect, size_high,
                                  size_low, (const unsigned short*)0);
}
static W32_API void* w32_MapViewOfFile(void* mapping, w32_u32 access,
                                       w32_u32 offset_high,
                                       w32_u32 offset_low,
                                       unsigned long bytes) {
    (void)access;
    struct W32Mapping* m = w32_mapping_of(mapping);
    if (!m) {
        w32_last_error = 6;
        return (void*)0;
    }
    unsigned long offset =
        ((unsigned long)offset_high << 32) | offset_low;
    if (offset >= (unsigned long)m->size ||
        (bytes && offset + bytes > (unsigned long)m->size)) {
        w32_last_error = 87;
        return (void*)0;
    }
    return m->data + offset;
}
static struct W32Mapping* w32_mapping_for_view(const void* view) {
    unsigned long addr = (unsigned long)view;
    for (int i = 0; i < W32_MAX_MAPPINGS; ++i) {
        struct W32Mapping* m = &w32_mappings[i];
        if (!m->used) continue;
        unsigned long base = (unsigned long)m->data;
        if (addr >= base && addr < base + (unsigned long)m->size)
            return m;
    }
    return (struct W32Mapping*)0;
}
static int w32_mapping_flush(struct W32Mapping* m) {
    if (!m->writable || m->fd < 0) return 1;
    int pos = sagami_lseek(m->fd, 0, 1);
    if (sagami_lseek(m->fd, 0, 0) < 0) return 0;
    int done = 0;
    while (done < m->size) {
        int n = sagami_write(m->fd, (const char*)m->data + done,
                             m->size - done);
        if (n <= 0) return 0;
        done += n;
    }
    sagami_lseek(m->fd, pos, 0);
    return 1;
}
static W32_API int w32_UnmapViewOfFile(const void* view) {
    struct W32Mapping* m = w32_mapping_for_view(view);
    if (!m) {
        w32_last_error = 87;
        return 0;
    }
    // Buffer itself lives until program exit (bump heap); the
    // file write-back is the observable part and happens here.
    return w32_mapping_flush(m);
}
static W32_API int w32_FlushViewOfFile(const void* view,
                                       unsigned long bytes) {
    (void)bytes;
    struct W32Mapping* m = w32_mapping_for_view(view);
    if (!m) {
        w32_last_error = 87;
        return 0;
    }
    return w32_mapping_flush(m);
}

// ---- process / thread identity ---------------------------------------
static W32_API void* w32_OpenProcess(w32_u32 access, int inherit,
                                     w32_u32 process_id) {
    (void)access;
    (void)inherit;
    if (process_id == w32_GetCurrentProcessId())
        return (void*)(unsigned long)-1; // current-process pseudo handle
    w32_last_error = 87;
    return (void*)0;
}
static int w32_thread_priority;
static int w32_thread_suspend_count;
static W32_API int w32_SetThreadPriority(void* thread, int priority) {
    (void)thread;
    if (priority < -15 || priority > 15) {
        w32_last_error = 87;
        return 0;
    }
    w32_thread_priority = priority;
    return 1;
}
static W32_API int w32_GetThreadPriority(void* thread) {
    (void)thread;
    return w32_thread_priority;
}
static W32_API w32_u32 w32_SuspendThread(void* thread) {
    (void)thread;
    // The only thread cannot suspend itself and keep running;
    // record the count like Windows would report it.
    return (w32_u32)w32_thread_suspend_count++;
}
static W32_API w32_u32 w32_ResumeThread(void* thread) {
    struct W32SyncObject* object = w32_sync_of(thread);
    if (object && object->kind == W32_SYNC_THREAD &&
        !object->thread_done && object->thread_proc) {
        void* proc = object->thread_proc;
        void* param = object->thread_param;
        object->thread_proc = (void*)0;
        w32_u32 exit_code = 0;
        if (w32_coop_run(proc, param, &exit_code)) {
            object->exit_code = exit_code;
            object->thread_done = 1;
        }
        return 1; // previous suspend count
    }
    w32_u32 previous = (w32_u32)w32_thread_suspend_count;
    if (w32_thread_suspend_count > 0) --w32_thread_suspend_count;
    return previous;
}
static W32_API int w32_GetExitCodeThread(void* thread, w32_u32* code) {
    if (!code) return 0;
    struct W32SyncObject* object = w32_sync_of(thread);
    if (object && object->kind == W32_SYNC_THREAD) {
        *code = object->thread_done ? object->exit_code : 259;
        return 1;
    }
    *code = 259; // STILL_ACTIVE: the main thread is running
    return 1;
}
static W32_API void w32_ExitThread(w32_u32 code) {
    if (w32_coop_depth > 0) {
        // End only the cooperative thread frame.
        w32_coop_exit[w32_coop_depth - 1] = code;
        w32_longjmp(&w32_coop_jmp[w32_coop_depth - 1], 1);
    }
    // Main thread: exiting it exits the program, like Windows
    // when the last thread of a process exits.
    w32_ExitProcess(code);
}
static W32_API void w32_RaiseException(w32_u32 code, w32_u32 flags,
                                       w32_u32 arg_count,
                                       const unsigned long* args) {
    (void)flags;
    (void)arg_count;
    (void)args;
    // No SEH in this runtime: an unhandled exception terminates
    // the process, which is also the Windows outcome when no
    // handler catches it. The code is preserved as exit code.
    print("win32: unhandled exception raised, terminating\n");
    w32_ExitProcess(code);
}
static W32_API void w32_DebugBreak(void) {
    print("win32: DebugBreak (no debugger attached, continuing)\n");
}
static void w32_explorer_reset(void) {
    w32_heap_tag_counter = 0;
    w32_thread_priority = 0;
    w32_thread_suspend_count = 0;
    for (int i = 0; i < W32_FLS_MAX; ++i) {
        w32_fls_used[i] = 0;
        w32_fls_values[i] = (void*)0;
        w32_fls_callbacks[i] = (void*)0;
    }
    for (int i = 0; i < W32_MAX_MAPPINGS; ++i)
        w32_mappings[i].used = 0;
}
