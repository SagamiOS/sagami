#pragma once
// Win32 runtime: kernel32 basics (process, memory, files, time).
// File paths map onto the SagamiOS VFS: C:\... and relative paths
// resolve under /tmp (the writable ramfs), so a program's files are
// visible from the shell afterwards.

static int w32_exit_code;
static int w32_exited;

// setjmp/longjmp for ExitProcess: the PE program runs on the shell
// stack, so exiting means unwinding back into the loader.
struct W32JmpBuf {
    unsigned long rsp, rbp, rip, rbx, r12, r13, r14, r15;
};
static struct W32JmpBuf w32_jmp;
__asm__(
    ".globl w32_setjmp\n"
    "w32_setjmp:\n"
    "mov %rsp, 0(%rdi)\n"
    "mov %rbp, 8(%rdi)\n"
    "mov (%rsp), %rax\n"
    "mov %rax, 16(%rdi)\n"
    "mov %rbx, 24(%rdi)\n"
    "mov %r12, 32(%rdi)\n"
    "mov %r13, 40(%rdi)\n"
    "mov %r14, 48(%rdi)\n"
    "mov %r15, 56(%rdi)\n"
    "xor %eax, %eax\n"
    "ret\n"
    ".globl w32_longjmp\n"
    "w32_longjmp:\n"
    "mov 0(%rdi), %rsp\n"
    "mov 8(%rdi), %rbp\n"
    "mov 24(%rdi), %rbx\n"
    "mov 32(%rdi), %r12\n"
    "mov 40(%rdi), %r13\n"
    "mov 48(%rdi), %r14\n"
    "mov 56(%rdi), %r15\n"
    "mov 16(%rdi), %r10\n"
    "add $8, %rsp\n" // pop the saved return address, like ret
    "mov %esi, %eax\n"
    "jmp *%r10\n");
extern int w32_setjmp(struct W32JmpBuf* buf);
extern void w32_longjmp(struct W32JmpBuf* buf, int value)
    __attribute__((noreturn));

// Cooperative threads with real stacks.
//
// This runtime has one OS thread, but each created Win32 thread
// gets its own stack (from the runtime heap) and a saved
// context. CreateThread/SHCreateThread return before the
// procedure runs, like Windows. Contexts switch at blocking
// points only (GetMessage/WaitMessage/MsgWait with no message,
// Sleep, waits): the blocking context yields round-robin to the
// next runnable one. Two message loops (Explorer's main loop
// and its tray thread) therefore take turns instead of the
// first loop starving the other forever, which is what kept
// Progman from ever being created: the tray ran nested inside
// the main thread's GetMessage and never returned.
//
// Limits, honestly: no preemption (a compute-bound thread
// starves the others until it blocks), one shared message
// queue (dispatch is by window, as before), shared TLS slots.
// Each thread does get its own thread id and stack.
#define W32_CONTEXT_MAX 17 // main + 16 threads
#define W32_THREAD_STACK_SIZE (1024 * 1024)
#define W32_CTX_EMPTY 0
#define W32_CTX_RUNNABLE 1
#define W32_CTX_SUSPENDED 2
#define W32_CTX_SLEEPING 3
#define W32_CTX_DONE 4
struct W32Context {
    int state;
    struct W32JmpBuf jmp;
    void* proc;
    void* param;
    void* callback;    // SHCreateThread callback, runs first
    w32_u32 com_flags; // SHCreateThread CTF_* flags, 0 = none
    w32_u32 tid;
    void* handle;      // thread handle, or 0 for SHCreateThread
    int* done;         // sync-object fields to complete, or 0
    w32_u32* exit_code;
    long wake_ms;      // W32_CTX_SLEEPING deadline
    int started;
    unsigned long stack_base;  // TEB StackBase for this thread
    unsigned long stack_limit; // TEB StackLimit
};
static struct W32Context w32_contexts[W32_CONTEXT_MAX];
static int w32_current_context; // 0 = main thread
static w32_u32 w32_next_tid = 100;
static void* w32_thread_handle_new(void* proc, void* param, int done,
                                   w32_u32 exit_code);
static int w32_thread_handle_fields(void* handle, int** done,
                                    w32_u32** exit_code);
typedef w32_u32 (*W32ThreadFn)(void*) __attribute__((ms_abi));
// COM initialisation for SHCreateThread entries (win32_shell.h).
static W32_API __attribute__((used)) int w32_CoInitializeEx(
    void* reserved, w32_u32 coinit);
static W32_API __attribute__((used)) void w32_CoUninitialize(void);
// TEB stack bounds/tid follow the running context
// (win32_pe.h). Without this, a thread on its heap stack
// probes against the main thread's TEB bounds and faults.
static void w32_context_teb_update(w32_u32 tid,
                                   unsigned long stack_base,
                                   unsigned long stack_limit);
static void w32_coop_reset(void) {
    for (int i = 0; i < W32_CONTEXT_MAX; ++i)
        w32_contexts[i].state = W32_CTX_EMPTY;
    w32_contexts[0].state = W32_CTX_RUNNABLE;
    w32_contexts[0].tid = 0; // main: pid, resolved on query
    w32_contexts[0].started = 1;
    w32_current_context = 0;
    w32_next_tid = 100;
}
static int w32_context_runnable(struct W32Context* ctx) {
    if (ctx->state == W32_CTX_RUNNABLE) return 1;
    if (ctx->state == W32_CTX_SLEEPING &&
        w32_now_ms() >= ctx->wake_ms)
        return 1;
    return 0;
}
// Switch to the next runnable context, round-robin. Returns 1
// when a switch happened (and later switched back), 0 when no
// other context can run right now.
static int w32_coop_yield(void) {
    int next = -1;
    for (int step = 1; step < W32_CONTEXT_MAX; ++step) {
        int i = (w32_current_context + step) % W32_CONTEXT_MAX;
        if (w32_context_runnable(&w32_contexts[i])) {
            next = i;
            break;
        }
    }
    if (next < 0) return 0;
    int previous = w32_current_context;
    if (w32_setjmp(&w32_contexts[previous].jmp) == 0) {
        w32_current_context = next;
        if (w32_contexts[next].state == W32_CTX_SLEEPING)
            w32_contexts[next].state = W32_CTX_RUNNABLE;
        w32_context_teb_update(w32_contexts[next].tid,
                               w32_contexts[next].stack_base,
                               w32_contexts[next].stack_limit);
        w32_longjmp(&w32_contexts[next].jmp, 1);
    }
    // Resumed: our own bounds go back into the TEB.
    w32_context_teb_update(
        w32_contexts[w32_current_context].tid,
        w32_contexts[w32_current_context].stack_base,
        w32_contexts[w32_current_context].stack_limit);
    return 1;
}
// Blocking-point pump kept for existing callers: give queued
// threads a turn.
static void w32_coop_pump(void) { w32_coop_yield(); }
static void w32_coop_finish_current(w32_u32 exit_code)
    __attribute__((noreturn));
static void w32_coop_finish_current(w32_u32 exit_code) {
    struct W32Context* ctx = &w32_contexts[w32_current_context];
    if (ctx->exit_code) *ctx->exit_code = exit_code;
    if (ctx->done) *ctx->done = 1;
    ctx->state = W32_CTX_DONE;
    ctx->proc = (void*)0;
    ctx->handle = (void*)0;
    for (;;) {
        if (!w32_coop_yield()) {
            // Nobody else can run: the program is over in
            // practice. Exit like the last thread exiting.
            w32_exit_code = (int)exit_code;
            w32_exited = 1;
            w32_longjmp(&w32_jmp, 1);
        }
    }
}
// First entry on a fresh thread stack (see enqueue for the
// fabricated context). Never returns.
static void w32_thread_trampoline(void) {
    struct W32Context* ctx = &w32_contexts[w32_current_context];
    int com = 0;
    if (ctx->com_flags & 0x1000u) { // CTF_COINIT_MTA
        com = w32_CoInitializeEx((void*)0, 0u) >= 0;
    } else if (ctx->com_flags & 0x808u) { // STA | OLEINITIALIZE
        com = w32_CoInitializeEx((void*)0, 0x2u) >= 0;
    }
    if (ctx->callback)
        ((W32ThreadFn)ctx->callback)(ctx->param);
    w32_u32 exit_code = ((W32ThreadFn)ctx->proc)(ctx->param);
    if (com) w32_CoUninitialize();
    w32_coop_finish_current(exit_code);
}
static int w32_thread_enqueue(void* proc, void* param, void* callback,
                              w32_u32 com_flags, int suspended,
                              void* handle, w32_u32* tid_out) {
    for (int i = 1; i < W32_CONTEXT_MAX; ++i) {
        struct W32Context* ctx = &w32_contexts[i];
        if (ctx->state != W32_CTX_EMPTY &&
            ctx->state != W32_CTX_DONE)
            continue;
        unsigned char* stack = (unsigned char*)w32_alloc(
            W32_THREAD_STACK_SIZE, 0);
        if (!stack) return 0;
        ctx->proc = proc;
        ctx->param = param;
        ctx->callback = callback;
        ctx->com_flags = com_flags;
        ctx->tid = w32_next_tid++;
        ctx->handle = handle;
        ctx->done = (int*)0;
        ctx->exit_code = (w32_u32*)0;
        ctx->wake_ms = 0;
        ctx->started = 0;
        if (handle)
            w32_thread_handle_fields(handle, &ctx->done,
                                     &ctx->exit_code);
        // Fabricate the first context: longjmp lands in the
        // trampoline with rsp at the top of the new stack
        // (rsp % 16 == 8, as after a call).
        unsigned long top =
            (unsigned long)(stack + W32_THREAD_STACK_SIZE) & ~15ul;
        ctx->stack_base = top;
        ctx->stack_limit = (unsigned long)stack;
        ctx->jmp.rsp = top - 16;
        ctx->jmp.rbp = 0;
        ctx->jmp.rip = (unsigned long)w32_thread_trampoline;
        ctx->jmp.rbx = 0;
        ctx->jmp.r12 = 0;
        ctx->jmp.r13 = 0;
        ctx->jmp.r14 = 0;
        ctx->jmp.r15 = 0;
        ctx->state =
            suspended ? W32_CTX_SUSPENDED : W32_CTX_RUNNABLE;
        if (tid_out) *tid_out = ctx->tid;
        return 1;
    }
    return 0;
}
// Yield until the given handle's thread finishes (wait
// semantics). Returns 1 when it is done.
static int w32_coop_pump_handle(void* handle) {
    for (;;) {
        struct W32Context* target = (struct W32Context*)0;
        for (int i = 1; i < W32_CONTEXT_MAX; ++i) {
            if (w32_contexts[i].state != W32_CTX_EMPTY &&
                w32_contexts[i].state != W32_CTX_DONE &&
                w32_contexts[i].handle == handle)
                target = &w32_contexts[i];
        }
        if (!target) return 1; // finished and dequeued
        if (target->state == W32_CTX_SUSPENDED) return 0;
        if (!w32_coop_yield()) {
            sagami_sleep(2);
            sagami_yield();
        }
    }
}
// ResumeThread support: suspended -> runnable. Returns the
// previous suspend count (1 when it was suspended).
static int w32_coop_resume(void* handle) {
    for (int i = 1; i < W32_CONTEXT_MAX; ++i) {
        if (w32_contexts[i].state == W32_CTX_SUSPENDED &&
            w32_contexts[i].handle == handle) {
            w32_contexts[i].state = W32_CTX_RUNNABLE;
            return 1;
        }
    }
    return 0;
}
// ExitThread: finish only the current context.
static void w32_coop_exit_current(w32_u32 code)
    __attribute__((noreturn));
static void w32_coop_exit_current(w32_u32 code) {
    if (w32_current_context == 0) {
        w32_exit_code = (int)code;
        w32_exited = 1;
        w32_longjmp(&w32_jmp, 1);
    }
    w32_coop_finish_current(code);
}
static W32_API void w32_ExitProcess(w32_u32 code) {
    w32_exit_code = (int)code;
    w32_exited = 1;
    w32_longjmp(&w32_jmp, 1);
}
// DLL handles are small tags (win32_explorer_kernel.h owns the
// table); GetProcAddress resolves from them. Programs routinely
// ask for ntdll.dll and friends, so every known module answers.
static void* w32_module_tag_for(const char* name);
static W32_API void* w32_GetModuleHandleA(const char* name) {
    if (!name) return w32_image_base;
    void* tag = w32_module_tag_for(name);
    if (!tag) w32_last_error = 126; // ERROR_MOD_NOT_FOUND
    return tag;
}
static W32_API void* w32_GetModuleHandleW(const unsigned short* name) {
    char buf[128];
    if (!name) return w32_image_base;
    w32_copy_wstr(buf, sizeof(buf), name);
    return w32_GetModuleHandleA(buf);
}
static W32_API char* w32_GetCommandLineA(void) { return w32_cmdline; }
static W32_API unsigned short* w32_GetCommandLineW(void) {
    static unsigned short wide[256];
    int i = 0;
    while (w32_cmdline[i] && i < 255) {
        wide[i] = (unsigned char)w32_cmdline[i];
        ++i;
    }
    wide[i] = 0;
    return wide;
}
static W32_API w32_u32 w32_GetTickCount(void) {
    return (w32_u32)(w32_now_ms() - w32_start_ms);
}
static W32_API w32_u64 w32_GetTickCount64(void) {
    return (w32_u64)(w32_now_ms() - w32_start_ms);
}
static void w32_tp_timers_pump(void); // win32_notepad.h
static W32_API void w32_Sleep(w32_u32 ms) {
    { static int n; if (n++ < 20) {
        print("win32 trace: Sleep ms=");
        print_uint(ms); print("\n"); } }
    long end = w32_now_ms() + (long)ms;
    // Sleeping is a blocking point: other contexts run while
    // this one waits, like parallel threads on Windows. A
    // 60-second shell Sleep no longer freezes the desktop
    // thread for a minute.
    struct W32Context* ctx = &w32_contexts[w32_current_context];
    while (w32_now_ms() < end) {
        w32_poll_input();
        // Threadpool timer callbacks run on this thread in this
        // runtime; a wait that sleeps must still deliver them, or
        // a program waiting for its own timer callback deadlocks.
        w32_tp_timers_pump();
        ctx->state = W32_CTX_SLEEPING;
        ctx->wake_ms = end;
        int switched = w32_coop_yield();
        ctx->state = W32_CTX_RUNNABLE;
        if (!switched) {
            sagami_sleep(2);
            sagami_yield();
        }
    }
}
static W32_API void w32_OutputDebugStringA(const char* text) {
    if (text) print(text);
}
static W32_API w32_u32 w32_GetLastError(void) {
    return w32_last_error;
}
static W32_API void w32_SetLastError(w32_u32 error) {
    w32_last_error = error;
}
static W32_API void* w32_GetProcessHeap(void) {
    return (void*)0x2001;
}
static W32_API void* w32_HeapAlloc(void* heap, w32_u32 flags,
                                    unsigned long size) {
    (void)heap;
    return w32_alloc((int)size, (flags & 8) != 0);
}
static W32_API int w32_HeapFree(void* heap, w32_u32 flags, void* ptr) {
    (void)heap; (void)flags; (void)ptr;
    return 1; // bump heap: freed at program exit
}
static W32_API void* w32_HeapReAlloc(void* heap, w32_u32 flags, void* ptr,
                                      unsigned long size) {
    (void)heap;
    void* next = w32_alloc((int)size, (flags & 8) != 0);
    if (!next) return (void*)0;
    int old_size = w32_alloc_size(ptr);
    int copy = old_size < (int)size ? old_size : (int)size;
    unsigned char* dst = (unsigned char*)next;
    unsigned char* src = (unsigned char*)ptr;
    for (int i = 0; i < copy; ++i) dst[i] = src[i];
    return next;
}
static W32_API unsigned long w32_HeapSize(void* heap, w32_u32 flags,
                                           void* ptr) {
    (void)heap; (void)flags;
    return (unsigned long)w32_alloc_size(ptr);
}
static W32_API void* w32_VirtualAlloc(void* address, unsigned long size,
                                       w32_u32 type, w32_u32 protect) {
    (void)type; (void)protect;
    if (address) {
        // Fixed-address reservations inside the heap arena only.
        unsigned long addr = (unsigned long)address;
        unsigned long base = (unsigned long)W32_HEAP_ADDRESS;
        if (addr >= base && addr + size <= base + W32_HEAP_SIZE) {
            w32_heap_init();
            unsigned char* p = (unsigned char*)address;
            for (unsigned long i = 0; i < size; ++i) p[i] = 0;
            return address;
        }
        w32_last_error = 87;
        return (void*)0;
    }
    int rounded = (int)((size + 4095) & ~4095ul);
    return w32_alloc(rounded, 1);
}
static W32_API int w32_VirtualFree(void* address, unsigned long size,
                                    w32_u32 type) {
    (void)address; (void)size; (void)type;
    return 1;
}
static W32_API int w32_VirtualProtect(void* address, unsigned long size,
                                       w32_u32 protect, w32_u32* old) {
    if (old) *old = 0x04; // PAGE_READWRITE
    int prot = 1;
    if (protect == 0x02 || protect == 0x04 || protect == 0x08) prot |= 2;
    if (protect == 0x10 || protect == 0x20 || protect == 0x40) prot |= 4;
    return sagami_mprotect(address, (int)size, prot) == 0;
}
static W32_API int w32_lstrlenA(const char* s) { return w32_strlen(s); }
static W32_API int w32_lstrlenW(const unsigned short* s) {
    return w32_wstrlen(s);
}
static W32_API char* w32_lstrcpyA(char* dst, const char* src) {
    int i = 0;
    while (src && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
    return dst;
}
static W32_API char* w32_lstrcatA(char* dst, const char* src) {
    int len = w32_strlen(dst);
    int i = 0;
    while (src && src[i]) dst[len++] = src[i++];
    dst[len] = '\0';
    return dst;
}
static W32_API int w32_lstrcmpA(const char* a, const char* b) {
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return (unsigned char)a[i] - (unsigned char)b[i];
}
static W32_API int w32_lstrcmpiA(const char* a, const char* b) {
    return w32_streq_ci(a, b) ? 0 : w32_lstrcmpA(a, b);
}
static W32_API w32_u32 w32_GetCurrentProcessId(void) {
    return (w32_u32)sagami_getpid();
}
static W32_API w32_u32 w32_GetCurrentThreadId(void) {
    if (w32_current_context > 0)
        return w32_contexts[w32_current_context].tid;
    return (w32_u32)sagami_getpid(); // main thread
}
static W32_API w32_u32 w32_GetVersion(void) {
    // Windows 7 SP1: 6.1 build 7601, consistently from every
    // version source. Measured: reporting Windows 10 (or
    // IsOS for Windows 8+) makes the genuine Windows 10
    // Explorer exit with code 1 during startup instead of
    // building the tray; the modern shell gate behind that is
    // not understood yet, so the runtime reports the release
    // whose shell path it actually implements.
    return (7601u << 16) | (1u << 8) | 6u;
}
struct W32OsVersionInfoA {
    w32_u32 size;
    w32_u32 major, minor, build, platform;
    char csd[128];
};
static W32_API int w32_GetVersionExA(struct W32OsVersionInfoA* info) {
    if (!info) return 0;
    info->major = 6;
    info->minor = 1;
    info->build = 7601;
    info->platform = 2; // VER_PLATFORM_WIN32_NT
    w32_copy_str(info->csd, sizeof(info->csd), "Service Pack 1");
    return 1;
}
static W32_API int w32_QueryPerformanceCounter(w32_i64* count) {
    if (!count) return 0;
    *count = (w32_i64)w32_now_ms() * 10000;
    return 1;
}
static W32_API int w32_QueryPerformanceFrequency(w32_i64* freq) {
    if (!freq) return 0;
    *freq = 10000000;
    return 1;
}
struct W32SystemTime {
    unsigned short year, month, day_of_week, day;
    unsigned short hour, minute, second, milliseconds;
};
static void w32_fill_system_time(struct W32SystemTime* st) {
    struct sagami_system_info info;
    for (unsigned int i = 0; i < sizeof(info); ++i)
        ((unsigned char*)&info)[i] = 0;
    sagami_system_info(&info);
    st->year = info.year;
    st->month = info.month;
    // Day of week (0=Sunday) from the civil date; it was
    // always Sunday, which date pictures (ddd/dddd) showed.
    {
        int y = info.year, m = info.month, d = info.day;
        if (m < 3) { m += 12; --y; }
        int k = y % 100, j = y / 100;
        int h = (d + 13 * (m + 1) / 5 + k + k / 4 + j / 4 + 5 * j) % 7;
        st->day_of_week = (unsigned short)((h + 6) % 7);
    }
    st->day = info.day;
    st->hour = info.hour;
    st->minute = info.minute;
    st->second = info.second;
    st->milliseconds = (unsigned short)(w32_now_ms() % 1000);
}
static W32_API void w32_GetSystemTime(struct W32SystemTime* st) {
    if (st) w32_fill_system_time(st);
}
static W32_API void w32_GetLocalTime(struct W32SystemTime* st) {
    if (st) w32_fill_system_time(st);
}
static W32_API void w32_GetSystemTimeAsFileTime(w32_u64* ft) {
    if (!ft) return;
    // 100ns ticks since 1601; approximate from uptime + a fixed epoch
    // offset for 2026. Programs using it for relative timing work.
    *ft = 134000000000000000ull + (w32_u64)w32_now_ms() * 10000ull;
}
static W32_API int w32_IsDebuggerPresent(void) { return 0; }
static W32_API w32_u32 w32_GetModuleFileNameA(void* module, char* buffer,
                                              w32_u32 size) {
    (void)module;
    if (!buffer || size == 0) return 0;
    w32_copy_str(buffer, (int)size, w32_exe_path);
    return (w32_u32)w32_strlen(buffer);
}
static W32_API w32_u32 w32_GetEnvironmentVariableA(const char* name,
                                                   char* buffer,
                                                   w32_u32 size) {
    const char* value = (const char*)0;
    if (w32_streq_ci(name, "PATH")) value = "C:\\Windows\\system32";
    else if (w32_streq_ci(name, "TEMP") || w32_streq_ci(name, "TMP"))
        value = "C:\\Temp";
    else if (w32_streq_ci(name, "SystemRoot") ||
             w32_streq_ci(name, "windir"))
        value = "C:\\Windows";
    else if (w32_streq_ci(name, "USERNAME")) value = "user";
    else if (w32_streq_ci(name, "COMPUTERNAME")) value = "SAGAMIOS";
    else if (w32_streq_ci(name, "NUMBER_OF_PROCESSORS")) value = "1";
    else if (w32_streq_ci(name, "OS")) value = "Windows_NT";
    else if (w32_streq_ci(name, "USERPROFILE"))
        value = "C:\\Users\\user";
    else if (w32_streq_ci(name, "APPDATA"))
        value = "C:\\Users\\user\\AppData\\Roaming";
    else if (w32_streq_ci(name, "LOCALAPPDATA"))
        value = "C:\\Users\\user\\AppData\\Local";
    else if (w32_streq_ci(name, "ProgramData"))
        value = "C:\\ProgramData";
    else if (w32_streq_ci(name, "ProgramFiles"))
        value = "C:\\Program Files";
    else if (w32_streq_ci(name, "CommonProgramFiles"))
        value = "C:\\Program Files\\Common Files";
    else if (w32_streq_ci(name, "SystemDrive")) value = "C:";
    else if (w32_streq_ci(name, "HOMEDRIVE")) value = "C:";
    else if (w32_streq_ci(name, "HOMEPATH")) value = "\\Users\\user";
    else if (w32_streq_ci(name, "USERDOMAIN")) value = "SAGAMIOS";
    else if (w32_streq_ci(name, "PROCESSOR_ARCHITECTURE"))
        value = "AMD64";
    if (!value) {
        w32_last_error = 203; // ERROR_ENVVAR_NOT_FOUND
        return 0;
    }
    int len = w32_strlen(value);
    if (buffer && size > 0) w32_copy_str(buffer, (int)size, value);
    return (w32_u32)len;
}
static W32_API w32_u32 w32_ExpandEnvironmentStringsA(const char* src,
                                                     char* dst,
                                                     w32_u32 size) {
    if (!src || !dst || size == 0) return 0;
    w32_copy_str(dst, (int)size, src);
    return (w32_u32)w32_strlen(dst) + 1;
}
static W32_API w32_u32 w32_GetCurrentDirectoryA(w32_u32 size, char* buffer) {
    const char* cwd = "C:\\Temp";
    if (buffer && size > 0) w32_copy_str(buffer, (int)size, cwd);
    return (w32_u32)w32_strlen(cwd) + 1;
}
static W32_API int w32_SetCurrentDirectoryA(const char* path) {
    (void)path;
    return 1; // single directory model: everything is under /tmp
}
static W32_API w32_u32 w32_GetTempPathA(w32_u32 size, char* buffer) {
    const char* path = "C:\\Temp\\";
    if (buffer && size > 0) w32_copy_str(buffer, (int)size, path);
    return (w32_u32)w32_strlen(path);
}
static W32_API w32_u32 w32_GetWindowsDirectoryA(char* buffer, w32_u32 size) {
    const char* path = "C:\\Windows";
    if (buffer && size > 0) w32_copy_str(buffer, (int)size, path);
    return (w32_u32)w32_strlen(path);
}
static W32_API w32_u32 w32_GetSystemDirectoryA(char* buffer, w32_u32 size) {
    const char* path = "C:\\Windows\\system32";
    if (buffer && size > 0) w32_copy_str(buffer, (int)size, path);
    return (w32_u32)w32_strlen(path);
}
static W32_API int w32_MultiByteToWideChar(w32_u32 cp, w32_u32 flags,
                                           const char* src, int src_len,
                                           unsigned short* dst,
                                           int dst_len) {
    (void)cp; (void)flags;
    if (!src) return 0;
    if (src_len < 0) src_len = w32_strlen(src) + 1;
    if (!dst || dst_len <= 0) return src_len;
    int n = src_len < dst_len ? src_len : dst_len;
    for (int i = 0; i < n; ++i) dst[i] = (unsigned char)src[i];
    return n;
}
static W32_API int w32_WideCharToMultiByte(w32_u32 cp, w32_u32 flags,
                                           const unsigned short* src,
                                           int src_len, char* dst,
                                           int dst_len, const char* def,
                                           int* used_def) {
    (void)cp; (void)flags; (void)def;
    if (used_def) *used_def = 0;
    if (!src) return 0;
    if (src_len < 0) src_len = w32_wstrlen(src) + 1;
    if (!dst || dst_len <= 0) return src_len;
    int n = src_len < dst_len ? src_len : dst_len;
    for (int i = 0; i < n; ++i)
        dst[i] = src[i] < 128 ? (char)src[i] : '?';
    return n;
}
static W32_API void* w32_LocalAlloc(w32_u32 flags, unsigned long size) {
    return w32_alloc((int)size, (flags & 0x40) != 0);
}
static W32_API void* w32_LocalFree(void* ptr) {
    (void)ptr;
    return (void*)0;
}
static W32_API void* w32_GlobalAlloc(w32_u32 flags, unsigned long size) {
    return w32_alloc((int)size, (flags & 0x40) != 0);
}
static W32_API void* w32_GlobalFree(void* ptr) {
    (void)ptr;
    return (void*)0;
}
static W32_API void* w32_GlobalLock(void* ptr) { return ptr; }
static W32_API int w32_GlobalUnlock(void* ptr) {
    (void)ptr;
    return 1;
}
static W32_API unsigned long w32_GlobalSize(void* ptr) {
    return (unsigned long)w32_alloc_size(ptr);
}

// ---- files -----------------------------------------------------------
// HANDLE values for files are fd + 0x3000. Standard handles are
// -10/-11/-12 like Windows.

static void w32_map_path(const char* path, char* out, int cap) {
    // C:\foo\bar -> /tmp/foo/bar ; relative -> /tmp/<path> ;
    // /tmp/... and other absolute VFS paths pass through.
    if (!path) path = "";
    char tmp[256];
    int ti = 0;
    for (int i = 0; path[i] && ti < 250; ++i) {
        tmp[ti++] = path[i] == '\\' ? '/' : path[i];
    }
    tmp[ti] = '\0';
    const char* p = tmp;
    if (p[0] && p[1] == ':') p += 2; // drive letter
    if (p[0] == '/') {
        // Already absolute: keep /tmp and /dev, map the rest to /tmp.
        if ((p[1] == 't' && p[2] == 'm' && p[3] == 'p') ||
            (p[1] == 'd' && p[2] == 'e' && p[3] == 'v')) {
            w32_copy_str(out, cap, p);
            return;
        }
        p++;
    }
    // Skip leading ./ and ../ (single directory model).
    while ((p[0] == '.' && p[1] == '/') ||
           (p[0] == '.' && p[1] == '.' && p[2] == '/')) {
        p += p[1] == '.' ? 3 : 2;
    }
    int oi = 0;
    const char* prefix = "/tmp/";
    while (prefix[oi] && oi + 1 < cap) {
        out[oi] = prefix[oi];
        ++oi;
    }
    int i = 0;
    while (p[i] && oi + 1 < cap) out[oi++] = p[i++];
    out[oi] = '\0';
}
static int w32_fd_of(void* handle) {
    unsigned long v = (unsigned long)handle;
    if (v >= 0x3000 && v < 0x4000) return (int)v - 0x3000;
    return -1;
}
static W32_API void* w32_CreateFileA(const char* path, w32_u32 access,
                                     w32_u32 share, void* security,
                                     w32_u32 disposition, w32_u32 flags,
                                     void* templ) {
    (void)share; (void)security; (void)flags; (void)templ;
    char mapped[256];
    w32_map_path(path, mapped, sizeof(mapped));
    int open_flags = 0;
    // CREATE_NEW=1 CREATE_ALWAYS=2 OPEN_EXISTING=3 OPEN_ALWAYS=4
    // TRUNCATE_EXISTING=5
    if (disposition == 1 || disposition == 2 || disposition == 4)
        open_flags |= 0100; // O_CREAT
    if (disposition == 2 || disposition == 5) open_flags |= 01000; // O_TRUNC
    (void)access;
    int fd = sagami_open(mapped, open_flags);
    if (fd < 0) {
        w32_last_error = 2; // ERROR_FILE_NOT_FOUND
        return (void*)(unsigned long)-1; // INVALID_HANDLE_VALUE
    }
    return (void*)(unsigned long)(fd + 0x3000);
}
static W32_API void* w32_CreateFileW(const unsigned short* path,
                                     w32_u32 access, w32_u32 share,
                                     void* security, w32_u32 disposition,
                                     w32_u32 flags, void* templ) {
    char buf[256];
    w32_copy_wstr(buf, sizeof(buf), path);
    return w32_CreateFileA(buf, access, share, security, disposition, flags,
                           templ);
}
static W32_API int w32_ReadFile(void* handle, void* buffer, w32_u32 length,
                                w32_u32* read_count, void* overlapped) {
    (void)overlapped;
    int fd = w32_fd_of(handle);
    if (fd < 0) {
        if (read_count) *read_count = 0;
        return 0;
    }
    int total = 0;
    while (total < (int)length) {
        int chunk = (int)length - total;
        if (chunk > 4096) chunk = 4096;
        int n = sagami_read(fd, (char*)buffer + total, chunk);
        if (n <= 0) break;
        total += n;
    }
    if (read_count) *read_count = (w32_u32)total;
    return 1;
}
static W32_API int w32_WriteFile(void* handle, const void* buffer,
                                 w32_u32 length, w32_u32* written,
                                 void* overlapped) {
    (void)overlapped;
    unsigned long v = (unsigned long)handle;
    int fd = w32_fd_of(handle);
    if (v == (unsigned long)-11 || v == (unsigned long)-12) fd = 1;
    if (fd < 0) {
        if (written) *written = 0;
        return 0;
    }
    int total = 0;
    while (total < (int)length) {
        int chunk = (int)length - total;
        if (chunk > 4096) chunk = 4096;
        int n = sagami_write(fd, (const char*)buffer + total, chunk);
        if (n <= 0) break;
        total += n;
    }
    if (written) *written = (w32_u32)total;
    return total == (int)length;
}
static int w32_sync_close(void* handle); // win32_shell.h
static W32_API int w32_CloseHandle(void* handle) {
    if (w32_sync_close(handle)) return 1;
    int fd = w32_fd_of(handle);
    if (fd >= 0) sagami_close(fd);
    return 1;
}
static W32_API w32_u32 w32_GetFileSize(void* handle, w32_u32* high) {
    if (high) *high = 0;
    int fd = w32_fd_of(handle);
    if (fd < 0) return 0xFFFFFFFFu;
    int pos = sagami_lseek(fd, 0, 1); // SEEK_CUR
    int end = sagami_lseek(fd, 0, 2); // SEEK_END
    sagami_lseek(fd, pos, 0);
    return end < 0 ? 0xFFFFFFFFu : (w32_u32)end;
}
static W32_API w32_u32 w32_SetFilePointer(void* handle, int distance,
                                          int* high, w32_u32 method) {
    int fd = w32_fd_of(handle);
    if (fd < 0) return 0xFFFFFFFFu;
    if (high) *high = 0;
    int whence = method == 0 ? 0 : method == 1 ? 1 : 2;
    int result = sagami_lseek(fd, distance, whence);
    return result < 0 ? 0xFFFFFFFFu : (w32_u32)result;
}
static W32_API int w32_DeleteFileA(const char* path) {
    char mapped[256];
    w32_map_path(path, mapped, sizeof(mapped));
    if (sagami_unlink(mapped) < 0) {
        w32_last_error = 2;
        return 0;
    }
    return 1;
}
static W32_API int w32_CreateDirectoryA(const char* path, void* security) {
    (void)security;
    char mapped[256];
    w32_map_path(path, mapped, sizeof(mapped));
    return sagami_mkdir(mapped) == 0;
}
static W32_API int w32_RemoveDirectoryA(const char* path) {
    return w32_DeleteFileA(path);
}
static W32_API int w32_MoveFileA(const char* from, const char* to) {
    char a[256], b[256];
    w32_map_path(from, a, sizeof(a));
    w32_map_path(to, b, sizeof(b));
    return sagami_rename(a, b) == 0;
}
static W32_API int w32_CopyFileA(const char* from, const char* to,
                                 int fail_if_exists) {
    (void)fail_if_exists;
    char a[256], b[256];
    w32_map_path(from, a, sizeof(a));
    w32_map_path(to, b, sizeof(b));
    int in = sagami_open(a, 0);
    if (in < 0) return 0;
    int out = sagami_open(b, 0100 | 01000);
    if (out < 0) {
        sagami_close(in);
        return 0;
    }
    char buf[4096];
    int n;
    while ((n = sagami_read(in, buf, sizeof(buf))) > 0) {
        sagami_write(out, buf, n);
    }
    sagami_close(in);
    sagami_close(out);
    return 1;
}
static W32_API w32_u32 w32_GetFileAttributesA(const char* path) {
    char mapped[256];
    w32_map_path(path, mapped, sizeof(mapped));
    struct sagami_stat st;
    if (sagami_stat(mapped, &st) < 0) {
        w32_last_error = 2;
        return 0xFFFFFFFFu;
    }
    if (st.type == 2) return 0x10; // FILE_ATTRIBUTE_DIRECTORY
    return 0x80;                       // FILE_ATTRIBUTE_NORMAL
}
static W32_API void* w32_GetStdHandle(w32_u32 std_handle) {
    // STD_INPUT_HANDLE=-10 STD_OUTPUT_HANDLE=-11 STD_ERROR_HANDLE=-12
    return (void*)(unsigned long)(w32_i64)(int)std_handle;
}
static W32_API int w32_WriteConsoleA(void* handle, const void* buffer,
                                     w32_u32 length, w32_u32* written,
                                     void* reserved) {
    (void)reserved;
    return w32_WriteFile(handle, buffer, length, written, (void*)0);
}
static W32_API int w32_FlushFileBuffers(void* handle) {
    (void)handle;
    return 1;
}
static W32_API w32_u32 w32_GetFileType(void* handle) {
    (void)handle;
    return 1; // FILE_TYPE_DISK
}
struct W32FindDataA {
    w32_u32 attributes;
    w32_u64 creation, access, write;
    w32_u32 size_high, size_low;
    w32_u32 reserved0, reserved1;
    char file_name[260];
    char alternate[14];
};
static int w32_find_index;
static char w32_find_dir[256];
static int w32_find_fill(struct W32FindDataA* data) {
    struct sagami_dir_entry entry;
    if (sagami_readdir(w32_find_dir, w32_find_index, &entry) < 0) return 0;
    ++w32_find_index;
    for (unsigned int i = 0; i < sizeof(*data); ++i)
        ((unsigned char*)data)[i] = 0;
    data->attributes = entry.type == 2 ? 0x10 : 0x80;
    data->size_low = entry.size;
    w32_copy_str(data->file_name, sizeof(data->file_name), entry.name);
    return 1;
}
static W32_API void* w32_FindFirstFileA(const char* pattern,
                                        struct W32FindDataA* data) {
    char mapped[256];
    w32_map_path(pattern, mapped, sizeof(mapped));
    // Strip a trailing /*.* or /* wildcard to the directory.
    int len = w32_strlen(mapped);
    for (int i = len - 1; i >= 0; --i) {
        if (mapped[i] == '*') {
            int slash = i;
            while (slash > 0 && mapped[slash] != '/') --slash;
            mapped[slash] = '\0';
            break;
        }
    }
    if (!mapped[0]) w32_copy_str(mapped, sizeof(mapped), "/tmp");
    w32_copy_str(w32_find_dir, sizeof(w32_find_dir), mapped);
    w32_find_index = 0;
    if (!data || !w32_find_fill(data)) {
        w32_last_error = 2;
        return (void*)(unsigned long)-1;
    }
    return (void*)0x4001;
}
static W32_API int w32_FindNextFileA(void* handle,
                                     struct W32FindDataA* data) {
    (void)handle;
    if (!data) return 0;
    return w32_find_fill(data);
}
static W32_API int w32_FindClose(void* handle) {
    (void)handle;
    return 1;
}
static W32_API w32_u32 w32_FormatMessageA(w32_u32 flags, const void* source,
                                          w32_u32 message_id,
                                          w32_u32 language, char* buffer,
                                          w32_u32 size, void* args) {
    (void)flags; (void)source; (void)language; (void)args;
    if (!buffer || size == 0) return 0;
    // Minimal: "Error <id>" built by hand.
    char tmp[64] = "Error ";
    int i = 6;
    w32_u32 v = message_id;
    char digits[12];
    int d = 0;
    if (v == 0) digits[d++] = '0';
    while (v > 0) {
        digits[d++] = (char)('0' + v % 10);
        v /= 10;
    }
    while (d > 0) tmp[i++] = digits[--d];
    tmp[i] = '\0';
    w32_copy_str(buffer, (int)size, tmp);
    return (w32_u32)w32_strlen(buffer);
}
static W32_API void w32_GetStartupInfoA(void* info) {
    if (!info) return;
    unsigned char* p = (unsigned char*)info;
    for (int i = 0; i < 104; ++i) p[i] = 0;
    *(w32_u32*)p = 104; // cb
}
static W32_API void* w32_CreateThread(void* security, unsigned long stack,
                                      void* start, void* param,
                                      w32_u32 flags, w32_u32* thread_id) {
    print("win32 trace: CreateThread flags=");
    print_uint(flags); print("\n");
    (void)security; (void)stack;
    if (!start) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return (void*)0;
    }
    void* handle = w32_thread_handle_new(start, param, 0, 259);
    if (!handle) {
        w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
        return (void*)0;
    }
    // Queue, do not run inline: Windows returns before the
    // procedure starts. It runs at the next blocking point
    // (or on ResumeThread + a wait when created suspended).
    if (!w32_thread_enqueue(start, param, (void*)0, 0,
                            (flags & 4u) != 0, handle, thread_id)) {
        w32_last_error = 8;
        return (void*)0;
    }
    return handle;
}
// Event/mutex/wait objects live in win32_shell.h (real state).
static W32_API void w32_InitializeCriticalSection(void* section) {
    if (section) {
        unsigned char* p = (unsigned char*)section;
        for (int i = 0; i < 40; ++i) p[i] = 0;
    }
}
static W32_API void w32_EnterCriticalSection(void* section) {
    (void)section; // single thread: always uncontended
}
static W32_API void w32_LeaveCriticalSection(void* section) {
    (void)section;
}
static W32_API void w32_DeleteCriticalSection(void* section) {
    (void)section;
}
static W32_API int w32_TryEnterCriticalSection(void* section) {
    (void)section;
    return 1;
}
// Thread-local storage: 64 slots (the TEB minimum Windows
// guarantees). The TEB's ThreadLocalStoragePointer (gs:0x58)
// points at this array (win32_pe.h), so the CRT fast path
// `*(gs:0x58 + index*8)` and TlsGetValue see the same values.
// One thread runs at a time here, so one slot set is the state;
// cooperative threads share it, which is a documented limit.
#define W32_TLS_MAX 64
static void* w32_tls_slots[W32_TLS_MAX];
static int w32_tls_used[W32_TLS_MAX];
static void w32_tls_reset(void) {
    for (int i = 0; i < W32_TLS_MAX; ++i) {
        w32_tls_slots[i] = (void*)0;
        w32_tls_used[i] = 0;
    }
}
static W32_API w32_u32 w32_TlsAlloc(void) {
    for (int i = 0; i < W32_TLS_MAX; ++i) {
        if (!w32_tls_used[i]) {
            w32_tls_used[i] = 1;
            w32_tls_slots[i] = (void*)0;
            return (w32_u32)i;
        }
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return 0xFFFFFFFFu; // TLS_OUT_OF_INDEXES
}
static W32_API int w32_TlsFree(w32_u32 index) {
    if (index >= W32_TLS_MAX || !w32_tls_used[index]) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    w32_tls_used[index] = 0;
    w32_tls_slots[index] = (void*)0;
    return 1;
}
static W32_API void* w32_TlsGetValue(w32_u32 index) {
    if (index >= W32_TLS_MAX || !w32_tls_used[index]) {
        w32_last_error = 87;
        return (void*)0;
    }
    w32_last_error = 0;
    return w32_tls_slots[index];
}
static W32_API int w32_TlsSetValue(w32_u32 index, void* value) {
    if (index >= W32_TLS_MAX || !w32_tls_used[index]) {
        w32_last_error = 87;
        return 0;
    }
    w32_tls_slots[index] = value;
    return 1;
}

static void* w32_lookup_symbol(const char* dll, const char* name);
static const char* w32_module_name_for_tag(void* module);
static W32_API void* w32_LoadLibraryA(const char* name) {
    print("win32 trace: LoadLibrary ");
    print(name ? name : "(null)"); print("\n");
    if (!name) return (void*)0;
    void* handle = w32_GetModuleHandleA(name);
    if (handle) return handle;
    // Known system DLLs without a full implementation still load as
    // tags; their functions resolve through the symbol table or the
    // logging stub, and the loader prints what was missing.
    static const char* known[] = {
        "advapi32", "shell32", "comctl32", "comdlg32", "ole32",
        "oleaut32", "msvcrt", "ucrtbase", "winmm", "ws2_32",
        "shlwapi", "version", "psapi", "imm32", "uxtheme", "dwmapi",
        "bcrypt", "crypt32", "secur32", "rpcrt4", "ntdll",
        "kernel32", "user32", "gdi32", "shcore", "winlangdb",
        "msimg32", "combase", "kernelbase", "dxgi", "d3d11",
        "dcomp", "dwrite", "d2d1", "d3dcompiler_47",
    };
    char base[64];
    int bi = 0;
    const char* p = name;
    for (int i = 0; name[i]; ++i) {
        if (name[i] == '\\' || name[i] == '/') p = name + i + 1;
    }
    for (int i = 0; p[i] && p[i] != '.' && bi < 62; ++i) {
        char ch = p[i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
        base[bi++] = ch;
    }
    base[bi] = '\0';
    for (unsigned int i = 0; i < sizeof(known) / sizeof(known[0]); ++i) {
        if (w32_streq_ci(base, known[i]))
            return w32_module_tag_for(base);
    }
    if (base[0] == 'a' && base[1] == 'p' && base[2] == 'i')
        return w32_module_tag_for(base);
    w32_last_error = 126;
    return (void*)0;
}
static W32_API int w32_FreeLibrary(void* module) {
    (void)module;
    return 1;
}
static W32_API void* w32_GetProcAddress(void* module, const char* name) {
    if (!name) return (void*)0;
    const char* dll = w32_module_name_for_tag(module);
    if ((unsigned long)name < 0x10000) {
        // Ordinal lookup (MAKEINTRESOURCE): the symbol table
        // registers ordinal exports as "#<n>" under their DLL,
        // for example comctl32 DSA_Create at #320.
        char ordinal[16];
        unsigned long value = (unsigned long)name;
        int pos = 0;
        ordinal[pos++] = '#';
        char digits[12];
        int count = 0;
        if (!value) digits[count++] = '0';
        while (value) {
            digits[count++] = (char)('0' + value % 10);
            value /= 10;
        }
        while (count > 0) ordinal[pos++] = digits[--count];
        ordinal[pos] = '\0';
        void* address =
            w32_lookup_symbol(dll ? dll : "kernel32", ordinal);
        if (!address) {
            w32_last_error = 127; // ERROR_PROC_NOT_FOUND
            print("win32: GetProcAddress unresolved ordinal ");
            print(ordinal);
            print(" in ");
            print(dll ? dll : "(unknown module)");
            print("\n");
        }
        return address;
    }
    void* address = w32_lookup_symbol(dll ? dll : "kernel32", name);
    if (!address) {
        w32_last_error = 127;
        print("win32: GetProcAddress unresolved: ");
        print(name);
        print("\n");
    }
    return address;
}
