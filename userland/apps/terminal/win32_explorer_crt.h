#pragma once
// Win32 runtime: CRT private / msvcp_win / ntdll surface a shell
// program (Explorer class) imports, measured from the real
// explorer.exe import table. Included after win32_notepad.h (so
// win32_crt.h, win32_misc.h and the explorer kernel/user headers
// are already in), before win32_symbols.h.
//
// Model, same as the rest of the runtime: one thread, bump heap
// freed at exit, "C" locale with UTF-8/ASCII semantics, Windows
// 7 SP1 version answers. Nothing returns a fake success: C++
// exception throwers and exception_ptr rethrow end the program
// through the existing ExitProcess path (SEH unwinding is not
// implemented), thread creation fails honestly, and the wide
// stream/locale classes are a minimal object model (registry of
// ios state, streambuf get/put areas at the MSVC offsets) rather
// than a full STL ABI. Virtual-base ios state is keyed by the
// basic_ios subobject address the most-derived constructor passes
// to the basic_ios constructor, which is the address ios_base /
// basic_ios methods later receive.

static int w32_ecrt_error_mode;
static w32_u64 w32_ecrt_locale_id_counter;
static unsigned long long w32_msvcp_collate_w_id;
static unsigned long long w32_msvcp_ctype_w_id;
static unsigned long long w32_msvcp_time_get_w_id;
static int w32_ecrt_lockit_depth[8];
static int w32_ecrt_streambuf_lock_depth;
static w32_i64 w32_ecrt_xtime_base_ticks;
static long w32_ecrt_xtime_base_ms;
static int w32_ecrt_xtime_ready;
static void* w32_ecrt_cnd_exit_list[16][2];
static int w32_ecrt_cnd_exit_count;

struct W32EcrtIos {
    void* self;
    void* rdbuf;
    void* tie;
    int state;
    int flags;
    w32_i64 width;
    w32_i64 precision;
    unsigned short fill;
    int claimed;
};
#define W32_ECRT_MAX_IOS 32
static struct W32EcrtIos w32_ecrt_ios[W32_ECRT_MAX_IOS];
struct W32EcrtLocinfo {
    void* self;
    char name[64];
};
#define W32_ECRT_MAX_LOCINFO 16
static struct W32EcrtLocinfo w32_ecrt_locinfo[W32_ECRT_MAX_LOCINFO];
static unsigned char w32_ecrt_locimp[512];
static void* w32_ecrt_locimp_facets[64];

static void w32_explorer_crt_reset(void) {
    w32_ecrt_error_mode = 0;
    w32_ecrt_locale_id_counter = 16;
    w32_msvcp_collate_w_id = 1;
    w32_msvcp_ctype_w_id = 2;
    w32_msvcp_time_get_w_id = 5;
    for (int i = 0; i < 8; ++i) w32_ecrt_lockit_depth[i] = 0;
    w32_ecrt_streambuf_lock_depth = 0;
    w32_ecrt_xtime_ready = 0;
    w32_ecrt_cnd_exit_count = 0;
    for (int i = 0; i < W32_ECRT_MAX_IOS; ++i) w32_ecrt_ios[i].self = 0;
    for (int i = 0; i < W32_ECRT_MAX_LOCINFO; ++i)
        w32_ecrt_locinfo[i].self = 0;
    for (int i = 0; i < 512; ++i) w32_ecrt_locimp[i] = 0;
    for (int i = 0; i < 64; ++i) w32_ecrt_locimp_facets[i] = 0;
    // _Locimp head: reference count, facet vector, facet count.
    // use_facet-style inline code reads the facet vector through
    // the locale object, so keep those three slots truthful.
    *(unsigned long long*)(w32_ecrt_locimp + 0) = 1;
    *(void**)(w32_ecrt_locimp + 8) = w32_ecrt_locimp_facets;
    *(unsigned long long*)(w32_ecrt_locimp + 16) = 64;
}

// Lazy guard so locale answers are sane even if the reset hook
// has not been wired into the loader yet.
static void w32_ecrt_ensure_locimp(void) {
    if (*(void**)(w32_ecrt_locimp + 8) != w32_ecrt_locimp_facets)
        w32_explorer_crt_reset();
}

// ---- shared helpers -------------------------------------------------
static void w32_ecrt_set_errno(int value) { w32_crt_errno_cell = value; }
static int w32_ecrt_is_space(int ch) {
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\v' ||
           ch == '\f' || ch == '\r' || ch == 0x3000;
}
static int w32_ecrt_is_digit(int ch) { return ch >= '0' && ch <= '9'; }
static int w32_ecrt_is_alpha(int ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
           ch >= 0x80;
}
static int w32_ecrt_lower(int ch) {
    if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 'a';
    if (ch >= 0xC0 && ch <= 0xDE && ch != 0xD7) return ch + 0x20;
    return ch;
}
static int w32_ecrt_upper(int ch) {
    if (ch >= 'a' && ch <= 'z') return ch - 'a' + 'A';
    if (ch >= 0xE0 && ch <= 0xFE && ch != 0xF7) return ch - 0x20;
    return ch;
}
static unsigned long w32_ecrt_wcslen(const unsigned short* s) {
    unsigned long n = 0;
    if (s)
        while (s[n]) ++n;
    return n;
}
static void w32_ecrt_memcpy(void* dst, const void* src,
                            unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (unsigned long i = 0; i < n; ++i) d[i] = s[i];
}
static void w32_ecrt_memset(void* dst, int value, unsigned long n) {
    unsigned char* d = (unsigned char*)dst;
    for (unsigned long i = 0; i < n; ++i) d[i] = (unsigned char)value;
}
static void w32_ecrt_terminate(const char* what) {
    print("win32: ");
    print(what);
    print("; SEH unwinding is not implemented, ending the program\n");
    w32_ExitProcess(3);
}

// ---- math (no libm in the freestanding runtime) ---------------------
static int w32_ecrt_double_class(double x, unsigned long long* bits) {
    union {
        double d;
        unsigned long long u;
    } cast;
    cast.d = x;
    if (bits) *bits = cast.u;
    unsigned long long exp = (cast.u >> 52) & 0x7FF;
    if (exp == 0x7FF) return (cast.u & 0xFFFFFFFFFFFFFULL) ? 2 : 1;
    return 0; // finite (or zero/subnormal)
}
static double w32_ecrt_make_double(unsigned long long bits) {
    union {
        double d;
        unsigned long long u;
    } cast;
    cast.u = bits;
    return cast.d;
}
static W32_API double w32_crt_o_sqrt(double x) {
    if (x < 0) {
        w32_ecrt_set_errno(33); // EDOM
        return w32_ecrt_make_double(0x7FF8000000000000ULL);
    }
    double result;
    // sqrtsd directly: __builtin_sqrt can become a libm call,
    // and there is no libm in the freestanding runtime.
    __asm__ volatile("sqrtsd %1, %0" : "=x"(result) : "x"(x));
    return result;
}
static W32_API double w32_crt_o_floor(double x) {
    if (w32_ecrt_double_class(x, 0)) return x;
    if (x >= 4503599627370496.0 || x <= -4503599627370496.0) return x;
    w32_i64 whole = (w32_i64)x;
    double result = (double)whole;
    if (result > x) result -= 1.0;
    return result;
}
static W32_API double w32_crt_o_ceil(double x) {
    if (w32_ecrt_double_class(x, 0)) return x;
    if (x >= 4503599627370496.0 || x <= -4503599627370496.0) return x;
    w32_i64 whole = (w32_i64)x;
    double result = (double)whole;
    if (result < x) result += 1.0;
    return result;
}
static W32_API float w32_crt_o_roundf(float x) {
    double d = (double)x;
    if (w32_ecrt_double_class(d, 0)) return x;
    double floored = w32_crt_o_floor(d);
    double frac = d - floored;
    double result = frac >= 0.5 ? floored + 1.0 : floored;
    if (d < 0 && frac == 0.5) result = floored; // away from zero
    return (float)result;
}
static W32_API float w32_crt_floorf(float x) {
    return (float)w32_crt_o_floor((double)x);
}
static W32_API float w32_crt_ceilf(float x) {
    return (float)w32_crt_o_ceil((double)x);
}
// ln/exp by range reduction + series; enough for pow() callers
// (scaling factors), integer exponents take the exact path.
static double w32_ecrt_ln(double x) {
    unsigned long long bits;
    w32_ecrt_double_class(x, &bits);
    int exp = (int)((bits >> 52) & 0x7FF) - 1023;
    double m = w32_ecrt_make_double((bits & 0x800FFFFFFFFFFFFFULL) |
                                    (1023ULL << 52));
    // m in [1,2); fold to [sqrt(1/2), sqrt(2)) for the series.
    if (m > 1.4142135623730951) {
        m *= 0.5;
        ++exp;
    }
    double t = (m - 1.0) / (m + 1.0);
    double t2 = t * t;
    double sum = 0.0, term = t;
    for (int i = 1; i < 40; i += 2) {
        sum += term / (double)i;
        term *= t2;
    }
    return 2.0 * sum + (double)exp * 0.6931471805599453;
}
static double w32_ecrt_exp(double x) {
    if (x > 709.782712893384) return w32_ecrt_make_double(
        0x7FF0000000000000ULL);
    if (x < -745.1332191019411) return 0.0;
    double k = w32_crt_o_floor(x / 0.6931471805599453 + 0.5);
    double r = x - k * 0.6931471805599453;
    double sum = 1.0, term = 1.0;
    for (int i = 1; i < 25; ++i) {
        term *= r / (double)i;
        sum += term;
    }
    int ki = (int)k;
    double scale = w32_ecrt_make_double(
        (unsigned long long)(ki + 1023) << 52);
    return sum * scale;
}
static W32_API double w32_crt_o_pow(double base, double exponent) {
    if (exponent == 0.0) return 1.0;
    if (base == 1.0) return 1.0;
    int base_class = w32_ecrt_double_class(base, 0);
    int exp_class = w32_ecrt_double_class(exponent, 0);
    if (base_class == 2 || exp_class == 2)
        return w32_ecrt_make_double(0x7FF8000000000000ULL);
    // Exact integer-exponent path (also covers negative bases).
    if (exponent == w32_crt_o_floor(exponent) &&
        exponent >= -100000.0 && exponent <= 100000.0) {
        long long n = (long long)exponent;
        if (base == 0.0) {
            if (n < 0) {
                w32_ecrt_set_errno(33);
                return w32_ecrt_make_double(0x7FF0000000000000ULL);
            }
            return 0.0;
        }
        unsigned long long count =
            n < 0 ? (unsigned long long)(-n) : (unsigned long long)n;
        double result = 1.0, factor = base;
        while (count) {
            if (count & 1) result *= factor;
            factor *= factor;
            count >>= 1;
        }
        return n < 0 ? 1.0 / result : result;
    }
    if (base < 0.0) {
        w32_ecrt_set_errno(33); // EDOM
        return w32_ecrt_make_double(0x7FF8000000000000ULL);
    }
    if (base == 0.0) {
        if (exponent < 0) {
            w32_ecrt_set_errno(33);
            return w32_ecrt_make_double(0x7FF0000000000000ULL);
        }
        return 0.0;
    }
    double result = w32_ecrt_exp(exponent * w32_ecrt_ln(base));
    if (w32_ecrt_double_class(result, 0) == 1)
        w32_ecrt_set_errno(34); // ERANGE
    return result;
}

// ---- CRT private (_o_*) and crt-string/runtime/time -----------------
static W32_API int w32_crt_o_iswspace(int ch) {
    return w32_ecrt_is_space(ch);
}
static W32_API int w32_crt_iswalpha(int ch) {
    return w32_ecrt_is_alpha(ch);
}
static W32_API int w32_crt_o_iswalnum(int ch) {
    return w32_ecrt_is_alpha(ch) || w32_ecrt_is_digit(ch);
}
static W32_API int w32_crt_o_towlower(int ch) {
    return w32_ecrt_lower(ch);
}
static W32_API int w32_crt_o__set_errno(int value) {
    w32_ecrt_set_errno(value);
    return 0;
}
static W32_API int w32_crt_o__get_errno(int* out) {
    if (!out) return 22; // EINVAL
    *out = w32_crt_errno_cell;
    return 0;
}
static W32_API int w32_crt_set_error_mode(int mode) {
    int old = w32_ecrt_error_mode;
    w32_ecrt_error_mode = mode;
    return old;
}
static W32_API unsigned int w32_crt_o____lc_codepage_func(void) {
    return 65001; // UTF-8, matching GetACP
}
static W32_API void w32_crt_o__invalid_parameter_noinfo_noreturn(void) {
    print("win32: invalid CRT parameter; ending the program\n");
    w32_ExitProcess(3);
}
static W32_API void w32_crt_std_terminate(void) {
    unsigned long caller =
        (unsigned long)__builtin_return_address(0);
    unsigned long base = (unsigned long)w32_image_base;
    print("win32: std::terminate called caller_rva=0x");
    unsigned long rva = caller >= base ? caller - base : caller;
    for (int shift = 28; shift >= 0; shift -= 4) {
        char digit[2] = {"0123456789abcdef"[(rva >> shift) & 15], 0};
        print(digit);
    }
    print("; ending the program\n");
    w32_ExitProcess(3);
}
// __CxxFrameHandler4 lives in win32_seh.h.
static W32_API unsigned short* w32_crt_wcsstr(
    const unsigned short* haystack, const unsigned short* needle) {
    if (!haystack || !needle) return (unsigned short*)0;
    if (!needle[0]) return (unsigned short*)haystack;
    for (int i = 0; haystack[i]; ++i) {
        int j = 0;
        while (needle[j] && haystack[i + j] == needle[j]) ++j;
        if (!needle[j]) return (unsigned short*)(haystack + i);
    }
    return (unsigned short*)0;
}
static W32_API int w32_crt_o__wcsnicmp(const unsigned short* a,
                                       const unsigned short* b,
                                       unsigned long count) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    for (unsigned long i = 0; i < count; ++i) {
        int ca = w32_ecrt_lower(a[i]);
        int cb = w32_ecrt_lower(b[i]);
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
    return 0;
}
static W32_API int w32_crt_wcsncmp(const unsigned short* a,
                                   const unsigned short* b,
                                   unsigned long count) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    for (unsigned long i = 0; i < count; ++i) {
        if (a[i] != b[i]) return (int)a[i] - (int)b[i];
        if (!a[i]) return 0;
    }
    return 0;
}
static W32_API unsigned short* w32_crt_wcsncpy(unsigned short* dst,
                                               const unsigned short* src,
                                               unsigned long count) {
    if (!dst || !src) return dst;
    unsigned long i = 0;
    while (i < count && src[i]) {
        dst[i] = src[i];
        ++i;
    }
    while (i < count) dst[i++] = 0;
    return dst;
}
static W32_API unsigned short* w32_crt_wcsrev(unsigned short* s) {
    if (!s) return s;
    unsigned long len = w32_ecrt_wcslen(s);
    for (unsigned long i = 0; i < len / 2; ++i) {
        unsigned short tmp = s[i];
        s[i] = s[len - 1 - i];
        s[len - 1 - i] = tmp;
    }
    return s;
}
static W32_API unsigned long w32_crt_wcscspn(const unsigned short* s,
                                             const unsigned short* reject) {
    if (!s) return 0;
    unsigned long i = 0;
    while (s[i]) {
        int hit = 0;
        if (reject)
            for (int j = 0; reject[j]; ++j)
                if (s[i] == reject[j]) hit = 1;
        if (hit) break;
        ++i;
    }
    return i;
}
static int w32_ecrt_wide_in_set(unsigned short ch,
                                const unsigned short* set) {
    if (!set) return 0;
    for (int i = 0; set[i]; ++i)
        if (set[i] == ch) return 1;
    return 0;
}
static W32_API unsigned short* w32_ntdll_wcschr(const unsigned short* s,
                                                int ch) {
    if (!s) return (unsigned short*)0;
    for (int i = 0;; ++i) {
        if (s[i] == (unsigned short)ch) return (unsigned short*)(s + i);
        if (!s[i]) return (unsigned short*)0;
    }
}
static W32_API unsigned short* w32_ntdll_wcsrchr(const unsigned short* s,
                                                 int ch) {
    if (!s) return (unsigned short*)0;
    const unsigned short* found = (const unsigned short*)0;
    for (int i = 0;; ++i) {
        if (s[i] == (unsigned short)ch) found = s + i;
        if (!s[i]) break;
    }
    return (unsigned short*)found;
}
static W32_API unsigned long w32_ntdll_wcsspn(const unsigned short* s,
                                              const unsigned short* accept) {
    if (!s) return 0;
    unsigned long i = 0;
    while (s[i] && w32_ecrt_wide_in_set(s[i], accept)) ++i;
    return i;
}
// Secure string functions: errno_t return, destination cleared on
// a range error, matching the CRT contract callers check.
static W32_API int w32_crt_o_wcscpy_s(unsigned short* dst,
                                      unsigned long dst_size,
                                      const unsigned short* src) {
    if (!dst || dst_size == 0 || !src) return 22;
    unsigned long len = w32_ecrt_wcslen(src);
    if (len + 1 > dst_size) {
        dst[0] = 0;
        return 34; // ERANGE
    }
    for (unsigned long i = 0; i <= len; ++i) dst[i] = src[i];
    return 0;
}
static W32_API int w32_crt_o_wcscat_s(unsigned short* dst,
                                      unsigned long dst_size,
                                      const unsigned short* src) {
    if (!dst || dst_size == 0 || !src) return 22;
    unsigned long have = 0;
    while (have < dst_size && dst[have]) ++have;
    if (have == dst_size) return 22; // not terminated
    unsigned long len = w32_ecrt_wcslen(src);
    if (have + len + 1 > dst_size) {
        dst[0] = 0;
        return 34;
    }
    for (unsigned long i = 0; i <= len; ++i) dst[have + i] = src[i];
    return 0;
}
static W32_API int w32_crt_o_wcsncpy_s(unsigned short* dst,
                                       unsigned long dst_size,
                                       const unsigned short* src,
                                       unsigned long count) {
    if (!dst || dst_size == 0 || !src) return 22;
    unsigned long len = w32_ecrt_wcslen(src);
    unsigned long copy = len < count ? len : count;
    if (copy + 1 > dst_size) {
        if (count == (unsigned long)-1) { // _TRUNCATE
            for (unsigned long i = 0; i + 1 < dst_size; ++i)
                dst[i] = src[i];
            dst[dst_size - 1] = 0;
            return 80; // STRUNCATE
        }
        dst[0] = 0;
        return 34;
    }
    for (unsigned long i = 0; i < copy; ++i) dst[i] = src[i];
    dst[copy] = 0;
    return 0;
}
static W32_API int w32_crt_o_memcpy_s(void* dst, unsigned long dst_size,
                                      const void* src,
                                      unsigned long count) {
    if (!dst || (!src && count)) return 22;
    if (count > dst_size) {
        w32_ecrt_memset(dst, 0, dst_size);
        return 34;
    }
    w32_ecrt_memcpy(dst, src, count);
    return 0;
}
static W32_API int w32_crt_o_mbstowcs_s(unsigned long* converted,
                                        unsigned short* dst,
                                        unsigned long dst_size,
                                        const char* src,
                                        unsigned long count) {
    if (!src) return 22;
    if (!dst && dst_size) return 22;
    // Convert the first `count` source bytes (or all of src).
    char narrow[1024];
    unsigned long take = 0;
    while (src[take] && take < count && take + 1 < sizeof(narrow)) {
        narrow[take] = src[take];
        ++take;
    }
    narrow[take] = '\0';
    int needed = w32_copy_to_wstr((unsigned short*)0, 0, narrow);
    if (converted) *converted = (unsigned long)needed + 1;
    if (!dst) return 0;
    if ((unsigned long)needed + 1 > dst_size) {
        if (count == (unsigned long)-1 && dst_size) {
            w32_copy_to_wstr(dst, (int)dst_size, narrow);
            if (converted) *converted = dst_size;
            return 80; // STRUNCATE
        }
        dst[0] = 0;
        return 34;
    }
    w32_copy_to_wstr(dst, (int)dst_size, narrow);
    return 0;
}
static W32_API int w32_crt_o__itow_s(int value, unsigned short* buffer,
                                     unsigned long size, int radix) {
    if (!buffer || size == 0) return 22;
    if (radix < 2 || radix > 36) {
        buffer[0] = 0;
        return 22;
    }
    char digits[40];
    int count = 0;
    unsigned int magnitude =
        value < 0 ? (unsigned int)(-(value + 1)) + 1u : (unsigned int)value;
    if (magnitude == 0) digits[count++] = '0';
    while (magnitude) {
        unsigned int digit = magnitude % (unsigned int)radix;
        digits[count++] =
            (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
        magnitude /= (unsigned int)radix;
    }
    int negative = value < 0 && radix == 10;
    if ((unsigned long)(count + negative + 1) > size) {
        buffer[0] = 0;
        return 34;
    }
    int out = 0;
    if (negative) buffer[out++] = '-';
    while (count > 0) buffer[out++] = (unsigned short)digits[--count];
    buffer[out] = 0;
    return 0;
}
static long long w32_ecrt_wcstoll(const unsigned short* s,
                                  unsigned short** end, int base,
                                  long long low, long long high) {
    if (!s) {
        if (end) *end = (unsigned short*)s;
        return 0;
    }
    int i = 0;
    while (w32_ecrt_is_space(s[i])) ++i;
    int negative = 0;
    if (s[i] == '-' || s[i] == '+') {
        negative = s[i] == '-';
        ++i;
    }
    if ((base == 0 || base == 16) && s[i] == '0' &&
        (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        base = 16;
        i += 2;
    } else if (base == 0) {
        base = s[i] == '0' ? 8 : 10;
    }
    unsigned long long limit =
        negative ? (unsigned long long)(-(low + 1)) + 1u
                 : (unsigned long long)high;
    unsigned long long value = 0;
    int any = 0, overflow = 0;
    for (;; ++i) {
        int ch = s[i];
        int digit;
        if (ch >= '0' && ch <= '9')
            digit = ch - '0';
        else if (ch >= 'a' && ch <= 'z')
            digit = ch - 'a' + 10;
        else if (ch >= 'A' && ch <= 'Z')
            digit = ch - 'A' + 10;
        else
            break;
        if (digit >= base) break;
        any = 1;
        if (value > (limit - (unsigned long long)digit) /
                        (unsigned long long)base)
            overflow = 1;
        else
            value = value * (unsigned long long)base +
                    (unsigned long long)digit;
    }
    if (end) *end = (unsigned short*)(s + (any ? i : 0));
    if (!any) return 0;
    if (overflow) {
        w32_ecrt_set_errno(34); // ERANGE
        return negative ? low : high;
    }
    return negative ? -(long long)value : (long long)value;
}
static W32_API long long w32_crt_o_wcstol(const unsigned short* s,
                                          unsigned short** end,
                                          int base) {
    return w32_ecrt_wcstoll(s, end, base, -2147483648LL, 2147483647LL);
}
static W32_API int w32_crt_o__wtoi(const unsigned short* s) {
    return (int)w32_ecrt_wcstoll(s, (unsigned short**)0, 10,
                                 -2147483648LL, 2147483647LL);
}
typedef int (*W32EcrtCompare)(const void*, const void*)
    __attribute__((ms_abi));
static W32_API void* w32_crt_o_bsearch(const void* key, const void* base,
                                       unsigned long count,
                                       unsigned long size,
                                       W32EcrtCompare compare) {
    if (!key || !base || !compare || size == 0) return (void*)0;
    unsigned long low = 0, high = count;
    const unsigned char* items = (const unsigned char*)base;
    while (low < high) {
        unsigned long mid = low + (high - low) / 2;
        int order = compare(key, items + mid * size);
        if (order == 0) return (void*)(items + mid * size);
        if (order < 0)
            high = mid;
        else
            low = mid + 1;
    }
    return (void*)0;
}
static W32_API void* w32_crt_o_realloc(void* ptr, unsigned long size) {
    if (size == 0) return (void*)0; // bump heap: freed at exit
    if (!ptr) return w32_alloc((int)size, 0);
    void* next = w32_alloc((int)size, 0);
    if (!next) {
        w32_ecrt_set_errno(12); // ENOMEM
        return (void*)0;
    }
    int old_size = w32_alloc_size(ptr);
    unsigned long copy =
        (unsigned long)old_size < size ? (unsigned long)old_size : size;
    w32_ecrt_memcpy(next, ptr, copy);
    return next;
}
static W32_API void* w32_crt_o__recalloc(void* ptr, unsigned long count,
                                         unsigned long size) {
    if (size && count > (unsigned long)-1 / size) {
        w32_ecrt_set_errno(12);
        return (void*)0;
    }
    unsigned long total = count * size;
    if (!ptr) return w32_alloc((int)total, 1);
    int old_size = w32_alloc_size(ptr);
    void* next = w32_crt_o_realloc(ptr, total);
    if (next && total > (unsigned long)old_size)
        w32_ecrt_memset((unsigned char*)next + old_size, 0,
                        total - (unsigned long)old_size);
    return next;
}
static W32_API unsigned long w32_crt_o__beginthreadex(
    void* security, unsigned int stack_size, void* start, void* arg,
    unsigned int flags, unsigned int* thread_id) {
    (void)security;
    (void)stack_size;
    (void)start;
    (void)arg;
    (void)flags;
    // Single-threaded runtime, same honest failure as CreateThread:
    // starting the routine inline could block the message loop.
    if (thread_id) *thread_id = 0;
    w32_ecrt_set_errno(11); // EAGAIN
    w32_last_error = 8;     // ERROR_NOT_ENOUGH_MEMORY
    return 0;
}

// Time: the runtime has no timezone database and GetSystemTime /
// GetLocalTime already answer the same wall clock, so local time
// and UTC coincide here. Civil-date conversion is exact.
struct W32EcrtTm {
    int sec, min, hour, mday, mon, year, wday, yday, isdst;
};
static long long w32_ecrt_days_from_civil(long long y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    int yoe = (int)(y - era * 400);
    int mp = (m + 9) % 12;
    int doy = (153 * mp + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static void w32_ecrt_civil_from_days(long long z, int* year, int* month,
                                     int* day) {
    z += 719468;
    long long era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = (int)(z - era * 146097);
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long long y = yoe + era * 400;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    int d = doy - (153 * mp + 2) / 5 + 1;
    int m = mp < 10 ? mp + 3 : mp - 9;
    *year = (int)(y + (m <= 2));
    *month = m;
    *day = d;
}
static int w32_ecrt_is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
}
static void w32_ecrt_tm_from_epoch(long long epoch,
                                   struct W32EcrtTm* out) {
    long long days = epoch / 86400;
    long long secs = epoch % 86400;
    if (secs < 0) {
        secs += 86400;
        --days;
    }
    int year, month, day;
    w32_ecrt_civil_from_days(days, &year, &month, &day);
    out->year = year - 1900;
    out->mon = month - 1;
    out->mday = day;
    out->hour = (int)(secs / 3600);
    out->min = (int)((secs % 3600) / 60);
    out->sec = (int)(secs % 60);
    long long wday = (days + 4) % 7; // 1970-01-01 was Thursday
    out->wday = (int)(wday < 0 ? wday + 7 : wday);
    out->yday = (int)(days - w32_ecrt_days_from_civil(year, 1, 1));
    out->isdst = 0;
}
static long long w32_ecrt_wall_epoch(void) {
    struct sagami_system_info info;
    w32_ecrt_memset(&info, 0, sizeof(info));
    sagami_system_info(&info);
    if (info.year < 1970 || info.month < 1 || info.month > 12 ||
        info.day < 1 || info.day > 31)
        return 1767225600LL; // fixed fallback, as elsewhere
    return w32_ecrt_days_from_civil(info.year, info.month, info.day) *
               86400 +
           info.hour * 3600 + info.minute * 60 + info.second;
}
static W32_API long long w32_crt_time64(long long* out) {
    long long now = w32_ecrt_wall_epoch();
    if (out) *out = now;
    return now;
}
static W32_API struct W32EcrtTm* w32_crt_o__localtime64(
    const long long* value) {
    static struct W32EcrtTm storage;
    if (!value) {
        w32_ecrt_set_errno(22);
        return (struct W32EcrtTm*)0;
    }
    w32_ecrt_tm_from_epoch(*value, &storage);
    return &storage;
}
static W32_API long long w32_crt_o__mktime64(struct W32EcrtTm* tm) {
    if (!tm) return -1;
    // Normalise through the epoch so out-of-range fields wrap the
    // way mktime specifies, then write the broken-down form back.
    long long days = w32_ecrt_days_from_civil(tm->year + 1900, 1, 1);
    static const int month_days[12] = {31, 28, 31, 30, 31, 30,
                                       31, 31, 30, 31, 30, 31};
    int year = tm->year + 1900;
    int mon = tm->mon;
    while (mon < 0) {
        mon += 12;
        --year;
    }
    while (mon > 11) {
        mon -= 12;
        ++year;
    }
    days = w32_ecrt_days_from_civil(year, 1, 1);
    for (int m = 0; m < mon; ++m) {
        days += month_days[m];
        if (m == 1 && w32_ecrt_is_leap(year)) days += 1;
    }
    days += tm->mday - 1;
    long long epoch = days * 86400 + (long long)tm->hour * 3600 +
                      (long long)tm->min * 60 + tm->sec;
    w32_ecrt_tm_from_epoch(epoch, tm);
    return epoch;
}
static W32_API double w32_crt_o__difftime64(long long a, long long b) {
    return (double)(a - b);
}

// __stdio_common_*_s: options/locale ignored (C locale), the
// va_list is the caller's argument-slot array on x64.
static W32_API int w32_crt_o___stdio_common_vswprintf_s(
    w32_u64 options, unsigned short* buffer, unsigned long size,
    unsigned long count, const unsigned short* format, void* locale,
    const unsigned long* args) {
    (void)options;
    (void)locale;
    if (!buffer || size == 0 || !format) return -1;
    static unsigned short scratch[1024];
    int written = w32_wsprintfw_impl(scratch, format, args, 16);
    unsigned long limit = size - 1;
    if (count != (unsigned long)-1 && count < limit) limit = count;
    if ((unsigned long)written > limit) {
        unsigned long copy = limit;
        for (unsigned long i = 0; i < copy; ++i) buffer[i] = scratch[i];
        buffer[copy] = 0;
        return count == (unsigned long)-1 ? (int)copy : -1;
    }
    for (int i = 0; i <= written; ++i) buffer[i] = scratch[i];
    return written;
}
static W32_API int w32_crt_o___stdio_common_vsnwprintf_s(
    w32_u64 options, unsigned short* buffer, unsigned long size,
    unsigned long count, const unsigned short* format, void* locale,
    const unsigned long* args) {
    return w32_crt_o___stdio_common_vswprintf_s(
        options, buffer, size, count, format, locale, args);
}
// Legacy msvcrt _vsnwprintf: like vsnwprintf but the buffer is
// not guaranteed NUL-terminated on truncation in old CRTs;
// terminate anyway and return the written count or -1.
static W32_API int w32_crt__vsnwprintf(unsigned short* buffer,
                                       unsigned long count,
                                       const unsigned short* format,
                                       const unsigned long* args) {
    if (!buffer || count == 0 || !format) return -1;
    static unsigned short scratch[1024];
    int written = w32_wsprintfw_impl(scratch, format, args, 16);
    unsigned long copy = (unsigned long)written;
    int truncated = 0;
    if (copy >= count) {
        copy = count - 1;
        truncated = 1;
    }
    for (unsigned long i = 0; i < copy; ++i) buffer[i] = scratch[i];
    buffer[copy] = 0;
    return truncated ? -1 : written;
}
static W32_API int w32_crt_o___stdio_common_vsnprintf_s(
    w32_u64 options, char* buffer, unsigned long size,
    unsigned long count, const char* format, void* locale,
    const unsigned long* args) {
    (void)options;
    (void)locale;
    if (!buffer || size == 0 || !format) return -1;
    static char scratch[1024];
    int written = w32_format_into(scratch, sizeof(scratch), format,
                                  args, 16);
    unsigned long limit = size - 1;
    if (count != (unsigned long)-1 && count < limit) limit = count;
    if ((unsigned long)written > limit) {
        unsigned long copy = limit;
        for (unsigned long i = 0; i < copy; ++i) buffer[i] = scratch[i];
        buffer[copy] = 0;
        return count == (unsigned long)-1 ? (int)copy : -1;
    }
    for (int i = 0; i <= written; ++i) buffer[i] = scratch[i];
    return written;
}
// Wide scanf subset: %d %i %u %x %o %s %c %f %lf, field width and
// assignment suppression. Unsupported conversions stop the scan
// and report what was assigned so far instead of guessing.
static W32_API int w32_crt_o___stdio_common_vswscanf(
    w32_u64 options, const unsigned short* buffer,
    unsigned long buffer_count, const unsigned short* format,
    void* locale, const unsigned long* args) {
    (void)options;
    (void)buffer_count;
    (void)locale;
    if (!buffer || !format) return -1;
    int assigned = 0, argi = 0;
    int at = 0;
    for (int f = 0; format[f]; ++f) {
        if (w32_ecrt_is_space(format[f])) {
            while (w32_ecrt_is_space(buffer[at])) ++at;
            continue;
        }
        if (format[f] != '%') {
            if (buffer[at] != format[f])
                return assigned ? assigned : -1;
            ++at;
            continue;
        }
        ++f;
        if (format[f] == '%') {
            while (w32_ecrt_is_space(buffer[at])) ++at;
            if (buffer[at] != '%') return assigned ? assigned : -1;
            ++at;
            continue;
        }
        int suppress = 0;
        if (format[f] == '*') {
            suppress = 1;
            ++f;
        }
        int width = 0;
        while (w32_ecrt_is_digit(format[f])) {
            width = width * 10 + (format[f] - '0');
            ++f;
        }
        int is_long = 0, is_llong = 0;
        while (format[f] == 'l' || format[f] == 'h' ||
               format[f] == 'I' || format[f] == '6' ||
               format[f] == '4' || format[f] == '3' ||
               format[f] == '2') {
            if (format[f] == 'l') {
                if (is_long) is_llong = 1;
                is_long = 1;
            }
            ++f;
        }
        int conv = format[f];
        void* target = suppress ? (void*)0 : (void*)args[argi];
        if (!suppress) ++argi;
        if (conv == 'c') {
            int take = width ? width : 1;
            for (int i = 0; i < take; ++i) {
                if (!buffer[at]) return assigned ? assigned : -1;
                if (target)
                    ((unsigned short*)target)[i] = buffer[at];
                ++at;
            }
            if (!suppress) ++assigned;
            continue;
        }
        while (w32_ecrt_is_space(buffer[at])) ++at;
        if (!buffer[at]) return assigned ? assigned : -1;
        if (conv == 's') {
            int out = 0;
            while (buffer[at] && !w32_ecrt_is_space(buffer[at]) &&
                   (!width || out < width)) {
                if (target)
                    ((unsigned short*)target)[out] = buffer[at];
                ++out;
                ++at;
            }
            if (!out) return assigned ? assigned : -1;
            if (target) ((unsigned short*)target)[out] = 0;
            if (!suppress) ++assigned;
        } else if (conv == 'd' || conv == 'i' || conv == 'u' ||
                   conv == 'x' || conv == 'X' || conv == 'o') {
            int base = conv == 'x' || conv == 'X' ? 16
                       : conv == 'o'               ? 8
                       : conv == 'i'               ? 0
                                                   : 10;
            unsigned short* end = (unsigned short*)0;
            long long value =
                w32_ecrt_wcstoll(buffer + at, &end, base,
                                 -9223372036854775807LL - 1,
                                 9223372036854775807LL);
            if (end == buffer + at) return assigned ? assigned : -1;
            at = (int)(end - buffer);
            if (target) {
                if (is_llong)
                    *(long long*)target = value;
                else if (is_long)
                    *(int*)target = (int)value;
                else
                    *(int*)target = (int)value;
            }
            if (!suppress) ++assigned;
        } else if (conv == 'f' || conv == 'e' || conv == 'g') {
            int start = at;
            int negative = 0;
            if (buffer[at] == '-' || buffer[at] == '+') {
                negative = buffer[at] == '-';
                ++at;
            }
            double value = 0.0, scale = 0.1;
            int any = 0;
            while (w32_ecrt_is_digit(buffer[at])) {
                value = value * 10.0 + (buffer[at] - '0');
                ++at;
                any = 1;
            }
            if (buffer[at] == '.') {
                ++at;
                while (w32_ecrt_is_digit(buffer[at])) {
                    value += (buffer[at] - '0') * scale;
                    scale *= 0.1;
                    ++at;
                    any = 1;
                }
            }
            if (!any) {
                at = start;
                return assigned ? assigned : -1;
            }
            if (buffer[at] == 'e' || buffer[at] == 'E') {
                int save = at;
                ++at;
                int exp_negative = 0;
                if (buffer[at] == '-' || buffer[at] == '+') {
                    exp_negative = buffer[at] == '-';
                    ++at;
                }
                if (w32_ecrt_is_digit(buffer[at])) {
                    int exponent = 0;
                    while (w32_ecrt_is_digit(buffer[at])) {
                        exponent = exponent * 10 + (buffer[at] - '0');
                        ++at;
                    }
                    value *= w32_crt_o_pow(
                        10.0, exp_negative ? -exponent : exponent);
                } else {
                    at = save;
                }
            }
            if (negative) value = -value;
            if (target) {
                if (is_long)
                    *(double*)target = value;
                else
                    *(float*)target = (float)value;
            }
            if (!suppress) ++assigned;
        } else {
            return assigned ? assigned : -1;
        }
    }
    return assigned;
}

// ---- msvcp_win: threads, mutexes, once, clocks, error maps ----------
// _Mtx_t storage belongs to the caller (std::mutex); only its
// first word is used, holding a pointer to state on the bump
// heap. That is safe whether the real object is a bare handle or
// an in-situ critical section, and no other code reads the word.
struct W32EcrtMutex {
    unsigned int owner;
    int count;
    int flags;
    int valid;
};
static struct W32EcrtMutex* w32_ecrt_mutex_of(void* mtx) {
    if (!mtx) return (struct W32EcrtMutex*)0;
    struct W32EcrtMutex* state = *(struct W32EcrtMutex**)mtx;
    return state && state->valid ? state : (struct W32EcrtMutex*)0;
}
static W32_API int w32_msvcp_Mtx_init_in_situ(void* mtx, int flags) {
    if (!mtx) return 2; // thrd_error
    struct W32EcrtMutex* state =
        (struct W32EcrtMutex*)w32_alloc(sizeof(*state), 1);
    if (!state) return 3; // thrd_nomem
    state->flags = flags;
    state->valid = 1;
    *(struct W32EcrtMutex**)mtx = state;
    return 0; // thrd_success
}
static W32_API int w32_msvcp_Mtx_lock(void* mtx) {
    struct W32EcrtMutex* state = w32_ecrt_mutex_of(mtx);
    if (!state) return 2;
    // One thread: re-locking can only be the owner. Count it
    // (recursive behaviour) instead of deadlocking the process;
    // the SRW layer above makes the same model choice.
    state->owner = w32_GetCurrentThreadId();
    ++state->count;
    return 0;
}
static W32_API int w32_msvcp_Mtx_trylock(void* mtx) {
    struct W32EcrtMutex* state = w32_ecrt_mutex_of(mtx);
    if (!state) return 2;
    if (state->count > 0 &&
        state->owner != w32_GetCurrentThreadId())
        return 1; // thrd_busy (unreachable with one thread)
    return w32_msvcp_Mtx_lock(mtx);
}
static W32_API int w32_msvcp_Mtx_unlock(void* mtx) {
    struct W32EcrtMutex* state = w32_ecrt_mutex_of(mtx);
    if (!state || state->count <= 0) return 2;
    if (--state->count == 0) state->owner = 0;
    return 0;
}
static W32_API void w32_msvcp_Mtx_destroy_in_situ(void* mtx) {
    struct W32EcrtMutex* state = w32_ecrt_mutex_of(mtx);
    if (state) state->valid = 0;
    if (mtx) *(void**)mtx = (void*)0;
}
// _Thrd_t is {handle, id} (16 bytes): returned through a hidden
// pointer and passed by reference under the MS x64 ABI.
static W32_API void* w32_msvcp_Thrd_id(void* out) {
    if (!out) return out;
    void** slots = (void**)out;
    slots[0] = (void*)0; // no real thread handle for this thread
    *(unsigned int*)(slots + 1) = w32_GetCurrentThreadId();
    return out;
}
static W32_API int w32_msvcp_Thrd_join(void* thr, int* result) {
    (void)thr;
    if (result) *result = 0;
    // No other thread exists to join; saying so beats pretending
    // a join happened.
    return 2; // thrd_error
}
static W32_API int w32_msvcp_Thrd_detach(void* thr) {
    (void)thr;
    return 2; // thrd_error: no such thread
}
static W32_API void w32_msvcp_Cnd_do_broadcast_at_thread_exit(
    void* cond, void* mtx) {
    // Registered for thread exit; with one thread that is process
    // exit, when no waiter can be woken. Recorded, not dropped.
    if (w32_ecrt_cnd_exit_count < 16) {
        w32_ecrt_cnd_exit_list[w32_ecrt_cnd_exit_count][0] = cond;
        w32_ecrt_cnd_exit_list[w32_ecrt_cnd_exit_count][1] = mtx;
        ++w32_ecrt_cnd_exit_count;
    }
}
typedef int (*W32EcrtOnceFn)(void*, void*, void**)
    __attribute__((ms_abi));
static W32_API int w32_msvcp_std_Execute_once(void** flag,
                                              W32EcrtOnceFn fn,
                                              void* param) {
    if (!flag || !fn) return 0;
    if (*flag) return 1; // already run
    void* context = (void*)0;
    if (!fn(flag, param, &context)) return 0;
    *flag = (void*)1;
    return 1;
}
static W32_API long long w32_msvcp_Xtime_get_ticks(void) {
    // 100 ns ticks since 1970, anchored to the wall clock once
    // and then driven by the monotonic millisecond clock so
    // successive calls never go backwards.
    if (!w32_ecrt_xtime_ready) {
        w32_ecrt_xtime_base_ticks = w32_ecrt_wall_epoch() * 10000000LL;
        w32_ecrt_xtime_base_ms = w32_now_ms();
        w32_ecrt_xtime_ready = 1;
    }
    return w32_ecrt_xtime_base_ticks +
           (long long)(w32_now_ms() - w32_ecrt_xtime_base_ms) * 10000LL;
}
static W32_API int w32_msvcp_Wcscoll(const unsigned short* a,
                                     const unsigned short* b) {
    // "C" locale collation is code-unit order.
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return (int)a[i] - (int)b[i];
}
static W32_API unsigned long w32_msvcp_Wcsxfrm(unsigned short* dst,
                                               const unsigned short* src,
                                               unsigned long count) {
    if (!src) return 0;
    unsigned long len = w32_ecrt_wcslen(src);
    if (dst && count) {
        unsigned long copy = len < count - 1 ? len : count - 1;
        for (unsigned long i = 0; i < copy; ++i) dst[i] = src[i];
        dst[copy] = 0;
    }
    return len;
}
static W32_API int w32_msvcp_std_Winerror_map(int error) {
    // Win32 error -> errno, the mapping std::system_category uses.
    switch (error) {
    case 0: return 0;
    case 2: case 3: case 18: return 2;   // ENOENT
    case 4: return 24;                   // EMFILE
    case 5: case 19: case 32: case 33: return 13; // EACCES
    case 8: case 14: return 12;          // ENOMEM
    case 9: return 9;                    // EBADF
    case 11: case 17: return 17;         // EEXIST
    case 13: case 87: case 123: return 22; // EINVAL
    case 20: case 21: return 20;         // ENOTDIR
    case 26: return 13;
    case 28: case 39: case 112: return 28; // ENOSPC
    case 29: case 131: return 29;        // ESPIPE
    case 36: case 80: return 17;
    case 38: case 50: return 95;         // ENOTSUP
    case 53: case 64: case 67: return 2;
    case 59: case 121: return 5;         // EIO
    case 122: return 34;                 // ERANGE
    case 145: return 39;                 // ENOTEMPTY
    case 183: return 17;
    case 206: return 36;                 // ENAMETOOLONG
    case 267: return 20;
    case 10035: return 11;               // EAGAIN
    case 10048: return 98;               // EADDRINUSE
    case 10054: return 104;              // ECONNRESET
    case 10061: return 111;              // ECONNREFUSED
    case 11001: return 2;
    default: return 22;
    }
}
static W32_API const char* w32_msvcp_std_Syserror_map(int error) {
    switch (error) {
    case 0: return "success";
    case 1: return "operation not permitted";
    case 2: return "no such file or directory";
    case 4: return "interrupted system call";
    case 5: return "input/output error";
    case 9: return "bad file descriptor";
    case 11: return "resource temporarily unavailable";
    case 12: return "cannot allocate memory";
    case 13: return "permission denied";
    case 17: return "file exists";
    case 20: return "not a directory";
    case 21: return "is a directory";
    case 22: return "invalid argument";
    case 24: return "too many open files";
    case 28: return "no space left on device";
    case 32: return "broken pipe";
    case 34: return "numerical result out of range";
    case 36: return "file name too long";
    case 39: return "directory not empty";
    case 95: return "operation not supported";
    default: return "unknown error";
    }
}
static W32_API unsigned long w32_msvcp_std_Winerror_message(
    unsigned long error, char* buffer, unsigned long size) {
    const char* text;
    switch (error) {
    case 0: text = "The operation completed successfully."; break;
    case 2: text = "The system cannot find the file specified."; break;
    case 3: text = "The system cannot find the path specified."; break;
    case 5: text = "Access is denied."; break;
    case 6: text = "The handle is invalid."; break;
    case 8: text = "Not enough memory resources are available."; break;
    case 87: text = "The parameter is incorrect."; break;
    case 122: text = "The data area passed to a system call is too small."; break;
    case 126: text = "The specified module could not be found."; break;
    case 127: text = "The specified procedure could not be found."; break;
    case 183: text = "Cannot create a file when that file already exists."; break;
    default: text = (const char*)0; break;
    }
    char scratch[96];
    if (!text) {
        // "Unknown error <n>" built by hand.
        const char* head = "Unknown error ";
        int i = 0;
        while (head[i]) {
            scratch[i] = head[i];
            ++i;
        }
        char digits[12];
        int d = 0;
        unsigned long v = error;
        if (v == 0) digits[d++] = '0';
        while (v) {
            digits[d++] = (char)('0' + v % 10);
            v /= 10;
        }
        while (d > 0) scratch[i++] = digits[--d];
        scratch[i] = '\0';
        text = scratch;
    }
    unsigned long len = (unsigned long)w32_strlen(text);
    if (buffer && size) {
        unsigned long copy = len < size - 1 ? len : size - 1;
        for (unsigned long i = 0; i < copy; ++i) buffer[i] = text[i];
        buffer[copy] = '\0';
    }
    return len;
}
// Throwers: registering them keeps a throw from landing in the
// return-0 stub, which would fake success. They end the program
// through the same path as _CxxThrowException.
static W32_API void w32_msvcp_std_Xout_of_range(const char* message) {
    (void)message;
    w32_ecrt_terminate("std::out_of_range thrown");
}
static W32_API void w32_msvcp_std_Xlength_error(const char* message) {
    (void)message;
    w32_ecrt_terminate("std::length_error thrown");
}
static W32_API void w32_msvcp_std_Xbad_alloc(void) {
    w32_ecrt_terminate("std::bad_alloc thrown");
}
static W32_API void w32_msvcp_std_Xbad_function_call(void) {
    w32_ecrt_terminate("std::bad_function_call thrown");
}
static W32_API void w32_msvcp_std_Xregex_error(int code) {
    (void)code;
    w32_ecrt_terminate("std::regex_error thrown");
}
static W32_API void w32_msvcp_std_Throw_C_error(int error) {
    (void)error;
    w32_ecrt_terminate("std::system_error thrown (C error)");
}
static W32_API void w32_msvcp_std_Throw_Cpp_error(int error) {
    (void)error;
    w32_ecrt_terminate("std::system_error thrown (C++ error)");
}
static W32_API int w32_msvcp_std_uncaught_exception(void) {
    return 0; // true: no unwinding ever runs here
}
// exception_ptr: reference-counted box in the first word. The
// stored object/info pointers are shallow (the object is not
// copied), which is the honest limit without exception machinery.
struct W32EcrtExceptionBox {
    int refs;
    void* object;
    void* info;
};
static struct W32EcrtExceptionBox* w32_ecrt_exception_box_of(
    const void* ptr) {
    if (!ptr) return (struct W32EcrtExceptionBox*)0;
    return *(struct W32EcrtExceptionBox* const*)ptr;
}
static void w32_ecrt_exception_release(void* ptr) {
    struct W32EcrtExceptionBox* box = w32_ecrt_exception_box_of(ptr);
    if (box && box->refs > 0) --box->refs;
    if (ptr) {
        *(void**)ptr = (void*)0;
        *((void**)ptr + 1) = (void*)0;
    }
}
static W32_API void w32_msvcp_ExceptionPtrCreate(void* ptr) {
    if (!ptr) return;
    *(void**)ptr = (void*)0;
    *((void**)ptr + 1) = (void*)0;
}
static W32_API void w32_msvcp_ExceptionPtrCopy(void* dst,
                                               const void* src) {
    if (!dst) return;
    struct W32EcrtExceptionBox* box = w32_ecrt_exception_box_of(src);
    *(void**)dst = box;
    *((void**)dst + 1) = (void*)0;
    if (box) ++box->refs;
}
static W32_API void w32_msvcp_ExceptionPtrAssign(void* dst,
                                                 const void* src) {
    if (!dst || dst == src) return;
    w32_ecrt_exception_release(dst);
    w32_msvcp_ExceptionPtrCopy(dst, src);
}
static W32_API void w32_msvcp_ExceptionPtrDestroy(void* ptr) {
    w32_ecrt_exception_release(ptr);
}
static W32_API void w32_msvcp_ExceptionPtrCurrentException(void* ptr) {
    // No exception is ever in flight (throws terminate), so the
    // current exception is genuinely null.
    w32_msvcp_ExceptionPtrCreate(ptr);
}
static W32_API void w32_msvcp_ExceptionPtrCopyException(
    void* ptr, const void* object, const void* info) {
    if (!ptr) return;
    struct W32EcrtExceptionBox* box =
        (struct W32EcrtExceptionBox*)w32_alloc(sizeof(*box), 1);
    if (!box) {
        w32_msvcp_ExceptionPtrCreate(ptr);
        return;
    }
    box->refs = 1;
    box->object = (void*)object;
    box->info = (void*)info;
    *(void**)ptr = box;
    *((void**)ptr + 1) = (void*)0;
}
static W32_API int w32_msvcp_ExceptionPtrToBool(const void* ptr) {
    return w32_ecrt_exception_box_of(ptr) !=
           (struct W32EcrtExceptionBox*)0;
}
static W32_API void w32_msvcp_ExceptionPtrRethrow(const void* ptr) {
    (void)ptr;
    w32_ecrt_terminate("exception_ptr rethrown");
}
static W32_API void w32_msvcp_std_Lockit_ctor(void* self, int type) {
    if (self) *(int*)self = type;
    ++w32_ecrt_lockit_depth[type & 7];
}
static W32_API void w32_msvcp_std_Lockit_dtor(void* self) {
    int type = self ? *(int*)self : 0;
    if (w32_ecrt_lockit_depth[type & 7] > 0)
        --w32_ecrt_lockit_depth[type & 7];
}
static W32_API const char* w32_msvcp_std_Yarn_c_str(const void* self) {
    if (!self) return "";
    const char* text = *(const char* const*)self;
    return text ? text : "";
}

// ---- msvcp_win: locale, facets --------------------------------------
// facet layout: vtable pointer, then the reference count. A count
// of 0 means immortal (the STL convention): incref/decref leave
// it alone and decref reports "do not delete" with a null return.
static W32_API void w32_msvcp_std_locale_facet_Incref(void* self) {
    if (!self) return;
    unsigned long long* refs =
        (unsigned long long*)((unsigned char*)self + 8);
    if (*refs) ++*refs;
}
static W32_API void* w32_msvcp_std_locale_facet_Decref(void* self) {
    if (!self) return (void*)0;
    unsigned long long* refs =
        (unsigned long long*)((unsigned char*)self + 8);
    if (*refs && --*refs == 0) return self;
    return (void*)0;
}
static W32_API void w32_msvcp_std_locale_facet_dtor(void* self) {
    (void)self;
}
static void* w32_ecrt_facet_vtable[] = {
    (void*)w32_msvcp_std_locale_facet_dtor,
    (void*)w32_msvcp_std_locale_facet_Incref,
    (void*)w32_msvcp_std_locale_facet_Decref,
};
static W32_API void w32_msvcp_std_locale_facet_ctor(
    void* self, unsigned long long refs) {
    if (!self) return;
    *(void**)self = w32_ecrt_facet_vtable;
    *(unsigned long long*)((unsigned char*)self + 8) = refs;
}
static W32_API unsigned long long w32_msvcp_std_locale_id_op_size_t(
    void* self) {
    if (!self) return 0;
    unsigned long long* id = (unsigned long long*)self;
    if (*id == 0) *id = ++w32_ecrt_locale_id_counter;
    return *id;
}
static W32_API void* w32_msvcp_std_locale_Init(int classic) {
    (void)classic;
    w32_ecrt_ensure_locimp();
    return w32_ecrt_locimp;
}
static W32_API void* w32_msvcp_std_locale_Getgloballocale(void) {
    w32_ecrt_ensure_locimp();
    return w32_ecrt_locimp;
}
static W32_API void w32_msvcp_std_Locinfo_ctor(void* self,
                                               const char* name) {
    if (!self) return;
    for (int i = 0; i < W32_ECRT_MAX_LOCINFO; ++i) {
        if (!w32_ecrt_locinfo[i].self) {
            w32_ecrt_locinfo[i].self = self;
            w32_copy_str(w32_ecrt_locinfo[i].name,
                         sizeof(w32_ecrt_locinfo[i].name),
                         name ? name : "");
            return;
        }
    }
}
static W32_API void w32_msvcp_std_Locinfo_dtor(void* self) {
    for (int i = 0; i < W32_ECRT_MAX_LOCINFO; ++i)
        if (w32_ecrt_locinfo[i].self == self)
            w32_ecrt_locinfo[i].self = 0;
}
static W32_API void* w32_msvcp_std_Locinfo_Getcoll(void* out,
                                                   void* self) {
    (void)self;
    if (!out) return out;
    // _Collvec {handle, page}: a null handle is "C" collation.
    void** slots = (void**)out;
    slots[0] = (void*)0;
    *(unsigned int*)(slots + 1) = 0;
    return out;
}
// ctype<wchar_t>: "C" locale classification. Mask bits are the
// MSVC ctype_base values.
static int w32_ecrt_ctype_is(int mask, int ch) {
    int alpha = w32_ecrt_is_alpha(ch);
    int digit = w32_ecrt_is_digit(ch);
    int lower = ch >= 'a' && ch <= 'z';
    int upper = ch >= 'A' && ch <= 'Z';
    int space = w32_ecrt_is_space(ch);
    int punct = ch > ' ' && ch < 0x7F && !alpha && !digit;
    int result = 0;
    if ((mask & 0x001) && (alpha || digit)) result = 1;  // alnum
    if ((mask & 0x002) && alpha) result = 1;             // alpha
    if ((mask & 0x004) && (ch < 0x20 || ch == 0x7F)) result = 1;
    if ((mask & 0x008) && digit) result = 1;             // digit
    if ((mask & 0x010) && ch > ' ' && ch != 0x7F) result = 1;
    if ((mask & 0x020) && lower) result = 1;             // lower
    if ((mask & 0x040) && ch >= ' ' && ch != 0x7F) result = 1;
    if ((mask & 0x080) && punct) result = 1;             // punct
    if ((mask & 0x100) && space) result = 1;             // space
    if ((mask & 0x200) && upper) result = 1;             // upper
    if ((mask & 0x400) &&
        (digit || (ch >= 'a' && ch <= 'f') ||
         (ch >= 'A' && ch <= 'F')))
        result = 1; // xdigit
    return result;
}
static W32_API int w32_msvcp_std_ctype_w_is(const void* self, int mask,
                                            unsigned short ch) {
    (void)self;
    return w32_ecrt_ctype_is(mask, ch);
}
static W32_API unsigned short w32_msvcp_std_ctype_w_tolower_ch(
    const void* self, unsigned short ch) {
    (void)self;
    return (unsigned short)w32_ecrt_lower(ch);
}
static W32_API const unsigned short* w32_msvcp_std_ctype_w_tolower_range(
    const void* self, unsigned short* first,
    const unsigned short* last) {
    (void)self;
    for (unsigned short* at = first; at < last; ++at)
        *at = (unsigned short)w32_ecrt_lower(*at);
    return last;
}
static W32_API unsigned short w32_ecrt_ctype_toupper_ch(const void* self,
                                                unsigned short ch) {
    (void)self;
    return (unsigned short)w32_ecrt_upper(ch);
}
static W32_API const unsigned short* w32_ecrt_ctype_is_range(
    const void* self, const unsigned short* first,
    const unsigned short* last, short* masks) {
    (void)self;
    for (const unsigned short* at = first; at < last; ++at) {
        int mask = 0;
        for (int bit = 0; bit < 11; ++bit)
            if (w32_ecrt_ctype_is(1 << bit, *at)) mask |= 1 << bit;
        if (masks) masks[at - first] = (short)mask;
    }
    return last;
}
static const unsigned short* w32_ecrt_ctype_scan(
    const void* self, int mask, const unsigned short* first,
    const unsigned short* last, int want) {
    (void)self;
    for (const unsigned short* at = first; at < last; ++at)
        if (w32_ecrt_ctype_is(mask, *at) == want) return at;
    return last;
}
static W32_API const unsigned short* w32_ecrt_ctype_scan_is(
    const void* self, int mask, const unsigned short* first,
    const unsigned short* last) {
    return w32_ecrt_ctype_scan(self, mask, first, last, 1);
}
static W32_API const unsigned short* w32_ecrt_ctype_scan_not(
    const void* self, int mask, const unsigned short* first,
    const unsigned short* last) {
    return w32_ecrt_ctype_scan(self, mask, first, last, 0);
}
static W32_API const unsigned short* w32_ecrt_ctype_toupper_range(
    const void* self, unsigned short* first,
    const unsigned short* last) {
    (void)self;
    for (unsigned short* at = first; at < last; ++at)
        *at = (unsigned short)w32_ecrt_upper(*at);
    return last;
}
// Virtual slots in MSVC declaration order, best effort: objects
// of exactly these facet types dispatch here; derived facets in
// the program carry their own vtable pointing at the imports.
static void* w32_ecrt_ctype_vtable[] = {
    (void*)w32_msvcp_std_locale_facet_dtor,
    (void*)w32_msvcp_std_locale_facet_Incref,
    (void*)w32_msvcp_std_locale_facet_Decref,
    (void*)w32_msvcp_std_ctype_w_is,
    (void*)w32_ecrt_ctype_is_range,
    (void*)w32_ecrt_ctype_scan_is,
    (void*)w32_ecrt_ctype_scan_not,
    (void*)w32_ecrt_ctype_toupper_ch,
    (void*)w32_ecrt_ctype_toupper_range,
    (void*)w32_msvcp_std_ctype_w_tolower_ch,
    (void*)w32_msvcp_std_ctype_w_tolower_range,
};
static unsigned long long w32_ecrt_getcat(const void** facet_out,
                                          void* vtable,
                                          unsigned long long category) {
    if (facet_out) {
        unsigned char* facet =
            (unsigned char*)w32_alloc(64, 1);
        if (facet) {
            *(void**)facet = vtable;
            *(unsigned long long*)(facet + 8) = 1;
        }
        *facet_out = facet;
    }
    return category;
}
static W32_API unsigned long long w32_msvcp_std_ctype_w_Getcat(
    const void** facet_out, const void* locale) {
    (void)locale;
    return w32_ecrt_getcat(facet_out, w32_ecrt_ctype_vtable, 0x2);
}
static W32_API unsigned long long w32_msvcp_std_time_get_w_Getcat(
    const void** facet_out, const void* locale) {
    (void)locale;
    return w32_ecrt_getcat(facet_out, w32_ecrt_facet_vtable, 0x10);
}
// time_get::get: parse the numeric fields of a strftime-style
// format from the streambuf get area. Iterator objects are
// {streambuf*, ...}; the returned iterator is a copy of the
// begin iterator, and state gains failbit (2) / eofbit (1) the
// way the facet reports a mismatch or end of input.
struct W32EcrtStreambuf;
static int w32_ecrt_streambuf_peek(void* streambuf);
static int w32_ecrt_streambuf_take(void* streambuf);
static W32_API void* w32_msvcp_std_time_get_w_get(
    void* out, const void* self, const void* begin, const void* end,
    void* ios, int* state, struct W32EcrtTm* tm,
    const unsigned short* fmt_begin, const unsigned short* fmt_end) {
    (void)self;
    (void)end;
    (void)ios;
    if (out && begin) w32_ecrt_memcpy(out, begin, 24);
    void* streambuf = begin ? *(void* const*)begin : (void*)0;
    if (!streambuf || !tm || !fmt_begin) {
        if (state) *state |= 2;
        return out;
    }
    if (!fmt_end) fmt_end = fmt_begin + w32_ecrt_wcslen(fmt_begin);
    for (const unsigned short* f = fmt_begin; f < fmt_end; ++f) {
        if (*f != '%') {
            if (w32_ecrt_is_space(*f)) {
                while (w32_ecrt_is_space(
                    w32_ecrt_streambuf_peek(streambuf)))
                    w32_ecrt_streambuf_take(streambuf);
                continue;
            }
            if (w32_ecrt_streambuf_take(streambuf) != *f) {
                if (state) *state |= 2;
                return out;
            }
            continue;
        }
        if (++f >= fmt_end) break;
        int conv = *f;
        if (conv == '%') {
            if (w32_ecrt_streambuf_take(streambuf) != '%') {
                if (state) *state |= 2;
                return out;
            }
            continue;
        }
        while (w32_ecrt_is_space(w32_ecrt_streambuf_peek(streambuf)))
            w32_ecrt_streambuf_take(streambuf);
        int value = 0, digits = 0;
        while (w32_ecrt_is_digit(w32_ecrt_streambuf_peek(streambuf))) {
            value = value * 10 +
                    (w32_ecrt_streambuf_take(streambuf) - '0');
            ++digits;
        }
        if (!digits) {
            if (state)
                *state |=
                    w32_ecrt_streambuf_peek(streambuf) < 0 ? 3 : 2;
            return out;
        }
        switch (conv) {
        case 'Y': tm->year = value - 1900; break;
        case 'y': tm->year = value < 69 ? value + 100 : value; break;
        case 'm': tm->mon = value - 1; break;
        case 'd': case 'e': tm->mday = value; break;
        case 'H': case 'k': tm->hour = value; break;
        case 'I': case 'l': tm->hour = value % 12; break;
        case 'M': tm->min = value; break;
        case 'S': tm->sec = value; break;
        case 'j': tm->yday = value - 1; break;
        case 'U': case 'W': case 'V': case 'u': case 'w': break;
        default:
            if (state) *state |= 2;
            return out;
        }
    }
    if (w32_ecrt_streambuf_peek(streambuf) < 0 && state) *state |= 1;
    return out;
}

// ---- msvcp_win: basic_streambuf<wchar_t> ----------------------------
// Member offsets follow the MSVC layout (vtable, locale, then
// the get and put area triples) because inline STL code in the
// program reads those triples directly.
#define W32_ECRT_SB_LOCALE 8
#define W32_ECRT_SB_GFIRST 16
#define W32_ECRT_SB_GNEXT 24
#define W32_ECRT_SB_GCOUNT 32
#define W32_ECRT_SB_PFIRST 40
#define W32_ECRT_SB_PNEXT 48
#define W32_ECRT_SB_PCOUNT 56
static unsigned short** w32_ecrt_sb_slot(void* self, int offset) {
    return (unsigned short**)((unsigned char*)self + offset);
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_pbase(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_PFIRST)
                : (unsigned short*)0;
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_pptr(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_PNEXT)
                : (unsigned short*)0;
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_epptr(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_PCOUNT)
                : (unsigned short*)0;
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_eback(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_GFIRST)
                : (unsigned short*)0;
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_gptr(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_GNEXT)
                : (unsigned short*)0;
}
static W32_API unsigned short* w32_msvcp_std_streambuf_w_egptr(
    const void* self) {
    return self ? *w32_ecrt_sb_slot((void*)self, W32_ECRT_SB_GCOUNT)
                : (unsigned short*)0;
}
static W32_API void w32_msvcp_std_streambuf_w_setp(
    void* self, unsigned short* first, unsigned short* last) {
    if (!self) return;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PFIRST) = first;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PNEXT) = first;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PCOUNT) = last;
}
static W32_API void w32_msvcp_std_streambuf_w_setp_next(
    void* self, unsigned short* first, unsigned short* next,
    unsigned short* last) {
    if (!self) return;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PFIRST) = first;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PNEXT) = next;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_PCOUNT) = last;
}
static W32_API void w32_msvcp_std_streambuf_w_setg(
    void* self, unsigned short* first, unsigned short* next,
    unsigned short* last) {
    if (!self) return;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_GFIRST) = first;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_GNEXT) = next;
    *w32_ecrt_sb_slot(self, W32_ECRT_SB_GCOUNT) = last;
}
static W32_API void w32_msvcp_std_streambuf_w_gbump(void* self,
                                                    int count) {
    if (!self) return;
    unsigned short** next = w32_ecrt_sb_slot(self, W32_ECRT_SB_GNEXT);
    if (*next) *next += count;
}
static W32_API unsigned short w32_msvcp_std_streambuf_w_Pninc(
    void* self) {
    if (!self) return 0xFFFF;
    unsigned short** next = w32_ecrt_sb_slot(self, W32_ECRT_SB_PNEXT);
    unsigned short* last = *w32_ecrt_sb_slot(self, W32_ECRT_SB_PCOUNT);
    if (*next && *next < last) return *(*next)++;
    return 0xFFFF; // overflow() on the base class: EOF
}
static W32_API unsigned short w32_msvcp_std_streambuf_w_sputc(
    void* self, unsigned short ch) {
    if (!self) return 0xFFFF;
    unsigned short** next = w32_ecrt_sb_slot(self, W32_ECRT_SB_PNEXT);
    unsigned short* last = *w32_ecrt_sb_slot(self, W32_ECRT_SB_PCOUNT);
    if (*next && *next < last) {
        **next = ch;
        ++*next;
        return ch;
    }
    return 0xFFFF;
}
static W32_API long long w32_msvcp_std_streambuf_w_xsputn(
    void* self, const unsigned short* text, long long count) {
    if (!self || !text || count <= 0) return 0;
    long long done = 0;
    while (done < count) {
        if (w32_msvcp_std_streambuf_w_sputc(self, text[done]) ==
            0xFFFF)
            break;
        ++done;
    }
    return done;
}
static W32_API long long w32_msvcp_std_streambuf_w_sputn(
    void* self, const unsigned short* text, long long count) {
    return w32_msvcp_std_streambuf_w_xsputn(self, text, count);
}
static W32_API unsigned short w32_msvcp_std_streambuf_w_uflow(
    void* self) {
    if (!self) return 0xFFFF;
    unsigned short** next = w32_ecrt_sb_slot(self, W32_ECRT_SB_GNEXT);
    unsigned short* last = *w32_ecrt_sb_slot(self, W32_ECRT_SB_GCOUNT);
    if (*next && *next < last) return *(*next)++;
    return 0xFFFF; // underflow() on the base class: EOF
}
static W32_API long long w32_msvcp_std_streambuf_w_xsgetn(
    void* self, unsigned short* text, long long count) {
    if (!self || !text || count <= 0) return 0;
    long long done = 0;
    while (done < count) {
        unsigned short ch = w32_msvcp_std_streambuf_w_uflow(self);
        if (ch == 0xFFFF) break;
        text[done++] = ch;
    }
    return done;
}
static W32_API long long w32_msvcp_std_streambuf_w_showmanyc(
    void* self) {
    (void)self;
    return 0; // base class: nothing known beyond the get area
}
static W32_API int w32_msvcp_std_streambuf_w_sync(void* self) {
    (void)self;
    return 0;
}
static W32_API void* w32_msvcp_std_streambuf_w_setbuf(
    void* self, unsigned short* buffer, long long count) {
    (void)buffer;
    (void)count;
    return self; // base class ignores the suggested buffer
}
static W32_API void w32_msvcp_std_streambuf_w_imbue(void* self,
                                                    const void* locale) {
    if (!self || !locale) return;
    // locale is { _Locimp* }; the streambuf keeps its own copy.
    *(void**)((unsigned char*)self + W32_ECRT_SB_LOCALE) =
        *(void* const*)locale;
}
static W32_API void w32_msvcp_std_streambuf_w_Lock(void* self) {
    (void)self;
    ++w32_ecrt_streambuf_lock_depth;
}
static W32_API void w32_msvcp_std_streambuf_w_Unlock(void* self) {
    (void)self;
    if (w32_ecrt_streambuf_lock_depth > 0)
        --w32_ecrt_streambuf_lock_depth;
}
static W32_API void w32_msvcp_std_streambuf_w_dtor(void* self) {
    (void)self;
}
static W32_API unsigned short w32_ecrt_streambuf_overflow(
    void* self, unsigned short ch) {
    (void)self;
    (void)ch;
    return 0xFFFF;
}
static W32_API unsigned short w32_ecrt_streambuf_eof(void* self) {
    (void)self;
    return 0xFFFF;
}
static W32_API long long w32_ecrt_streambuf_seekoff(
    void* self, long long offset, int dir, int mode) {
    (void)self;
    (void)offset;
    (void)dir;
    (void)mode;
    return -1; // pos_type(-1): not seekable
}
static W32_API long long w32_ecrt_streambuf_seekpos(void* self,
                                                    long long pos,
                                                    int mode) {
    (void)self;
    (void)pos;
    (void)mode;
    return -1;
}
// Virtual slots in MSVC declaration order, best effort (derived
// streambufs in the program carry their own vtable).
static void* w32_ecrt_streambuf_vtable[] = {
    (void*)w32_msvcp_std_streambuf_w_dtor,
    (void*)w32_ecrt_streambuf_overflow,
    (void*)w32_ecrt_streambuf_overflow, // pbackfail
    (void*)w32_ecrt_streambuf_eof,      // underflow
    (void*)w32_msvcp_std_streambuf_w_uflow,
    (void*)w32_msvcp_std_streambuf_w_xsgetn,
    (void*)w32_msvcp_std_streambuf_w_xsputn,
    (void*)w32_ecrt_streambuf_seekoff,
    (void*)w32_ecrt_streambuf_seekpos,
    (void*)w32_msvcp_std_streambuf_w_setbuf,
    (void*)w32_msvcp_std_streambuf_w_sync,
    (void*)w32_msvcp_std_streambuf_w_imbue,
    (void*)w32_msvcp_std_streambuf_w_Lock,
    (void*)w32_msvcp_std_streambuf_w_Unlock,
};
static W32_API void w32_msvcp_std_streambuf_w_ctor(void* self) {
    if (!self) return;
    w32_ecrt_memset(self, 0, 64);
    *(void**)self = w32_ecrt_streambuf_vtable;
    *(void**)((unsigned char*)self + W32_ECRT_SB_LOCALE) =
        w32_ecrt_locimp;
}
static int w32_ecrt_streambuf_peek(void* streambuf) {
    if (!streambuf) return -1;
    unsigned short* next =
        *w32_ecrt_sb_slot(streambuf, W32_ECRT_SB_GNEXT);
    unsigned short* last =
        *w32_ecrt_sb_slot(streambuf, W32_ECRT_SB_GCOUNT);
    if (next && next < last) return *next;
    return -1;
}
static int w32_ecrt_streambuf_take(void* streambuf) {
    int ch = w32_ecrt_streambuf_peek(streambuf);
    if (ch >= 0)
        ++*w32_ecrt_sb_slot(streambuf, W32_ECRT_SB_GNEXT);
    return ch;
}

// ---- msvcp_win: ios_base / basic_ios / istream / ostream ------------
// State lives in a registry keyed by the basic_ios subobject
// address (see the file header). Constructors only write the
// vtable pointer, never the vbtable slot or derived members.
static struct W32EcrtIos* w32_ecrt_ios_of(const void* self,
                                          int create) {
    if (!self) return (struct W32EcrtIos*)0;
    struct W32EcrtIos* nearest = (struct W32EcrtIos*)0;
    long nearest_distance = 0;
    for (int i = 0; i < W32_ECRT_MAX_IOS; ++i) {
        if (!w32_ecrt_ios[i].self) continue;
        if (w32_ecrt_ios[i].self == self) return &w32_ecrt_ios[i];
        long distance = (long)((const unsigned char*)self -
                               (const unsigned char*)w32_ecrt_ios[i].self);
        if (distance < 0) distance = -distance;
        // Same-object subobjects sit within a few hundred bytes;
        // this only bridges istream/ostream `this` to its ios
        // entry when no exact match exists.
        if (distance < 1024 &&
            (!nearest || distance < nearest_distance)) {
            nearest = &w32_ecrt_ios[i];
            nearest_distance = distance;
        }
    }
    if (nearest) return nearest;
    if (!create) return (struct W32EcrtIos*)0;
    for (int i = 0; i < W32_ECRT_MAX_IOS; ++i) {
        if (!w32_ecrt_ios[i].self) {
            struct W32EcrtIos* entry = &w32_ecrt_ios[i];
            entry->self = (void*)self;
            entry->rdbuf = (void*)0;
            entry->tie = (void*)0;
            entry->state = 0;
            entry->flags = 0x1002; // skipws | dec
            entry->width = 0;
            entry->precision = 6;
            entry->fill = ' ';
            entry->claimed = 0;
            return entry;
        }
    }
    return (struct W32EcrtIos*)0;
}
static void w32_ecrt_ios_claim(void* stream, void* streambuf) {
    // Associate the streambuf with the ios entry the most-derived
    // constructor just created (nearest unclaimed), or with an
    // entry keyed by the stream object itself as a fallback.
    struct W32EcrtIos* best = (struct W32EcrtIos*)0;
    long best_distance = 0;
    for (int i = 0; i < W32_ECRT_MAX_IOS; ++i) {
        if (!w32_ecrt_ios[i].self || w32_ecrt_ios[i].claimed) continue;
        long distance =
            (long)((unsigned char*)stream -
                   (unsigned char*)w32_ecrt_ios[i].self);
        if (distance < 0) distance = -distance;
        if (distance < 1024 && (!best || distance < best_distance)) {
            best = &w32_ecrt_ios[i];
            best_distance = distance;
        }
    }
    if (!best) best = w32_ecrt_ios_of(stream, 1);
    if (best) {
        best->rdbuf = streambuf;
        best->claimed = 1;
        if (!streambuf) best->state |= 4; // badbit, like init(0)
    }
}
static W32_API void w32_msvcp_std_ios_w_dtor(void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 0);
    if (entry && entry->self == self) entry->self = 0;
}
static void* w32_ecrt_ios_vtable[] = {
    (void*)w32_msvcp_std_ios_w_dtor,
};
static W32_API void w32_msvcp_std_ios_w_ctor(void* self) {
    if (!self) return;
    *(void**)self = w32_ecrt_ios_vtable;
    w32_ecrt_ios_of(self, 1);
}
static W32_API int w32_msvcp_std_ios_base_good(const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry && entry->state == 0;
}
static W32_API int w32_msvcp_std_ios_base_fail(const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry && (entry->state & 6) != 0; // failbit | badbit
}
static W32_API long long w32_msvcp_std_ios_base_width_get(
    const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry ? entry->width : 0;
}
static W32_API long long w32_msvcp_std_ios_base_width_set(
    void* self, long long width) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    if (!entry) return 0;
    long long old = entry->width;
    entry->width = width;
    return old;
}
static W32_API int w32_msvcp_std_ios_base_flags(const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry ? entry->flags : 0;
}
static W32_API void* w32_msvcp_std_ios_base_getloc(const void* self) {
    (void)self;
    w32_ecrt_ensure_locimp();
    // locale is a single _Locimp* returned in RAX.
    return w32_ecrt_locimp;
}
static W32_API void* w32_msvcp_std_ios_w_tie(const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry ? entry->tie : (void*)0;
}
static W32_API unsigned short w32_msvcp_std_ios_w_fill(
    const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry ? entry->fill : (unsigned short)' ';
}
static W32_API void* w32_msvcp_std_ios_w_rdbuf(const void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    return entry ? entry->rdbuf : (void*)0;
}
static W32_API void w32_msvcp_std_ios_w_setstate(void* self, int state,
                                                 int reraise) {
    (void)reraise; // exceptions mask is empty in this model
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    if (entry) entry->state |= state;
}
static W32_API void w32_msvcp_std_istream_w_ctor(void* self,
                                                 void* streambuf,
                                                 int is_std) {
    (void)is_std;
    if (!self) return;
    *(void**)self = w32_ecrt_ios_vtable;
    w32_ecrt_ios_claim(self, streambuf);
}
static W32_API void w32_msvcp_std_istream_w_dtor(void* self) {
    (void)self;
}
static W32_API int w32_msvcp_std_istream_w_Ipfx(void* self,
                                                int noskip) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    if (!entry || entry->state != 0) return 0;
    if (entry->tie) {
        struct W32EcrtIos* tied = w32_ecrt_ios_of(entry->tie, 0);
        if (tied && tied->rdbuf)
            w32_msvcp_std_streambuf_w_sync(tied->rdbuf);
    }
    if (!noskip && (entry->flags & 0x1000) && entry->rdbuf) {
        while (w32_ecrt_is_space(
            w32_ecrt_streambuf_peek(entry->rdbuf)))
            w32_ecrt_streambuf_take(entry->rdbuf);
    }
    if (!entry->rdbuf ||
        w32_ecrt_streambuf_peek(entry->rdbuf) < 0) {
        // Only call it EOF when the get area is really empty; a
        // derived streambuf may still underflow more data, which
        // this model cannot see, so do not set state on a guess.
        if (!entry->rdbuf) entry->state |= 4;
    }
    return entry->state == 0;
}
static W32_API void* w32_msvcp_std_ostream_w_flush(void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    if (entry && entry->rdbuf &&
        w32_msvcp_std_streambuf_w_sync(entry->rdbuf) != 0)
        entry->state |= 4;
    return self;
}
static W32_API void w32_msvcp_std_ostream_w_Osfx(void* self) {
    struct W32EcrtIos* entry = w32_ecrt_ios_of(self, 1);
    if (entry && (entry->flags & 0x2000)) // unitbuf
        w32_msvcp_std_ostream_w_flush(self);
}
static W32_API void w32_msvcp_std_iostream_w_ctor(void* self,
                                                  void* streambuf) {
    if (!self) return;
    *(void**)self = w32_ecrt_ios_vtable;
    w32_ecrt_ios_claim(self, streambuf);
}
static W32_API void w32_msvcp_std_iostream_w_dtor(void* self) {
    (void)self;
}

// ---- ntdll: Rtl* -----------------------------------------------------
// UNICODE_STRING / ANSI_STRING: {USHORT Length, MaximumLength;
// PWSTR/PSTR Buffer}, lengths in bytes.
struct W32EcrtUnicodeString {
    unsigned short length;
    unsigned short maximum_length;
    unsigned int reserved;
    unsigned short* buffer;
};
struct W32EcrtAnsiString {
    unsigned short length;
    unsigned short maximum_length;
    unsigned int reserved;
    char* buffer;
};
#define W32_STATUS_SUCCESS 0
#define W32_STATUS_BUFFER_TOO_SMALL ((int)0xC0000023)
#define W32_STATUS_INVALID_PARAMETER ((int)0xC000000D)
#define W32_STATUS_NO_MEMORY ((int)0xC0000017)
#define W32_STATUS_NAME_TOO_LONG ((int)0xC0000106)
#define W32_STATUS_REVISION_MISMATCH ((int)0xC0000059)
#define W32_STATUS_NOT_SUPPORTED ((int)0xC00000BB)
#define W32_STATUS_INVALID_INFO_CLASS ((int)0xC0000003)
#define W32_STATUS_UNSUCCESSFUL ((int)0xC0000001)

static W32_API void w32_RtlInitString(struct W32EcrtAnsiString* out,
                                      const char* src) {
    if (!out) return;
    if (!src) {
        out->length = 0;
        out->maximum_length = 0;
        out->buffer = (char*)0;
        return;
    }
    unsigned long len = (unsigned long)w32_strlen(src);
    if (len > 0xFFFE) len = 0xFFFE;
    out->length = (unsigned short)len;
    out->maximum_length = (unsigned short)(len + 1);
    out->buffer = (char*)src;
}
static W32_API void w32_RtlInitUnicodeString(
    struct W32EcrtUnicodeString* out, const unsigned short* src) {
    if (!out) return;
    if (!src) {
        out->length = 0;
        out->maximum_length = 0;
        out->buffer = (unsigned short*)0;
        return;
    }
    unsigned long bytes = w32_ecrt_wcslen(src) * 2;
    if (bytes > 0xFFFC) bytes = 0xFFFC;
    out->length = (unsigned short)bytes;
    out->maximum_length = (unsigned short)(bytes + 2);
    out->buffer = (unsigned short*)src;
}
static W32_API int w32_RtlInitUnicodeStringEx(
    struct W32EcrtUnicodeString* out, const unsigned short* src) {
    if (!out) return W32_STATUS_INVALID_PARAMETER;
    if (src && w32_ecrt_wcslen(src) * 2 > 0xFFFC) {
        out->length = 0;
        out->maximum_length = 0;
        out->buffer = (unsigned short*)0;
        return W32_STATUS_NAME_TOO_LONG;
    }
    w32_RtlInitUnicodeString(out, src);
    return W32_STATUS_SUCCESS;
}
static W32_API long w32_RtlCompareUnicodeString(
    const struct W32EcrtUnicodeString* a,
    const struct W32EcrtUnicodeString* b, int case_insensitive) {
    unsigned long a_units = a ? a->length / 2 : 0;
    unsigned long b_units = b ? b->length / 2 : 0;
    unsigned long common = a_units < b_units ? a_units : b_units;
    for (unsigned long i = 0; i < common; ++i) {
        int ca = a->buffer[i], cb = b->buffer[i];
        if (case_insensitive) {
            ca = w32_ecrt_upper(ca);
            cb = w32_ecrt_upper(cb);
        }
        if (ca != cb) return ca - cb;
    }
    if (a_units == b_units) return 0;
    return a_units < b_units ? -1 : 1;
}
static W32_API unsigned short w32_RtlUpcaseUnicodeChar(
    unsigned short ch) {
    return (unsigned short)w32_ecrt_upper(ch);
}
static W32_API int w32_RtlUpcaseUnicodeString(
    struct W32EcrtUnicodeString* dst,
    const struct W32EcrtUnicodeString* src, int allocate) {
    if (!dst || !src) return W32_STATUS_INVALID_PARAMETER;
    if (allocate) {
        dst->maximum_length = (unsigned short)(src->length + 2);
        dst->buffer = (unsigned short*)w32_alloc(
            dst->maximum_length, 0);
        if (!dst->buffer) return W32_STATUS_NO_MEMORY;
    } else if (dst->maximum_length < src->length) {
        return W32_STATUS_BUFFER_TOO_SMALL;
    }
    unsigned long units = src->length / 2;
    for (unsigned long i = 0; i < units; ++i)
        dst->buffer[i] =
            (unsigned short)w32_ecrt_upper(src->buffer[i]);
    dst->length = src->length;
    if (dst->maximum_length > dst->length)
        dst->buffer[units] = 0;
    return W32_STATUS_SUCCESS;
}
static W32_API void w32_RtlCopyUnicodeString(
    struct W32EcrtUnicodeString* dst,
    const struct W32EcrtUnicodeString* src) {
    if (!dst) return;
    if (!src) {
        dst->length = 0;
        return;
    }
    unsigned long copy = src->length;
    if (copy > dst->maximum_length) copy = dst->maximum_length;
    if (dst->buffer && src->buffer)
        w32_ecrt_memcpy(dst->buffer, src->buffer, copy);
    dst->length = (unsigned short)copy;
    if (dst->buffer && copy + 2 <= dst->maximum_length)
        dst->buffer[copy / 2] = 0;
}
static W32_API int w32_RtlAppendUnicodeStringToString(
    struct W32EcrtUnicodeString* dst,
    const struct W32EcrtUnicodeString* src) {
    if (!dst || !src) return W32_STATUS_INVALID_PARAMETER;
    if (dst->maximum_length - dst->length < src->length)
        return W32_STATUS_BUFFER_TOO_SMALL;
    w32_ecrt_memcpy((unsigned char*)dst->buffer + dst->length,
                    src->buffer, src->length);
    dst->length = (unsigned short)(dst->length + src->length);
    if (dst->maximum_length > dst->length)
        dst->buffer[dst->length / 2] = 0;
    return W32_STATUS_SUCCESS;
}
static W32_API int w32_RtlAppendUnicodeToString(
    struct W32EcrtUnicodeString* dst, const unsigned short* src) {
    if (!dst) return W32_STATUS_INVALID_PARAMETER;
    if (!src) return W32_STATUS_SUCCESS;
    struct W32EcrtUnicodeString view;
    w32_RtlInitUnicodeString(&view, src);
    return w32_RtlAppendUnicodeStringToString(dst, &view);
}
static W32_API void w32_RtlFreeUnicodeString(
    struct W32EcrtUnicodeString* text) {
    if (!text) return;
    text->length = 0;
    text->maximum_length = 0;
    text->buffer = (unsigned short*)0; // bump heap: freed at exit
}
static W32_API unsigned long w32_RtlxAnsiStringToUnicodeSize(
    const struct W32EcrtAnsiString* src) {
    if (!src || !src->buffer) return 2;
    char narrow[1024];
    unsigned long take = src->length;
    if (take >= sizeof(narrow)) take = sizeof(narrow) - 1;
    w32_ecrt_memcpy(narrow, src->buffer, take);
    narrow[take] = '\0';
    int units = w32_copy_to_wstr((unsigned short*)0, 0, narrow);
    return (unsigned long)(units + 1) * 2;
}
static W32_API int w32_RtlAnsiStringToUnicodeString(
    struct W32EcrtUnicodeString* dst,
    const struct W32EcrtAnsiString* src, int allocate) {
    if (!dst || !src) return W32_STATUS_INVALID_PARAMETER;
    unsigned long needed = w32_RtlxAnsiStringToUnicodeSize(src);
    if (allocate) {
        dst->maximum_length = (unsigned short)needed;
        dst->buffer =
            (unsigned short*)w32_alloc((int)needed, 0);
        if (!dst->buffer) return W32_STATUS_NO_MEMORY;
    } else if (dst->maximum_length < needed - 2) {
        return W32_STATUS_BUFFER_TOO_SMALL;
    }
    char narrow[1024];
    unsigned long take = src->length;
    if (take >= sizeof(narrow)) take = sizeof(narrow) - 1;
    if (src->buffer) w32_ecrt_memcpy(narrow, src->buffer, take);
    narrow[take] = '\0';
    int units = w32_copy_to_wstr(dst->buffer,
                                 dst->maximum_length / 2, narrow);
    dst->length = (unsigned short)(units * 2);
    return W32_STATUS_SUCCESS;
}
static W32_API void* w32_RtlAllocateHeap(void* heap, w32_u32 flags,
                                         unsigned long size) {
    (void)heap;
    return w32_alloc((int)size, (flags & 8) != 0);
}
static W32_API int w32_RtlFreeHeap(void* heap, w32_u32 flags,
                                   void* ptr) {
    (void)heap;
    (void)flags;
    (void)ptr;
    return 1; // bump heap: freed at program exit
}
static W32_API void* w32_RtlReAllocateHeap(void* heap, w32_u32 flags,
                                           void* ptr,
                                           unsigned long size) {
    (void)heap;
    void* next = w32_alloc((int)size, (flags & 8) != 0);
    if (!next) return (void*)0;
    if (ptr) {
        int old_size = w32_alloc_size(ptr);
        unsigned long copy = (unsigned long)old_size < size
                                 ? (unsigned long)old_size
                                 : size;
        w32_ecrt_memcpy(next, ptr, copy);
    }
    return next;
}
static W32_API unsigned long w32_RtlFlushHeaps(void) {
    return 1; // the one bump heap; nothing to flush back
}
static W32_API void w32_RtlAcquireSRWLockExclusive(void** lock) {
    w32_AcquireSRWLockExclusive(lock);
}
static W32_API void w32_RtlReleaseSRWLockExclusive(void** lock) {
    w32_ReleaseSRWLockExclusive(lock);
}
static W32_API void w32_RtlAcquireSRWLockShared(void** lock) {
    w32_AcquireSRWLockShared(lock);
}
static W32_API void w32_RtlReleaseSRWLockShared(void** lock) {
    w32_ReleaseSRWLockShared(lock);
}
typedef int (*W32EcrtRunOnceFn)(void*, void*, void**)
    __attribute__((ms_abi));
static W32_API int w32_RtlRunOnceExecuteOnce(void** once,
                                             W32EcrtRunOnceFn fn,
                                             void* param,
                                             void** context) {
    if (!once || !fn) return W32_STATUS_INVALID_PARAMETER;
    if (*once) {
        if (context) *context = (void*)0;
        return W32_STATUS_SUCCESS;
    }
    void* local_context = (void*)0;
    if (!fn(once, param, &local_context))
        return W32_STATUS_UNSUCCESSFUL;
    *once = (void*)1;
    if (context) *context = local_context;
    return W32_STATUS_SUCCESS;
}
// Version answers stay consistent with GetVersion/GetVersionEx:
// Windows 7 SP1 (6.1 build 7601); see GetVersion for why the
// runtime does not claim Windows 10 yet.
struct W32EcrtOsVersion {
    w32_u32 size;
    w32_u32 major, minor, build, platform;
    unsigned short csd[128];
    unsigned short service_pack_major, service_pack_minor;
    w32_u32 suite_mask;
    unsigned char product_type, reserved;
};
static W32_API int w32_RtlGetVersion(struct W32EcrtOsVersion* info) {
    if (!info || info->size < 276)
        return W32_STATUS_INVALID_PARAMETER;
    w32_u32 size = info->size;
    info->major = 6;
    info->minor = 1;
    info->build = 7601;
    info->platform = 2; // VER_PLATFORM_WIN32_NT
    w32_copy_to_wstr(info->csd, 128, "Service Pack 1");
    if (size >= sizeof(struct W32EcrtOsVersion)) {
        info->service_pack_major = 1;
        info->service_pack_minor = 0;
        info->suite_mask = 0x00000100; // VER_SUITE_SINGLEUSERTS
        info->product_type = 1;        // VER_NT_WORKSTATION
        info->reserved = 0;
    }
    return W32_STATUS_SUCCESS;
}
static W32_API w32_u64 w32_VerSetConditionMask(w32_u64 mask,
                                               w32_u32 type,
                                               unsigned char condition) {
    // Three condition bits per field, at the field's bit offset.
    int shift = 0;
    switch (type) {
    case 0x0000001: shift = 0; break;  // VER_MINORVERSION
    case 0x0000002: shift = 3; break;  // VER_MAJORVERSION
    case 0x0000004: shift = 6; break;  // VER_BUILDNUMBER
    case 0x0000008: shift = 9; break;  // VER_PLATFORMID
    case 0x0000010: shift = 12; break; // VER_SERVICEPACKMINOR
    case 0x0000020: shift = 15; break; // VER_SERVICEPACKMAJOR
    case 0x0000040: shift = 18; break; // VER_SUITENAME
    case 0x0000080: shift = 21; break; // VER_PRODUCT_TYPE
    default: return mask;
    }
    mask &= ~(7ULL << shift);
    mask |= (w32_u64)(condition & 7) << shift;
    return mask;
}
static int w32_ecrt_verify_field(w32_u32 actual, w32_u32 wanted,
                                 int condition) {
    switch (condition) {
    case 1: return actual == wanted; // VER_EQUAL
    case 2: return actual > wanted;  // VER_GREATER
    case 3: return actual >= wanted; // VER_GREATER_EQUAL
    case 4: return actual < wanted;  // VER_LESS
    case 5: return actual <= wanted; // VER_LESS_EQUAL
    case 6: return (actual & wanted) == wanted; // VER_AND
    case 7: return (actual & wanted) != 0;      // VER_OR
    default: return 1;
    }
}
static W32_API int w32_RtlVerifyVersionInfo(
    const struct W32EcrtOsVersion* wanted, w32_u32 type_mask,
    w32_u64 condition_mask) {
    if (!wanted) return W32_STATUS_INVALID_PARAMETER;
    struct {
        w32_u32 type;
        int shift;
        w32_u32 actual;
        w32_u32 wanted;
    } fields[8] = {
        {0x0000001, 0, 1, wanted->minor},
        {0x0000002, 3, 6, wanted->major},
        {0x0000004, 6, 7601, wanted->build},
        {0x0000008, 9, 2, wanted->platform},
        {0x0000010, 12, 0, wanted->service_pack_minor},
        {0x0000020, 15, 1, wanted->service_pack_major},
        {0x0000040, 18, 0x00000100, wanted->suite_mask},
        {0x0000080, 21, 1, wanted->product_type},
    };
    // Major/minor compare as a pair on Windows; field-wise is
    // stricter for ">= 6.1" style checks, so handle that pair
    // together when both are masked with VER_GREATER_EQUAL.
    if ((type_mask & 0x3) == 0x3 &&
        ((condition_mask >> 0) & 7) == 3 &&
        ((condition_mask >> 3) & 7) == 3) {
        if (6 < wanted->major ||
            (6 == wanted->major && 1 < wanted->minor))
            return W32_STATUS_REVISION_MISMATCH;
        type_mask &= ~0x3u;
    }
    for (int i = 0; i < 8; ++i) {
        if (!(type_mask & fields[i].type)) continue;
        int condition =
            (int)((condition_mask >> fields[i].shift) & 7);
        if (!w32_ecrt_verify_field(fields[i].actual, fields[i].wanted,
                                   condition))
            return W32_STATUS_REVISION_MISMATCH;
    }
    return W32_STATUS_SUCCESS;
}
static W32_API void* w32_RtlImageDirectoryEntryToData(
    void* base, int mapped_as_image, unsigned short directory,
    w32_u32* size) {
    if (size) *size = 0;
    if (!base || directory >= 16) return (void*)0;
    const unsigned char* image = (const unsigned char*)base;
    if (image[0] != 'M' || image[1] != 'Z') return (void*)0;
    w32_u32 pe_offset = *(const w32_u32*)(image + 0x3C);
    if (pe_offset > 0x100000) return (void*)0;
    const unsigned char* pe = image + pe_offset;
    if (pe[0] != 'P' || pe[1] != 'E') return (void*)0;
    unsigned short section_count = *(const unsigned short*)(pe + 6);
    unsigned short optional_size = *(const unsigned short*)(pe + 20);
    const unsigned char* optional = pe + 24;
    unsigned short magic = *(const unsigned short*)optional;
    int directories_offset = magic == 0x20B ? 112 : 96;
    if (optional_size < directories_offset + (directory + 1) * 8)
        return (void*)0;
    const unsigned char* entry =
        optional + directories_offset + directory * 8;
    w32_u32 rva = *(const w32_u32*)entry;
    w32_u32 bytes = *(const w32_u32*)(entry + 4);
    if (!rva) return (void*)0;
    if (size) *size = bytes;
    if (mapped_as_image) return (void*)(image + rva);
    // File layout: translate through the section table.
    const unsigned char* sections = optional + optional_size;
    for (int i = 0; i < section_count; ++i) {
        const unsigned char* section = sections + i * 40;
        w32_u32 virtual_size = *(const w32_u32*)(section + 8);
        w32_u32 virtual_address = *(const w32_u32*)(section + 12);
        w32_u32 raw_size = *(const w32_u32*)(section + 16);
        w32_u32 raw_offset = *(const w32_u32*)(section + 20);
        w32_u32 span = virtual_size > raw_size ? virtual_size : raw_size;
        if (rva >= virtual_address && rva < virtual_address + span)
            return (void*)(image + raw_offset + (rva - virtual_address));
    }
    return (void*)(image + rva); // headers are mapped 1:1
}
static W32_API unsigned long w32_RtlNtStatusToDosError(int status) {
    if (status >= 0) return 0;
    switch ((unsigned int)status) {
    case 0xC0000005: return 998;  // ACCESS_VIOLATION
    case 0xC0000008: return 6;    // INVALID_HANDLE
    case 0xC000000D: return 87;   // INVALID_PARAMETER
    case 0xC0000010: return 87;
    case 0xC0000017: return 8;    // NO_MEMORY
    case 0xC0000022: return 5;    // ACCESS_DENIED
    case 0xC0000023: return 122;  // BUFFER_TOO_SMALL
    case 0xC0000034: return 2;    // OBJECT_NAME_NOT_FOUND
    case 0xC0000035: return 183;  // OBJECT_NAME_COLLISION
    case 0xC000003A: return 3;    // OBJECT_PATH_NOT_FOUND
    case 0xC0000043: return 32;   // SHARING_VIOLATION
    case 0xC0000059: return 59;   // REVISION_MISMATCH
    case 0xC0000061: return 5;
    case 0xC00000BB: return 50;   // NOT_SUPPORTED
    case 0xC00000CC: return 2;
    case 0xC0000106: return 206;  // NAME_TOO_LONG
    case 0xC0000135: return 126;  // DLL_NOT_FOUND
    case 0xC0000139: return 127;  // ENTRYPOINT_NOT_FOUND
    case 0xC0000142: return 1114; // DLL_INIT_FAILED
    case 0xC0000225: return 1168; // NOT_FOUND
    default: return 317;          // ERROR_MR_MID_NOT_FOUND
    }
}
static W32_API unsigned long w32_RtlNtStatusToDosErrorNoTeb(
    int status) {
    return w32_RtlNtStatusToDosError(status);
}
static W32_API int w32_RtlIsStateSeparationEnabled(void) {
    return 0; // truthful: no state separation in this runtime
}
static W32_API void w32_RtlGetDeviceFamilyInfoEnum(
    unsigned long long* family, unsigned long long* form) {
    if (family) *family = 3; // desktop
    if (form) *form = 0;     // unknown form factor
}
static W32_API int w32_RtlQueryResourcePolicy(void* name, void* out) {
    (void)name;
    (void)out;
    return W32_STATUS_NOT_SUPPORTED;
}
static W32_API int w32_RtlGetNativeSystemInformation(
    int info_class, void* buffer, unsigned long size,
    unsigned long* returned) {
    if (!buffer) return W32_STATUS_INVALID_PARAMETER;
    struct sagami_system_info info;
    w32_ecrt_memset(&info, 0, sizeof(info));
    sagami_system_info(&info);
    if (info_class == 0) { // SystemBasicInformation
        if (size < 64) return W32_STATUS_BUFFER_TOO_SMALL;
        unsigned char* out = (unsigned char*)buffer;
        w32_ecrt_memset(out, 0, 64);
        *(w32_u32*)(out + 4) = 156250;  // timer resolution (100ns)
        *(w32_u32*)(out + 8) = 4096;    // page size
        *(w32_u32*)(out + 12) =
            info.total_memory_kib / 4;  // physical pages
        *(w32_u32*)(out + 24) = 65536;  // allocation granularity
        *(void**)(out + 32) = (void*)0x10000;
        *(void**)(out + 40) = (void*)0x7FFFFFFFFFFFULL;
        *(unsigned long long*)(out + 48) = 1; // processor mask
        out[56] = 1;                          // processors
        if (returned) *returned = 64;
        return W32_STATUS_SUCCESS;
    }
    if (info_class == 1) { // SystemProcessorInformation
        if (size < 12) return W32_STATUS_BUFFER_TOO_SMALL;
        unsigned char* out = (unsigned char*)buffer;
        w32_ecrt_memset(out, 0, 12);
        *(unsigned short*)(out + 0) = 9; // PROCESSOR_ARCHITECTURE_AMD64
        *(unsigned short*)(out + 2) = 6; // level
        *(unsigned short*)(out + 4) = 0; // revision
        *(unsigned short*)(out + 6) = 1; // processors
        if (returned) *returned = 12;
        return W32_STATUS_SUCCESS;
    }
    if (info_class == 3) { // SystemTimeOfDayInformation
        if (size < 48) return W32_STATUS_BUFFER_TOO_SMALL;
        unsigned char* out = (unsigned char*)buffer;
        w32_ecrt_memset(out, 0, 48);
        long long boot = w32_ecrt_wall_epoch() - info.uptime_seconds;
        *(long long*)(out + 0) =
            (boot + 11644473600LL) * 10000000LL; // boot time
        *(long long*)(out + 8) =
            (w32_ecrt_wall_epoch() + 11644473600LL) * 10000000LL;
        *(long long*)(out + 16) =
            (long long)info.uptime_seconds * 10000000LL;
        if (returned) *returned = 48;
        return W32_STATUS_SUCCESS;
    }
    return W32_STATUS_INVALID_INFO_CLASS;
}
struct W32EcrtRtlBuffer {
    unsigned char* buffer;
    unsigned char* static_buffer;
    unsigned long size;
    unsigned long static_size;
    unsigned long reserved_size;
    void* reserved_malloc;
};
static W32_API int w32_RtlpEnsureBufferSize(
    w32_u32 flags, struct W32EcrtRtlBuffer* buffer,
    unsigned long needed) {
    (void)flags;
    if (!buffer) return W32_STATUS_INVALID_PARAMETER;
    if (buffer->size >= needed) return W32_STATUS_SUCCESS;
    unsigned char* fresh = (unsigned char*)w32_alloc((int)needed, 0);
    if (!fresh) return W32_STATUS_NO_MEMORY;
    if (buffer->buffer && buffer->size)
        w32_ecrt_memcpy(fresh, buffer->buffer, buffer->size);
    buffer->buffer = fresh;
    buffer->size = needed;
    return W32_STATUS_SUCCESS;
}
static W32_API int w32_RtlFormatCurrentUserKeyPath(
    struct W32EcrtUnicodeString* out) {
    if (!out) return W32_STATUS_INVALID_PARAMETER;
    // The runtime's single user identity, in registry-path form.
    const char* path =
        "\\REGISTRY\\USER\\S-1-5-21-1000-1000-1000-1000";
    int units = w32_copy_to_wstr((unsigned short*)0, 0, path);
    out->maximum_length = (unsigned short)((units + 1) * 2);
    out->buffer =
        (unsigned short*)w32_alloc(out->maximum_length, 0);
    if (!out->buffer) return W32_STATUS_NO_MEMORY;
    w32_copy_to_wstr(out->buffer, units + 1, path);
    out->length = (unsigned short)(units * 2);
    return W32_STATUS_SUCCESS;
}
static W32_API int w32_RtlDosPathNameToNtPathName_U_WithStatus(
    const unsigned short* dos, struct W32EcrtUnicodeString* nt,
    unsigned short** file_part, void* relative) {
    (void)relative;
    if (!dos || !nt) return W32_STATUS_INVALID_PARAMETER;
    // C:\path -> \??\C:\path ; \\server\share -> \??\UNC\server\share
    int unc = dos[0] == '\\' && dos[1] == '\\';
    const char* prefix = unc ? "\\??\\UNC" : "\\??\\";
    int prefix_units = w32_strlen(prefix);
    unsigned long dos_units = w32_ecrt_wcslen(dos);
    unsigned long skip = unc ? 1 : 0;
    unsigned long total = prefix_units + dos_units - skip;
    nt->maximum_length = (unsigned short)((total + 1) * 2);
    nt->buffer = (unsigned short*)w32_alloc(nt->maximum_length, 0);
    if (!nt->buffer) return W32_STATUS_NO_MEMORY;
    w32_copy_to_wstr(nt->buffer, prefix_units + 1, prefix);
    for (unsigned long i = 0; i < dos_units - skip; ++i)
        nt->buffer[prefix_units + i] = dos[skip + i];
    nt->buffer[total] = 0;
    nt->length = (unsigned short)(total * 2);
    if (file_part) {
        *file_part = nt->buffer;
        for (unsigned long i = 0; i < total; ++i)
            if (nt->buffer[i] == '\\') *file_part = nt->buffer + i + 1;
        if ((*file_part)[0] == 0) *file_part = (unsigned short*)0;
    }
    return W32_STATUS_SUCCESS;
}
static W32_API int w32_RtlNtPathNameToDosPathName(
    w32_u32 flags, struct W32EcrtUnicodeString* path,
    unsigned short** file_part, void* relative) {
    (void)flags;
    (void)relative;
    if (!path || !path->buffer) return 0;
    // Strip a leading \??\ (or \??\UNC\ -> \\) in place.
    unsigned long units = path->length / 2;
    unsigned long strip = 0;
    if (units >= 4 && path->buffer[0] == '\\' &&
        path->buffer[1] == '?' && path->buffer[2] == '?' &&
        path->buffer[3] == '\\') {
        strip = 4;
        if (units >= 8 && path->buffer[4] == 'U' &&
            path->buffer[5] == 'N' && path->buffer[6] == 'C' &&
            path->buffer[7] == '\\') {
            // \??\UNC\server -> \\server : keep one backslash.
            path->buffer[3] = '\\';
            strip = 7;
            // Move from index 7 so buffer[3..] becomes \\server.
            for (unsigned long i = 7; i < units; ++i)
                path->buffer[i - 4] = path->buffer[i];
            units -= 4;
            path->length = (unsigned short)(units * 2);
            if (units * 2 + 2 <= path->maximum_length)
                path->buffer[units] = 0;
            strip = 0;
        }
    }
    if (strip) {
        for (unsigned long i = strip; i < units; ++i)
            path->buffer[i - strip] = path->buffer[i];
        units -= strip;
        path->length = (unsigned short)(units * 2);
        if (units * 2 + 2 <= path->maximum_length)
            path->buffer[units] = 0;
    }
    if (file_part) {
        *file_part = path->buffer;
        for (unsigned long i = 0; i < units; ++i)
            if (path->buffer[i] == '\\')
                *file_part = path->buffer + i + 1;
        if ((*file_part)[0] == 0) *file_part = (unsigned short*)0;
    }
    return 1;
}
// WNF (Windows Notification Facility) has no counterpart here;
// fail with a real NTSTATUS instead of the stub's fake success.
static W32_API int w32_RtlPublishWnfStateData(void* name, void* type,
                                              const void* buffer,
                                              w32_u32 length,
                                              const void* scope) {
    (void)name;
    (void)type;
    (void)buffer;
    (void)length;
    (void)scope;
    return W32_STATUS_NOT_SUPPORTED;
}
// Real signature (5 args, callback form):
// RtlQueryWnfStateData(PWNF_CHANGE_STAMP, WNF_STATE_NAME,
//   PWNF_USER_CALLBACK, PVOID context, PWNF_TYPE_ID).
// The previous 6-arg form wrote through a garbage 6th argument and
// page-faulted Explorer (cr2 in its .rdata).
static W32_API int w32_RtlQueryWnfStateData(w32_u32* stamp,
                                            w32_u64 name,
                                            void* callback,
                                            void* context,
                                            void* type) {
    (void)name;
    (void)callback;
    (void)context;
    (void)type;
    if (stamp) *stamp = 0;
    return W32_STATUS_NOT_SUPPORTED;
}
// NtQuerySystemInformation for the classes with a real backing
// here; anything else is STATUS_NOT_SUPPORTED, never fake success.
static W32_API int w32_NtQuerySystemInformation(w32_u32 info_class,
                                                void* buffer,
                                                w32_u32 length,
                                                w32_u32* return_length) {
    unsigned char* out = (unsigned char*)buffer;
    w32_u32 needed = 0;
    if (info_class == 0) needed = 64;       // SystemBasicInformation
    else if (info_class == 3) needed = 48;  // SystemTimeOfDayInformation
    else if (info_class == 5) needed = 256; // SystemProcessInformation
    else return W32_STATUS_NOT_SUPPORTED;
    if (return_length) *return_length = needed;
    if (!buffer || length < needed)
        return (int)0xC0000004; // STATUS_INFO_LENGTH_MISMATCH
    for (w32_u32 i = 0; i < needed; ++i) out[i] = 0;
    if (info_class == 0) {
        // Reserved, TimerResolution, PageSize, NumberOfPhysicalPages,
        // LowestPhysicalPageNumber, HighestPhysicalPageNumber,
        // AllocationGranularity, MinimumUserModeAddress,
        // MaximumUserModeAddress, ActiveProcessorsAffinityMask,
        // NumberOfProcessors.
        *(w32_u32*)(out + 4) = 156250;      // 15.625ms in 100ns
        *(w32_u32*)(out + 8) = 4096;
        *(w32_u32*)(out + 12) = 262144;     // 1 GiB of pages
        *(w32_u32*)(out + 20) = 262143;
        *(w32_u32*)(out + 24) = 65536;
        *(void**)(out + 32) = (void*)0x10000;
        *(void**)(out + 40) = (void*)0x7FFFFFFFFFFFull;
        *(w32_u64*)(out + 48) = 1;
        out[56] = 1; // NumberOfProcessors
    } else if (info_class == 5) {
        // One process entry, NextEntryOffset = 0 (end of list).
        *(w32_u32*)(out + 4) = 1;           // NumberOfThreads
        *(w32_u64*)(out + 80) = 4;          // UniqueProcessId-ish slot
    }
    return 0; // STATUS_SUCCESS
}
// WinLangdb: the ja-JP profile this runtime reports already exists;
// ensuring it is a no-op success.
static W32_API int w32_EnsureLanguageProfileExists(void) { return 0; }
static W32_API int w32_RtlSubscribeWnfStateChangeNotification(
    void** subscription, w32_u64 name, w32_u32 stamp, void* callback,
    void* context, void* type, w32_u32 group, w32_u32 reserved) {
    (void)name;
    (void)stamp;
    (void)callback;
    (void)context;
    (void)type;
    (void)group;
    (void)reserved;
    if (subscription) *subscription = (void*)0;
    return W32_STATUS_NOT_SUPPORTED;
}
static W32_API int w32_RtlUnsubscribeWnfNotificationWaitForCompletion(
    void* subscription) {
    (void)subscription;
    return W32_STATUS_NOT_SUPPORTED;
}

// WinSqm is Windows Software Quality Metrics telemetry. This
// system has no telemetry opt-in and no collection endpoint, so
// the truthful behaviour is: not opted in, and every record
// handed to the stream is discarded. That is also what Windows
// does on a machine where SQM is disabled; it is not a success
// fake, because nothing is recorded anywhere.
static W32_API __attribute__((used)) int w32_WinSqmIsOptedIn(void) {
    return 0; // FALSE: no telemetry opt-in on this system
}
static W32_API __attribute__((used)) int w32_WinSqmAddToStream(
    void* stream, void* size, void* data, void* extra) {
    (void)stream; (void)size; (void)data; (void)extra;
    return 0; // discarded: telemetry is off
}
static W32_API __attribute__((used)) int w32_WinSqmAddToStreamEx(
    void* handle, void* stream, void* size, void* data) {
    (void)handle; (void)stream; (void)size; (void)data;
    return 0;
}
static W32_API __attribute__((used)) int w32_WinSqmSetDWORD(
    void* handle, void* id, void* value, void* extra) {
    (void)handle; (void)id; (void)value; (void)extra;
    return 0;
}
static W32_API __attribute__((used)) int w32_WinSqmIncrementDWORD(
    void* handle, void* id, void* value, void* extra) {
    (void)handle; (void)id; (void)value; (void)extra;
    return 0;
}

// NT system services without a backing implementation fail honestly
// with STATUS_NOT_SUPPORTED instead of falling through to the logging
// stub, whose zero return would look like STATUS_SUCCESS.
#define W32_NT_UNSUPPORTED(name)                                       \
    static W32_API __attribute__((used)) int w32_##name(void* a, void* b, void* c, void* d, \
                                  void* e, void* f, void* g,          \
                                  void* h) {                           \
        (void)a; (void)b; (void)c; (void)d;                            \
        (void)e; (void)f; (void)g; (void)h;                            \
        return W32_STATUS_NOT_SUPPORTED;                               \
    }
W32_NT_UNSUPPORTED(ZwQuerySystemInformation)
W32_NT_UNSUPPORTED(ZwQueryDirectoryFile)
W32_NT_UNSUPPORTED(ZwOpenFile)
W32_NT_UNSUPPORTED(ZwEnumerateKey)
W32_NT_UNSUPPORTED(ZwCreateFile)
W32_NT_UNSUPPORTED(ZwQueryInformationFile)
W32_NT_UNSUPPORTED(ZwCreateSection)
W32_NT_UNSUPPORTED(ZwQueryInformationProcess)
W32_NT_UNSUPPORTED(ZwSetInformationProcess)
W32_NT_UNSUPPORTED(ZwUnmapViewOfSection)
W32_NT_UNSUPPORTED(ZwMapViewOfSection)
W32_NT_UNSUPPORTED(ZwQueryValueKey)
W32_NT_UNSUPPORTED(ZwOpenKey)
W32_NT_UNSUPPORTED(ZwClose)
W32_NT_UNSUPPORTED(NtOpenThreadToken)
W32_NT_UNSUPPORTED(NtClose)
W32_NT_UNSUPPORTED(NtQueryInformationToken)
W32_NT_UNSUPPORTED(NtOpenProcessToken)
W32_NT_UNSUPPORTED(NtSetSystemInformation)
W32_NT_UNSUPPORTED(NtSetInformationProcess)
W32_NT_UNSUPPORTED(NtQueryInformationProcess)
W32_NT_UNSUPPORTED(NtSetThreadExecutionState)
W32_NT_UNSUPPORTED(NtQueryWnfStateData)
W32_NT_UNSUPPORTED(LdrResSearchResource)
#undef W32_NT_UNSUPPORTED
