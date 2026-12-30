#pragma once
// Win32 runtime: remaining user32 helpers, menus (tracked but not
// drawn as a bar yet), dialogs, and the small CRT surface that
// /nodefaultlib programs and simple msvcrt imports need.

static W32_API int w32_AdjustWindowRect(struct W32Rect* rect, w32_u32 style,
                                        int menu) {
    (void)menu;
    if (!rect) return 0;
    if (style & 0x00C00000u) { // WS_CAPTION
        rect->left -= W32_BORDER;
        rect->right += W32_BORDER;
        rect->top -= W32_CAPTION;
        rect->bottom += W32_BORDER;
    } else if (style & 0x00800000u) { // WS_BORDER
        rect->left -= 1;
        rect->top -= 1;
        rect->right += 1;
        rect->bottom += 1;
    }
    return 1;
}
static W32_API int w32_AdjustWindowRectEx(struct W32Rect* rect,
                                          w32_u32 style, int menu,
                                          w32_u32 ex_style) {
    (void)ex_style;
    return w32_AdjustWindowRect(rect, style, menu);
}
static W32_API int w32_SetRect(struct W32Rect* rect, int l, int t, int r,
                               int b) {
    if (!rect) return 0;
    rect->left = l;
    rect->top = t;
    rect->right = r;
    rect->bottom = b;
    return 1;
}
static W32_API int w32_OffsetRect(struct W32Rect* rect, int dx, int dy) {
    if (!rect) return 0;
    rect->left += dx;
    rect->right += dx;
    rect->top += dy;
    rect->bottom += dy;
    return 1;
}
static W32_API int w32_InflateRect(struct W32Rect* rect, int dx, int dy) {
    if (!rect) return 0;
    rect->left -= dx;
    rect->right += dx;
    rect->top -= dy;
    rect->bottom += dy;
    return 1;
}
static W32_API int w32_PtInRect(const struct W32Rect* rect,
                                struct W32Point point) {
    if (!rect) return 0;
    return point.x >= rect->left && point.x < rect->right &&
           point.y >= rect->top && point.y < rect->bottom;
}
static W32_API int w32_IsRectEmpty(const struct W32Rect* rect) {
    return !rect || rect->left >= rect->right || rect->top >= rect->bottom;
}
static W32_API int w32_UnionRect(struct W32Rect* dst,
                                 const struct W32Rect* a,
                                 const struct W32Rect* b) {
    if (!dst || !a || !b) return 0;
    dst->left = a->left < b->left ? a->left : b->left;
    dst->top = a->top < b->top ? a->top : b->top;
    dst->right = a->right > b->right ? a->right : b->right;
    dst->bottom = a->bottom > b->bottom ? a->bottom : b->bottom;
    return 1;
}
static W32_API void* w32_GetActiveWindow(void) {
    return w32_top_index >= 0 ? w32_hwnd_of(w32_top_index) : (void*)0;
}
static W32_API void* w32_GetForegroundWindow(void) {
    return w32_GetActiveWindow();
}
static W32_API int w32_SetForegroundWindow(void* hwnd) {
    (void)hwnd;
    return 1;
}
static W32_API void* w32_GetDesktopWindow(void) {
    return w32_top_index >= 0 ? w32_hwnd_of(w32_top_index) : (void*)0;
}
static W32_API int w32_BringWindowToTop(void* hwnd) {
    (void)hwnd;
    return 1;
}
static W32_API int w32_GetWindowPlacement(void* hwnd, void* placement) {
    (void)hwnd;
    if (!placement) return 0;
    unsigned char* p = (unsigned char*)placement;
    for (int i = 0; i < 44; ++i) p[i] = 0;
    *(w32_u32*)p = 44;
    return 1;
}
static W32_API int w32_CharUpperBuffA(char* s, w32_u32 len) {
    for (w32_u32 i = 0; i < len && s[i]; ++i) {
        if (s[i] >= 'a' && s[i] <= 'z') s[i] = (char)(s[i] - 'a' + 'A');
    }
    return (int)len;
}
static W32_API int w32_CharLowerBuffA(char* s, w32_u32 len) {
    for (w32_u32 i = 0; i < len && s[i]; ++i) {
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    }
    return (int)len;
}
static W32_API int w32_IsCharAlphaA(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
static W32_API int w32_IsCharAlphaNumericA(char ch) {
    return w32_IsCharAlphaA(ch) || (ch >= '0' && ch <= '9');
}

// Menus: items are recorded; a menu bar is not drawn yet, so
// AppendMenu succeeds (the data exists) but nothing appears. This
// is documented in docs/win32-compatibility.md.
struct W32MenuItem {
    int used;
    w32_u64 id;
    char text[64];
};
static struct W32MenuItem w32_menu_items[64];
static W32_API void* w32_CreateMenu(void) { return (void*)0x6001; }
static W32_API void* w32_CreatePopupMenu(void) { return (void*)0x6002; }
static W32_API int w32_AppendMenuA(void* menu, w32_u32 flags, w32_u64 id,
                                   const char* text) {
    (void)menu; (void)flags;
    for (int i = 0; i < 64; ++i) {
        if (!w32_menu_items[i].used) {
            w32_menu_items[i].used = 1;
            w32_menu_items[i].id = id;
            w32_copy_str(w32_menu_items[i].text,
                         sizeof(w32_menu_items[i].text), text ? text : "");
            return 1;
        }
    }
    return 0;
}
static W32_API int w32_SetMenu(void* hwnd, void* menu) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) return 0;
    win->menu = menu;
    return 1;
}
static W32_API void* w32_GetMenu(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win ? win->menu : (void*)0;
}
static W32_API int w32_DrawMenuBar(void* hwnd) {
    (void)hwnd;
    return 1;
}
static W32_API int w32_DestroyMenu(void* menu) {
    (void)menu;
    return 1;
}
static W32_API int w32_EnableMenuItem(void* menu, w32_u32 id,
                                      w32_u32 enable) {
    (void)menu; (void)id; (void)enable;
    return 0;
}
static W32_API int w32_CheckMenuItem(void* menu, w32_u32 id, w32_u32 check) {
    (void)menu; (void)id; (void)check;
    return 0;
}
static W32_API int w32_TrackPopupMenu(void* menu, w32_u32 flags, int x,
                                      int y, int reserved, void* hwnd,
                                      const struct W32Rect* rect) {
    (void)menu; (void)flags; (void)x; (void)y; (void)reserved;
    (void)hwnd; (void)rect;
    return 0; // popup menus are not drawn yet (documented)
}
static W32_API int w32_EndDialog(void* hwnd, w32_i64 result) {
    (void)result;
    return w32_DestroyWindow(hwnd);
}
static W32_API void* w32_CreateDialogParamA(void* instance,
                                            const char* templ, void* parent,
                                            void* proc, w32_i64 param) {
    (void)instance; (void)templ; (void)parent; (void)proc; (void)param;
    // Resource dialogs need the .rsrc parser (not implemented).
    w32_last_error = 1812; // ERROR_RESOURCE_DATA_NOT_FOUND
    return (void*)0;
}
static W32_API w32_i64 w32_DialogBoxParamA(void* instance,
                                           const char* templ, void* parent,
                                           void* proc, w32_i64 param) {
    (void)instance; (void)templ; (void)parent; (void)proc; (void)param;
    w32_last_error = 1812;
    return -1;
}
static W32_API int w32_MessageBeep(w32_u32 type) {
    (void)type;
    return 1; // no audio route from the runtime yet
}
static W32_API void* w32_LoadBitmapA(void* instance, const char* name) {
    (void)instance; (void)name;
    w32_last_error = 1812;
    return (void*)0;
}
static W32_API void* w32_SetCursor(void* cursor) {
    return cursor;
}
static W32_API void* w32_GetCursor(void) { return (void*)0x7001; }
static W32_API int w32_ShowCursor(int show) { return show ? 0 : -1; }
static W32_API int w32_ClipCursor(const struct W32Rect* rect) {
    (void)rect;
    return 1;
}
static W32_API void* w32_GetClipboardData(w32_u32 format) {
    (void)format;
    return (void*)0;
}
static W32_API int w32_OpenClipboard(void* hwnd) {
    (void)hwnd;
    return 0;
}
static W32_API int w32_CloseClipboard(void) { return 1; }
static W32_API int w32_EmptyClipboard(void) { return 1; }
static W32_API void* w32_SetClipboardData(w32_u32 format, void* data) {
    (void)format;
    return data;
}
static W32_API w32_u32 w32_GetDoubleClickTime(void) { return 500; }
static W32_API int w32_SystemParametersInfoA(w32_u32 action, w32_u32 param,
                                             void* value, w32_u32 ini) {
    (void)param; (void)ini;
    if (!value) return 1;
    if (action == 0x002F) { // SPI_GETWORKAREA
        struct W32Rect* rect = (struct W32Rect*)value;
        rect->left = 0;
        rect->top = 0;
        rect->right = 1024;
        rect->bottom = 720;
    }
    return 1;
}

// ---- wsprintf / CRT ---------------------------------------------------

int w32_format_into(char* dst, int cap, const char* fmt,
                           const unsigned long* args, int arg_count) {
    int out = 0;
    int argi = 0;
    for (int i = 0; fmt[i]; ++i) {
        if (fmt[i] != '%') {
            if (out + 1 < cap) dst[out++] = fmt[i];
            continue;
        }
        ++i;
        if (fmt[i] == '%') {
            if (out + 1 < cap) dst[out++] = '%';
            continue;
        }
        int zero_pad = 0, width = 0, left = 0;
        while (fmt[i] == '0' || fmt[i] == '-' || fmt[i] == '+' ||
               fmt[i] == ' ') {
            if (fmt[i] == '0') zero_pad = 1;
            if (fmt[i] == '-') left = 1;
            ++i;
        }
        while (fmt[i] >= '0' && fmt[i] <= '9') {
            width = width * 10 + (fmt[i] - '0');
            ++i;
        }
        int precision = -1;
        if (fmt[i] == '.') {
            ++i;
            precision = 0;
            while (fmt[i] >= '0' && fmt[i] <= '9') {
                precision = precision * 10 + (fmt[i] - '0');
                ++i;
            }
        }
        int is_long = 0;
        while (fmt[i] == 'l' || fmt[i] == 'h' || fmt[i] == 'I' ||
               fmt[i] == '6' || fmt[i] == '4' || fmt[i] == '3' ||
               fmt[i] == '2') {
            if (fmt[i] == 'l') is_long = 1;
            ++i;
        }
        char conv = fmt[i];
        char tmp[80];
        int tlen = 0;
        unsigned long value = argi < arg_count ? args[argi] : 0;
        if (conv == 's') {
            const char* s = (const char*)value;
            if (!s) s = "(null)";
            while (s[tlen] && tlen < 78 &&
                   (precision < 0 || tlen < precision)) {
                tmp[tlen] = s[tlen];
                ++tlen;
            }
            ++argi;
        } else if (conv == 'c') {
            tmp[tlen++] = (char)value;
            ++argi;
        } else if (conv == 'd' || conv == 'i' || conv == 'u' ||
                   conv == 'x' || conv == 'X' || conv == 'p') {
            unsigned long v = value;
            if (!is_long && conv != 'p') {
                if (conv == 'd' || conv == 'i')
                    v = (unsigned long)(long)(int)value;
                else
                    v = (unsigned int)value;
            }
            int negative = 0;
            if ((conv == 'd' || conv == 'i') && (long)v < 0) {
                negative = 1;
                v = (unsigned long)(-(long)v);
            }
            int base = (conv == 'x' || conv == 'X' || conv == 'p') ? 16 : 10;
            char digits[24];
            int d = 0;
            if (v == 0) digits[d++] = '0';
            while (v > 0) {
                int digit = (int)(v % (unsigned long)base);
                digits[d++] = (char)(digit < 10
                                         ? '0' + digit
                                         : (conv == 'X' ? 'A' : 'a') +
                                               digit - 10);
                v /= (unsigned long)base;
            }
            if (negative) tmp[tlen++] = '-';
            if (conv == 'p') {
                tmp[tlen++] = '0';
                tmp[tlen++] = 'x';
            }
            while (d > 0) tmp[tlen++] = digits[--d];
            ++argi;
        } else if (conv == 'f' || conv == 'g' || conv == 'e') {
            // Floating point is rare in the target programs; print
            // the integer part so the string stays meaningful.
            union { unsigned long u; double d; } cast;
            cast.u = value;
            long whole = (long)cast.d;
            char digits[24];
            int d = 0;
            int negative = whole < 0;
            unsigned long v = negative ? (unsigned long)-whole
                                       : (unsigned long)whole;
            if (v == 0) digits[d++] = '0';
            while (v > 0) {
                digits[d++] = (char)('0' + v % 10);
                v /= 10;
            }
            if (negative) tmp[tlen++] = '-';
            while (d > 0) tmp[tlen++] = digits[--d];
            tmp[tlen++] = '.';
            tmp[tlen++] = '0';
            ++argi;
        } else {
            tmp[tlen++] = '%';
            if (conv) tmp[tlen++] = conv;
        }
        int pad = width - tlen;
        if (pad > 0 && !left) {
            char fill = zero_pad && conv != 's' ? '0' : ' ';
            // Keep the sign in front of zero padding.
            int start = 0;
            if (fill == '0' && tlen > 0 && tmp[0] == '-') {
                if (out + 1 < cap) dst[out++] = '-';
                start = 1;
            }
            for (int k = 0; k < pad && out + 1 < cap; ++k) dst[out++] = fill;
            for (int k = start; k < tlen && out + 1 < cap; ++k)
                dst[out++] = tmp[k];
        } else {
            for (int k = 0; k < tlen && out + 1 < cap; ++k)
                dst[out++] = tmp[k];
            for (int k = 0; k < pad && out + 1 < cap; ++k)
                dst[out++] = ' ';
        }
    }
    if (cap > 0) dst[out < cap ? out : cap - 1] = '\0';
    return out;
}

// Variadic entry points are assembly thunks: they collect the MS
// x64 register + stack arguments into an array and call the SysV
// formatter. At entry rsp % 16 == 8; push rbp makes it 0 and the
// 144-byte frame keeps it 0 for the SysV call.
__asm__(
    ".globl w32_wsprintf_thunk\n"
    "w32_wsprintf_thunk:\n"          // rcx dst, rdx fmt, r8.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov $8192, %esi\n"
    "mov 128(%rsp), %rdx\n"
    "mov %rsp, %rcx\n"
    "mov $16, %r8d\n"
    "call w32_format_into\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_wsprintfw_thunk\n"
    "w32_wsprintfw_thunk:\n"         // rcx dst, rdx fmt(wide), r8..
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov 128(%rsp), %rsi\n"
    "mov %rsp, %rdx\n"
    "mov $16, %ecx\n"
    "call w32_wsprintfw_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_snprintf_thunk\n"
    "w32_snprintf_thunk:\n"          // rcx dst, rdx cap, r8 fmt, r9..
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %r8, 128(%rsp)\n"
    "mov %r9, 0(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 8(%rsp), %r11\n"
    "mov $15, %r10\n"
    "1: mov (%rax), %r8\n"
    "mov %r8, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov %rcx, %rdi\n"
    "mov %edx, %esi\n"
    "mov 128(%rsp), %rdx\n"
    "mov %rsp, %rcx\n"
    "mov $16, %r8d\n"
    "call w32_format_into\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_printf_thunk\n"
    "w32_printf_thunk:\n"            // rcx fmt, rdx.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rcx, 128(%rsp)\n"
    "mov %rdx, 0(%rsp)\n"
    "mov %r8, 8(%rsp)\n"
    "mov %r9, 16(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 24(%rsp), %r11\n"
    "mov $13, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov 128(%rsp), %rdi\n"
    "mov %rsp, %rsi\n"
    "mov $16, %edx\n"
    "call w32_printf_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n"
    ".globl w32_fprintf_thunk\n"
    "w32_fprintf_thunk:\n"           // rcx stream, rdx fmt, r8.. args
    "push %rbp\n"
    "mov %rsp, %rbp\n"
    "push %rdi\n"
    "push %rsi\n"
    "sub $144, %rsp\n"
    "mov %rdx, 128(%rsp)\n"
    "mov %r8, 0(%rsp)\n"
    "mov %r9, 8(%rsp)\n"
    "lea 48(%rbp), %rax\n"
    "lea 16(%rsp), %r11\n"
    "mov $14, %r10\n"
    "1: mov (%rax), %rdx\n"
    "mov %rdx, (%r11)\n"
    "add $8, %rax\n"
    "add $8, %r11\n"
    "dec %r10\n"
    "jnz 1b\n"
    "mov 128(%rsp), %rdi\n"
    "mov %rsp, %rsi\n"
    "mov $16, %edx\n"
    "call w32_printf_impl\n"
    "add $144, %rsp\n"
    "pop %rsi\n"
    "pop %rdi\n"
    "leave\n"
    "ret\n");
extern int w32_wsprintf_thunk(void);
extern int w32_wsprintfw_thunk(void);
extern int w32_snprintf_thunk(void);
extern int w32_printf_thunk(void);
extern int w32_fprintf_thunk(void);
int w32_format_into(char* dst, int cap, const char* fmt,
                    const unsigned long* args, int arg_count);
__attribute__((used)) int w32_wsprintfw_impl(unsigned short* dst,
                              const unsigned short* fmt,
                              const unsigned long* args, int arg_count) {
    char narrow_fmt[512];
    char narrow_out[1024];
    w32_copy_wstr(narrow_fmt, sizeof(narrow_fmt), fmt);
    int len = w32_format_into(narrow_out, sizeof(narrow_out), narrow_fmt,
                              args, arg_count);
    for (int i = 0; i < len; ++i) dst[i] = (unsigned char)narrow_out[i];
    dst[len] = 0;
    return len;
}
__attribute__((used)) int w32_printf_impl(const char* fmt, const unsigned long* args,
                           int arg_count) {
    char buffer[1024];
    int len = w32_format_into(buffer, sizeof(buffer), fmt, args, arg_count);
    print(buffer);
    return len;
}

// CRT surface (msvcrt/ucrtbase subset).
static W32_API void* w32_crt_memcpy(void* dst, const void* src,
                                    unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (unsigned long i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}
static W32_API void* w32_crt_memset(void* dst, int value, unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    for (unsigned long i = 0; i < n; ++i) d[i] = (unsigned char)value;
    return dst;
}
static W32_API void* w32_crt_memmove(void* dst, const void* src,
                                     unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    if (d < s) {
        for (unsigned long i = 0; i < n; ++i) d[i] = s[i];
    } else {
        for (unsigned long i = n; i > 0; --i) d[i - 1] = s[i - 1];
    }
    return dst;
}
static W32_API int w32_crt_memcmp(const void* a, const void* b,
                                  unsigned long n) {
    const unsigned char* x = (const unsigned char*)a;
    const unsigned char* y = (const unsigned char*)b;
    for (unsigned long i = 0; i < n; ++i) {
        if (x[i] != y[i]) return x[i] - y[i];
    }
    return 0;
}
static W32_API unsigned long w32_crt_strlen(const char* s) {
    return (unsigned long)w32_strlen(s);
}
static W32_API char* w32_crt_strcpy(char* dst, const char* src) {
    return w32_lstrcpyA(dst, src);
}
static W32_API char* w32_crt_strncpy(char* dst, const char* src,
                                     unsigned long n) {
    unsigned long i = 0;
    while (i < n && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    while (i < n) dst[i++] = '\0';
    return dst;
}
static W32_API char* w32_crt_strcat(char* dst, const char* src) {
    return w32_lstrcatA(dst, src);
}
static W32_API int w32_crt_strcmp(const char* a, const char* b) {
    return w32_lstrcmpA(a, b);
}
static W32_API int w32_crt_strncmp(const char* a, const char* b,
                                   unsigned long n) {
    for (unsigned long i = 0; i < n; ++i) {
        if (a[i] != b[i]) return (unsigned char)a[i] - (unsigned char)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static W32_API char* w32_crt_strchr(const char* s, int ch) {
    for (int i = 0;; ++i) {
        if (s[i] == (char)ch) return (char*)s + i;
        if (!s[i]) return (char*)0;
    }
}
static W32_API char* w32_crt_strrchr(const char* s, int ch) {
    const char* found = (const char*)0;
    for (int i = 0;; ++i) {
        if (s[i] == (char)ch) found = s + i;
        if (!s[i]) break;
    }
    return (char*)found;
}
static W32_API void* w32_crt_malloc(unsigned long size) {
    return w32_alloc((int)size, 0);
}
static W32_API void* w32_crt_calloc(unsigned long count, unsigned long size) {
    return w32_alloc((int)(count * size), 1);
}
static W32_API void* w32_crt_realloc(void* ptr, unsigned long size) {
    if (!ptr) return w32_alloc((int)size, 0);
    void* next = w32_alloc((int)size, 0);
    if (!next) return (void*)0;
    int old_size = w32_alloc_size(ptr);
    int copy = old_size < (int)size ? old_size : (int)size;
    unsigned char* dst = (unsigned char*)next;
    unsigned char* src = (unsigned char*)ptr;
    for (int i = 0; i < copy; ++i) dst[i] = src[i];
    return next;
}
static W32_API void w32_crt_free(void* ptr) { (void)ptr; }
static W32_API int w32_crt_atoi(const char* s) {
    int sign = 1, value = 0, i = 0;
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
static W32_API void w32_crt_exit(int code) { w32_ExitProcess((w32_u32)code); }
static W32_API void w32_crt_abort(void) { w32_ExitProcess(3); }
static W32_API int w32_crt_abs(int value) { return value < 0 ? -value : value; }
static W32_API int w32_crt_isdigit(int ch) { return ch >= '0' && ch <= '9'; }
static W32_API int w32_crt_isalpha(int ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}
static W32_API int w32_crt_isspace(int ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}
static W32_API int w32_crt_toupper(int ch) {
    return ch >= 'a' && ch <= 'z' ? ch - 'a' + 'A' : ch;
}
static W32_API int w32_crt_tolower(int ch) {
    return ch >= 'A' && ch <= 'Z' ? ch - 'A' + 'a' : ch;
}
