#pragma once
// Win32 runtime: MSVC CRT private entry points (api-ms-win-crt-*).
//
// A real MSVC-built program does not enter at WinMain: its entry is
// the CRT startup, which calls these private functions before the
// application's WinMain. Returning 0 from a logging stub is not
// enough -- startup dereferences several results (the wide command
// line, the _commode pointer, the errno pointer) and runs the
// static-initialiser tables through _initterm. This file implements
// that surface with real state: atexit/onexit tables that are
// actually run, an errno cell, wide argv/environment setup, and
// the string/memory functions Notepad-class programs import.
//
// SEH unwinding lives in win32_seh.h. Locale is the "C" locale
// with UTF-8/ASCII
// semantics, matching the rest of the runtime.

static int w32_crt_errno_cell;
static int w32_crt_commode_cell;
static int w32_crt_fmode_cell;
static int w32_crt_app_type;
static int w32_crt_new_mode;
static unsigned short w32_crt_wide_cmdline[256];
static unsigned short* w32_crt_wide_argv[32];
static unsigned short w32_crt_wide_argv_storage[32][128];
static int w32_crt_wide_argc;
static unsigned short* w32_crt_wide_env[16];
static unsigned short w32_crt_wide_env_storage[16][128];
static void* w32_crt_atexit_table[64];
static int w32_crt_atexit_count;
static void* w32_crt_onexit_table[64];
static int w32_crt_onexit_count;
// Legacy msvcrt data imports (_wcmdln and friends): the IAT
// slot holds the address of these cells.
static unsigned short* w32_crt_wcmdln_cell;
static char* w32_crt_acmdln_cell;
static int w32_crt_argc_cell;
static unsigned short** w32_crt_wargv_cell;
static unsigned short** w32_crt_wenviron_cell;
static char w32_crt_acmdln_storage[256];

static void w32_crt_reset(void) {
    w32_crt_errno_cell = 0;
    w32_crt_commode_cell = 0;
    w32_crt_fmode_cell = 0;
    w32_crt_app_type = 0;
    w32_crt_new_mode = 0;
    w32_crt_wide_argc = 0;
    w32_crt_atexit_count = 0;
    w32_crt_onexit_count = 0;
    for (int i = 0; i < 64; ++i) {
        w32_crt_atexit_table[i] = (void*)0;
        w32_crt_onexit_table[i] = (void*)0;
    }
}

// Run registered exit handlers in reverse order (CRT semantics).
// Called from the _exit family before ExitProcess.
static void w32_crt_run_exit_handlers(void) {
    typedef void (*Handler)(void) __attribute__((ms_abi));
    for (int i = w32_crt_onexit_count - 1; i >= 0; --i) {
        if (w32_crt_onexit_table[i])
            ((Handler)w32_crt_onexit_table[i])();
    }
    w32_crt_onexit_count = 0;
    for (int i = w32_crt_atexit_count - 1; i >= 0; --i) {
        if (w32_crt_atexit_table[i])
            ((Handler)w32_crt_atexit_table[i])();
    }
    w32_crt_atexit_count = 0;
}

static W32_API int* w32_crt__errno(void) { return &w32_crt_errno_cell; }
static W32_API int* w32_crt___p__commode(void) {
    return &w32_crt_commode_cell;
}
static W32_API int w32_crt__set_app_type(int type) {
    w32_crt_app_type = type;
    return 0;
}
static W32_API int w32_crt__set_fmode(int mode) {
    w32_crt_fmode_cell = mode;
    return 0;
}
static W32_API int w32_crt__set_new_mode(int mode) {
    int old = w32_crt_new_mode;
    w32_crt_new_mode = mode;
    return old;
}
static W32_API int w32_crt__configthreadlocale(int flag) {
    (void)flag;
    return 0; // previous setting: per-process locale
}

// Split the wide command line into argv (standard quoting: quotes
// group, backslash before a quote escapes it).
static int w32_crt_split_wide_argv(void) {
    w32_copy_to_wstr(w32_crt_wide_cmdline, 256, w32_cmdline);
    int argc = 0;
    int i = 0;
    while (w32_crt_wide_cmdline[i] && argc < 31) {
        while (w32_crt_wide_cmdline[i] == ' ' ||
               w32_crt_wide_cmdline[i] == '\t')
            ++i;
        if (!w32_crt_wide_cmdline[i]) break;
        unsigned short* dst = w32_crt_wide_argv_storage[argc];
        int out = 0;
        int quoted = 0;
        while (w32_crt_wide_cmdline[i]) {
            unsigned short ch = w32_crt_wide_cmdline[i];
            if (ch == '\\' && w32_crt_wide_cmdline[i + 1] == '"') {
                if (out < 127) dst[out++] = '"';
                i += 2;
                continue;
            }
            if (ch == '"') {
                quoted = !quoted;
                ++i;
                continue;
            }
            if (!quoted && (ch == ' ' || ch == '\t')) break;
            if (out < 127) dst[out++] = ch;
            ++i;
        }
        dst[out] = 0;
        w32_crt_wide_argv[argc++] = dst;
    }
    w32_crt_wide_argv[argc] = (unsigned short*)0;
    w32_crt_wide_argc = argc;
    w32_crt_wcmdln_cell = w32_crt_wide_cmdline;
    w32_copy_str(w32_crt_acmdln_storage,
                 (int)sizeof(w32_crt_acmdln_storage), w32_cmdline);
    w32_crt_acmdln_cell = w32_crt_acmdln_storage;
    w32_crt_argc_cell = argc;
    w32_crt_wargv_cell = w32_crt_wide_argv;
    return argc;
}
static W32_API int w32_crt__configure_wide_argv(int mode) {
    (void)mode;
    w32_crt_split_wide_argv();
    return 0;
}
static W32_API int w32_crt__initialize_wide_environment(void) {
    static const char* entries[] = {
        "SystemRoot=C:\\Windows", "PATH=C:\\Windows\\System32",
        "TEMP=C:\\Temp",          "TMP=C:\\Temp",
        "USERNAME=user",          "COMPUTERNAME=SAGAMIOS",
    };
    int count = 0;
    for (int i = 0; i < 6; ++i) {
        w32_copy_to_wstr(w32_crt_wide_env_storage[count], 128,
                         entries[i]);
        w32_crt_wide_env[count] = w32_crt_wide_env_storage[count];
        ++count;
    }
    w32_crt_wide_env[count] = (unsigned short*)0;
    w32_crt_wenviron_cell = w32_crt_wide_env;
    if (!w32_crt_wide_argc) w32_crt_split_wide_argv();
    return 0;
}
static W32_API unsigned short* w32_crt__get_wide_winmain_command_line(
    void) {
    // Command line without the program name, as wWinMain receives.
    w32_copy_to_wstr(w32_crt_wide_cmdline, 256, w32_cmdline);
    int i = 0;
    if (w32_crt_wide_cmdline[i] == '"') {
        ++i;
        while (w32_crt_wide_cmdline[i] &&
               w32_crt_wide_cmdline[i] != '"')
            ++i;
        if (w32_crt_wide_cmdline[i]) ++i;
    } else {
        while (w32_crt_wide_cmdline[i] &&
               w32_crt_wide_cmdline[i] != ' ')
            ++i;
    }
    while (w32_crt_wide_cmdline[i] == ' ') ++i;
    return w32_crt_wide_cmdline + i;
}

// _initterm: call every non-null function pointer in [first, last).
static W32_API void w32_crt__initterm(void** first, void** last) {
    typedef void (*InitFn)(void) __attribute__((ms_abi));
    for (void** at = first; at < last; ++at) {
        if (*at) ((InitFn)*at)();
    }
}
// _initterm_e: same, but each returns int; stop on the first error.
static W32_API int w32_crt__initterm_e(void** first, void** last) {
    typedef int (*InitFn)(void) __attribute__((ms_abi));
    for (void** at = first; at < last; ++at) {
        if (*at) {
            int result = ((InitFn)*at)();
            if (result != 0) return result;
        }
    }
    return 0;
}
static W32_API int w32_crt__initialize_onexit_table(void* table) {
    // The table is a {first, last, end} triple the CRT owns; this
    // runtime keeps its own list, so just zero the caller's triple.
    if (table) {
        void** slots = (void**)table;
        slots[0] = slots[1] = slots[2] = (void*)0;
    }
    return 0;
}
static W32_API int w32_crt__register_onexit_function(void* table,
                                                     void* fn) {
    (void)table;
    if (!fn) return -1;
    if (w32_crt_onexit_count >= 64) return -1;
    w32_crt_onexit_table[w32_crt_onexit_count++] = fn;
    return 0;
}
static W32_API int w32_crt__crt_atexit(void* fn) {
    if (!fn) return -1;
    if (w32_crt_atexit_count >= 64) return -1;
    w32_crt_atexit_table[w32_crt_atexit_count++] = fn;
    return 0;
}
static W32_API int w32_crt_atexit(void* fn) {
    return w32_crt__crt_atexit(fn) == 0 ? 0 : -1;
}
// Legacy msvcrt _onexit: registers and returns the function
// itself (NULL on failure), unlike atexit's 0/-1.
static W32_API void* w32_crt__onexit(void* fn) {
    if (!fn || w32_crt_onexit_count >= 64) return (void*)0;
    w32_crt_onexit_table[w32_crt_onexit_count++] = fn;
    return fn;
}
// Legacy msvcrt __wgetmainargs: fills argc/argv/envp for the
// CRT startup. Leaving them untouched handed Win7-era programs
// uninitialised stack values as argv.
static W32_API int w32_crt___wgetmainargs(int* argc,
                                          unsigned short*** argv,
                                          unsigned short*** envp,
                                          int expand_wildcards,
                                          void* start_info) {
    (void)expand_wildcards; (void)start_info;
    w32_crt__initialize_wide_environment();
    if (!w32_crt_wide_argc) w32_crt_split_wide_argv();
    if (argc) *argc = w32_crt_wide_argc;
    if (argv) *argv = w32_crt_wide_argv;
    if (envp) *envp = w32_crt_wide_env;
    return 0;
}
// Shift-JIS lead byte test (the runtime's ANSI code page is
// 932 for Japanese programs).
static W32_API int w32_crt__ismbblead(unsigned int ch) {
    ch &= 0xFF;
    return (ch >= 0x81 && ch <= 0x9F) ||
           (ch >= 0xE0 && ch <= 0xFC);
}
// Narrow twin: __getmainargs fills char** argv/envp.
static char* w32_crt_narrow_argv[32];
static char w32_crt_narrow_argv_storage[32][128];
static char* w32_crt_narrow_env[16];
static char w32_crt_narrow_env_storage[16][128];
static W32_API int w32_crt___getmainargs(int* argc, char*** argv,
                                         char*** envp,
                                         int expand_wildcards,
                                         void* start_info) {
    (void)expand_wildcards; (void)start_info;
    w32_crt__initialize_wide_environment();
    if (!w32_crt_wide_argc) w32_crt_split_wide_argv();
    for (int i = 0; i < w32_crt_wide_argc && i < 31; ++i) {
        w32_copy_wstr(w32_crt_narrow_argv_storage[i], 128,
                      w32_crt_wide_argv[i]);
        w32_crt_narrow_argv[i] = w32_crt_narrow_argv_storage[i];
    }
    w32_crt_narrow_argv[w32_crt_wide_argc] = (char*)0;
    int env_count = 0;
    for (int i = 0; w32_crt_wide_env[i] && i < 15; ++i) {
        w32_copy_wstr(w32_crt_narrow_env_storage[i], 128,
                      w32_crt_wide_env[i]);
        w32_crt_narrow_env[i] = w32_crt_narrow_env_storage[i];
        ++env_count;
    }
    w32_crt_narrow_env[env_count] = (char*)0;
    if (argc) *argc = w32_crt_wide_argc;
    if (argv) *argv = w32_crt_narrow_argv;
    if (envp) *envp = w32_crt_narrow_env;
    return 0;
}
static W32_API void w32_crt__cexit(void) { w32_crt_run_exit_handlers(); }
static W32_API void w32_crt__c_exit(void) { w32_crt_run_exit_handlers(); }
static W32_API void w32_crt__exit(int code) {
    w32_crt_run_exit_handlers();
    w32_ExitProcess((w32_u32)code);
}
static W32_API void w32_crt_exit_process(int code) {
    w32_crt_run_exit_handlers();
    w32_ExitProcess((w32_u32)code);
}
static W32_API void w32_crt__terminate(void) {
    unsigned long base = (unsigned long)w32_image_base;
    unsigned long* stack = (unsigned long*)__builtin_frame_address(0);
    print("win32: std::terminate called stack_rvas=");
    int printed = 0;
    for (int i = 0; i < 512 && printed < 24; ++i) {
        unsigned long value = stack[i];
        if (value > base && value < base + 0x800000) {
            print(" 0x");
            unsigned long rva = value - base;
            for (int shift = 28; shift >= 0; shift -= 4) {
                char digit[2] = {
                    "0123456789abcdef"[(rva >> shift) & 15], 0};
                print(digit);
            }
            ++printed;
        }
    }
    print("; ending the program\n");
    w32_ExitProcess(3);
}
static W32_API void w32_crt__purecall(void) {
    print("win32: pure virtual call; ending the program\n");
    w32_ExitProcess(3);
}
static W32_API void w32_crt__invalid_parameter_noinfo(void) {
    w32_crt_errno_cell = 22; // EINVAL
}
static W32_API int w32_crt__callnewh(unsigned long size) {
    (void)size;
    return 0; // no new-handler installed: allocation failure stands
}
static W32_API int w32_crt__register_thread_local_exe_atexit_callback(
    void* fn) {
    (void)fn;
    return 0;
}
// Exception machinery lives in win32_seh.h.
static W32_API void w32_crt___std_exception_copy(void* dst,
                                                 const void* src) {
    if (dst && src) {
        unsigned char* d = (unsigned char*)dst;
        const unsigned char* s = (const unsigned char*)src;
        for (int i = 0; i < 32; ++i) d[i] = s[i];
    }
}
static W32_API void w32_crt___std_exception_destroy(void* object) {
    (void)object;
}

// Wide string / character helpers the CRT private DLL forwards.
static W32_API unsigned long w32_crt_wcsnlen(const unsigned short* s,
                                             unsigned long max) {
    unsigned long n = 0;
    if (!s) return 0;
    while (n < max && s[n]) ++n;
    return n;
}
static W32_API int w32_crt_wcscmp(const unsigned short* a,
                                  const unsigned short* b) {
    int i = 0;
    if (!a) a = (const unsigned short*)"";
    if (!b) b = (const unsigned short*)"";
    while (a[i] && a[i] == b[i]) ++i;
    return (int)a[i] - (int)b[i];
}
static W32_API int w32_crt__wcsicmp(const unsigned short* a,
                                    const unsigned short* b) {
    int i = 0;
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    for (;; ++i) {
        int ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
}
static W32_API long w32_crt__wtol(const unsigned short* s) {
    long sign = 1, value = 0;
    int i = 0;
    if (!s) return 0;
    while (s[i] == ' ' || s[i] == '\t') ++i;
    if (s[i] == '-') {
        sign = -1;
        ++i;
    } else if (s[i] == '+') {
        ++i;
    }
    while (s[i] >= '0' && s[i] <= '9') {
        value = value * 10 + (s[i] - '0');
        ++i;
    }
    return sign * value;
}
static W32_API int w32_crt_iswdigit(int ch) {
    return ch >= '0' && ch <= '9';
}
static W32_API int w32_crt_toupper_wide(int ch) {
    return ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch;
}

// __stdio_common_vswprintf(options, buffer, count, format, locale,
// va_list): the va_list is a pointer to the caller's argument slots
// on x64, which is exactly the array the formatter consumes.
__attribute__((used)) int w32_wsprintfw_impl(
    unsigned short* dst, const unsigned short* fmt,
    const unsigned long* args, int arg_count);
static W32_API int w32_crt___stdio_common_vswprintf(
    w32_u64 options, unsigned short* buffer, unsigned long count,
    const unsigned short* format, void* locale,
    const unsigned long* args) {
    (void)options;
    (void)locale;
    if (!buffer || !format) return -1;
    static unsigned short scratch[1024];
    int written = w32_wsprintfw_impl(scratch, format, args, 16);
    if (count == 0) return written;
    unsigned long copy = (unsigned long)written;
    if (copy >= count) copy = count - 1;
    for (unsigned long i = 0; i < copy; ++i) buffer[i] = scratch[i];
    buffer[copy] = 0;
    return written;
}
