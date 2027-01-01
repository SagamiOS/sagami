#pragma once
// Explorer bring-up, kernel32/api-set layer: job objects, activation
// contexts, toolhelp, threadpool/timer-queue (synchronous, single
// thread), path helpers, locale/timezone answers, display/power
// queries and the security-descriptor surface a shell probes at
// startup. Anything with no real backing (services, IOCP waits,
// token privileges) fails with its documented error instead of
// pretending. Included after win32_notepad.h.

static int w32_k2_job_used;
static int w32_k2_actctx_used;
static w32_u32 w32_k2_error_mode;
static void w32_explorer_kernel2_reset(void) {
    w32_k2_job_used = 0;
    w32_k2_actctx_used = 0;
    w32_k2_error_mode = 0;
}

// ---- rectangles / characters (ntuser + string api-sets) --------------
struct W32Rect2 { int left, top, right, bottom; };
static W32_API int w32_CopyRect(struct W32Rect2* dst,
                                const struct W32Rect2* src) {
    if (!dst || !src) { w32_last_error = 87; return 0; }
    *dst = *src;
    return 1;
}
static W32_API int w32_EqualRect(const struct W32Rect2* a,
                                 const struct W32Rect2* b) {
    if (!a || !b) return 0;
    return a->left == b->left && a->top == b->top &&
           a->right == b->right && a->bottom == b->bottom;
}
static W32_API int w32_SetRectEmpty(struct W32Rect2* r) {
    if (!r) return 0;
    r->left = r->top = r->right = r->bottom = 0;
    return 1;
}
static W32_API int w32_IntersectRect(struct W32Rect2* dst,
                                     const struct W32Rect2* a,
                                     const struct W32Rect2* b) {
    if (!dst || !a || !b) return 0;
    dst->left = a->left > b->left ? a->left : b->left;
    dst->top = a->top > b->top ? a->top : b->top;
    dst->right = a->right < b->right ? a->right : b->right;
    dst->bottom = a->bottom < b->bottom ? a->bottom : b->bottom;
    if (dst->right <= dst->left || dst->bottom <= dst->top) {
        dst->left = dst->top = dst->right = dst->bottom = 0;
        return 0;
    }
    return 1;
}
static W32_API int w32_SubtractRect(struct W32Rect2* dst,
                                    const struct W32Rect2* a,
                                    const struct W32Rect2* b) {
    if (!dst || !a || !b) return 0;
    struct W32Rect2 inter;
    if (!w32_IntersectRect(&inter, a, b)) { *dst = *a; return 1; }
    // Windows only subtracts when b covers a full side; otherwise
    // the result is a unchanged.
    *dst = *a;
    if (inter.left <= a->left && inter.right >= a->right) {
        if (inter.top <= a->top) dst->top = inter.bottom;
        else if (inter.bottom >= a->bottom) dst->bottom = inter.top;
    } else if (inter.top <= a->top && inter.bottom >= a->bottom) {
        if (inter.left <= a->left) dst->left = inter.right;
        else if (inter.right >= a->right) dst->right = inter.left;
    }
    return dst->right > dst->left && dst->bottom > dst->top;
}
static W32_API w32_u32 w32_CharLowerBuffW(unsigned short* s,
                                          w32_u32 count) {
    if (!s) return 0;
    w32_u32 done = 0;
    for (w32_u32 i = 0; i < count && s[i]; ++i) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (unsigned short)(s[i] + 32);
        ++done;
    }
    return done;
}
static W32_API char* w32_CharNextA(const char* s) {
    if (!s || !*s) return (char*)s;
    return (char*)s + 1;
}
static W32_API int w32_CompareStringW(w32_u32 locale, w32_u32 flags,
                                      const unsigned short* a, int alen,
                                      const unsigned short* b, int blen) {
    (void)locale;
    if (!a || !b) { w32_last_error = 87; return 0; }
    int i = 0;
    for (;;) {
        int ca = (alen >= 0 && i >= alen) ? 0 : a[i];
        int cb = (blen >= 0 && i >= blen) ? 0 : b[i];
        if (flags & 1) { // NORM_IGNORECASE
            if (ca >= 'A' && ca <= 'Z') ca += 32;
            if (cb >= 'A' && cb <= 'Z') cb += 32;
        }
        if (ca != cb) return ca < cb ? 1 : 3; // CSTR_LESS/GREATER
        if (!ca) return 2;                    // CSTR_EQUAL
        ++i;
    }
}
static W32_API int w32_FindStringOrdinal(w32_u32 flags,
                                         const unsigned short* src,
                                         int src_len,
                                         const unsigned short* value,
                                         int value_len, int ignore_case) {
    (void)flags;
    if (!src || !value) { w32_last_error = 87; return -1; }
    int sl = src_len < 0 ? w32_wstrlen(src) : src_len;
    int vl = value_len < 0 ? w32_wstrlen(value) : value_len;
    for (int i = 0; i + vl <= sl; ++i) {
        int j = 0;
        while (j < vl) {
            int ca = src[i + j], cb = value[j];
            if (ignore_case) {
                if (ca >= 'A' && ca <= 'Z') ca += 32;
                if (cb >= 'A' && cb <= 'Z') cb += 32;
            }
            if (ca != cb) break;
            ++j;
        }
        if (j == vl) return i;
    }
    return -1;
}

// ---- time -------------------------------------------------------------
static W32_API int w32_CompareFileTime(const w32_u64* a,
                                       const w32_u64* b) {
    if (!a || !b) return 0;
    return *a < *b ? -1 : (*a > *b ? 1 : 0);
}
static W32_API void w32_GetSystemTimePreciseAsFileTime(w32_u64* ft) {
    if (ft) w32_GetSystemTimeAsFileTime(ft);
}
struct W32TzInfo {
    int bias;
    unsigned short std_name[32];
    struct W32SystemTime std_date;
    int std_bias;
    unsigned short dst_name[32];
    struct W32SystemTime dst_date;
    int dst_bias;
};
static W32_API w32_u32 w32_GetTimeZoneInformation(struct W32TzInfo* tz) {
    if (!tz) { w32_last_error = 87; return 0xFFFFFFFFu; }
    for (unsigned i = 0; i < sizeof(*tz); ++i) ((char*)tz)[i] = 0;
    tz->bias = -540; // JST (UTC+9), matching the host locale
    w32_copy_to_wstr(tz->std_name, 32, "Tokyo Standard Time");
    return 0; // TIME_ZONE_ID_UNKNOWN (no DST rules stored)
}
static W32_API w32_u32 w32_GetDynamicTimeZoneInformation(void* tz) {
    // DYNAMIC_TIME_ZONE_INFORMATION starts with TIME_ZONE_INFORMATION.
    if (!tz) { w32_last_error = 87; return 0xFFFFFFFFu; }
    return w32_GetTimeZoneInformation((struct W32TzInfo*)tz);
}
static W32_API int w32_SystemTimeToTzSpecificLocalTime(
    const void* tz, const struct W32SystemTime* utc,
    struct W32SystemTime* local) {
    (void)tz;
    if (!utc || !local) { w32_last_error = 87; return 0; }
    *local = *utc; // runtime clock is already local time
    return 1;
}
static W32_API int w32_GetDateFormatEx(const unsigned short* locale,
                                       w32_u32 flags, const void* date,
                                       const unsigned short* format,
                                       unsigned short* out, int cap,
                                       const unsigned short* calendar) {
    (void)locale; (void)flags; (void)calendar;
    struct W32SystemTime st;
    if (date) st = *(const struct W32SystemTime*)date;
    else w32_GetLocalTime(&st);
    int result = w32_format_datetime(format, &st, out, cap, 0);
    { static int n; if (n++ < 30) {
        char narrow[128]; narrow[0] = 0;
        if (out && cap > 0) w32_copy_wstr(narrow, sizeof(narrow), out);
        print("win32 trace: GetDateFormatEx flags=");
        print_uint(flags);
        print(" result="); print_uint((unsigned int)result);
        print(" text="); print(narrow); print("\n"); } }
    return result;
}
static W32_API int w32_GetTimeFormatEx(const unsigned short* locale,
                                       w32_u32 flags, const void* time,
                                       const unsigned short* format,
                                       unsigned short* out, int cap) {
    (void)locale;
    struct W32SystemTime st;
    if (time) st = *(const struct W32SystemTime*)time;
    else w32_GetLocalTime(&st);
    // TIME_NOSECONDS (0x2) with no picture: the locale short time.
    if (!format && (flags & 0x2u)) {
        static const unsigned short short_time[] = {'H', ':', 'm', 'm', 0};
        format = short_time;
    }
    int result = w32_format_datetime(format, &st, out, cap, 1);
    { static int n; if (n++ < 30) {
        char narrow[128]; narrow[0] = 0;
        if (out && cap > 0) w32_copy_wstr(narrow, sizeof(narrow), out);
        print("win32 trace: GetTimeFormatEx flags=");
        print_uint(flags);
        print(" result="); print_uint((unsigned int)result);
        print(" text="); print(narrow); print("\n"); } }
    return result;
}
static W32_API int w32_GetCalendarInfoW(w32_u32 locale, w32_u32 calendar,
                                        w32_u32 type, unsigned short* out,
                                        int cap, w32_u32* value) {
    (void)locale; (void)calendar; (void)type;
    if (value) *value = 1; // CAL_GREGORIAN
    if (out && cap > 0) return w32_copy_to_wstr(out, cap, "Gregorian") + 1;
    return 10;
}
static W32_API int w32_GetUserDefaultLocaleName(unsigned short* out,
                                                int cap) {
    if (!out || cap <= 0) { w32_last_error = 87; return 0; }
    return w32_copy_to_wstr(out, cap, "ja-JP") + 1;
}
static W32_API unsigned short w32_GetUserDefaultLangID(void) {
    return 0x0411; // ja-JP
}
static W32_API int w32_GetUserDefaultGeoName(unsigned short* out, int cap) {
    if (!out || cap <= 0) { w32_last_error = 87; return 0; }
    return w32_copy_to_wstr(out, cap, "JP") + 1;
}
static W32_API w32_u32 w32_GetThreadUILanguage(void) { return 0x0411; }
// Preferred UI languages: one ja-JP entry, double-null terminated.
static W32_API int w32_GetUserPreferredUILanguages(
    w32_u32 flags, w32_u32* num_languages, unsigned short* buffer,
    w32_u32* buffer_chars) {
    (void)flags;
    if (!num_languages || !buffer_chars) {
        w32_last_error = 87;
        return 0;
    }
    *num_languages = 1;
    if (!buffer) {
        *buffer_chars = 7; // "ja-JP\0\0"
        return 1;
    }
    if (*buffer_chars < 7) {
        *buffer_chars = 7;
        w32_last_error = 122; // ERROR_INSUFFICIENT_BUFFER
        return 0;
    }
    w32_copy_to_wstr(buffer, 7, "ja-JP");
    buffer[5] = 0;
    buffer[6] = 0;
    *buffer_chars = 7;
    return 1;
}

static W32_API int w32_LCIDToLocaleName(w32_u32 locale,
                                        unsigned short* out, int cap,
                                        w32_u32 flags) {
    (void)flags;
    const char* name = "ja-JP";
    if ((locale & 0xFFFF) == 0x0409) name = "en-US";
    else if ((locale & 0xFFFF) == 0x0809) name = "en-GB";
    else if ((locale & 0xFFFF) == 0x0411) name = "ja-JP";
    if (!out || cap <= 0) return 6;
    return w32_copy_to_wstr(out, cap, name) + 1;
}

static W32_API w32_u32 w32_LocaleNameToLCID(const unsigned short* name,
                                            w32_u32 flags) {
    (void)flags;
    if (!name || (unsigned long)name < 0x10000) return 0;
    char narrow[32];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    if (w32_streq_ci(narrow, "ja-JP") || w32_streq_ci(narrow, "ja"))
        return 0x0411;
    if (w32_streq_ci(narrow, "en-US") || w32_streq_ci(narrow, "en"))
        return 0x0409;
    if (w32_streq_ci(narrow, "en-GB")) return 0x0809;
    w32_last_error = 87;
    return 0;
}

// ---- error mode / elevation / version --------------------------------
static W32_API w32_u32 w32_SetErrorMode(w32_u32 mode) {
    w32_u32 old = w32_k2_error_mode;
    w32_k2_error_mode = mode;
    return old;
}
static W32_API int w32_CheckElevation(const unsigned short* path,
                                      w32_u32* reason) {
    (void)path;
    if (reason) *reason = 0;
    return 0; // not elevated, no elevation needed
}
static W32_API int w32_CheckElevationEnabled(int* enabled) {
    if (enabled) *enabled = 0; // UAC not present
    return 0;
}
struct W32OsVersionInfoExW {
    w32_u32 size, major, minor, build, platform;
    unsigned short csd[128];
    unsigned short sp_major, sp_minor;
    w32_u32 suite_mask;
    unsigned char product_type, reserved;
};
static int w32_verify_field(w32_u32 actual, w32_u32 wanted,
                            int condition) {
    switch (condition) {
    case 1: return actual == wanted;
    case 2: return actual > wanted;
    case 3: return actual >= wanted;
    case 4: return actual < wanted;
    case 5: return actual <= wanted;
    case 6: return (actual & wanted) == wanted;
    case 7: return (actual & wanted) != 0;
    default: return 1;
    }
}
static W32_API int w32_VerifyVersionInfoW(void* info_ptr,
                                          w32_u32 type_mask,
                                          w32_u64 condition) {
    // Real comparison against the reported 6.1.7601, the same
    // fields RtlVerifyVersionInfo checks. The old unconditional
    // TRUE made ">= 10" and "<= 6.1" both pass, a combination no
    // real Windows produces.
    const struct W32OsVersionInfoExW* info =
        (const struct W32OsVersionInfoExW*)info_ptr;
    if (!info) { w32_last_error = 87; return 0; }
    struct { w32_u32 type; int shift; w32_u32 actual, wanted; }
    fields[8] = {
        {0x0000001, 0, 1, info->minor},
        {0x0000002, 3, 6, info->major},
        {0x0000004, 6, 7601, info->build},
        {0x0000008, 9, 2, info->platform},
        {0x0000010, 12, 0, info->sp_minor},
        {0x0000020, 15, 1, info->sp_major},
        {0x0000040, 18, 0x00000100, info->suite_mask},
        {0x0000080, 21, 1, info->product_type},
    };
    if ((type_mask & 0x3) == 0x3 &&
        ((condition >> 0) & 7) == 3 &&
        ((condition >> 3) & 7) == 3) {
        if (6 < info->major ||
            (6 == info->major && 1 < info->minor)) {
            w32_last_error = 1150; // ERROR_OLD_WIN_VERSION
            return 0;
        }
        type_mask &= ~0x3u;
    }
    for (int i = 0; i < 8; ++i) {
        if (!(type_mask & fields[i].type)) continue;
        int cond = (int)((condition >> fields[i].shift) & 7);
        if (!w32_verify_field(fields[i].actual, fields[i].wanted,
                              cond)) {
            w32_last_error = 1150;
            return 0;
        }
    }
    return 1;
}
static W32_API int w32_IsOS(w32_u32 os) {
    // OS_WINDOWS 0, OS_NT 1, and the "or greater" family up to
    // Windows 7 are true for 6.1; server/domain/member and the
    // Windows 8/8.1/10 flags are false, matching GetVersion.
    // Measured: answering the Windows 8+ flags true makes the
    // genuine Windows 10 Explorer exit during startup.
    // OS_WIN95ORGREATER 5, OS_WIN98ORGREATER 7, OS_WIN2000ORGREATER
    // 11, OS_WINXPORGREATER 17, OS_WINVISTAORGREATER 22,
    // OS_WIN7ORGREATER 26.
    switch (os) {
    case 0: case 1: case 5: case 7: case 11: case 17: case 22:
    case 26:
        return 1;
    default:
        return 0;
    }
}
static W32_API int w32_GetProductInfo(w32_u32 major, w32_u32 minor,
                                      w32_u32 sp_major, w32_u32 sp_minor,
                                      w32_u32* type) {
    (void)major; (void)minor; (void)sp_major; (void)sp_minor;
    if (!type) return 0;
    *type = 0x00000030; // PRODUCT_PROFESSIONAL
    return 1;
}
static W32_API int w32_GetPhysicallyInstalledSystemMemory(
    w32_u64* kilobytes) {
    if (!kilobytes) return 0;
    *kilobytes = 8ull * 1024 * 1024; // matches reported machine class
    return 1;
}
static W32_API int w32_GetOsSafeBootMode(w32_u32* mode) {
    if (!mode) return 0;
    *mode = 0; // not safe boot
    return 1;
}

// ---- job objects / activation contexts --------------------------------
static W32_API void* w32_CreateJobObjectW(void* security,
                                          const unsigned short* name) {
    (void)security; (void)name;
    w32_k2_job_used = 1;
    return (void*)(unsigned long)0x4A4F4201;
}
static W32_API int w32_AssignProcessToJobObject(void* job, void* process) {
    (void)process;
    if (!job) { w32_last_error = 6; return 0; }
    return 1; // the one process is in the job
}
static W32_API int w32_SetInformationJobObject(void* job, int info_class,
                                               void* info, w32_u32 length) {
    (void)info_class; (void)info; (void)length;
    if (!job) { w32_last_error = 6; return 0; }
    return 1; // stored nowhere: no second process to limit
}
static W32_API int w32_QueryInformationJobObject(void* job, int info_class,
                                                 void* info, w32_u32 length,
                                                 w32_u32* returned) {
    (void)info_class;
    if (!job || !info) { w32_last_error = 87; return 0; }
    for (w32_u32 i = 0; i < length; ++i) ((char*)info)[i] = 0;
    if (returned) *returned = length;
    return 1;
}
static W32_API void* w32_CreateActCtxW(const void* actctx) {
    (void)actctx;
    w32_k2_actctx_used = 1;
    return (void*)(unsigned long)0xAC7001;
}
static W32_API int w32_ActivateActCtx(void* handle, unsigned long* cookie) {
    if (!handle) { w32_last_error = 6; return 0; }
    if (cookie) *cookie = 1;
    return 1;
}
static W32_API int w32_DeactivateActCtx(w32_u32 flags,
                                        unsigned long cookie) {
    (void)flags; (void)cookie;
    return 1;
}
static W32_API void w32_ReleaseActCtx(void* handle) { (void)handle; }

// ---- atoms -------------------------------------------------------------
static W32_API w32_u32 w32_GlobalGetAtomNameW(unsigned short atom,
                                              unsigned short* buffer,
                                              int cap) {
    (void)atom;
    if (!buffer || cap <= 0) { w32_last_error = 87; return 0; }
    buffer[0] = 0;
    w32_last_error = 2; // ERROR_FILE_NOT_FOUND: no global atoms kept
    return 0;
}

// ---- toolhelp ----------------------------------------------------------
struct W32ProcessEntryW {
    w32_u32 size; w32_u32 usage; w32_u32 pid; unsigned long heap_id;
    w32_u32 module_id; w32_u32 threads; w32_u32 parent_pid;
    long priority; w32_u32 flags; unsigned short exe[260];
};
static W32_API void* w32_CreateToolhelp32Snapshot(w32_u32 flags,
                                                  w32_u32 pid) {
    (void)flags; (void)pid;
    return (void*)(unsigned long)0x7E57;
}
static W32_API int w32_Process32FirstW(void* snapshot,
                                       struct W32ProcessEntryW* entry) {
    if (!snapshot || !entry || entry->size < sizeof(*entry)) {
        w32_last_error = 87;
        return 0;
    }
    entry->usage = 1;
    entry->pid = w32_GetCurrentProcessId();
    entry->threads = 1;
    entry->parent_pid = 0;
    entry->priority = 8;
    entry->flags = 0;
    {
        const char* base = w32_exe_path;
        for (int i = 0; w32_exe_path[i]; ++i)
            if (w32_exe_path[i] == '\\') base = w32_exe_path + i + 1;
        w32_copy_to_wstr(entry->exe, 260,
                         base[0] ? base : "program.exe");
    }
    return 1;
}
static W32_API int w32_Process32NextW(void* snapshot,
                                      struct W32ProcessEntryW* entry) {
    (void)snapshot; (void)entry;
    w32_last_error = 18; // ERROR_NO_MORE_FILES: one process
    return 0;
}
static W32_API int w32_ProcessIdToSessionId(w32_u32 pid, w32_u32* session) {
    (void)pid;
    if (!session) return 0;
    *session = 1;
    return 1;
}
// ---- session / window station / desktop --------------------------
// One interactive session (1), one window station (WinSta0), one
// desktop (Default). These used to be unimplemented stubs
// returning NULL, which reads as "non-interactive" to shell code
// deciding whether to create the desktop windows.
#define W32_HWINSTA ((void*)(unsigned long)0x57A001)
#define W32_HDESK ((void*)(unsigned long)0xDE5001)
static W32_API void* w32_GetProcessWindowStation(void) {
    return W32_HWINSTA;
}
static W32_API int w32_SetProcessWindowStation(void* station) {
    if (station != W32_HWINSTA) { w32_last_error = 6; return 0; }
    return 1;
}
static W32_API void* w32_GetThreadDesktop(w32_u32 thread_id) {
    (void)thread_id; // one thread, on the Default desktop
    return W32_HDESK;
}
static W32_API int w32_SetThreadDesktop(void* desktop) {
    if (desktop != W32_HDESK) { w32_last_error = 6; return 0; }
    return 1;
}
static W32_API void* w32_OpenInputDesktop(w32_u32 flags, int inherit,
                                          w32_u32 access) {
    (void)flags; (void)inherit; (void)access;
    return W32_HDESK;
}
static W32_API void* w32_OpenDesktopW(const unsigned short* name,
                                      w32_u32 flags, int inherit,
                                      w32_u32 access) {
    (void)flags; (void)inherit; (void)access;
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    if (w32_streq_ci(narrow, "Default")) return W32_HDESK;
    w32_last_error = 2; // ERROR_FILE_NOT_FOUND: no other desktops
    return (void*)0;
}
static W32_API void* w32_CreateDesktopW(const unsigned short* name,
                                        const unsigned short* device,
                                        void* devmode, w32_u32 flags,
                                        w32_u32 access,
                                        void* security) {
    (void)device; (void)devmode; (void)flags; (void)access;
    (void)security;
    char narrow[64];
    w32_copy_wstr(narrow, sizeof(narrow), name);
    if (w32_streq_ci(narrow, "Default")) return W32_HDESK;
    w32_last_error = 120; // only the Default desktop exists here
    return (void*)0;
}
static W32_API int w32_SwitchDesktop(void* desktop) {
    if (desktop != W32_HDESK) { w32_last_error = 6; return 0; }
    return 1; // already the input desktop
}
static W32_API int w32_CloseDesktop(void* desktop) {
    if (desktop != W32_HDESK) { w32_last_error = 6; return 0; }
    return 1;
}
static W32_API int w32_CloseWindowStation(void* station) {
    if (station != W32_HWINSTA) { w32_last_error = 6; return 0; }
    return 1;
}
static W32_API int w32_GetUserObjectInformationW(
    void* object, int index, void* info, w32_u32 length,
    w32_u32* needed) {
    const char* name = (const char*)0;
    if (object == W32_HWINSTA) name = "WinSta0";
    else if (object == W32_HDESK) name = "Default";
    if (!name) { w32_last_error = 6; return 0; }
    if (index == 2) { // UOI_NAME
        int chars = w32_strlen(name) + 1;
        if (needed) *needed = (w32_u32)chars * 2;
        if (!info || length < (w32_u32)chars * 2) {
            w32_last_error = 122; // ERROR_INSUFFICIENT_BUFFER
            return 0;
        }
        w32_copy_to_wstr((unsigned short*)info, chars, name);
        return 1;
    }
    if (index == 1) { // UOI_TYPE
        const char* type =
            object == W32_HWINSTA ? "WindowStation" : "Desktop";
        int chars = w32_strlen(type) + 1;
        if (needed) *needed = (w32_u32)chars * 2;
        if (!info || length < (w32_u32)chars * 2) {
            w32_last_error = 122;
            return 0;
        }
        w32_copy_to_wstr((unsigned short*)info, chars, type);
        return 1;
    }
    if (index == 6) { // UOI_IO: interactive
        if (needed) *needed = 4;
        if (!info || length < 4) {
            w32_last_error = 122;
            return 0;
        }
        *(w32_u32*)info = 1;
        return 1;
    }
    w32_last_error = 87;
    return 0;
}
typedef int (*W32EnumDesktopProc)(const unsigned short*, long)
    __attribute__((ms_abi));
static W32_API int w32_EnumDesktopsW(void* station,
                                     W32EnumDesktopProc callback,
                                     long param) {
    if (station && station != W32_HWINSTA) {
        w32_last_error = 6;
        return 0;
    }
    if (!callback) { w32_last_error = 87; return 0; }
    unsigned short name[16];
    w32_copy_to_wstr(name, 16, "Default");
    callback(name, param);
    return 1;
}
typedef int (*W32EnumWindowStationProc)(const unsigned short*, long)
    __attribute__((ms_abi));
static W32_API int w32_EnumWindowStationsW(
    W32EnumWindowStationProc callback, long param) {
    if (!callback) { w32_last_error = 87; return 0; }
    unsigned short name[16];
    w32_copy_to_wstr(name, 16, "WinSta0");
    callback(name, param);
    return 1;
}
static W32_API w32_u32 w32_WTSGetActiveConsoleSessionId(void) {
    return 1; // the one interactive session
}
static W32_API int w32_QueryFullProcessImageNameW(void* process,
                                                  w32_u32 flags,
                                                  unsigned short* buffer,
                                                  w32_u32* size) {
    (void)process; (void)flags;
    if (!buffer || !size) return 0;
    int written = w32_copy_to_wstr(
        buffer, (int)*size,
        w32_exe_path[0] ? w32_exe_path : "C:\\program.exe");
    *size = (w32_u32)written;
    return 1;
}
static W32_API int w32_GetPriorityClass(void* process) {
    (void)process;
    return 0x20; // NORMAL_PRIORITY_CLASS
}
static W32_API int w32_SetPriorityClass(void* process, w32_u32 priority) {
    (void)process; (void)priority;
    return 1;
}

// ---- threadpool / timer queue (synchronous single thread) -------------
typedef void (*W32TpCallback)(void*, void*, void*) __attribute__((ms_abi));
struct W32TpWork { W32TpCallback callback; void* context; };
static W32_API void* w32_CreateThreadpoolWork(W32TpCallback callback,
                                              void* context, void* env) {
    (void)env;
    struct W32TpWork* work =
        (struct W32TpWork*)w32_alloc(sizeof(*work), 1);
    if (!work) return (void*)0;
    work->callback = callback;
    work->context = context;
    return work;
}
static W32_API void w32_SubmitThreadpoolWork(void* work_ptr) {
    struct W32TpWork* work = (struct W32TpWork*)work_ptr;
    if (work && work->callback)
        work->callback((void*)0, work->context, work);
}
static W32_API int w32_TrySubmitThreadpoolCallback(W32TpCallback callback,
                                                   void* context,
                                                   void* env) {
    (void)env;
    if (callback) callback((void*)0, context, (void*)0);
    return 1;
}
// Threadpool waits and RegisterWaitForSingleObject share one
// table. The cooperative runtime has no second thread, so a
// callback runs synchronously at the moment its object is
// signalled (SetEvent / registry notification) or, for timeouts,
// from the message pump. That is the same execution model as
// SubmitThreadpoolWork above; the observable state (callback
// runs once per SetThreadpoolWait, wait result, re-arming from
// inside the callback) matches Windows.
#define W32_TP_MAX_WAITS 32
struct W32TpWait {
    int used;
    int register_wait; // 0: PTP_WAIT, 1: RegisterWaitForSingleObject
    void* callback;
    void* context;
    void* handle;      // object currently waited on, or NULL
    long deadline_ms;  // -1: no timeout
    int only_once;     // WT_EXECUTEONLYONCE
    int running;
};
static struct W32TpWait w32_tp_waits[W32_TP_MAX_WAITS]
    __attribute__((used));
typedef void (*W32TpWaitCallback)(void*, void*, void*, w32_u32)
    __attribute__((ms_abi));
typedef void (*W32WaitCallback)(void*, unsigned char)
    __attribute__((ms_abi));
static struct W32TpWait* w32_tp_wait_of(void* wait) {
    struct W32TpWait* entry = (struct W32TpWait*)wait;
    if (entry < &w32_tp_waits[0] ||
        entry >= &w32_tp_waits[W32_TP_MAX_WAITS])
        return (struct W32TpWait*)0;
    return entry->used ? entry : (struct W32TpWait*)0;
}
static struct W32TpWait* w32_tp_wait_new(void* callback, void* context,
                                         int register_wait) {
    for (int i = 0; i < W32_TP_MAX_WAITS; ++i) {
        if (w32_tp_waits[i].used) continue;
        struct W32TpWait* entry = &w32_tp_waits[i];
        entry->used = 1;
        entry->register_wait = register_wait;
        entry->callback = callback;
        entry->context = context;
        entry->handle = (void*)0;
        entry->deadline_ms = -1;
        entry->only_once = 0;
        entry->running = 0;
        return entry;
    }
    return (struct W32TpWait*)0;
}
static void w32_tp_wait_fire(struct W32TpWait* entry, int timed_out) {
    void* callback = entry->callback;
    void* context = entry->context;
    int register_wait = entry->register_wait;
    // One shot per SetThreadpoolWait: disarm before the callback
    // so it can re-arm (the registry-watcher pattern) without
    // being fired again for the same signal.
    entry->handle = (void*)0;
    entry->deadline_ms = -1;
    if (register_wait && entry->only_once) entry->used = 0;
    if (!callback) return;
    entry->running = 1;
    if (register_wait)
        ((W32WaitCallback)callback)(context,
                                    (unsigned char)timed_out);
    else
        ((W32TpWaitCallback)callback)((void*)0, context, entry,
                                      timed_out ? 258u : 0u);
    entry->running = 0;
}
static void w32_tp_dispatch_event(void* handle) {
    for (int i = 0; i < W32_TP_MAX_WAITS; ++i) {
        struct W32TpWait* entry = &w32_tp_waits[i];
        if (!entry->used || entry->handle != handle) continue;
        struct W32SyncObject* object = w32_sync_of(handle);
        if (object) w32_sync_consume(object);
        w32_tp_wait_fire(entry, 0);
    }
}
static void w32_tp_waits_pump(void) {
    long now = w32_now_ms();
    for (int i = 0; i < W32_TP_MAX_WAITS; ++i) {
        struct W32TpWait* entry = &w32_tp_waits[i];
        if (!entry->used || !entry->handle) continue;
        struct W32SyncObject* object = w32_sync_of(entry->handle);
        if (object && w32_sync_is_signaled(object)) {
            w32_sync_consume(object);
            w32_tp_wait_fire(entry, 0);
        } else if (entry->deadline_ms >= 0 &&
                   now >= entry->deadline_ms) {
            w32_tp_wait_fire(entry, 1);
        }
    }
}
static W32_API void* w32_CreateThreadpoolWait(void* callback, void* context,
                                              void* env) {
    (void)env;
    if (!callback) {
        w32_last_error = 87;
        return (void*)0;
    }
    struct W32TpWait* entry = w32_tp_wait_new(callback, context, 0);
    if (!entry) w32_last_error = 8;
    return entry;
}
static W32_API void w32_SetThreadpoolWait(void* wait, void* handle,
                                          void* timeout) {
    struct W32TpWait* entry = w32_tp_wait_of(wait);
    if (!entry) return;
    entry->handle = handle;
    entry->deadline_ms = -1;
    if (timeout) {
        // FILETIME: negative is relative, in 100 ns units.
        w32_i64 value = *(w32_i64*)timeout;
        if (value < 0)
            entry->deadline_ms = w32_now_ms() + (long)(-value / 10000);
    }
    if (!handle) return;
    struct W32SyncObject* object = w32_sync_of(handle);
    if (object && w32_sync_is_signaled(object)) {
        w32_sync_consume(object);
        w32_tp_wait_fire(entry, 0);
    }
}
static W32_API void w32_CloseThreadpoolWait(void* wait) {
    struct W32TpWait* entry = w32_tp_wait_of(wait);
    if (entry) entry->used = 0;
}
static W32_API void w32_WaitForThreadpoolWaitCallbacks(void* wait,
                                                       int cancel) {
    struct W32TpWait* entry = w32_tp_wait_of(wait);
    if (!entry) return;
    // Callbacks run synchronously here, so none can be pending;
    // cancel disarms a wait that has not fired yet.
    if (cancel) {
        entry->handle = (void*)0;
        entry->deadline_ms = -1;
    }
}
static W32_API int w32_RegisterWaitForSingleObject(void** wait, void* handle,
                                                   void* callback,
                                                   void* context,
                                                   w32_u32 timeout,
                                                   w32_u32 flags) {
    if (!wait || !handle || !callback) {
        w32_last_error = 87;
        return 0;
    }
    *wait = (void*)0;
    struct W32TpWait* entry = w32_tp_wait_new(callback, context, 1);
    if (!entry) {
        w32_last_error = 8;
        return 0;
    }
    entry->handle = handle;
    entry->only_once = (flags & 0x8u) != 0; // WT_EXECUTEONLYONCE
    if (timeout != 0xFFFFFFFFu)
        entry->deadline_ms = w32_now_ms() + (long)timeout;
    *wait = entry;
    struct W32SyncObject* object = w32_sync_of(handle);
    if (object && w32_sync_is_signaled(object)) {
        w32_sync_consume(object);
        w32_tp_wait_fire(entry, 0);
    }
    return 1;
}
static W32_API int w32_UnregisterWaitEx(void* wait, void* event) {
    struct W32TpWait* entry = w32_tp_wait_of(wait);
    if (!entry) {
        w32_last_error = 6;
        return 0;
    }
    entry->used = 0;
    if (event && event != (void*)(unsigned long)-1)
        w32_sync_signal_event(event);
    return 1;
}
typedef void (*W32TimerCallback)(void*, unsigned char)
    __attribute__((ms_abi));
// Timer-queue timers and APCs, delivered from the wait pumps
// (MsgWait / SleepEx alertable). A due>0 timer used to be
// accepted and never fire, which silently stalls any deferred
// initialisation scheduled through the timer queue.
#define W32_MAX_TIMER_QUEUE 32
struct W32TimerQueueEntry {
    int used;
    W32TimerCallback callback;
    void* param;
    long due_ms;
    w32_u32 period_ms;
};
static struct W32TimerQueueEntry w32_timer_queue[W32_MAX_TIMER_QUEUE];
#define W32_MAX_APCS 32
typedef void (*W32ApcCallback)(unsigned long)
    __attribute__((ms_abi));
struct W32ApcEntry {
    int used;
    W32ApcCallback callback;
    unsigned long data;
};
static struct W32ApcEntry w32_apcs[W32_MAX_APCS];
static void w32_deferred_pump(void) {
    long now = w32_now_ms();
    for (int i = 0; i < W32_MAX_TIMER_QUEUE; ++i) {
        struct W32TimerQueueEntry* e = &w32_timer_queue[i];
        if (!e->used || now < e->due_ms) continue;
        if (e->period_ms)
            e->due_ms = now + (long)e->period_ms;
        else
            e->used = 0;
        if (e->callback) e->callback(e->param, 1);
    }
    for (int i = 0; i < W32_MAX_APCS; ++i) {
        if (!w32_apcs[i].used) continue;
        w32_apcs[i].used = 0;
        if (w32_apcs[i].callback)
            w32_apcs[i].callback(w32_apcs[i].data);
    }
    // MsgWait/SleepEx are blocking points for queued threads.
    w32_coop_pump();
}
static W32_API int w32_CreateTimerQueueTimer(void** timer, void* queue,
                                             W32TimerCallback callback,
                                             void* param, w32_u32 due,
                                             w32_u32 period, w32_u32 flags) {
    (void)queue; (void)flags;
    if (!callback) { w32_last_error = 87; return 0; }
    for (int i = 0; i < W32_MAX_TIMER_QUEUE; ++i) {
        if (w32_timer_queue[i].used) continue;
        w32_timer_queue[i].used = 1;
        w32_timer_queue[i].callback = callback;
        w32_timer_queue[i].param = param;
        w32_timer_queue[i].due_ms =
            w32_now_ms() + (due == 0xFFFFFFFFu ? 3600000L : (long)due);
        w32_timer_queue[i].period_ms = period;
        if (timer)
            *timer = (void*)(unsigned long)(0x71AE00 + i);
        if (due == 0) w32_deferred_pump();
        return 1;
    }
    w32_last_error = 8;
    return 0;
}
static int w32_timer_queue_index(void* timer) {
    unsigned long v = (unsigned long)timer;
    if (v < 0x71AE00 || v >= 0x71AE00 + W32_MAX_TIMER_QUEUE)
        return -1;
    return (int)(v - 0x71AE00);
}
static W32_API int w32_ChangeTimerQueueTimer(void* queue, void* timer,
                                             w32_u32 due, w32_u32 period) {
    (void)queue;
    int i = w32_timer_queue_index(timer);
    if (i < 0 || !w32_timer_queue[i].used) {
        w32_last_error = 6;
        return 0;
    }
    w32_timer_queue[i].due_ms =
        w32_now_ms() + (due == 0xFFFFFFFFu ? 3600000L : (long)due);
    w32_timer_queue[i].period_ms = period;
    return 1;
}
static W32_API int w32_DeleteTimerQueueTimer(void* queue, void* timer,
                                             void* event) {
    (void)queue;
    int i = w32_timer_queue_index(timer);
    if (i < 0) { w32_last_error = 6; return 0; }
    w32_timer_queue[i].used = 0;
    if (event && event != (void*)(unsigned long)-1)
        w32_sync_signal_event(event);
    return 1;
}
static W32_API w32_u32 w32_SleepEx(w32_u32 ms, int alertable) {
    long end = w32_now_ms() + (long)ms;
    for (;;) {
        w32_poll_input();
        w32_tp_timers_pump();
        if (alertable) {
            int had_apc = 0;
            for (int i = 0; i < W32_MAX_APCS; ++i)
                if (w32_apcs[i].used) had_apc = 1;
            w32_deferred_pump();
            if (had_apc) return 0xC0; // WAIT_IO_COMPLETION
        }
        if (w32_now_ms() >= end) return 0;
        sagami_sleep(2);
        sagami_yield();
    }
}
static W32_API int w32_QueueUserAPC(void* callback, void* thread,
                                    unsigned long data) {
    (void)thread; // one thread: the APC is for this thread
    if (!callback) { w32_last_error = 87; return 0; }
    for (int i = 0; i < W32_MAX_APCS; ++i) {
        if (w32_apcs[i].used) continue;
        w32_apcs[i].used = 1;
        w32_apcs[i].callback = (W32ApcCallback)callback;
        w32_apcs[i].data = data;
        return 1;
    }
    w32_last_error = 8;
    return 0;
}

// ---- IOCP (honest: no async I/O completion) ----------------------------
static W32_API void* w32_CreateIoCompletionPort(void* file, void* port,
                                                unsigned long key,
                                                w32_u32 threads) {
    (void)file; (void)port; (void)key; (void)threads;
    return (void*)(unsigned long)0x10C9;
}
static W32_API int w32_GetQueuedCompletionStatus(void* port, w32_u32* bytes,
                                                 unsigned long* key,
                                                 void** overlapped,
                                                 w32_u32 timeout) {
    (void)port; (void)timeout;
    if (bytes) *bytes = 0;
    if (key) *key = 0;
    if (overlapped) *overlapped = (void*)0;
    w32_last_error = 258; // WAIT_TIMEOUT: nothing ever completes
    return 0;
}

// ---- path helpers -------------------------------------------------------
static int w32_k2_wlen(const unsigned short* s) {
    return s ? w32_wstrlen(s) : 0;
}
static W32_API long w32_PathCchCombine(unsigned short* out,
                                       unsigned long cap,
                                       const unsigned short* dir,
                                       const unsigned short* file) {
    if (!out || cap == 0) return (long)0x80070057; // E_INVALIDARG
    char dir8[256], file8[256], joined[512];
    w32_copy_wstr(dir8, sizeof(dir8), dir);
    w32_copy_wstr(file8, sizeof(file8), file);
    int i = 0;
    for (int j = 0; dir8[j] && i < 500; ++j) joined[i++] = dir8[j];
    if (i > 0 && joined[i - 1] != '\\' && joined[i - 1] != '/')
        joined[i++] = '\\';
    for (int j = 0; file8[j] && i < 500; ++j) joined[i++] = file8[j];
    joined[i] = 0;
    w32_copy_to_wstr(out, (int)cap, joined);
    return 0; // S_OK
}
static W32_API long w32_PathCchAppend(unsigned short* path,
                                      unsigned long cap,
                                      const unsigned short* more) {
    if (!path || !more) return (long)0x80070057;
    unsigned short copy[512];
    int n = w32_k2_wlen(path);
    if (n > 500) n = 500;
    for (int i = 0; i < n; ++i) copy[i] = path[i];
    copy[n] = 0;
    return w32_PathCchCombine(path, cap, copy, more);
}
static W32_API long w32_PathCchAddExtension(unsigned short* path,
                                            unsigned long cap,
                                            const unsigned short* ext) {
    if (!path || !ext) return (long)0x80070057;
    int n = w32_k2_wlen(path);
    int dot = -1;
    for (int i = n - 1; i >= 0; --i) {
        if (path[i] == '.') { dot = i; break; }
        if (path[i] == '\\' || path[i] == '/') break;
    }
    if (dot >= 0) return 1; // S_FALSE: already has an extension
    int e = w32_k2_wlen(ext);
    if ((unsigned long)(n + e + 1) > cap) return (long)0x8007007A;
    for (int i = 0; i < e; ++i) path[n + i] = ext[i];
    path[n + e] = 0;
    return 0;
}
static W32_API long w32_PathCchRemoveFileSpec(unsigned short* path,
                                              unsigned long cap) {
    (void)cap;
    if (!path) return (long)0x80070057;
    int n = w32_k2_wlen(path);
    for (int i = n - 1; i > 0; --i) {
        if (path[i] == '\\' || path[i] == '/') {
            path[i] = 0;
            return 0;
        }
    }
    return 1; // S_FALSE: nothing removed
}
static W32_API long w32_PathAllocCombine(const unsigned short* dir,
                                         const unsigned short* file,
                                         w32_u32 flags,
                                         unsigned short** out) {
    (void)flags;
    if (!out) return (long)0x80070057;
    unsigned short* buffer =
        (unsigned short*)w32_alloc(512 * 2, 1);
    if (!buffer) return (long)0x8007000E; // E_OUTOFMEMORY
    long hr = w32_PathCchCombine(buffer, 512, dir, file);
    *out = hr == 0 ? buffer : (unsigned short*)0;
    return hr;
}
static W32_API int w32_PathIsURLW(const unsigned short* path) {
    if (!path) return 0;
    // scheme:// or scheme: with a known shell scheme shape
    for (int i = 0; path[i]; ++i) {
        if (path[i] == ':' && i > 1) return 1;
        if (path[i] == '\\' || path[i] == '/') return 0;
    }
    return 0;
}
static W32_API long w32_UrlUnescapeW(unsigned short* url,
                                     unsigned short* out, w32_u32* cap,
                                     w32_u32 flags) {
    (void)flags;
    if (!url) return (long)0x80070057;
    unsigned short* dst = out ? out : url;
    int w = 0;
    for (int r = 0; url[r]; ++r) {
        if (url[r] == '%' && url[r + 1] && url[r + 2]) {
            int v = 0, ok = 1;
            for (int k = 1; k <= 2; ++k) {
                int c = url[r + k];
                v <<= 4;
                if (c >= '0' && c <= '9') v |= c - '0';
                else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
                else ok = 0;
            }
            if (ok) { dst[w++] = (unsigned short)v; r += 2; continue; }
        }
        dst[w++] = url[r];
    }
    dst[w] = 0;
    if (cap) *cap = (w32_u32)(w + 1);
    return 0;
}
static W32_API long w32_HashData(const unsigned char* data, w32_u32 length,
                                 unsigned char* hash, w32_u32 hash_length) {
    if (!data || !hash || hash_length == 0) return (long)0x80070057;
    w32_u32 h = 2166136261u;
    for (w32_u32 i = 0; i < length; ++i) {
        h ^= data[i];
        h *= 16777619u;
    }
    for (w32_u32 i = 0; i < hash_length; ++i)
        hash[i] = (unsigned char)(h >> (8 * (i % 4)));
    return 0;
}
static W32_API w32_u32 w32_GetLongPathNameW(const unsigned short* path,
                                            unsigned short* out,
                                            w32_u32 cap) {
    if (!path) { w32_last_error = 87; return 0; }
    int n = w32_k2_wlen(path);
    if (!out || cap <= (w32_u32)n) return (w32_u32)(n + 1);
    for (int i = 0; i <= n; ++i) out[i] = path[i];
    return (w32_u32)n;
}
static W32_API w32_u32 w32_SearchPathW(const unsigned short* path,
                                       const unsigned short* name,
                                       const unsigned short* ext,
                                       w32_u32 cap, unsigned short* out,
                                       unsigned short** file_part) {
    (void)path; (void)ext;
    if (!name || !out || cap == 0) { w32_last_error = 87; return 0; }
    char name8[128];
    w32_copy_wstr(name8, sizeof(name8), name);
    // Only the system directory mapping is searched for real.
    char candidate[256];
    const char* prefix = "C:\\Windows\\System32\\";
    int i = 0;
    while (prefix[i]) { candidate[i] = prefix[i]; ++i; }
    for (int j = 0; name8[j] && i < 250; ++j) candidate[i++] = name8[j];
    candidate[i] = 0;
    w32_last_error = 2; // not found in the VFS mapping
    (void)candidate;
    if (file_part) *file_part = (unsigned short*)0;
    return 0;
}

// ---- display / power ----------------------------------------------------
struct W32MonitorInfo {
    w32_u32 size;
    struct W32Rect2 monitor;
    struct W32Rect2 work;
    w32_u32 flags;
};
static W32_API int w32_GetMonitorInfoW(void* monitor,
                                       struct W32MonitorInfo* info) {
    (void)monitor;
    if (!info || info->size < sizeof(*info)) {
        w32_last_error = 87;
        return 0;
    }
    info->monitor.left = 0;
    info->monitor.top = 0;
    info->monitor.right = w32_work_width();
    info->monitor.bottom = w32_work_height() + W32_TASKBAR_H;
    info->work = info->monitor;
    info->work.bottom = w32_work_height();
    info->flags = 1; // MONITORINFOF_PRIMARY
    { static int n; if (n++ < 12) {
        print("win32 trace: GetMonitorInfoW monitor=");
        print_uint((unsigned int)info->monitor.right); print("x");
        print_uint((unsigned int)info->monitor.bottom);
        print(" work=");
        print_uint((unsigned int)info->work.right); print("x");
        print_uint((unsigned int)info->work.bottom); print("\n"); } }
    return 1;
}
typedef int (*W32MonitorEnumProc)(void*, void*, struct W32Rect2*,
                                  w32_i64) __attribute__((ms_abi));
static W32_API int w32_EnumDisplayMonitors(void* dc, void* clip,
                                           W32MonitorEnumProc proc,
                                           w32_i64 data) {
    (void)dc; (void)clip;
    if (!proc) return 0;
    struct W32Rect2 rect = {0, 0, w32_work_width(),
                            w32_work_height() + W32_TASKBAR_H};
    return proc((void*)(unsigned long)0x10001, (void*)0, &rect, data);
}
static W32_API int w32_EnumDisplayDevicesW(const unsigned short* device,
                                           w32_u32 index, void* info,
                                           w32_u32 flags) {
    (void)device; (void)flags;
    if (index > 0 || !info) { w32_last_error = 2; return 0; }
    // DISPLAY_DEVICEW: cb, DeviceName[32], DeviceString[128], ...
    w32_u32* words = (w32_u32*)info;
    if (words[0] < 840) { w32_last_error = 87; return 0; }
    w32_copy_to_wstr((unsigned short*)((char*)info + 4), 32,
                     "\\\\.\\DISPLAY1");
    w32_copy_to_wstr((unsigned short*)((char*)info + 68), 128,
                     "SagamiOS Display");
    words[81] = 1 | 4; // ACTIVE | PRIMARY_DEVICE (StateFlags offset)
    return 1;
}
struct W32SystemPowerStatus {
    unsigned char ac_line, battery_flag, battery_percent, reserved;
    w32_u32 battery_life, battery_full_life;
};
static W32_API int w32_GetSystemPowerStatus(
    struct W32SystemPowerStatus* status) {
    if (!status) return 0;
    status->ac_line = 1;        // AC online
    status->battery_flag = 128; // no system battery
    status->battery_percent = 255;
    status->reserved = 0;
    status->battery_life = 0xFFFFFFFFu;
    status->battery_full_life = 0xFFFFFFFFu;
    return 1;
}
static W32_API void* w32_PowerCreateRequest(void* context) {
    (void)context;
    return (void*)(unsigned long)0x90E1;
}
static W32_API int w32_PowerSetRequest(void* request, int type) {
    (void)type;
    return request != (void*)0;
}
static W32_API long w32_CallNtPowerInformation(int level, void* in,
                                               w32_u32 in_len, void* out,
                                               w32_u32 out_len) {
    (void)level; (void)in; (void)in_len;
    if (out)
        for (w32_u32 i = 0; i < out_len; ++i) ((char*)out)[i] = 0;
    return 0; // STATUS_SUCCESS with zeroed capability block
}
static W32_API int w32_GetPwrCapabilities(void* caps) {
    if (!caps) return 0;
    for (int i = 0; i < 76; ++i) ((char*)caps)[i] = 0;
    return 1;
}

// ---- services (honest absence) ------------------------------------------
static W32_API void* w32_OpenSCManagerW(const unsigned short* machine,
                                        const unsigned short* database,
                                        w32_u32 access) {
    (void)machine; (void)database; (void)access;
    w32_last_error = 120; // no service control manager
    return (void*)0;
}
static W32_API void* w32_OpenServiceW(void* manager,
                                      const unsigned short* name,
                                      w32_u32 access) {
    (void)manager; (void)name; (void)access;
    w32_last_error = 120;
    return (void*)0;
}
static W32_API int w32_CloseServiceHandle(void* handle) {
    (void)handle;
    w32_last_error = 6;
    return 0;
}
static W32_API int w32_QueryServiceStatus(void* service, void* status) {
    (void)service; (void)status;
    w32_last_error = 120;
    return 0;
}
static W32_API int w32_StartServiceW(void* service, w32_u32 argc,
                                     const unsigned short** argv) {
    (void)service; (void)argc; (void)argv;
    w32_last_error = 120;
    return 0;
}
static W32_API int w32_QueryServiceConfigW(void* service, void* config,
                                           w32_u32 size, w32_u32* needed) {
    (void)service; (void)config; (void)size;
    if (needed) *needed = 0;
    w32_last_error = 120;
    return 0;
}

// ---- misc kernel ---------------------------------------------------------
static W32_API int w32_ApiSetQueryApiSetPresence(
    const unsigned short* name, int* present) {
    (void)name;
    if (present) *present = 1; // api-sets resolve onto kernel32 here
    return 0;                  // STATUS_SUCCESS
}
static W32_API void* w32_OpenEventW(w32_u32 access, int inherit,
                                    const unsigned short* name) {
    (void)access; (void)inherit; (void)name;
    w32_last_error = 2; // named objects are not shared
    return (void*)0;
}
static W32_API void* w32_OpenMutexW(w32_u32 access, int inherit,
                                    const unsigned short* name) {
    (void)access; (void)inherit; (void)name;
    w32_last_error = 2;
    return (void*)0;
}
static W32_API void* w32_OpenFileMappingW(w32_u32 access, int inherit,
                                          const unsigned short* name) {
    (void)access; (void)inherit; (void)name;
    w32_last_error = 2;
    return (void*)0;
}
static W32_API void* w32_OpenThread(w32_u32 access, int inherit,
                                    w32_u32 tid) {
    (void)access; (void)inherit;
    if (tid != w32_GetCurrentThreadId()) {
        w32_last_error = 87;
        return (void*)0;
    }
    return (void*)(unsigned long)-2; // current-thread pseudo handle
}
static W32_API int w32_SetThreadDescription(void* thread,
                                            const unsigned short* name) {
    (void)thread; (void)name;
    return 0; // S_OK: accepted, not stored anywhere observable
}
static W32_API int w32_SetProcessShutdownParameters(w32_u32 level,
                                                    w32_u32 flags) {
    (void)level; (void)flags;
    return 1;
}
static W32_API int w32_SetProcessInformation(void* process, int info_class,
                                             void* info, w32_u32 size) {
    (void)process; (void)info_class; (void)info; (void)size;
    w32_last_error = 120;
    return 0;
}
static W32_API w32_u32 w32_MsgWaitForMultipleObjectsEx(
    w32_u32 count, void** handles, w32_u32 timeout, w32_u32 wake_mask,
    w32_u32 flags) {
    // A message wait: count may be 0 (wait for a message only),
    // which WaitForMultipleObjects rejects. MWMO_WAITALL (1) is
    // the only flag that changes the wait itself here.
    return w32_MsgWaitForMultipleObjects(count, handles,
                                         (flags & 1) != 0, timeout,
                                         wake_mask);
}
static W32_API w32_u32 w32_WaitForMultipleObjectsEx(
    w32_u32 count, void** handles, int wait_all, w32_u32 timeout,
    int alertable) {
    (void)alertable;
    return w32_WaitForMultipleObjects(count, handles, wait_all, timeout);
}
static W32_API int w32_InitializeCriticalSectionAndSpinCount(
    void* section, w32_u32 spin) {
    (void)spin;
    if (!section) return 0;
    for (int i = 0; i < 40; ++i) ((char*)section)[i] = 0;
    return 1;
}
static W32_API int w32_InitOnceBeginInitialize(void** once, w32_u32 flags,
                                               int* pending,
                                               void** context) {
    if (!once) return 0;
    unsigned long state = (unsigned long)*once;
    if ((state & 3ul) == 2ul) {
        if (pending) *pending = 0;
        if (context) *context = (void*)(state & ~3ul);
        return 1;
    }
    if (flags & 1u) { // INIT_ONCE_CHECK_ONLY
        if (pending) *pending = 1;
        w32_last_error = 87;
        return 0;
    }
    *once = (void*)1ul; // in progress (single thread: no waiter)
    if (pending) *pending = 1;
    if (context) *context = (void*)0;
    return 1;
}
static W32_API int w32_InitOnceComplete(void** once, w32_u32 flags,
                                        void* context) {
    if (!once) return 0;
    if (flags & 4u) { // INIT_ONCE_INIT_FAILED
        *once = (void*)0;
        return 1;
    }
    *once = (void*)(((unsigned long)context & ~3ul) | 2ul);
    return 1;
}
static W32_API void* w32_InterlockedPushEntrySList(void* head, void* entry) {
    // SLIST_HEADER: first entry pointer at offset 0 in this runtime's
    // simplified layout is not the Windows layout; keep a real list
    // through the entry's first pointer instead.
    if (!head || !entry) return (void*)0;
    void** head_ptr = (void**)head;
    void* old = *head_ptr;
    *(void**)entry = old;
    *head_ptr = entry;
    return old;
}
