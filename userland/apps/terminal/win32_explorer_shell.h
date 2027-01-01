#pragma once
// Win32 runtime: shell32 / shcore / shlwapi / oleaut32 / propsys
// surface a shell program (Explorer class) needs beyond
// win32_shell.h and win32_notepad.h. Include AFTER
// win32_notepad.h and BEFORE win32_symbols.h; the symbol list to
// register is at the bottom of this file, and
// w32_explorer_shell_reset() belongs in w32_reset_runtime().
//
// Same rule as the other headers: real behaviour within the
// model (single thread, bump heap, C:\ paths mapped under /tmp
// by w32_map_path, PIDL/known-folder helpers from win32_shell.h),
// or the Windows error code. Nothing returns a fake success:
// no tray, no icon-resource parsing, no WinRT, no second thread
// and no property-schema files exist here, and the calls that
// need them say so.
//
// OLEAUT32 ordinals follow the real export table (verified
// against published ordinal lists): #2 SysAllocString,
// #3 SysReAllocString, #4 SysAllocStringLen,
// #5 SysReAllocStringLen, #6 SysFreeString, #7 SysStringLen,
// #8 VariantInit, #9 VariantClear, #10 VariantCopy,
// #11 VariantCopyInd, #12 VariantChangeType,
// #13 VariantTimeToDosDateTime, #14 DosDateTimeToVariantTime,
// #15 SafeArrayCreate, #16 SafeArrayDestroy, #17 SafeArrayGetDim,
// #18 SafeArrayGetElemsize, #19 SafeArrayGetUBound,
// #20 SafeArrayGetLBound, #21 SafeArrayLock, #22 SafeArrayUnlock,
// #23 SafeArrayAccessData, #24 SafeArrayUnaccessData,
// #25 SafeArrayGetElement, #26 SafeArrayPutElement,
// #27 SafeArrayCopy, #147 VariantChangeTypeEx. In particular
// #8/#9 are NOT SysAllocStringLen/SysReAllocStringLen and
// #15/#16/#23/#24 are SafeArray, not Variant, entry points.

// W32_ES_API is ms_abi: every function a real program can reach
// (imports and COM vtable slots alike) must use it, because the
// caller passes `this`/arguments in rcx/rdx/r8/r9. Vtable slots
// once pointed at SysV helpers and only worked while rdi happened
// to hold the object pointer; the genuine Explorer faulted in
// AddRef with rdi=1 during tray layout. W32_ES_HELPER is for
// internal calls only.
#define W32_ES_API static W32_API __attribute__((used))
#define W32_ES_HELPER static __attribute__((used))

#define W32_ES_E_NOTIMPL W32_E_NOTIMPL
#define W32_ES_HR_WIN32(e) W32_HRESULT_FROM_WIN32(e)

// ---- small helpers ---------------------------------------------------
W32_ES_HELPER void w32_es_zero(void* ptr, int size) {
    unsigned char* p = (unsigned char*)ptr;
    for (int i = 0; i < size; ++i) p[i] = 0;
}
W32_ES_HELPER void w32_es_copy(void* dst, const void* src, int size) {
    unsigned char* d = (unsigned char*)dst;
    const unsigned char* s = (const unsigned char*)src;
    for (int i = 0; i < size; ++i) d[i] = s[i];
}
W32_ES_HELPER int w32_es_lower(int ch) {
    return ch >= 'A' && ch <= 'Z' ? ch + 32 : ch;
}
W32_ES_HELPER int w32_es_streq(const char* a, const char* b) {
    return w32_shell_streq(a, b);
}
// Narrow a wide string (UTF-8 preserved, like w32_copy_wstr).
W32_ES_HELPER void w32_es_narrow(char* dst, int cap,
                                 const unsigned short* src) {
    if (src) w32_copy_wstr(dst, cap, src);
    else if (cap > 0) dst[0] = '\0';
}
// Wide string in CoTaskMem (caller frees with CoTaskMemFree).
W32_ES_HELPER unsigned short* w32_es_dup_wide(const char* text) {
    return w32_shell_dup_wstr(text ? text : "");
}
W32_ES_HELPER char* w32_es_dup_narrow(const char* text) {
    int len = w32_strlen(text);
    char* out = (char*)w32_alloc(len + 1, 0);
    if (out) w32_copy_str(out, len + 1, text);
    return out;
}
// Format a signed/unsigned 64-bit integer in decimal.
W32_ES_HELPER void w32_es_format_i64(char* out, int cap, w32_i64 value) {
    char tmp[24];
    int n = 0;
    int neg = value < 0;
    w32_u64 v = neg ? (w32_u64)(-(value + 1)) + 1 : (w32_u64)value;
    if (v == 0) tmp[n++] = '0';
    while (v) {
        tmp[n++] = (char)('0' + (int)(v % 10));
        v /= 10;
    }
    int pos = 0;
    if (neg && pos + 1 < cap) out[pos++] = '-';
    while (n > 0 && pos + 1 < cap) out[pos++] = tmp[--n];
    if (cap > 0) out[pos] = '\0';
}
W32_ES_HELPER void w32_es_format_u64(char* out, int cap, w32_u64 value) {
    char tmp[24];
    int n = 0;
    if (value == 0) tmp[n++] = '0';
    while (value) {
        tmp[n++] = (char)('0' + (int)(value % 10));
        value /= 10;
    }
    int pos = 0;
    while (n > 0 && pos + 1 < cap) out[pos++] = tmp[--n];
    if (cap > 0) out[pos] = '\0';
}
// Decimal formatting for doubles: enough for display/conversion
// round-trips of ordinary values, not a full printf %g.
W32_ES_HELPER void w32_es_format_double(char* out, int cap, double value) {
    if (value != value) { w32_copy_str(out, cap, "NaN"); return; }
    int pos = 0;
    if (value < 0) {
        if (pos + 1 < cap) out[pos++] = '-';
        value = -value;
    }
    if (value > 1.0e15) { // fall back to exponent form
        int exp = 0;
        while (value >= 10.0) { value /= 10.0; ++exp; }
        char mant[32];
        w32_es_format_double(mant, sizeof(mant), value);
        w32_copy_str(out + pos, cap - pos, mant);
        int len = w32_strlen(out);
        if (len + 2 < cap) {
            out[len++] = 'e';
            out[len] = '\0';
            char num[16];
            w32_es_format_i64(num, sizeof(num), exp);
            w32_shell_cat(out, cap, num);
        }
        return;
    }
    w32_u64 whole = (w32_u64)value;
    char num[32];
    w32_es_format_u64(num, sizeof(num), whole);
    w32_copy_str(out + pos, cap - pos, num);
    double frac = value - (double)whole;
    if (frac > 0.0000005) {
        int len = w32_strlen(out);
        if (len + 1 < cap) {
            out[len++] = '.';
            out[len] = '\0';
            for (int i = 0; i < 6 && frac > 0.0000005; ++i) {
                frac *= 10.0;
                int digit = (int)frac;
                if (digit > 9) digit = 9;
                frac -= digit;
                len = w32_strlen(out);
                if (len + 1 < cap) {
                    out[len++] = (char)('0' + digit);
                    out[len] = '\0';
                }
            }
            // Trim trailing zeros.
            len = w32_strlen(out);
            while (len > 0 && out[len - 1] == '0') out[--len] = '\0';
            if (len > 0 && out[len - 1] == '.') out[--len] = '\0';
        }
    }
}
// Parse a decimal number; returns 1 when the whole string (bar
// surrounding blanks) was consumed.
W32_ES_HELPER int w32_es_parse_double(const char* text, double* out) {
    if (!text) return 0;
    int i = 0;
    while (text[i] == ' ' || text[i] == '\t') ++i;
    int neg = 0;
    if (text[i] == '+' || text[i] == '-') neg = text[i++] == '-';
    double value = 0;
    int digits = 0;
    while (text[i] >= '0' && text[i] <= '9') {
        value = value * 10.0 + (text[i++] - '0');
        ++digits;
    }
    if (text[i] == '.') {
        ++i;
        double scale = 0.1;
        while (text[i] >= '0' && text[i] <= '9') {
            value += (text[i++] - '0') * scale;
            scale /= 10.0;
            ++digits;
        }
    }
    if (!digits) return 0;
    if (text[i] == 'e' || text[i] == 'E') {
        ++i;
        int eneg = 0;
        if (text[i] == '+' || text[i] == '-') eneg = text[i++] == '-';
        int exp = 0, edigits = 0;
        while (text[i] >= '0' && text[i] <= '9') {
            exp = exp * 10 + (text[i++] - '0');
            ++edigits;
        }
        if (!edigits) return 0;
        while (exp-- > 0) value = eneg ? value / 10.0 : value * 10.0;
    }
    while (text[i] == ' ' || text[i] == '\t') ++i;
    if (text[i]) return 0;
    *out = neg ? -value : value;
    return 1;
}
W32_ES_HELPER int w32_es_parse_i64(const char* text, w32_i64* out) {
    double value;
    if (!w32_es_parse_double(text, &value)) return 0;
    *out = (w32_i64)value;
    return 1;
}

// Interface IDs used below (documented Windows values).
static const W32Guid w32_es_iid_shell_item __attribute__((used)) = {
    0x43826D1Eu, 0xE718, 0x42EE,
    {0xBC, 0x55, 0xA1, 0xE2, 0x61, 0xC3, 0x7B, 0xFE}};
static const W32Guid w32_es_iid_shell_item2 __attribute__((used)) = {
    0x7E9FB0D3u, 0x919F, 0x4307,
    {0xAB, 0x2E, 0x9B, 0x18, 0x60, 0x31, 0x0C, 0x93}};
static const W32Guid w32_es_iid_property_store __attribute__((used)) = {
    0x886D8EEBu, 0x8CF2, 0x4446,
    {0x8D, 0x02, 0xCD, 0xBA, 0x1D, 0xBD, 0xCF, 0x99}};
static const W32Guid w32_es_iid_property_description
    __attribute__((used)) = {0xF2275480u, 0xF782, 0x4291,
                              {0xBD, 0x94, 0x36, 0xF9, 0x15, 0xD9, 0xA3, 0xEC}};
static const W32Guid w32_es_iid_stream __attribute__((used)) = {
    0x0000000Cu, 0x0000, 0x0000,
    {0xC0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static const W32Guid w32_es_iid_sequential_stream __attribute__((used)) = {
    0x0B733A30u, 0x2A1C, 0x11CE,
    {0xAD, 0xE5, 0x00, 0xAA, 0x00, 0x44, 0x77, 0x3D}};
// BHID_SFObject / BHID_EnumItems (shobjidl).
static const W32Guid w32_es_bhid_sf_object __attribute__((used)) = {
    0x3981E224u, 0xF559, 0x11D3,
    {0x8E, 0x3A, 0x00, 0xC0, 0x4F, 0x68, 0x37, 0xD5}};
static const W32Guid w32_es_bhid_enum_items __attribute__((used)) = {
    0x94F60519u, 0x2850, 0x4924,
    {0xAA, 0x5A, 0xD1, 0x5E, 0x84, 0x86, 0x80, 0x39}};

// Generic COM reference counting for the objects in this file.
// The bump heap reclaims memory at program exit, so Release only
// tracks the count, exactly like win32_shell.h folders.
struct W32EsCom {
    void** vtbl;
    int refs;
};
W32_ES_API w32_u32 w32_es_com_add_ref(void* self) {
    struct W32EsCom* com = (struct W32EsCom*)self;
    return (w32_u32)++com->refs;
}
W32_ES_API w32_u32 w32_es_com_release(void* self) {
    struct W32EsCom* com = (struct W32EsCom*)self;
    int refs = --com->refs;
    return refs > 0 ? (w32_u32)refs : 0;
}
// Unimplemented vtable slot. x64 callers clean the stack, so one
// stub serves every arity; the slot returns E_NOTIMPL honestly.
W32_ES_API w32_hresult w32_es_notimpl_slot(void* self) {
    (void)self;
    return W32_E_NOTIMPL;
}

// ---- oleaut32: BSTR --------------------------------------------------
// BSTR layout: DWORD byte length, UTF-16 text, NUL terminator;
// the returned pointer addresses the text.
W32_ES_API unsigned short* w32_SysAllocStringLen(
    const unsigned short* text, w32_u32 length) {
    unsigned char* block =
        (unsigned char*)w32_alloc(4 + ((int)length + 1) * 2, 1);
    if (!block) return (unsigned short*)0;
    w32_u32 bytes = length * 2;
    for (int i = 0; i < 4; ++i)
        block[i] = (unsigned char)(bytes >> (i * 8));
    unsigned short* out = (unsigned short*)(block + 4);
    for (w32_u32 i = 0; i < length; ++i) out[i] = text ? text[i] : 0;
    out[length] = 0;
    return out;
}
W32_ES_API unsigned short* w32_SysAllocString(
    const unsigned short* text) {
    if (!text) return (unsigned short*)0;
    return w32_SysAllocStringLen(text, (w32_u32)w32_wstrlen(text));
}
W32_ES_API w32_u32 w32_SysStringLen(const unsigned short* text) {
    if (!text) return 0;
    const unsigned char* at = (const unsigned char*)text - 4;
    w32_u32 bytes = at[0] | ((w32_u32)at[1] << 8) |
                    ((w32_u32)at[2] << 16) | ((w32_u32)at[3] << 24);
    return bytes / 2;
}
W32_ES_API w32_u32 w32_SysStringByteLen(const unsigned short* text) {
    return w32_SysStringLen(text) * 2;
}
W32_ES_API unsigned short* w32_SysAllocStringByteLen(const char* text,
                                                     w32_u32 bytes) {
    unsigned char* block =
        (unsigned char*)w32_alloc(4 + (int)bytes + 2, 1);
    if (!block) return (unsigned short*)0;
    for (int i = 0; i < 4; ++i)
        block[i] = (unsigned char)(bytes >> (i * 8));
    unsigned char* out = block + 4;
    for (w32_u32 i = 0; i < bytes; ++i) out[i] = text ? (unsigned char)text[i] : 0;
    out[bytes] = 0;
    out[bytes + 1] = 0;
    return (unsigned short*)out;
}
W32_ES_API void w32_SysFreeString(unsigned short* text) {
    (void)text; // bump heap: reclaimed at program exit
}
W32_ES_API int w32_SysReAllocStringLen(unsigned short** text,
                                       const unsigned short* source,
                                       w32_u32 length) {
    if (!text) return 0;
    unsigned short* fresh = w32_SysAllocStringLen(source, length);
    if (!fresh) return 0; // original left untouched, like Windows
    *text = fresh;
    return 1;
}
W32_ES_API int w32_SysReAllocString(unsigned short** text,
                                    const unsigned short* source) {
    if (!text) return 0;
    if (!source) {
        *text = (unsigned short*)0;
        return 1;
    }
    return w32_SysReAllocStringLen(text, source,
                                   (w32_u32)w32_wstrlen(source));
}

// ---- oleaut32: VARIANT / PROPVARIANT ---------------------------------
// VARTYPE values used here: EMPTY 0, NULL 1, I2 2, I4 3, R4 4,
// R8 5, CY 6, DATE 7, BSTR 8, DISPATCH 9, ERROR 10, BOOL 11,
// VARIANT 12, UNKNOWN 13, DECIMAL 14, I1 16, UI1 17, UI2 18,
// UI4 19, I8 20, UI8 21, INT 22, UINT 23, LPSTR 30, LPWSTR 31,
// FILETIME 64, BLOB 65, CLSID 72; VECTOR 0x1000, ARRAY 0x2000,
// BYREF 0x4000.
// PROPVARIANT is 16 bytes; VARIANT is 24 (16-byte union).
struct W32EsPropVariant {
    w32_u16 vt;
    w32_u16 reserved1;
    w32_u16 reserved2;
    w32_u16 reserved3;
    union {
        char cval;
        unsigned char bval;
        short ival;
        unsigned short uival;
        int lval;
        w32_u32 ulval;
        w32_i64 hval;
        w32_u64 uhval;
        float fltval;
        double dblval;
        short boolval;
        void* ptr;
        unsigned short* pwszval;
        char* pszval;
        w32_u64 filetime;
        unsigned char bytes[8];
    } value;
};
struct W32EsVariant {
    w32_u16 vt;
    w32_u16 reserved1;
    w32_u16 reserved2;
    w32_u16 reserved3;
    union {
        char cval;
        unsigned char bval;
        short ival;
        unsigned short uival;
        int lval;
        w32_u32 ulval;
        w32_i64 hval;
        w32_u64 uhval;
        float fltval;
        double dblval;
        short boolval;
        void* ptr;
        unsigned short* bstrval;
        unsigned char bytes[16];
    } value;
};
_Static_assert(sizeof(struct W32EsPropVariant) == 16, "PROPVARIANT size");
_Static_assert(sizeof(struct W32EsVariant) == 24, "VARIANT size");

W32_ES_HELPER int w32_es_vt_is_string(w32_u32 vt) {
    return vt == 8 || vt == 30 || vt == 31; // BSTR / LPSTR / LPWSTR
}
// Release owned data of a PROPVARIANT (arena heap: mostly a
// no-op, but COM pointers are Released for real).
W32_ES_HELPER void w32_es_propvariant_release(
    struct W32EsPropVariant* variant) {
    if (!variant) return;
    w32_u32 vt = variant->vt;
    if ((vt == 9 || vt == 13) && variant->value.ptr) {
        void** vtbl = *(void***)variant->value.ptr;
        typedef w32_u32 (*ReleaseFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[2])
            ((ReleaseFn)vtbl[2])(variant->value.ptr);
    }
    w32_es_zero(variant, (int)sizeof(*variant));
}
W32_ES_HELPER w32_hresult w32_es_propvariant_copy(
    struct W32EsPropVariant* dst, const struct W32EsPropVariant* src) {
    if (!dst || !src) return W32_E_POINTER;
    w32_es_propvariant_release(dst);
    *dst = *src;
    w32_u32 vt = src->vt;
    if (vt == 8 && src->value.pwszval) { // VT_BSTR: deep copy
        dst->value.pwszval = w32_SysAllocStringLen(
            src->value.pwszval, w32_SysStringLen(src->value.pwszval));
        if (!dst->value.pwszval) return W32_E_OUTOFMEMORY;
    } else if (vt == 31 && src->value.pwszval) { // VT_LPWSTR
        dst->value.pwszval = w32_es_dup_wide("");
        char narrow[1024];
        w32_es_narrow(narrow, sizeof(narrow), src->value.pwszval);
        dst->value.pwszval = w32_es_dup_wide(narrow);
        if (!dst->value.pwszval) return W32_E_OUTOFMEMORY;
    } else if (vt == 30 && src->value.pszval) { // VT_LPSTR
        dst->value.pszval = w32_es_dup_narrow(src->value.pszval);
        if (!dst->value.pszval) return W32_E_OUTOFMEMORY;
    } else if ((vt == 9 || vt == 13) && src->value.ptr) {
        void** vtbl = *(void***)src->value.ptr;
        typedef w32_u32 (*AddRefFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[1]) ((AddRefFn)vtbl[1])(src->value.ptr);
    } else if ((vt & 0x1000u) && src->value.ptr) {
        // VT_VECTOR: { DWORD cElems; pointer } with element data.
        // Only string vectors are deep-copied; other vectors copy
        // the element block (elements are plain data there).
        const unsigned char* head = (const unsigned char*)src->value.ptr;
        w32_u32 count = head[0] | ((w32_u32)head[1] << 8) |
                        ((w32_u32)head[2] << 16) | ((w32_u32)head[3] << 24);
        const void* elems = *(void* const*)(head + 8);
        w32_u32 elem_vt = vt & 0x0FFFu;
        int elem_size = elem_vt == 31 || elem_vt == 30 || elem_vt == 8
                            ? 8
                        : elem_vt == 20 || elem_vt == 21 || elem_vt == 5
                            ? 8
                        : elem_vt == 3 || elem_vt == 19 || elem_vt == 4
                            ? 4
                        : elem_vt == 2 || elem_vt == 18 || elem_vt == 11
                            ? 2
                            : 1;
        unsigned char* copy_head = (unsigned char*)w32_alloc(16, 1);
        void* copy_elems =
            w32_alloc((int)count * elem_size > 0
                          ? (int)count * elem_size
                          : 8,
                      1);
        if (!copy_head || !copy_elems) return W32_E_OUTOFMEMORY;
        for (int i = 0; i < 4; ++i)
            copy_head[i] = (unsigned char)(count >> (i * 8));
        *(void**)(copy_head + 8) = copy_elems;
        if (elems)
            w32_es_copy(copy_elems, elems, (int)count * elem_size);
        if (elem_vt == 31 || elem_vt == 8) {
            unsigned short** strings = (unsigned short**)copy_elems;
            for (w32_u32 i = 0; i < count; ++i) {
                if (!strings[i]) continue;
                char narrow[1024];
                w32_es_narrow(narrow, sizeof(narrow), strings[i]);
                strings[i] = elem_vt == 8
                                 ? w32_SysAllocString(
                                       (const unsigned short*)0)
                                 : w32_es_dup_wide(narrow);
                if (elem_vt == 8) {
                    unsigned short wide[512];
                    w32_copy_to_wstr(wide, 512, narrow);
                    strings[i] = w32_SysAllocString(wide);
                }
            }
        }
        dst->value.ptr = copy_head;
    }
    return W32_S_OK;
}
// Numeric value of a variant/propvariant. kind: 0 = not numeric.
W32_ES_HELPER int w32_es_vt_number(w32_u32 vt, const void* value,
                                   double* out) {
    const struct W32EsPropVariant* v = (const struct W32EsPropVariant*)0;
    (void)v;
    // value points at the 8-byte union of either struct.
    const unsigned char* at = (const unsigned char*)value;
    w32_u64 raw = 0;
    for (int i = 0; i < 8; ++i) raw |= (w32_u64)at[i] << (i * 8);
    switch (vt) {
    case 16: *out = (char)raw; return 1;          // I1
    case 17: *out = (unsigned char)raw; return 1; // UI1
    case 2: *out = (short)raw; return 1;          // I2
    case 18: *out = (unsigned short)raw; return 1;
    case 11: *out = raw ? -1 : 0; return 1;       // BOOL
    case 3: case 22: *out = (int)raw; return 1;   // I4 / INT
    case 19: case 23: *out = (w32_u32)raw; return 1;
    case 10: *out = (int)raw; return 1;           // ERROR
    case 20: *out = (double)(w32_i64)raw; return 1;
    case 21: *out = (double)raw; return 1;
    case 4: { float f; w32_u32 bits = (w32_u32)raw;
              w32_es_copy(&f, &bits, 4); *out = f; return 1; }
    case 5: case 7: { double d; w32_es_copy(&d, &raw, 8);
                      *out = d; return 1; }       // R8 / DATE
    case 6: *out = (double)(w32_i64)raw / 10000.0; return 1; // CY
    default: return 0;
    }
}
W32_ES_HELPER void w32_es_vt_store_number(w32_u32 vt, void* value,
                                          double number) {
    unsigned char* at = (unsigned char*)value;
    for (int i = 0; i < 8; ++i) at[i] = 0;
    w32_u64 raw = 0;
    switch (vt) {
    case 16: raw = (unsigned char)(char)number; break;
    case 17: raw = (unsigned char)number; break;
    case 2: raw = (unsigned short)(short)number; break;
    case 18: raw = (unsigned short)number; break;
    case 11: raw = number != 0 ? 0xFFFFu : 0; break;
    case 3: case 22: case 10: raw = (w32_u32)(int)number; break;
    case 19: case 23: raw = (w32_u32)number; break;
    case 20: raw = (w32_u64)(w32_i64)number; break;
    case 21: raw = (w32_u64)number; break;
    case 4: { float f = (float)number; w32_u32 bits;
              w32_es_copy(&bits, &f, 4); raw = bits; break; }
    case 5: case 7: w32_es_copy(&raw, &number, 8); break;
    case 6: raw = (w32_u64)(w32_i64)(number * 10000.0); break;
    default: break;
    }
    for (int i = 0; i < 8; ++i) at[i] = (unsigned char)(raw >> (i * 8));
}
W32_ES_HELPER int w32_es_vt_is_numeric(w32_u32 vt) {
    double dummy;
    unsigned char zero[8] = {0};
    return w32_es_vt_number(vt, zero, &dummy);
}
// String form of a variant value (narrow). Returns 1 on success.
W32_ES_HELPER int w32_es_vt_to_string(w32_u32 vt, const void* value,
                                      int alpha_bool, char* out,
                                      int cap) {
    const unsigned char* at = (const unsigned char*)value;
    void* ptr = *(void* const*)at;
    if (vt == 0 || vt == 1) { // EMPTY / NULL
        w32_copy_str(out, cap, "");
        return 1;
    }
    if (vt == 8 || vt == 31) {
        w32_es_narrow(out, cap, (const unsigned short*)ptr);
        return 1;
    }
    if (vt == 30) {
        w32_copy_str(out, cap, ptr ? (const char*)ptr : "");
        return 1;
    }
    if (vt == 11) {
        short b = (short)(at[0] | (at[1] << 8));
        w32_copy_str(out, cap,
                     alpha_bool ? (b ? "True" : "False")
                                : (b ? "-1" : "0"));
        return 1;
    }
    double number;
    if (w32_es_vt_number(vt, value, &number)) {
        if (vt == 4 || vt == 5 || vt == 6 || vt == 7)
            w32_es_format_double(out, cap, number);
        else if (vt == 21 || vt == 19 || vt == 23) {
            w32_u64 raw = 0;
            for (int i = 0; i < 8; ++i) raw |= (w32_u64)at[i] << (i * 8);
            if (vt != 21) raw &= 0xFFFFFFFFu;
            w32_es_format_u64(out, cap, raw);
        } else {
            w32_es_format_i64(out, cap, (w32_i64)number);
        }
        return 1;
    }
    return 0;
}

W32_ES_API void w32_VariantInit(struct W32EsVariant* variant) {
    if (variant) w32_es_zero(variant, (int)sizeof(*variant));
}
W32_ES_API w32_hresult w32_VariantClear(struct W32EsVariant* variant) {
    if (!variant) return W32_E_INVALIDARG;
    w32_u32 vt = variant->vt;
    if ((vt == 9 || vt == 13) && variant->value.ptr) {
        void** vtbl = *(void***)variant->value.ptr;
        typedef w32_u32 (*ReleaseFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[2]) ((ReleaseFn)vtbl[2])(variant->value.ptr);
    }
    // VT_ARRAY|* and VT_BSTR own arena memory only.
    w32_es_zero(variant, (int)sizeof(*variant));
    return W32_S_OK;
}
W32_ES_HELPER w32_hresult w32_es_variant_copy_into(
    struct W32EsVariant* dst, const struct W32EsVariant* src);
W32_ES_API w32_hresult w32_VariantCopy(struct W32EsVariant* dst,
                                       const struct W32EsVariant* src) {
    if (!dst || !src) return W32_E_INVALIDARG;
    if (dst == src) return W32_S_OK;
    w32_VariantClear(dst);
    return w32_es_variant_copy_into(dst, src);
}
W32_ES_API w32_hresult w32_VariantCopyInd(struct W32EsVariant* dst,
                                          const struct W32EsVariant* src) {
    if (!dst || !src) return W32_E_INVALIDARG;
    if (!(src->vt & 0x4000u)) return w32_VariantCopy(dst, src);
    // Dereference a VT_BYREF source into a plain value.
    struct W32EsVariant plain;
    w32_es_zero(&plain, (int)sizeof(plain));
    plain.vt = (w32_u16)(src->vt & ~0x4000u);
    const void* at = src->value.ptr;
    if (!at) return W32_E_INVALIDARG;
    int size = plain.vt == 12 ? 24 : 8;
    w32_es_copy(&plain.value, at, size > 16 ? 16 : size);
    if (plain.vt == 12) {
        // VT_VARIANT|VT_BYREF points at a whole VARIANT.
        plain = *(const struct W32EsVariant*)at;
    }
    return w32_VariantCopy(dst, &plain);
}
// Convert between the scalar types this runtime models. dest may
// alias source. Unsupported pairs fail with DISP_E_TYPEMISMATCH
// (0x80020005), like Windows, instead of inventing a value.
W32_ES_API w32_hresult w32_VariantChangeType(struct W32EsVariant* dst,
                                             const struct W32EsVariant* src,
                                             w32_u32 flags, w32_u32 vt) {
    if (!dst || !src) return W32_E_INVALIDARG;
    struct W32EsVariant work;
    w32_es_zero(&work, (int)sizeof(work));
    w32_hresult hr = w32_es_variant_copy_into(&work, src);
    if (hr < 0) return hr;
    if (work.vt & 0x4000u) {
        struct W32EsVariant plain;
        w32_es_zero(&plain, (int)sizeof(plain));
        hr = w32_VariantCopyInd(&plain, &work);
        if (hr < 0) return hr;
        work = plain;
    }
    if (work.vt == vt) {
        w32_VariantClear(dst);
        *dst = work;
        return W32_S_OK;
    }
    struct W32EsVariant result;
    w32_es_zero(&result, (int)sizeof(result));
    result.vt = (w32_u16)vt;
    int alpha_bool = (flags & 0x02u) != 0; // VARIANT_ALPHABOOL
    if (vt == 0 || vt == 1) { // EMPTY / NULL
        // Any value converts to EMPTY/NULL.
    } else if (vt == 8) { // BSTR
        char narrow[512];
        if (!w32_es_vt_to_string(work.vt, &work.value, alpha_bool,
                                 narrow, sizeof(narrow)))
            return (w32_hresult)0x80020005u; // DISP_E_TYPEMISMATCH
        unsigned short wide[512];
        w32_copy_to_wstr(wide, 512, narrow);
        result.value.bstrval = w32_SysAllocString(wide);
        if (!result.value.bstrval) return W32_E_OUTOFMEMORY;
    } else if (w32_es_vt_is_numeric(vt)) {
        double number;
        if (work.vt == 8 || work.vt == 31 || work.vt == 30) {
            char narrow[512];
            w32_es_vt_to_string(work.vt, &work.value, 0, narrow,
                                sizeof(narrow));
            if (w32_es_streq(narrow, "True") ||
                w32_es_streq(narrow, "true"))
                number = -1;
            else if (w32_es_streq(narrow, "False") ||
                     w32_es_streq(narrow, "false"))
                number = 0;
            else if (!w32_es_parse_double(narrow, &number))
                return (w32_hresult)0x80020005u;
        } else if (work.vt == 0 || work.vt == 1) {
            number = 0;
        } else if (!w32_es_vt_number(work.vt, &work.value, &number)) {
            return (w32_hresult)0x80020005u;
        }
        if (vt == 11) number = number != 0 ? -1 : 0; // BOOL
        w32_es_vt_store_number(vt, &result.value, number);
    } else {
        return (w32_hresult)0x80020005u;
    }
    w32_VariantClear(dst);
    *dst = result;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_VariantChangeTypeEx(
    struct W32EsVariant* dst, const struct W32EsVariant* src,
    w32_u32 locale, w32_u32 flags, w32_u32 vt) {
    (void)locale; // one locale in this runtime
    return w32_VariantChangeType(dst, src, flags, vt);
}

// Civil date <-> days since 1899-12-30 (OLE DATE epoch), and the
// DOS date/time packing VariantTimeToDosDateTime uses.
W32_ES_HELPER w32_i64 w32_es_days_from_civil(int y, int m, int d) {
    y -= m <= 2;
    int era = (y >= 0 ? y : y - 399) / 400;
    int yoe = y - era * 400;
    int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return (w32_i64)era * 146097 + doe - 719468; // days since 1970-01-01
}
W32_ES_HELPER void w32_es_civil_from_days(w32_i64 z, int* y, int* m,
                                          int* d) {
    z += 719468;
    w32_i64 era = (z >= 0 ? z : z - 146096) / 146097;
    int doe = (int)(z - era * 146097);
    int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    int yy = yoe + (int)era * 400;
    int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    int mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp + (mp < 10 ? 3 : -9);
    *y = yy + (*m <= 2);
}
W32_ES_API int w32_VariantTimeToDosDateTime(double variant_time,
                                            unsigned short* dos_date,
                                            unsigned short* dos_time) {
    if (!dos_date || !dos_time) return 0;
    // OLE epoch 1899-12-30 is 25569 days before 1970-01-01.
    w32_i64 days = (w32_i64)variant_time;
    double frac = variant_time - (double)days;
    if (frac < 0) { frac = -frac; } // negative DATE: time counts back
    int y, m, d;
    w32_es_civil_from_days(days - 25569, &y, &m, &d);
    if (y < 1980 || y > 2107) return 0; // DOS range
    int seconds = (int)(frac * 86400.0 + 0.5);
    if (seconds >= 86400) seconds = 86399;
    *dos_date = (unsigned short)(((y - 1980) << 9) | (m << 5) | d);
    *dos_time = (unsigned short)(((seconds / 3600) << 11) |
                                 (((seconds / 60) % 60) << 5) |
                                 ((seconds % 60) / 2));
    return 1;
}
W32_ES_API int w32_DosDateTimeToVariantTime(unsigned short dos_date,
                                            unsigned short dos_time,
                                            double* variant_time) {
    if (!variant_time) return 0;
    int y = 1980 + (dos_date >> 9);
    int m = (dos_date >> 5) & 0xF;
    int d = dos_date & 0x1F;
    if (m < 1 || m > 12 || d < 1 || d > 31) return 0;
    int seconds = ((dos_time >> 11) & 0x1F) * 3600 +
                  ((dos_time >> 5) & 0x3F) * 60 + (dos_time & 0x1F) * 2;
    *variant_time = (double)(w32_es_days_from_civil(y, m, d) + 25569) +
                    (double)seconds / 86400.0;
    return 1;
}

// ---- oleaut32: SAFEARRAY ---------------------------------------------
// SAFEARRAY x64 layout: cDims, fFeatures, cbElements, cLocks,
// pvData, rgsabound[] ({cElements, lLbound} per dimension).
struct W32EsSafeArrayBound {
    w32_u32 elements;
    int lower;
};
struct W32EsSafeArray {
    w32_u16 dims;
    w32_u16 features;
    w32_u32 elem_size;
    w32_u32 locks;
    w32_u32 reserved;
    void* data;
    struct W32EsSafeArrayBound bounds[1];
};
_Static_assert(sizeof(struct W32EsSafeArray) == 32, "SAFEARRAY size");
W32_ES_HELPER w32_u32 w32_es_vt_elem_size(w32_u32 vt) {
    switch (vt & 0x0FFFu) {
    case 16: case 17: return 1;
    case 2: case 18: case 11: return 2;
    case 3: case 19: case 22: case 23: case 4: case 10: return 4;
    case 20: case 21: case 5: case 6: case 7: return 8;
    case 8: case 9: case 13: return 8; // BSTR / interface pointer
    case 14: return 16;                 // DECIMAL
    case 12: return 24;                 // VARIANT
    default: return 0;
    }
}
W32_ES_HELPER w32_u32 w32_es_safearray_total(
    const struct W32EsSafeArray* array) {
    w32_u64 total = 1;
    for (int i = 0; i < array->dims; ++i)
        total *= array->bounds[i].elements;
    return total > 0x1000000u ? 0 : (w32_u32)total;
}
W32_ES_API void* w32_SafeArrayCreate(w32_u32 vt, w32_u32 dims,
                                     const struct W32EsSafeArrayBound* bounds) {
    w32_u32 elem_size = w32_es_vt_elem_size(vt);
    if (!elem_size || dims == 0 || dims > 8 || !bounds)
        return (void*)0;
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)w32_alloc(
        (int)sizeof(*array) +
            (int)(dims - 1) * (int)sizeof(struct W32EsSafeArrayBound),
        1);
    if (!array) return (void*)0;
    array->dims = (w32_u16)dims;
    array->elem_size = elem_size;
    for (w32_u32 i = 0; i < dims; ++i) array->bounds[i] = bounds[i];
    w32_u32 total = w32_es_safearray_total(array);
    if (!total && bounds[0].elements) return (void*)0;
    array->data = w32_alloc(total ? (int)(total * elem_size) : 8, 1);
    if (!array->data) return (void*)0;
    return array;
}
W32_ES_API void* w32_SafeArrayCreateVector(w32_u32 vt, int lower,
                                           w32_u32 elements) {
    struct W32EsSafeArrayBound bound;
    bound.elements = elements;
    bound.lower = lower;
    return w32_SafeArrayCreate(vt, 1, &bound);
}
W32_ES_API w32_hresult w32_SafeArrayDestroy(void* array_ptr) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array) return W32_S_OK;
    if (array->locks > 0) return (w32_hresult)0x8002000Bu; // DISP_E_ARRAYISLOCKED
    array->data = (void*)0; // arena memory reclaimed at exit
    array->dims = 0;
    return W32_S_OK;
}
W32_ES_API w32_u32 w32_SafeArrayGetDim(const void* array_ptr) {
    const struct W32EsSafeArray* array =
        (const struct W32EsSafeArray*)array_ptr;
    return array ? array->dims : 0;
}
W32_ES_API w32_u32 w32_SafeArrayGetElemsize(const void* array_ptr) {
    const struct W32EsSafeArray* array =
        (const struct W32EsSafeArray*)array_ptr;
    return array ? array->elem_size : 0;
}
W32_ES_API w32_hresult w32_SafeArrayGetUBound(const void* array_ptr,
                                              w32_u32 dim, int* bound) {
    const struct W32EsSafeArray* array =
        (const struct W32EsSafeArray*)array_ptr;
    if (!array || !bound || dim < 1 || dim > array->dims)
        return W32_E_INVALIDARG;
    *bound = array->bounds[dim - 1].lower +
             (int)array->bounds[dim - 1].elements - 1;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayGetLBound(const void* array_ptr,
                                              w32_u32 dim, int* bound) {
    const struct W32EsSafeArray* array =
        (const struct W32EsSafeArray*)array_ptr;
    if (!array || !bound || dim < 1 || dim > array->dims)
        return W32_E_INVALIDARG;
    *bound = array->bounds[dim - 1].lower;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayLock(void* array_ptr) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array) return W32_E_INVALIDARG;
    ++array->locks;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayUnlock(void* array_ptr) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array || array->locks == 0) return W32_E_INVALIDARG;
    --array->locks;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayAccessData(void* array_ptr,
                                               void** data) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array || !data) return W32_E_INVALIDARG;
    ++array->locks;
    *data = array->data;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayUnaccessData(void* array_ptr) {
    return w32_SafeArrayUnlock(array_ptr);
}
W32_ES_HELPER int w32_es_safearray_offset(
    const struct W32EsSafeArray* array, const int* indices,
    w32_u32* offset) {
    w32_u32 stride = 1;
    w32_u32 at = 0;
    for (int i = 0; i < array->dims; ++i) {
        int rel = indices[i] - array->bounds[i].lower;
        if (rel < 0 || rel >= (int)array->bounds[i].elements) return 0;
        at += (w32_u32)rel * stride;
        stride *= array->bounds[i].elements;
    }
    *offset = at;
    return 1;
}
W32_ES_API w32_hresult w32_SafeArrayGetElement(void* array_ptr,
                                               const int* indices,
                                               void* element) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array || !indices || !element) return W32_E_INVALIDARG;
    w32_u32 offset;
    if (!w32_es_safearray_offset(array, indices, &offset))
        return (w32_hresult)0x80020009u; // DISP_E_BADINDEX
    w32_es_copy(element,
                (const unsigned char*)array->data +
                    offset * array->elem_size,
                (int)array->elem_size);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayPutElement(void* array_ptr,
                                               const int* indices,
                                               const void* element) {
    struct W32EsSafeArray* array = (struct W32EsSafeArray*)array_ptr;
    if (!array || !indices || !element) return W32_E_INVALIDARG;
    w32_u32 offset;
    if (!w32_es_safearray_offset(array, indices, &offset))
        return (w32_hresult)0x80020009u;
    // BSTR/interface elements arrive by value (pointer in the
    // argument slot on x64 for 8-byte elements); plain data is
    // pointed to. Copying elem_size bytes from the argument
    // address would be wrong for the by-value case, so 8-byte
    // elements are stored from the value itself when the caller
    // passed a pointer-sized datum. Windows PutElement takes
    // PVOID: for BSTR it is the BSTR, for numbers a pointer.
    // Distinguish by element size only for the pointer case is
    // impossible, so follow the documented contract: element
    // points at the data, except BSTR/interface where it IS it.
    // The array does not record its vt, so treat 8-byte elements
    // as pointed-to data (numeric) -- BSTR arrays should use
    // AccessData. Documented limitation.
    w32_es_copy((unsigned char*)array->data + offset * array->elem_size,
                element, (int)array->elem_size);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SafeArrayCopy(const void* array_ptr,
                                         void** copy_out) {
    const struct W32EsSafeArray* array =
        (const struct W32EsSafeArray*)array_ptr;
    if (!copy_out) return W32_E_INVALIDARG;
    *copy_out = (void*)0;
    if (!array) return W32_S_OK;
    struct W32EsSafeArray* copy = (struct W32EsSafeArray*)w32_alloc(
        (int)sizeof(*copy) +
            (int)(array->dims - 1) *
                (int)sizeof(struct W32EsSafeArrayBound),
        1);
    if (!copy) return W32_E_OUTOFMEMORY;
    *copy = *array;
    copy->locks = 0;
    for (int i = 0; i < array->dims; ++i) copy->bounds[i] = array->bounds[i];
    w32_u32 total = w32_es_safearray_total(array);
    copy->data = w32_alloc(total ? (int)(total * array->elem_size) : 8, 1);
    if (!copy->data) return W32_E_OUTOFMEMORY;
    if (total)
        w32_es_copy(copy->data, array->data,
                    (int)(total * array->elem_size));
    *copy_out = copy;
    return W32_S_OK;
}
W32_ES_HELPER w32_hresult w32_es_variant_copy_into(
    struct W32EsVariant* dst, const struct W32EsVariant* src) {
    *dst = *src;
    if (src->vt == 8 && src->value.bstrval) {
        dst->value.bstrval = w32_SysAllocStringLen(
            src->value.bstrval, w32_SysStringLen(src->value.bstrval));
        if (!dst->value.bstrval) return W32_E_OUTOFMEMORY;
    } else if ((src->vt == 9 || src->vt == 13) && src->value.ptr) {
        void** vtbl = *(void***)src->value.ptr;
        typedef w32_u32 (*AddRefFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[1]) ((AddRefFn)vtbl[1])(src->value.ptr);
    } else if ((src->vt & 0x2000u) && src->value.ptr) {
        void* copy = (void*)0;
        w32_hresult hr = w32_SafeArrayCopy(src->value.ptr, &copy);
        if (hr < 0) return hr;
        dst->value.ptr = copy;
    }
    return W32_S_OK;
}

// ---- property keys, descriptions, IPropertyStore ---------------------
struct W32EsPropertyKey {
    W32Guid fmtid;
    w32_u32 pid;
};
_Static_assert(sizeof(struct W32EsPropertyKey) == 20, "PROPERTYKEY size");
// The property descriptions this runtime can answer for real,
// from the file system. FMTID_Storage keys (propkey.h):
// System.ItemNameDisplay pid 10, System.Size pid 12,
// System.FileAttributes pid 13, System.DateModified pid 14,
// System.DateCreated pid 15. Dates have no VFS source, so their
// values come back VT_EMPTY instead of an invented timestamp.
struct W32EsPropDesc {
    struct W32EsPropertyKey key;
    const char* canonical;
    const char* display;
    w32_u16 vt;
    w32_u32 column_width;
};
#define W32_ES_STORAGE_FMTID                                               \
    {0xB725F130u, 0x47EF, 0x101A, {0xA5, 0xF1, 0x02, 0x60, 0x8C, 0x9E, 0xEB, 0xAC}}
static const struct W32EsPropDesc w32_es_prop_descs[]
    __attribute__((used)) = {
        {{W32_ES_STORAGE_FMTID, 10}, "System.ItemNameDisplay", "Name",
         31, 24},
        {{W32_ES_STORAGE_FMTID, 12}, "System.Size", "Size", 21, 12},
        {{W32_ES_STORAGE_FMTID, 13}, "System.FileAttributes",
         "Attributes", 19, 12},
        {{W32_ES_STORAGE_FMTID, 14}, "System.DateModified",
         "Date modified", 64, 20},
        {{W32_ES_STORAGE_FMTID, 15}, "System.DateCreated",
         "Date created", 64, 20},
};
#define W32_ES_PROP_DESC_COUNT                                             \
    ((int)(sizeof(w32_es_prop_descs) / sizeof(w32_es_prop_descs[0])))
W32_ES_HELPER int w32_es_prop_key_equal(
    const struct W32EsPropertyKey* a, const struct W32EsPropertyKey* b) {
    return a && b && a->pid == b->pid &&
           w32_guid_equal(&a->fmtid, &b->fmtid);
}
W32_ES_HELPER const struct W32EsPropDesc* w32_es_prop_desc_of(
    const struct W32EsPropertyKey* key) {
    for (int i = 0; i < W32_ES_PROP_DESC_COUNT; ++i)
        if (w32_es_prop_key_equal(key, &w32_es_prop_descs[i].key))
            return &w32_es_prop_descs[i];
    return (const struct W32EsPropDesc*)0;
}
W32_ES_HELPER const struct W32EsPropDesc* w32_es_prop_desc_by_name(
    const char* canonical) {
    for (int i = 0; i < W32_ES_PROP_DESC_COUNT; ++i)
        if (w32_streq_ci(canonical, w32_es_prop_descs[i].canonical))
            return &w32_es_prop_descs[i];
    return (const struct W32EsPropDesc*)0;
}

// IPropertyStore over: a file path, a window, or plain memory.
// SetValue stages entries; Commit persists them for window and
// memory stores. For a file store there is nowhere to write
// properties, so Commit with staged values fails honestly.
#define W32_ES_STORE_MAX_ENTRIES 16
struct W32EsStoreEntry {
    int used;
    struct W32EsPropertyKey key;
    struct W32EsPropVariant value;
};
struct W32EsPropertyStore {
    void** vtbl;
    int refs;
    int kind; // 0 memory, 1 file, 2 window
    int dirty;
    char winpath[260];
    void* hwnd;
    struct W32EsStoreEntry entries[W32_ES_STORE_MAX_ENTRIES];
};
static void* w32_es_store_vtbl[8] __attribute__((used));
static void w32_es_store_init_vtbl(void);
W32_ES_HELPER struct W32EsStoreEntry* w32_es_store_find(
    struct W32EsPropertyStore* store,
    const struct W32EsPropertyKey* key) {
    for (int i = 0; i < W32_ES_STORE_MAX_ENTRIES; ++i)
        if (store->entries[i].used &&
            w32_es_prop_key_equal(&store->entries[i].key, key))
            return &store->entries[i];
    return (struct W32EsStoreEntry*)0;
}
// File-backed value for a known key. S_FALSE + VT_EMPTY when the
// file system has no answer (dates, folder size).
W32_ES_HELPER w32_hresult w32_es_file_property(
    const char* winpath, const struct W32EsPropertyKey* key,
    struct W32EsPropVariant* out) {
    w32_es_zero(out, (int)sizeof(*out));
    const struct W32EsPropDesc* desc = w32_es_prop_desc_of(key);
    if (!desc) return W32_S_FALSE;
    char mapped[256];
    w32_map_path(winpath, mapped, sizeof(mapped));
    struct sagami_stat info;
    if (sagami_stat(mapped, &info) < 0)
        return W32_ES_HR_WIN32(2); // ERROR_FILE_NOT_FOUND
    int is_dir = info.type == 2;
    switch (key->pid) {
    case 10: { // System.ItemNameDisplay
        const char* base = w32_shell_basename(winpath);
        if (!base[0]) base = winpath;
        out->vt = 31; // VT_LPWSTR
        out->value.pwszval = w32_es_dup_wide(base);
        return out->value.pwszval ? W32_S_OK : W32_E_OUTOFMEMORY;
    }
    case 12: // System.Size (files only)
        if (is_dir) return W32_S_FALSE;
        out->vt = 21; // VT_UI8
        out->value.uhval = info.size;
        return W32_S_OK;
    case 13: // System.FileAttributes
        out->vt = 19; // VT_UI4
        out->value.ulval = is_dir ? 0x10 : 0x80;
        return W32_S_OK;
    default: // dates: no timestamp in the VFS model
        return W32_S_FALSE;
    }
}
W32_ES_API w32_hresult w32_es_store_query(void* self,
                                             const W32Guid* iid,
                                             void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_es_iid_property_store)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_ES_API w32_hresult w32_es_store_count(void* self, w32_u32* count) {
    struct W32EsPropertyStore* store = (struct W32EsPropertyStore*)self;
    if (!count) return W32_E_POINTER;
    w32_u32 total = 0;
    for (int i = 0; i < W32_ES_STORE_MAX_ENTRIES; ++i)
        if (store->entries[i].used) ++total;
    if (store->kind == 1) {
        for (int i = 0; i < W32_ES_PROP_DESC_COUNT; ++i)
            if (!w32_es_store_find(store, &w32_es_prop_descs[i].key))
                ++total;
    }
    *count = total;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_store_at(
    void* self, w32_u32 index, struct W32EsPropertyKey* key) {
    struct W32EsPropertyStore* store = (struct W32EsPropertyStore*)self;
    if (!key) return W32_E_POINTER;
    w32_u32 seen = 0;
    for (int i = 0; i < W32_ES_STORE_MAX_ENTRIES; ++i) {
        if (!store->entries[i].used) continue;
        if (seen++ == index) {
            *key = store->entries[i].key;
            return W32_S_OK;
        }
    }
    if (store->kind == 1) {
        for (int i = 0; i < W32_ES_PROP_DESC_COUNT; ++i) {
            if (w32_es_store_find(store, &w32_es_prop_descs[i].key))
                continue;
            if (seen++ == index) {
                *key = w32_es_prop_descs[i].key;
                return W32_S_OK;
            }
        }
    }
    return W32_E_INVALIDARG;
}
W32_ES_API w32_hresult w32_es_store_get(
    void* self, const struct W32EsPropertyKey* key,
    struct W32EsPropVariant* out) {
    struct W32EsPropertyStore* store = (struct W32EsPropertyStore*)self;
    if (!key || !out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    struct W32EsStoreEntry* entry = w32_es_store_find(store, key);
    if (entry) return w32_es_propvariant_copy(out, &entry->value);
    if (store->kind == 1)
        return w32_es_file_property(store->winpath, key, out);
    return W32_S_OK; // VT_EMPTY, as Windows answers unknown keys
}
W32_ES_API w32_hresult w32_es_store_set(
    void* self, const struct W32EsPropertyKey* key,
    const struct W32EsPropVariant* value) {
    struct W32EsPropertyStore* store = (struct W32EsPropertyStore*)self;
    if (!key || !value) return W32_E_POINTER;
    struct W32EsStoreEntry* entry = w32_es_store_find(store, key);
    if (!entry) {
        for (int i = 0; i < W32_ES_STORE_MAX_ENTRIES; ++i)
            if (!store->entries[i].used) {
                entry = &store->entries[i];
                break;
            }
    }
    if (!entry) return W32_E_OUTOFMEMORY;
    entry->used = 1;
    entry->key = *key;
    w32_hresult hr = w32_es_propvariant_copy(&entry->value, value);
    if (hr >= 0) store->dirty = 1;
    return hr;
}
W32_ES_API w32_hresult w32_es_store_commit(void* self) {
    struct W32EsPropertyStore* store = (struct W32EsPropertyStore*)self;
    if (store->kind == 1 && store->dirty)
        return W32_E_NOTIMPL; // no property persistence on files
    store->dirty = 0;
    return W32_S_OK;
}
static void w32_es_store_init_vtbl(void) {
    if (w32_es_store_vtbl[0]) return;
    w32_es_store_vtbl[0] = (void*)w32_es_store_query;
    w32_es_store_vtbl[1] = (void*)w32_es_com_add_ref;
    w32_es_store_vtbl[2] = (void*)w32_es_com_release;
    w32_es_store_vtbl[3] = (void*)w32_es_store_count;
    w32_es_store_vtbl[4] = (void*)w32_es_store_at;
    w32_es_store_vtbl[5] = (void*)w32_es_store_get;
    w32_es_store_vtbl[6] = (void*)w32_es_store_set;
    w32_es_store_vtbl[7] = (void*)w32_es_store_commit;
}
W32_ES_HELPER struct W32EsPropertyStore* w32_es_store_new(int kind,
                                                          const char* winpath,
                                                          void* hwnd) {
    w32_es_store_init_vtbl();
    struct W32EsPropertyStore* store =
        (struct W32EsPropertyStore*)w32_alloc((int)sizeof(*store), 1);
    if (!store) return (struct W32EsPropertyStore*)0;
    store->vtbl = w32_es_store_vtbl;
    store->refs = 1;
    store->kind = kind;
    store->hwnd = hwnd;
    if (winpath) w32_copy_str(store->winpath, sizeof(store->winpath), winpath);
    return store;
}
W32_ES_HELPER w32_hresult w32_es_store_out(
    struct W32EsPropertyStore* store, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!store) return W32_E_OUTOFMEMORY;
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_es_iid_property_store))
        return W32_E_NOINTERFACE;
    *out = store;
    return W32_S_OK;
}

// ---- propsys ----------------------------------------------------------
W32_ES_API w32_hresult w32_PSCreateMemoryPropertyStore(const W32Guid* iid,
                                                       void** out) {
    return w32_es_store_out(w32_es_store_new(0, (const char*)0, (void*)0),
                            iid, out);
}
W32_ES_API w32_hresult w32_PSGetNameFromPropertyKey(
    const struct W32EsPropertyKey* key, unsigned short** name) {
    if (!key || !name) return W32_E_POINTER;
    *name = (unsigned short*)0;
    const struct W32EsPropDesc* desc = w32_es_prop_desc_of(key);
    if (!desc) return W32_E_FAIL; // key not in the schema here
    *name = w32_es_dup_wide(desc->canonical);
    return *name ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_PSGetPropertyKeyFromName(
    const unsigned short* name, struct W32EsPropertyKey* key) {
    if (!name || !key) return W32_E_POINTER;
    char narrow[128];
    w32_es_narrow(narrow, sizeof(narrow), name);
    const struct W32EsPropDesc* desc = w32_es_prop_desc_by_name(narrow);
    if (!desc) return W32_E_FAIL;
    *key = desc->key;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PSStringFromPropertyKey(
    const struct W32EsPropertyKey* key, unsigned short* buffer,
    w32_u32 cap) {
    if (!key || !buffer) return W32_E_POINTER;
    unsigned short guid[40];
    if (!w32_StringFromGUID2(&key->fmtid, guid, 40)) return W32_E_FAIL;
    char narrow[64], pid[16];
    w32_es_narrow(narrow, sizeof(narrow), guid);
    w32_es_format_u64(pid, sizeof(pid), key->pid);
    w32_shell_cat(narrow, sizeof(narrow), " ");
    w32_shell_cat(narrow, sizeof(narrow), pid);
    if ((w32_u32)w32_strlen(narrow) + 1 > cap)
        return W32_ES_HR_WIN32(122); // ERROR_INSUFFICIENT_BUFFER
    w32_copy_to_wstr(buffer, (int)cap, narrow);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PSPropertyKeyFromString(
    const unsigned short* text, struct W32EsPropertyKey* key) {
    if (!text || !key) return W32_E_POINTER;
    // "{guid} pid" form; a bare canonical name is also accepted.
    char narrow[160];
    w32_es_narrow(narrow, sizeof(narrow), text);
    const struct W32EsPropDesc* desc = w32_es_prop_desc_by_name(narrow);
    if (desc) {
        *key = desc->key;
        return W32_S_OK;
    }
    if (narrow[0] != '{') return W32_E_INVALIDARG;
    unsigned short wide[64];
    w32_copy_to_wstr(wide, 64, narrow);
    // CLSIDFromString stops at the closing brace form.
    char guid_text[40];
    int i = 0;
    while (narrow[i] && narrow[i] != '}' && i < 38) {
        guid_text[i] = narrow[i];
        ++i;
    }
    if (narrow[i] != '}' || i != 37) return W32_E_INVALIDARG;
    guid_text[i++] = '}';
    guid_text[i] = '\0';
    w32_copy_to_wstr(wide, 64, guid_text);
    w32_hresult hr = w32_CLSIDFromString(wide, &key->fmtid);
    if (hr < 0) return hr;
    const char* at = narrow + 38;
    while (*at == ' ') ++at;
    w32_i64 pid;
    if (!w32_es_parse_i64(at, &pid) || pid < 0) return W32_E_INVALIDARG;
    key->pid = (w32_u32)pid;
    return W32_S_OK;
}
// IPropertyDescription over the table above.
struct W32EsPropDescription {
    void** vtbl;
    int refs;
    const struct W32EsPropDesc* desc;
};
static void* w32_es_propdesc_vtbl[24] __attribute__((used));
W32_ES_API w32_hresult w32_es_propdesc_query(void* self,
                                                const W32Guid* iid,
                                                void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_es_iid_property_description)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_ES_API w32_hresult w32_es_propdesc_key(
    void* self, struct W32EsPropertyKey* key) {
    struct W32EsPropDescription* obj = (struct W32EsPropDescription*)self;
    if (!key) return W32_E_POINTER;
    *key = obj->desc->key;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_propdesc_canonical(
    void* self, unsigned short** name) {
    struct W32EsPropDescription* obj = (struct W32EsPropDescription*)self;
    if (!name) return W32_E_POINTER;
    *name = w32_es_dup_wide(obj->desc->canonical);
    return *name ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_es_propdesc_type(void* self,
                                               w32_u16* vt) {
    struct W32EsPropDescription* obj = (struct W32EsPropDescription*)self;
    if (!vt) return W32_E_POINTER;
    *vt = obj->desc->vt;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_propdesc_display(
    void* self, unsigned short** name) {
    struct W32EsPropDescription* obj = (struct W32EsPropDescription*)self;
    if (!name) return W32_E_POINTER;
    *name = w32_es_dup_wide(obj->desc->display);
    return *name ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_es_propdesc_width(void* self,
                                                w32_u32* width) {
    struct W32EsPropDescription* obj = (struct W32EsPropDescription*)self;
    if (!width) return W32_E_POINTER;
    *width = obj->desc->column_width;
    return W32_S_OK;
}
W32_ES_HELPER void w32_es_propdesc_init_vtbl(void) {
    if (w32_es_propdesc_vtbl[0]) return;
    for (int i = 0; i < 24; ++i)
        w32_es_propdesc_vtbl[i] = (void*)w32_es_notimpl_slot;
    w32_es_propdesc_vtbl[0] = (void*)w32_es_propdesc_query;
    w32_es_propdesc_vtbl[1] = (void*)w32_es_com_add_ref;
    w32_es_propdesc_vtbl[2] = (void*)w32_es_com_release;
    w32_es_propdesc_vtbl[3] = (void*)w32_es_propdesc_key;
    w32_es_propdesc_vtbl[4] = (void*)w32_es_propdesc_canonical;
    w32_es_propdesc_vtbl[5] = (void*)w32_es_propdesc_type;
    w32_es_propdesc_vtbl[6] = (void*)w32_es_propdesc_display;
    // Slot 11 is GetDefaultColumnWidth in IPropertyDescription.
    w32_es_propdesc_vtbl[11] = (void*)w32_es_propdesc_width;
}
W32_ES_HELPER w32_hresult w32_es_propdesc_out(
    const struct W32EsPropDesc* desc, const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!desc) return W32_E_FAIL;
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_es_iid_property_description))
        return W32_E_NOINTERFACE;
    w32_es_propdesc_init_vtbl();
    struct W32EsPropDescription* obj =
        (struct W32EsPropDescription*)w32_alloc((int)sizeof(*obj), 1);
    if (!obj) return W32_E_OUTOFMEMORY;
    obj->vtbl = w32_es_propdesc_vtbl;
    obj->refs = 1;
    obj->desc = desc;
    *out = obj;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PSGetPropertyDescription(
    const struct W32EsPropertyKey* key, const W32Guid* iid, void** out) {
    if (!key) return W32_E_POINTER;
    return w32_es_propdesc_out(w32_es_prop_desc_of(key), iid, out);
}
W32_ES_API w32_hresult w32_PSGetPropertyDescriptionByName(
    const unsigned short* name, const W32Guid* iid, void** out) {
    if (!name) return W32_E_POINTER;
    char narrow[128];
    w32_es_narrow(narrow, sizeof(narrow), name);
    return w32_es_propdesc_out(w32_es_prop_desc_by_name(narrow), iid, out);
}
// IPropertyDescriptionList over a fixed set of descriptions.
struct W32EsPropDescList {
    void** vtbl;
    int refs;
    int count;
    const struct W32EsPropDesc* items[16];
};
static void* w32_es_propdesclist_vtbl[5] __attribute__((used));
W32_ES_API w32_hresult w32_es_propdesclist_query(void* self,
                                                    const W32Guid* iid,
                                                    void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    // Lenient: the list IID is not asserted here; the vtable
    // layout (GetCount/GetAt) is the documented one.
    w32_es_com_add_ref(self);
    *out = self;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_propdesclist_count(void* self,
                                                    w32_u32* count) {
    struct W32EsPropDescList* list = (struct W32EsPropDescList*)self;
    if (!count) return W32_E_POINTER;
    *count = (w32_u32)list->count;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_propdesclist_at(void* self, w32_u32 index,
                                                 const W32Guid* iid,
                                                 void** out) {
    struct W32EsPropDescList* list = (struct W32EsPropDescList*)self;
    if (index >= (w32_u32)list->count) return W32_E_INVALIDARG;
    return w32_es_propdesc_out(list->items[index], iid, out);
}
W32_ES_HELPER struct W32EsPropDescList* w32_es_propdesclist_new(void) {
    if (!w32_es_propdesclist_vtbl[0]) {
        w32_es_propdesclist_vtbl[0] = (void*)w32_es_propdesclist_query;
        w32_es_propdesclist_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_es_propdesclist_vtbl[2] = (void*)w32_es_com_release;
        w32_es_propdesclist_vtbl[3] = (void*)w32_es_propdesclist_count;
        w32_es_propdesclist_vtbl[4] = (void*)w32_es_propdesclist_at;
    }
    struct W32EsPropDescList* list =
        (struct W32EsPropDescList*)w32_alloc((int)sizeof(*list), 1);
    if (!list) return (struct W32EsPropDescList*)0;
    list->vtbl = w32_es_propdesclist_vtbl;
    list->refs = 1;
    return list;
}
W32_ES_API w32_hresult w32_PSEnumeratePropertyDescriptions(
    int filter, const W32Guid* iid, void** out) {
    (void)filter; // PDEF_ALL and friends: the whole known schema
    (void)iid;
    if (!out) return W32_E_POINTER;
    struct W32EsPropDescList* list = w32_es_propdesclist_new();
    if (!list) return W32_E_OUTOFMEMORY;
    for (int i = 0; i < W32_ES_PROP_DESC_COUNT; ++i)
        list->items[list->count++] = &w32_es_prop_descs[i];
    *out = list;
    return W32_S_OK;
}
// Real version of the win32_notepad.h stub of the same export;
// register this one for PSGetPropertyDescriptionListFromString.
W32_ES_API w32_hresult w32_PSGetPropertyDescriptionListFromStringReal(
    const unsigned short* names, const W32Guid* iid, void** out) {
    (void)iid;
    if (!names || !out) return W32_E_POINTER;
    *out = (void*)0;
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), names);
    struct W32EsPropDescList* list = w32_es_propdesclist_new();
    if (!list) return W32_E_OUTOFMEMORY;
    int start = 0;
    for (int i = 0;; ++i) {
        if (narrow[i] == ';' || narrow[i] == '\0') {
            char one[128];
            int len = i - start;
            if (len >= (int)sizeof(one)) len = (int)sizeof(one) - 1;
            for (int k = 0; k < len; ++k) one[k] = narrow[start + k];
            one[len] = '\0';
            if (len > 0) {
                const struct W32EsPropDesc* desc =
                    w32_es_prop_desc_by_name(one);
                if (!desc) return W32_E_FAIL;
                if (list->count < 16) list->items[list->count++] = desc;
            }
            start = i + 1;
            if (!narrow[i]) break;
        }
    }
    *out = list;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PSRegisterPropertySchema(
    const unsigned short* path) {
    if (!path) return W32_E_POINTER;
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir))
        return W32_ES_HR_WIN32(2);
    return W32_E_NOTIMPL; // schema files are not loaded here
}
W32_ES_API w32_hresult w32_PSUnregisterPropertySchema(
    const unsigned short* path) {
    (void)path;
    return W32_E_NOTIMPL;
}
W32_ES_API w32_hresult w32_PSRefreshPropertySchema(void) {
    return W32_E_NOTIMPL;
}
// PropVariant conversions (propsys).
W32_ES_API w32_hresult w32_PropVariantToStringAlloc(
    const struct W32EsPropVariant* variant, unsigned short** out) {
    if (!variant || !out) return W32_E_POINTER;
    *out = (unsigned short*)0;
    char narrow[1024];
    if (!w32_es_vt_to_string(variant->vt, &variant->value, 1, narrow,
                             sizeof(narrow)))
        return W32_E_INVALIDARG;
    *out = w32_es_dup_wide(narrow);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API const unsigned short* w32_PropVariantToStringWithDefault(
    const struct W32EsPropVariant* variant,
    const unsigned short* fallback) {
    if (!variant || variant->vt == 0) return fallback;
    if (variant->vt == 31 || variant->vt == 8)
        return variant->value.pwszval ? variant->value.pwszval : fallback;
    char narrow[512];
    if (!w32_es_vt_to_string(variant->vt, &variant->value, 1, narrow,
                             sizeof(narrow)))
        return fallback;
    return w32_es_dup_wide(narrow);
}
W32_ES_API w32_hresult w32_PropVariantToString(
    const struct W32EsPropVariant* variant, unsigned short* buffer,
    w32_u32 cap) {
    if (!variant || !buffer) return W32_E_POINTER;
    char narrow[1024];
    if (!w32_es_vt_to_string(variant->vt, &variant->value, 1, narrow,
                             sizeof(narrow)))
        return W32_E_INVALIDARG;
    if ((w32_u32)w32_strlen(narrow) + 1 > cap)
        return W32_ES_HR_WIN32(122);
    w32_copy_to_wstr(buffer, (int)cap, narrow);
    return W32_S_OK;
}
W32_ES_HELPER w32_hresult w32_es_propvariant_number(
    const struct W32EsPropVariant* variant, double* out) {
    if (!variant) return W32_E_POINTER;
    if (variant->vt == 31 || variant->vt == 8 || variant->vt == 30) {
        char narrow[256];
        w32_es_vt_to_string(variant->vt, &variant->value, 0, narrow,
                            sizeof(narrow));
        return w32_es_parse_double(narrow, out) ? W32_S_OK
                                                : W32_E_INVALIDARG;
    }
    return w32_es_vt_number(variant->vt, &variant->value, out)
               ? W32_S_OK
               : W32_E_INVALIDARG;
}
W32_ES_API w32_hresult w32_PropVariantToInt32(
    const struct W32EsPropVariant* variant, int* out) {
    double number;
    if (!out) return W32_E_POINTER;
    w32_hresult hr = w32_es_propvariant_number(variant, &number);
    if (hr < 0) return hr;
    *out = (int)number;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToUInt32(
    const struct W32EsPropVariant* variant, w32_u32* out) {
    double number;
    if (!out) return W32_E_POINTER;
    w32_hresult hr = w32_es_propvariant_number(variant, &number);
    if (hr < 0) return hr;
    *out = (w32_u32)number;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToInt64(
    const struct W32EsPropVariant* variant, w32_i64* out) {
    double number;
    if (!out) return W32_E_POINTER;
    w32_hresult hr = w32_es_propvariant_number(variant, &number);
    if (hr < 0) return hr;
    *out = variant->vt == 20 ? variant->value.hval : (w32_i64)number;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToUInt64(
    const struct W32EsPropVariant* variant, w32_u64* out) {
    double number;
    if (!out) return W32_E_POINTER;
    w32_hresult hr = w32_es_propvariant_number(variant, &number);
    if (hr < 0) return hr;
    *out = variant->vt == 21 ? variant->value.uhval : (w32_u64)number;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToBoolean(
    const struct W32EsPropVariant* variant, int* out) {
    double number;
    if (!out) return W32_E_POINTER;
    if (variant && (variant->vt == 31 || variant->vt == 8)) {
        char narrow[64];
        w32_es_vt_to_string(variant->vt, &variant->value, 0, narrow,
                            sizeof(narrow));
        if (w32_streq_ci(narrow, "True")) { *out = 1; return W32_S_OK; }
        if (w32_streq_ci(narrow, "False")) { *out = 0; return W32_S_OK; }
    }
    w32_hresult hr = w32_es_propvariant_number(variant, &number);
    if (hr < 0) return hr;
    *out = number != 0;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToDouble(
    const struct W32EsPropVariant* variant, double* out) {
    if (!out) return W32_E_POINTER;
    return w32_es_propvariant_number(variant, out);
}
W32_ES_API w32_hresult w32_InitPropVariantFromString(
    const unsigned short* text, struct W32EsPropVariant* out) {
    if (!out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    out->vt = 31; // VT_LPWSTR
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), text);
    out->value.pwszval = w32_es_dup_wide(narrow);
    return out->value.pwszval ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_HELPER w32_hresult w32_es_init_propvariant_number(
    w32_u32 vt, double number, struct W32EsPropVariant* out) {
    if (!out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    out->vt = (w32_u16)vt;
    w32_es_vt_store_number(vt, &out->value, number);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_InitPropVariantFromInt32(
    int value, struct W32EsPropVariant* out) {
    return w32_es_init_propvariant_number(3, value, out);
}
W32_ES_API w32_hresult w32_InitPropVariantFromUInt32(
    w32_u32 value, struct W32EsPropVariant* out) {
    return w32_es_init_propvariant_number(19, value, out);
}
W32_ES_API w32_hresult w32_InitPropVariantFromInt64(
    w32_i64 value, struct W32EsPropVariant* out) {
    if (!out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    out->vt = 20;
    out->value.hval = value;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_InitPropVariantFromUInt64(
    w32_u64 value, struct W32EsPropVariant* out) {
    if (!out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    out->vt = 21;
    out->value.uhval = value;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_InitPropVariantFromBoolean(
    int value, struct W32EsPropVariant* out) {
    return w32_es_init_propvariant_number(11, value ? -1 : 0, out);
}
W32_ES_API w32_hresult w32_InitPropVariantFromDouble(
    double value, struct W32EsPropVariant* out) {
    return w32_es_init_propvariant_number(5, value, out);
}
W32_ES_API w32_hresult w32_InitPropVariantFromFileTime(
    const w32_u64* filetime, struct W32EsPropVariant* out) {
    if (!filetime || !out) return W32_E_POINTER;
    w32_es_zero(out, (int)sizeof(*out));
    out->vt = 64; // VT_FILETIME
    out->value.filetime = *filetime;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PropVariantToFileTime(
    const struct W32EsPropVariant* variant, w32_u32 flags,
    w32_u64* filetime) {
    (void)flags;
    if (!variant || !filetime) return W32_E_POINTER;
    if (variant->vt != 64) return W32_E_INVALIDARG;
    *filetime = variant->value.filetime;
    return W32_S_OK;
}
W32_ES_API int w32_PropVariantCompare(
    const struct W32EsPropVariant* a, const struct W32EsPropVariant* b) {
    if (!a || !b) return -1;
    if (a->vt == 0 && b->vt == 0) return 0;
    if (a->vt == 0) return -1;
    if (b->vt == 0) return 1;
    double na, nb;
    if (w32_es_propvariant_number(a, &na) >= 0 &&
        w32_es_propvariant_number(b, &nb) >= 0 &&
        !w32_es_vt_is_string(a->vt) && !w32_es_vt_is_string(b->vt))
        return na < nb ? -1 : na > nb ? 1 : 0;
    char sa[512], sb[512];
    if (!w32_es_vt_to_string(a->vt, &a->value, 1, sa, sizeof(sa)) ||
        !w32_es_vt_to_string(b->vt, &b->value, 1, sb, sizeof(sb)))
        return a->vt < b->vt ? -1 : a->vt > b->vt ? 1 : 0;
    int i = 0;
    while (sa[i] && sb[i]) {
        int ca = w32_es_lower((unsigned char)sa[i]);
        int cb = w32_es_lower((unsigned char)sb[i]);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i;
    }
    return sa[i] == sb[i] ? 0 : sa[i] ? 1 : -1;
}
W32_ES_API w32_hresult w32_PSFormatForDisplay(
    const struct W32EsPropertyKey* key,
    const struct W32EsPropVariant* variant, w32_u32 flags,
    unsigned short** out) {
    (void)key;
    (void)flags;
    if (!variant || !out) return W32_E_POINTER;
    *out = (unsigned short*)0;
    if (variant->vt == 64) return W32_E_NOTIMPL; // no date formatting
    return w32_PropVariantToStringAlloc(variant, out);
}
W32_ES_API w32_hresult w32_PSFormatPropertyValue(
    void* store, const struct W32EsPropertyKey* key, w32_u32 flags,
    unsigned short** out) {
    if (!store || !key || !out) return W32_E_POINTER;
    void** vtbl = *(void***)store;
    typedef w32_hresult (*GetFn)(void*, const struct W32EsPropertyKey*,
                                 struct W32EsPropVariant*)
        __attribute__((ms_abi));
    if (!vtbl || !vtbl[5]) return W32_E_INVALIDARG;
    struct W32EsPropVariant value;
    w32_es_zero(&value, (int)sizeof(value));
    w32_hresult hr = ((GetFn)vtbl[5])(store, key, &value);
    if (hr < 0) return hr;
    hr = w32_PSFormatForDisplay(key, &value, flags, out);
    w32_es_propvariant_release(&value);
    return hr;
}
// Real version of the win32_notepad.h stub of the same export.
W32_ES_API w32_hresult w32_PropVariantToStringVectorAllocReal(
    const struct W32EsPropVariant* variant, unsigned short*** strings,
    w32_u32* count) {
    if (!variant || !strings || !count) return W32_E_POINTER;
    *strings = (unsigned short**)0;
    *count = 0;
    if (variant->vt == (31 | 0x1000) || variant->vt == (8 | 0x1000)) {
        const unsigned char* head =
            (const unsigned char*)variant->value.ptr;
        if (!head) return W32_E_INVALIDARG;
        w32_u32 n = head[0] | ((w32_u32)head[1] << 8) |
                    ((w32_u32)head[2] << 16) | ((w32_u32)head[3] << 24);
        unsigned short** elems = *(unsigned short***)(head + 8);
        unsigned short** copy = (unsigned short**)w32_alloc(
            (int)(n ? n : 1) * (int)sizeof(void*), 1);
        if (!copy) return W32_E_OUTOFMEMORY;
        for (w32_u32 i = 0; i < n; ++i) {
            char narrow[1024];
            w32_es_narrow(narrow, sizeof(narrow),
                          elems ? elems[i] : (const unsigned short*)0);
            copy[i] = w32_es_dup_wide(narrow);
        }
        *strings = copy;
        *count = n;
        return W32_S_OK;
    }
    if (variant->vt == 31 || variant->vt == 8) {
        unsigned short** copy =
            (unsigned short**)w32_alloc((int)sizeof(void*), 1);
        if (!copy) return W32_E_OUTOFMEMORY;
        char narrow[1024];
        w32_es_narrow(narrow, sizeof(narrow), variant->value.pwszval);
        copy[0] = w32_es_dup_wide(narrow);
        *strings = copy;
        *count = 1;
        return W32_S_OK;
    }
    return W32_E_INVALIDARG;
}

// ---- IShellItem / IShellItem2 -----------------------------------------
// One object, two vtables (IShellItem2 extends IShellItem). The
// item is a file-system path; existence was checked at creation
// (unless the caller asked not to verify).
struct W32EsShellItem {
    void** vtbl;
    int refs;
    int is_item2;
    char winpath[260];
};
static void* w32_es_item_vtbl[8] __attribute__((used));
static void* w32_es_item2_vtbl[19] __attribute__((used));
static struct W32EsShellItem* w32_es_item_new(const char* winpath,
                                              int item2);
W32_ES_API w32_hresult w32_es_item_query(void* self,
                                            const W32Guid* iid,
                                            void** out) {
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_es_iid_shell_item)) {
        if (item->is_item2) {
            // Hand back the IShellItem view of the same object:
            // a second header sharing the path. (COM identity is
            // per-object here; documented simplification.)
            struct W32EsShellItem* view =
                w32_es_item_new(item->winpath, 0);
            if (!view) return W32_E_OUTOFMEMORY;
            *out = view;
            return W32_S_OK;
        }
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    if (w32_guid_equal(iid, &w32_es_iid_shell_item2)) {
        if (!item->is_item2) {
            struct W32EsShellItem* view =
                w32_es_item_new(item->winpath, 1);
            if (!view) return W32_E_OUTOFMEMORY;
            *out = view;
            return W32_S_OK;
        }
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_ES_HELPER int w32_es_item_is_dir(struct W32EsShellItem* item) {
    int is_dir = 0;
    return w32_shell_stat_winpath(item->winpath, &is_dir) && is_dir;
}
W32_ES_API w32_hresult w32_es_item_bind(void* self, void* bind_ctx,
                                           const W32Guid* bhid,
                                           const W32Guid* iid,
                                           void** out) {
    (void)bind_ctx;
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!bhid) return W32_E_POINTER;
    if (w32_guid_equal(bhid, &w32_es_bhid_sf_object)) {
        if (!w32_es_item_is_dir(item)) return W32_E_FAIL;
        struct W32ShellFolder* folder =
            w32_shell_folder_new(item->winpath, 0);
        if (!folder) return W32_E_OUTOFMEMORY;
        if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
            !w32_guid_equal(iid, &w32_iid_shell_folder))
            return W32_E_NOINTERFACE;
        *out = folder;
        return W32_S_OK;
    }
    if (w32_guid_equal(bhid, &w32_es_bhid_enum_items)) {
        if (!w32_es_item_is_dir(item)) return W32_E_FAIL;
        struct W32ShellFolder* folder =
            w32_shell_folder_new(item->winpath, 0);
        if (!folder) return W32_E_OUTOFMEMORY;
        typedef w32_hresult (*EnumFn)(void*, void*, w32_u32, void**)
            __attribute__((ms_abi));
        // IShellFolder::EnumObjects is slot 4.
        return ((EnumFn)folder->vtbl[4])(folder, (void*)0, 0x60u, out);
    }
    return W32_E_NOTIMPL; // other handlers (property store etc.)
}
W32_ES_API w32_hresult w32_es_item_parent(void* self,
                                             const W32Guid* iid,
                                             void** out) {
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    char parent[260];
    w32_copy_str(parent, sizeof(parent), item->winpath);
    w32_shell_normalise(parent);
    if (w32_strlen(parent) <= 3)
        return W32_E_FAIL; // drive root: parent is the desktop
    int last = -1;
    for (int i = 0; parent[i]; ++i)
        if (parent[i] == '\\') last = i;
    if (last < 0) return W32_E_FAIL;
    if (last == 2) parent[3] = '\0'; // keep "C:\"
    else parent[last] = '\0';
    struct W32EsShellItem* view = w32_es_item_new(
        parent, iid && w32_guid_equal(iid, &w32_es_iid_shell_item2));
    if (!view) return W32_E_OUTOFMEMORY;
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_es_iid_shell_item) &&
        !w32_guid_equal(iid, &w32_es_iid_shell_item2))
        return W32_E_NOINTERFACE;
    *out = view;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_item_display_name(
    void* self, w32_u32 form, unsigned short** out) {
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!out) return W32_E_POINTER;
    *out = (unsigned short*)0;
    char shown[320];
    // SIGDN: DESKTOPABSOLUTEPARSING 0x80028000, FILESYSPATH
    // 0x80058000 and DESKTOPABSOLUTEEDITING 0x8004C000 are full
    // paths; URL 0x80068000 is a file: URL; the rest are leaf.
    if (form == 0x80028000u || form == 0x80058000u ||
        form == 0x8004C000u) {
        w32_copy_str(shown, sizeof(shown), item->winpath);
    } else if (form == 0x80068000u) {
        w32_copy_str(shown, sizeof(shown), "file:///");
        for (int i = 0; item->winpath[i]; ++i) {
            char ch = item->winpath[i] == '\\' ? '/' : item->winpath[i];
            int len = w32_strlen(shown);
            if (len + 1 < (int)sizeof(shown)) {
                shown[len] = ch;
                shown[len + 1] = '\0';
            }
        }
    } else {
        const char* base = w32_shell_basename(item->winpath);
        w32_copy_str(shown, sizeof(shown), base[0] ? base : item->winpath);
    }
    *out = w32_es_dup_wide(shown);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_es_item_attributes(void* self, w32_u32 mask,
                                                 w32_u32* out) {
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!out) return W32_E_POINTER;
    int is_dir = 0;
    int exists = w32_shell_stat_winpath(item->winpath, &is_dir);
    if (!exists) return W32_ES_HR_WIN32(2);
    // SFGAO_CANCOPY|CANMOVE|CANRENAME|CANDELETE|FILESYSTEM,
    // plus FOLDER|STORAGE|DROPTARGET for directories.
    w32_u32 attrs = 0x40000000u | 0x1u | 0x2u | 0x10u | 0x20u;
    if (is_dir) attrs |= 0x20000000u | 0x8u | 0x100u;
    *out = mask ? (attrs & mask) : attrs;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_item_compare(void* self, void* other,
                                              w32_u32 hint, int* order) {
    (void)hint;
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!other || !order) return W32_E_POINTER;
    struct W32EsShellItem* rhs = (struct W32EsShellItem*)other;
    if (rhs->vtbl != w32_es_item_vtbl && rhs->vtbl != w32_es_item2_vtbl)
        return W32_E_INVALIDARG;
    int i = 0;
    while (item->winpath[i] && rhs->winpath[i]) {
        int ca = w32_es_lower((unsigned char)item->winpath[i]);
        int cb = w32_es_lower((unsigned char)rhs->winpath[i]);
        if (ca != cb) {
            *order = ca < cb ? -1 : 1;
            return W32_S_FALSE;
        }
        ++i;
    }
    *order = item->winpath[i] == rhs->winpath[i]
                 ? 0
                 : item->winpath[i] ? 1 : -1;
    return *order == 0 ? W32_S_OK : W32_S_FALSE;
}
// IShellItem2 extras.
W32_ES_API w32_hresult w32_es_item2_store(void* self, w32_u32 flags,
                                             const W32Guid* iid,
                                             void** out) {
    (void)flags; // GPS_* handler flags: default store here
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    return w32_es_store_out(w32_es_store_new(1, item->winpath, (void*)0),
                            iid, out);
}
W32_ES_API w32_hresult w32_es_item2_update(void* self, void* bind_ctx) {
    (void)bind_ctx;
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    int is_dir = 0;
    return w32_shell_stat_winpath(item->winpath, &is_dir)
               ? W32_S_OK
               : W32_ES_HR_WIN32(2);
}
W32_ES_API w32_hresult w32_es_item2_property(
    void* self, const struct W32EsPropertyKey* key,
    struct W32EsPropVariant* out) {
    struct W32EsShellItem* item = (struct W32EsShellItem*)self;
    if (!key || !out) return W32_E_POINTER;
    return w32_es_file_property(item->winpath, key, out);
}
W32_ES_API w32_hresult w32_es_item2_filetime(
    void* self, const struct W32EsPropertyKey* key, w32_u64* out) {
    (void)self;
    (void)key;
    if (out) *out = 0;
    return W32_E_NOTIMPL; // no timestamps in the VFS model
}
W32_ES_API w32_hresult w32_es_item2_name(
    void* self, const struct W32EsPropertyKey* key,
    unsigned short** out) {
    struct W32EsPropVariant value;
    w32_hresult hr = w32_es_item2_property(self, key, &value);
    if (hr != W32_S_OK) {
        if (out) *out = (unsigned short*)0;
        return hr == W32_S_FALSE ? W32_E_FAIL : hr;
    }
    hr = w32_PropVariantToStringAlloc(&value, out);
    w32_es_propvariant_release(&value);
    return hr;
}
W32_ES_API w32_hresult w32_es_item2_uint64(
    void* self, const struct W32EsPropertyKey* key, w32_u64* out) {
    struct W32EsPropVariant value;
    w32_hresult hr = w32_es_item2_property(self, key, &value);
    if (hr != W32_S_OK) return hr == W32_S_FALSE ? W32_E_FAIL : hr;
    hr = w32_PropVariantToUInt64(&value, out);
    w32_es_propvariant_release(&value);
    return hr;
}
W32_ES_HELPER void w32_es_item_init_vtbls(void) {
    if (w32_es_item_vtbl[0]) return;
    void* slots[8];
    slots[0] = (void*)w32_es_item_query;
    slots[1] = (void*)w32_es_com_add_ref;
    slots[2] = (void*)w32_es_com_release;
    slots[3] = (void*)w32_es_item_bind;
    slots[4] = (void*)w32_es_item_parent;
    slots[5] = (void*)w32_es_item_display_name;
    slots[6] = (void*)w32_es_item_attributes;
    slots[7] = (void*)w32_es_item_compare;
    for (int i = 0; i < 8; ++i) {
        w32_es_item_vtbl[i] = slots[i];
        w32_es_item2_vtbl[i] = slots[i];
    }
    for (int i = 8; i < 19; ++i)
        w32_es_item2_vtbl[i] = (void*)w32_es_notimpl_slot;
    // IShellItem2: GetPropertyStore, WithCreateObject, ForKeys,
    // GetPropertyDescriptionList, Update, GetProperty, GetCLSID,
    // GetFileTime, GetName, GetPropertyDescription, GetUInt64.
    w32_es_item2_vtbl[8] = (void*)w32_es_item2_store;
    w32_es_item2_vtbl[12] = (void*)w32_es_item2_update;
    w32_es_item2_vtbl[13] = (void*)w32_es_item2_property;
    w32_es_item2_vtbl[15] = (void*)w32_es_item2_filetime;
    w32_es_item2_vtbl[16] = (void*)w32_es_item2_name;
    w32_es_item2_vtbl[18] = (void*)w32_es_item2_uint64;
}
static struct W32EsShellItem* w32_es_item_new(const char* winpath,
                                              int item2) {
    w32_es_item_init_vtbls();
    struct W32EsShellItem* item =
        (struct W32EsShellItem*)w32_alloc((int)sizeof(*item), 1);
    if (!item) return (struct W32EsShellItem*)0;
    item->vtbl = item2 ? w32_es_item2_vtbl : w32_es_item_vtbl;
    item->refs = 1;
    item->is_item2 = item2;
    w32_copy_str(item->winpath, sizeof(item->winpath), winpath);
    w32_shell_normalise(item->winpath);
    return item;
}
W32_ES_HELPER w32_hresult w32_es_item_out(const char* winpath,
                                          const W32Guid* iid, void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    int item2 = iid && w32_guid_equal(iid, &w32_es_iid_shell_item2);
    if (iid && !item2 && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_es_iid_shell_item))
        return W32_E_NOINTERFACE;
    struct W32EsShellItem* item = w32_es_item_new(winpath, item2);
    if (!item) return W32_E_OUTOFMEMORY;
    *out = item;
    return W32_S_OK;
}
// Real version of the win32_notepad.h singleton of the same
// export; register this one for SHCreateItemFromParsingName.
W32_ES_API w32_hresult w32_SHCreateItemFromParsingNameReal(
    const unsigned short* path, void* bind_ctx, const W32Guid* iid,
    void** out) {
    (void)bind_ctx;
    if (!path || !out) return W32_E_POINTER;
    *out = (void*)0;
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir))
        return W32_ES_HR_WIN32(2);
    return w32_es_item_out(narrow, iid, out);
}
W32_ES_API w32_hresult w32_SHCreateItemInKnownFolder(
    const W32Guid* folder_id, w32_u32 flags, const unsigned short* item,
    const W32Guid* iid, void** out) {
    if (!folder_id || !out) return W32_E_POINTER;
    *out = (void*)0;
    const char* known = w32_known_folder_path(folder_id);
    if (!known) return W32_E_INVALIDARG; // unknown FOLDERID
    char full[260];
    if (item && item[0]) {
        char child[260];
        w32_es_narrow(child, sizeof(child), item);
        w32_shell_join(full, sizeof(full), known, child);
    } else {
        w32_copy_str(full, sizeof(full), known);
    }
    w32_shell_normalise(full);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir)) {
        if (flags & 0x8000u) { // KF_FLAG_CREATE
            if (!w32_shell_create_dirs(full))
                return W32_ES_HR_WIN32(3); // ERROR_PATH_NOT_FOUND
        } else if (!(flags & 0x4000u)) { // KF_FLAG_DONT_VERIFY
            return W32_ES_HR_WIN32(2);
        }
    }
    return w32_es_item_out(full, iid, out);
}
W32_ES_API w32_hresult w32_SHCreateItemFromIDList(const void* pidl,
                                                  const W32Guid* iid,
                                                  void** out) {
    if (!pidl || !out) return W32_E_POINTER;
    *out = (void*)0;
    char path[260];
    if (!w32_pidl_to_winpath(pidl, path, sizeof(path)))
        return W32_E_INVALIDARG;
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir))
        return W32_ES_HR_WIN32(2);
    return w32_es_item_out(path, iid, out);
}
W32_ES_API w32_hresult w32_SHCreateItemWithParent(
    const void* parent_pidl, void* parent_folder, const void* child_pidl,
    const W32Guid* iid, void** out) {
    if (!out || !child_pidl) return W32_E_POINTER;
    *out = (void*)0;
    char child[260], full[260];
    if (!w32_pidl_to_winpath(child_pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    if (w32_pidl_is_absolute(child_pidl)) {
        w32_copy_str(full, sizeof(full), child);
    } else if (parent_pidl) {
        char parent[260];
        if (!w32_pidl_to_winpath(parent_pidl, parent, sizeof(parent)))
            return W32_E_INVALIDARG;
        w32_shell_join(full, sizeof(full), parent, child);
    } else if (parent_folder &&
               ((struct W32ShellFolder*)parent_folder)->vtbl ==
                   w32_shell_folder_vtbl) {
        w32_shell_join(full, sizeof(full),
                       ((struct W32ShellFolder*)parent_folder)->winpath,
                       child);
    } else {
        return W32_E_INVALIDARG;
    }
    int is_dir = 0;
    if (!w32_shell_stat_winpath(full, &is_dir))
        return W32_ES_HR_WIN32(2);
    return w32_es_item_out(full, iid, out);
}
W32_ES_API w32_hresult w32_SHCreateShellItem(const void* parent_pidl,
                                             void* parent_folder,
                                             const void* child_pidl,
                                             void** item) {
    return w32_SHCreateItemWithParent(parent_pidl, parent_folder,
                                      child_pidl,
                                      &w32_es_iid_shell_item, item);
}
W32_ES_API w32_hresult w32_SHGetIDListFromObject(void* unknown,
                                                 void** pidl) {
    if (!unknown || !pidl) return W32_E_POINTER;
    *pidl = (void*)0;
    struct W32EsShellItem* item = (struct W32EsShellItem*)unknown;
    if (item->vtbl != w32_es_item_vtbl &&
        item->vtbl != w32_es_item2_vtbl)
        return W32_E_NOINTERFACE;
    *pidl = w32_pidl_from_winpath(item->winpath);
    return *pidl ? W32_S_OK : W32_E_OUTOFMEMORY;
}
// One store per window, so values set through one call are
// visible through the next (AppUserModel properties).
static struct W32EsPropertyStore* w32_es_window_stores[W32_MAX_WINDOWS]
    __attribute__((used));
W32_ES_API w32_hresult w32_SHGetPropertyStoreForWindow(void* hwnd,
                                                       const W32Guid* iid,
                                                       void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    int index = w32_index_of(hwnd);
    if (!w32_win(index))
        return W32_ES_HR_WIN32(1400); // ERROR_INVALID_WINDOW_HANDLE
    if (!w32_es_window_stores[index])
        w32_es_window_stores[index] =
            w32_es_store_new(2, (const char*)0, hwnd);
    struct W32EsPropertyStore* store = w32_es_window_stores[index];
    if (store) ++store->refs;
    return w32_es_store_out(store, iid, out);
}
W32_ES_API w32_hresult w32_SHGetPropertyStoreFromIDList(
    const void* pidl, w32_u32 flags, const W32Guid* iid, void** out) {
    (void)flags;
    if (!pidl || !out) return W32_E_POINTER;
    *out = (void*)0;
    char path[260];
    if (!w32_pidl_to_winpath(pidl, path, sizeof(path)))
        return W32_E_INVALIDARG;
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir))
        return W32_ES_HR_WIN32(2);
    return w32_es_store_out(w32_es_store_new(1, path, (void*)0), iid, out);
}
W32_ES_API w32_hresult w32_SHGetPropertyStoreFromParsingName(
    const unsigned short* path, void* bind_ctx, w32_u32 flags,
    const W32Guid* iid, void** out) {
    (void)bind_ctx;
    (void)flags;
    if (!path || !out) return W32_E_POINTER;
    *out = (void*)0;
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir))
        return W32_ES_HR_WIN32(2);
    return w32_es_store_out(w32_es_store_new(1, narrow, (void*)0), iid,
                            out);
}

// ---- shell32: cached image index / stock icons -----------------------
// System image list indices allocated by this runtime: 0 = file,
// 3 = folder (as SHGetFileInfo reports), stock icons from 100,
// cached file icons from 256. Icon handles are tags in the same
// 0x20000 range LoadIcon returns.
#define W32_ES_ICON_CACHE_MAX 64
struct W32EsIconCache {
    int used;
    int index;
    int icon_index;
    w32_u32 flags;
    char path[260];
};
static struct W32EsIconCache w32_es_icon_cache[W32_ES_ICON_CACHE_MAX]
    __attribute__((used));
static int w32_es_icon_next __attribute__((used)) = 256;
static int w32_es_dup_icon_next __attribute__((used)) = 0x8000;
W32_ES_HELPER int w32_es_cached_image_index(const char* path,
                                            int icon_index,
                                            w32_u32 flags) {
    if (!path || !path[0]) {
        w32_last_error = 87;
        return -1;
    }
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir)) {
        w32_last_error = 2; // ERROR_FILE_NOT_FOUND
        return -1;
    }
    for (int i = 0; i < W32_ES_ICON_CACHE_MAX; ++i) {
        struct W32EsIconCache* entry = &w32_es_icon_cache[i];
        if (entry->used && entry->icon_index == icon_index &&
            entry->flags == flags && w32_streq_ci(entry->path, path))
            return entry->index;
    }
    for (int i = 0; i < W32_ES_ICON_CACHE_MAX; ++i) {
        struct W32EsIconCache* entry = &w32_es_icon_cache[i];
        if (entry->used) continue;
        entry->used = 1;
        entry->index = w32_es_icon_next++;
        entry->icon_index = icon_index;
        entry->flags = flags;
        w32_copy_str(entry->path, sizeof(entry->path), path);
        return entry->index;
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return -1;
}
W32_ES_API int w32_Shell_GetCachedImageIndexW(
    const unsigned short* path, int icon_index, w32_u32 flags) {
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    return w32_es_cached_image_index(path ? narrow : (const char*)0,
                                     icon_index, flags);
}
W32_ES_API int w32_Shell_GetCachedImageIndexA(const char* path,
                                              int icon_index,
                                              w32_u32 flags) {
    return w32_es_cached_image_index(path, icon_index, flags);
}
// SHSTOCKICONINFO x64: cbSize, hIcon, iSysImageIndex, iIcon,
// szPath[MAX_PATH].
struct W32EsStockIconInfo {
    w32_u32 size;
    w32_u32 reserved;
    void* icon;
    int sys_image_index;
    int icon_index;
    unsigned short path[260];
};
_Static_assert(sizeof(struct W32EsStockIconInfo) == 544,
               "SHSTOCKICONINFO size");
W32_ES_API w32_hresult w32_SHGetStockIconInfo(
    int stock_id, w32_u32 flags, struct W32EsStockIconInfo* info) {
    if (!info || info->size < sizeof(*info)) return W32_E_INVALIDARG;
    // SHSTOCKICONID ranges that exist (shellapi.h).
    int valid = (stock_id >= 0 && stock_id <= 106) ||
                (stock_id >= 132 && stock_id <= 140);
    if (!valid) return W32_E_INVALIDARG;
    info->icon = (void*)0;
    info->sys_image_index = 100 + stock_id;
    info->icon_index = -stock_id;
    w32_copy_to_wstr(info->path, 260,
                     "C:\\Windows\\System32\\shell32.dll");
    if (flags & 0x100u) // SHGSI_ICON
        info->icon = (void*)(unsigned long)(0x20000 + 100 + stock_id);
    return W32_S_OK;
}
W32_ES_API void* w32_DuplicateIcon(void* instance, void* icon) {
    (void)instance;
    unsigned long value = (unsigned long)icon;
    if (value < 0x20000 || value >= 0x30000) {
        w32_last_error = 1402; // ERROR_INVALID_CURSOR_HANDLE
        return (void*)0;
    }
    // A fresh tag, distinct from the source, in the icon range.
    return (void*)(unsigned long)(0x20000 + w32_es_dup_icon_next++);
}
// Icon extraction from .ico/.exe resources is not parsed (the
// same honest failure ExtractIconExW already reports).
W32_ES_API void* w32_ExtractIconW(void* instance,
                                  const unsigned short* file,
                                  w32_u32 index) {
    (void)instance; (void)file; (void)index;
    w32_last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED
    return (void*)0;
}
W32_ES_API void* w32_ExtractIconA(void* instance, const char* file,
                                  w32_u32 index) {
    (void)instance; (void)file; (void)index;
    w32_last_error = 120;
    return (void*)0;
}
W32_ES_API w32_hresult w32_SHDefExtractIconW(
    const unsigned short* file, int index, w32_u32 flags,
    void** large, void** small, w32_u32 size) {
    (void)file; (void)index; (void)flags; (void)size;
    if (large) *large = (void*)0;
    if (small) *small = (void*)0;
    return W32_E_NOTIMPL;
}
W32_ES_API w32_hresult w32_SHDefExtractIconA(
    const char* file, int index, w32_u32 flags, void** large,
    void** small, w32_u32 size) {
    (void)file; (void)index; (void)flags; (void)size;
    if (large) *large = (void*)0;
    if (small) *small = (void*)0;
    return W32_E_NOTIMPL;
}
W32_ES_API w32_hresult w32_Shell_GetImageList(int list, const W32Guid* iid,
                                              void** out) {
    (void)list; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL; // no IImageList object yet
}
W32_ES_API w32_hresult w32_SHGetImageList(int list, const W32Guid* iid,
                                          void** out) {
    return w32_Shell_GetImageList(list, iid, out);
}

// ---- shell32: localized names -----------------------------------------
#define W32_ES_LOCALIZED_MAX 16
struct W32EsLocalized {
    int used;
    int resource_id;
    char path[260];
    char module[260];
};
static struct W32EsLocalized w32_es_localized[W32_ES_LOCALIZED_MAX]
    __attribute__((used));
W32_ES_API w32_hresult w32_SHSetLocalizedName(
    const unsigned short* path, const unsigned short* module,
    int resource_id) {
    if (!path || !module) return W32_E_INVALIDARG;
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir))
        return W32_ES_HR_WIN32(2);
    struct W32EsLocalized* slot = (struct W32EsLocalized*)0;
    for (int i = 0; i < W32_ES_LOCALIZED_MAX; ++i) {
        if (w32_es_localized[i].used &&
            w32_streq_ci(w32_es_localized[i].path, narrow)) {
            slot = &w32_es_localized[i];
            break;
        }
        if (!w32_es_localized[i].used && !slot)
            slot = &w32_es_localized[i];
    }
    if (!slot) return W32_E_OUTOFMEMORY;
    slot->used = 1;
    slot->resource_id = resource_id;
    w32_copy_str(slot->path, sizeof(slot->path), narrow);
    w32_es_narrow(slot->module, sizeof(slot->module), module);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHGetLocalizedName(
    const unsigned short* path, unsigned short* module, w32_u32 cap,
    int* resource_id) {
    if (!path || !module || !resource_id) return W32_E_INVALIDARG;
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir))
        return W32_ES_HR_WIN32(2);
    for (int i = 0; i < W32_ES_LOCALIZED_MAX; ++i) {
        if (!w32_es_localized[i].used ||
            !w32_streq_ci(w32_es_localized[i].path, narrow))
            continue;
        if ((w32_u32)w32_strlen(w32_es_localized[i].module) + 1 > cap)
            return W32_ES_HR_WIN32(122);
        w32_copy_to_wstr(module, (int)cap, w32_es_localized[i].module);
        *resource_id = w32_es_localized[i].resource_id;
        return W32_S_OK;
    }
    // No localized name recorded: Windows fails the call and the
    // caller falls back to the file name.
    if (cap > 0) module[0] = 0;
    *resource_id = 0;
    return W32_E_FAIL;
}

// ---- shell32: notification state / tray rect --------------------------
W32_ES_API w32_hresult w32_SHQueryUserNotificationState(int* state) {
    if (!state) return W32_E_POINTER;
    // No presentation mode, quiet time or full-screen D3D app in
    // this model; the user is present and notifications are
    // accepted (QUNS_ACCEPTS_NOTIFICATIONS = 5).
    *state = 5;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_Shell_NotifyIconGetRect(const void* identifier,
                                                   void* rect) {
    if (!identifier || !rect) return W32_E_POINTER;
    w32_u32 size = *(const w32_u32*)identifier;
    if (size < 8) return W32_E_INVALIDARG;
    // NOTIFYICONIDENTIFIER: cbSize, hWnd, uID, guidItem.
    const unsigned char* id = (const unsigned char*)identifier;
    void* hwnd = size >= 16 ? *(void* const*)(id + 8) : (void*)0;
    w32_u32 uid = size >= 24 ? *(const w32_u32*)(id + 16) : 0;
    int has_guid = size >= 40;
    int window_index = hwnd ? w32_index_of(hwnd) : -1;
    if (w32_notify_icon_rect(window_index, uid,
                             has_guid ? id + 24 : (void*)0, has_guid,
                             (int*)rect))
        return W32_S_OK;
    if (has_guid && w32_notify_icon_rect(window_index, uid,
                                         (void*)0, 0, (int*)rect))
        return W32_S_OK;
    return W32_ES_HR_WIN32(1168); // ERROR_NOT_FOUND
}

// ---- shell32: command template ----------------------------------------
// Expand %VAR%, then split application from parameters. Quoted
// application, or the first blank-separated token; a path with
// blanks is taken whole when it names an existing file.
W32_ES_API w32_hresult w32_SHEvaluateSystemCommandTemplate(
    const unsigned short* templ, unsigned short** application,
    unsigned short** command_line, unsigned short** parameters) {
    if (!templ || !templ[0]) return W32_E_INVALIDARG;
    unsigned short expanded[1024];
    w32_ExpandEnvironmentStringsW(templ, expanded, 1024);
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), expanded);
    char app[512], params[512];
    app[0] = '\0';
    params[0] = '\0';
    int i = 0;
    while (narrow[i] == ' ') ++i;
    if (narrow[i] == '"') {
        ++i;
        int out = 0;
        while (narrow[i] && narrow[i] != '"' && out < 510)
            app[out++] = narrow[i++];
        app[out] = '\0';
        if (narrow[i] == '"') ++i;
    } else {
        int is_dir = 0;
        if (w32_shell_stat_winpath(narrow + i, &is_dir) && !is_dir) {
            w32_copy_str(app, sizeof(app), narrow + i);
            i = w32_strlen(narrow);
        } else {
            int out = 0;
            while (narrow[i] && narrow[i] != ' ' && out < 510)
                app[out++] = narrow[i++];
            app[out] = '\0';
        }
    }
    while (narrow[i] == ' ') ++i;
    w32_copy_str(params, sizeof(params), narrow + i);
    if (application) {
        *application = w32_es_dup_wide(app);
        if (!*application) return W32_E_OUTOFMEMORY;
    }
    if (command_line) {
        *command_line = w32_es_dup_wide(narrow);
        if (!*command_line) return W32_E_OUTOFMEMORY;
    }
    if (parameters) {
        *parameters = params[0] ? w32_es_dup_wide(params)
                                : (unsigned short*)0;
        if (params[0] && !*parameters) return W32_E_OUTOFMEMORY;
    }
    return W32_S_OK;
}

// ---- shell32: service objects / app user model ID ---------------------
#define W32_ES_SERVICE_MAX 8
struct W32EsServiceObject {
    int used;
    int enabled;
    W32Guid clsid;
};
static struct W32EsServiceObject w32_es_services[W32_ES_SERVICE_MAX]
    __attribute__((used));
W32_ES_API w32_hresult w32_SHEnableServiceObject(const W32Guid* clsid,
                                                 int enable) {
    if (!clsid) return W32_E_INVALIDARG;
    // Registered service objects live as values named by CLSID
    // under HKLM\...\Explorer\ShellServiceObjects. None are
    // seeded, so an unregistered CLSID is REGDB_E_CLASSNOTREG.
    unsigned short guid[40];
    w32_StringFromGUID2(clsid, guid, 40);
    void* key = (void*)0;
    unsigned short subkey[128];
    w32_copy_to_wstr(
        subkey, 128,
        "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\"
        "ShellServiceObjects");
    int registered = 0;
    if (w32_RegOpenKeyExW(W32_HKEY_LOCAL_MACHINE, subkey, 0, 0, &key) ==
        0) {
        w32_u32 type = 0, size = 0;
        registered = w32_RegQueryValueExW(key, guid, (w32_u32*)0, &type,
                                          (unsigned char*)0, &size) == 0;
    }
    if (!registered) return W32_REGDB_E_CLASSNOTREG;
    for (int i = 0; i < W32_ES_SERVICE_MAX; ++i) {
        if (w32_es_services[i].used &&
            w32_guid_equal(&w32_es_services[i].clsid, clsid)) {
            w32_es_services[i].enabled = enable != 0;
            return W32_S_OK;
        }
    }
    for (int i = 0; i < W32_ES_SERVICE_MAX; ++i) {
        if (w32_es_services[i].used) continue;
        w32_es_services[i].used = 1;
        w32_es_services[i].enabled = enable != 0;
        w32_es_services[i].clsid = *clsid;
        return W32_S_OK;
    }
    return W32_E_OUTOFMEMORY;
}
static char w32_es_app_id[260] __attribute__((used));
W32_ES_API w32_hresult w32_SetCurrentProcessExplicitAppUserModelID(
    const unsigned short* app_id) {
    if (!app_id || !app_id[0]) return W32_E_INVALIDARG;
    w32_es_narrow(w32_es_app_id, sizeof(w32_es_app_id), app_id);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_GetCurrentProcessExplicitAppUserModelID(
    unsigned short** app_id) {
    if (!app_id) return W32_E_POINTER;
    *app_id = (unsigned short*)0;
    if (!w32_es_app_id[0]) return W32_E_FAIL; // none set explicitly
    *app_id = w32_es_dup_wide(w32_es_app_id);
    return *app_id ? W32_S_OK : W32_E_OUTOFMEMORY;
}

// ---- shell32: recycle bin ---------------------------------------------
// Contents of C:\$Recycle.Bin in the VFS (/tmp/$Recycle.Bin).
W32_ES_HELPER void w32_es_recycle_scan(const char* mapped, int depth,
                                       w32_u64* size, w32_u64* items) {
    for (int i = 0;; ++i) {
        struct sagami_dir_entry entry;
        if (sagami_readdir(mapped, i, &entry) < 0) break;
        char child[320];
        w32_copy_str(child, sizeof(child), mapped);
        w32_shell_cat(child, sizeof(child), "/");
        w32_shell_cat(child, sizeof(child), entry.name);
        if (entry.type == 2) {
            if (depth < 4)
                w32_es_recycle_scan(child, depth + 1, size, items);
        } else {
            *size += entry.size;
            *items += 1;
        }
    }
}
static w32_u64 w32_es_recycle_size __attribute__((used));
static w32_u64 w32_es_recycle_items __attribute__((used));
W32_ES_API void w32_SHUpdateRecycleBinIcon(void) {
    // No desktop recycle-bin icon to repaint; refresh the cached
    // empty/full state the query below reports.
    char mapped[256];
    w32_map_path("C:\\$Recycle.Bin", mapped, sizeof(mapped));
    w32_es_recycle_size = 0;
    w32_es_recycle_items = 0;
    struct sagami_stat info;
    if (sagami_stat(mapped, &info) >= 0 && info.type == 2)
        w32_es_recycle_scan(mapped, 0, &w32_es_recycle_size,
                            &w32_es_recycle_items);
}
struct W32EsQueryRbInfo {
    w32_u32 size;
    w32_u32 reserved;
    w32_i64 total_size;
    w32_i64 num_items;
};
_Static_assert(sizeof(struct W32EsQueryRbInfo) == 24,
               "SHQUERYRBINFO size");
W32_ES_HELPER w32_hresult w32_es_query_recycle_bin(
    const char* root, struct W32EsQueryRbInfo* info) {
    if (!info || info->size < sizeof(*info)) return W32_E_INVALIDARG;
    if (root && root[0] &&
        !((root[0] == 'C' || root[0] == 'c') && root[1] == ':'))
        return W32_ES_HR_WIN32(3); // only drive C: exists
    w32_SHUpdateRecycleBinIcon();
    info->total_size = (w32_i64)w32_es_recycle_size;
    info->num_items = (w32_i64)w32_es_recycle_items;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHQueryRecycleBinW(
    const unsigned short* root, struct W32EsQueryRbInfo* info) {
    char narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), root);
    return w32_es_query_recycle_bin(root ? narrow : (const char*)0, info);
}
W32_ES_API w32_hresult w32_SHQueryRecycleBinA(
    const char* root, struct W32EsQueryRbInfo* info) {
    return w32_es_query_recycle_bin(root, info);
}
W32_ES_HELPER int w32_es_recycle_empty_dir(const char* mapped, int depth) {
    int ok = 1;
    for (int i = 0;; ++i) {
        struct sagami_dir_entry entry;
        if (sagami_readdir(mapped, 0, &entry) < 0) break;
        char child[320];
        w32_copy_str(child, sizeof(child), mapped);
        w32_shell_cat(child, sizeof(child), "/");
        w32_shell_cat(child, sizeof(child), entry.name);
        if (entry.type == 2 && depth < 4) {
            if (!w32_es_recycle_empty_dir(child, depth + 1)) ok = 0;
        }
        if (sagami_unlink(child) < 0) {
            // Directories may need a second pass after emptying.
            if (entry.type != 2) ok = 0;
            else if (sagami_unlink(child) < 0) {
                struct sagami_stat info;
                if (sagami_stat(child, &info) >= 0) ok = 0;
            }
        }
        if (i > 4096) break; // cannot make progress
    }
    return ok;
}
W32_ES_API w32_hresult w32_SHEmptyRecycleBinW(void* hwnd,
                                              const unsigned short* root,
                                              w32_u32 flags) {
    (void)hwnd;
    char narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), root);
    if (root && narrow[0] &&
        !((narrow[0] == 'C' || narrow[0] == 'c') && narrow[1] == ':'))
        return W32_ES_HR_WIN32(3);
    w32_SHUpdateRecycleBinIcon();
    if (w32_es_recycle_items == 0) return W32_S_OK;
    if (!(flags & 0x1u)) { // SHERB_NOCONFIRMATION
        int answer = w32_MessageBoxA(
            hwnd, "Permanently delete the items in the Recycle Bin?",
            "Empty Recycle Bin", 0x24); // MB_YESNO | MB_ICONQUESTION
        if (answer != 6) return W32_S_FALSE; // IDYES
    }
    char mapped[256];
    w32_map_path("C:\\$Recycle.Bin", mapped, sizeof(mapped));
    int ok = w32_es_recycle_empty_dir(mapped, 0);
    w32_SHUpdateRecycleBinIcon();
    return ok ? W32_S_OK : W32_E_FAIL;
}
W32_ES_API w32_hresult w32_SHEmptyRecycleBinA(void* hwnd, const char* root,
                                              w32_u32 flags) {
    unsigned short wide[64];
    if (root) w32_copy_to_wstr(wide, 64, root);
    return w32_SHEmptyRecycleBinW(hwnd, root ? wide : (unsigned short*)0,
                                  flags);
}

// ---- shell32: change notification registration ------------------------
// Registrations are real state. Delivery goes through
// w32_explorer_shell_change_notify(), which the parent step can
// call from SHChangeNotify (win32_shell.h) to post the registered
// window messages; until then no events are delivered, matching
// the existing SHChangeNotify no-op.
#define W32_ES_CHANGE_MAX 16
struct W32EsChangeReg {
    int used;
    w32_u32 id;
    int hwnd_index;
    int sources;
    int events;
    w32_u32 message;
    void* pidl;
    int recursive;
};
static struct W32EsChangeReg w32_es_change_regs[W32_ES_CHANGE_MAX]
    __attribute__((used));
static w32_u32 w32_es_change_next_id __attribute__((used)) = 1;
static int w32_es_notify_thread_enabled __attribute__((used)) = 1;
static int w32_es_notify_suspended __attribute__((used));
struct W32EsChangeEntry {
    const void* pidl;
    int recursive;
    int reserved;
};
W32_ES_API w32_u32 w32_SHChangeNotifyRegister(
    void* hwnd, int sources, int events, w32_u32 message, int count,
    const struct W32EsChangeEntry* entries) {
    int index = w32_index_of(hwnd);
    if (!w32_win(index) || count < 0 || (count > 0 && !entries)) {
        w32_last_error = 87;
        return 0;
    }
    if (count == 0) count = 1; // one registration, whole namespace
    w32_u32 id = w32_es_change_next_id;
    int made = 0;
    for (int e = 0; e < count; ++e) {
        for (int i = 0; i < W32_ES_CHANGE_MAX; ++i) {
            if (w32_es_change_regs[i].used) continue;
            struct W32EsChangeReg* reg = &w32_es_change_regs[i];
            reg->used = 1;
            reg->id = id;
            reg->hwnd_index = index;
            reg->sources = sources;
            reg->events = events;
            reg->message = message;
            reg->pidl = entries && entries[e].pidl
                            ? w32_ILClone(entries[e].pidl)
                            : (void*)0;
            reg->recursive = entries ? entries[e].recursive : 1;
            ++made;
            break;
        }
    }
    if (!made) {
        w32_last_error = 8;
        return 0;
    }
    ++w32_es_change_next_id;
    return id;
}
W32_ES_API int w32_SHChangeNotifyDeregister(w32_u32 id) {
    int found = 0;
    for (int i = 0; i < W32_ES_CHANGE_MAX; ++i) {
        if (w32_es_change_regs[i].used &&
            w32_es_change_regs[i].id == id) {
            w32_es_change_regs[i].used = 0;
            found = 1;
        }
    }
    if (!found) w32_last_error = 87;
    return found;
}
W32_ES_API int w32_SHChangeNotifyRegisterThread(w32_u32 status) {
    // SCNRT_ENABLE 0 / SCNRT_DISABLE 1 for this (the only) thread.
    if (status > 1) {
        w32_last_error = 87;
        return 0;
    }
    w32_es_notify_thread_enabled = status == 0;
    return 1;
}
W32_ES_API int w32_SHChangeNotifySuspendResume(int suspend,
                                               const void* pidl,
                                               int recursive,
                                               w32_u32 reserved) {
    (void)pidl;
    (void)recursive;
    (void)reserved;
    w32_es_notify_suspended = suspend != 0;
    return 1;
}
// Delivery hook for SHChangeNotify: posts wMsg with an
// SHNOTIFYSTRUCT { dwItem1, dwItem2 } in wParam and the event in
// lParam, as Windows does.
W32_ES_HELPER void w32_explorer_shell_change_notify(int event,
                                                    w32_u32 flags,
                                                    const void* item1,
                                                    const void* item2) {
    (void)flags;
    if (!w32_es_notify_thread_enabled || w32_es_notify_suspended)
        return;
    for (int i = 0; i < W32_ES_CHANGE_MAX; ++i) {
        struct W32EsChangeReg* reg = &w32_es_change_regs[i];
        if (!reg->used || !(reg->events & event)) continue;
        if (!w32_win(reg->hwnd_index)) continue;
        void** notify = (void**)w32_alloc(2 * (int)sizeof(void*), 1);
        if (!notify) return;
        notify[0] = item1 ? w32_ILClone(item1) : (void*)0;
        notify[1] = item2 ? w32_ILClone(item2) : (void*)0;
        w32_post(reg->hwnd_index, reg->message,
                 (w32_u64)(unsigned long)notify, event);
    }
}

// ---- shell32: bind / data / path preparation --------------------------
W32_ES_HELPER const void* w32_es_pidl_last(const void* pidl) {
    const unsigned char* at = (const unsigned char*)pidl;
    const unsigned char* last = at;
    while (w32_pidl_item_size(at) != 0) {
        last = at;
        at += w32_pidl_item_size(at);
    }
    return last;
}
W32_ES_API w32_hresult w32_SHBindToParent(const void* pidl,
                                          const W32Guid* iid, void** out,
                                          const void** child) {
    if (!pidl || !out) return W32_E_POINTER;
    *out = (void*)0;
    char path[260];
    if (!w32_pidl_to_winpath(pidl, path, sizeof(path)))
        return W32_E_INVALIDARG;
    w32_shell_normalise(path);
    if (child) *child = w32_es_pidl_last(pidl);
    if (w32_strlen(path) <= 3) {
        // Parent of a drive root is the desktop folder.
        return w32_SHGetDesktopFolder(out);
    }
    int last = -1;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\') last = i;
    if (last == 2) path[3] = '\0';
    else if (last > 0) path[last] = '\0';
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_shell_folder))
        return W32_E_NOINTERFACE;
    struct W32ShellFolder* folder = w32_shell_folder_new(path, 0);
    if (!folder) return W32_E_OUTOFMEMORY;
    *out = folder;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHBindToFolderIDListParent(
    void* root_folder, const void* pidl, const W32Guid* iid, void** out,
    const void** child) {
    if (!root_folder || !pidl || !out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32ShellFolder* root = (struct W32ShellFolder*)root_folder;
    if (root->vtbl != w32_shell_folder_vtbl) return W32_E_INVALIDARG;
    char rel[260], full[260];
    if (!w32_pidl_to_winpath(pidl, rel, sizeof(rel)))
        return W32_E_INVALIDARG;
    if (w32_pidl_is_absolute(pidl))
        w32_copy_str(full, sizeof(full), rel);
    else
        w32_shell_join(full, sizeof(full), root->winpath, rel);
    if (child) *child = w32_es_pidl_last(pidl);
    w32_shell_normalise(full);
    int last = -1;
    for (int i = 0; full[i]; ++i)
        if (full[i] == '\\') last = i;
    if (last == 2) full[3] = '\0';
    else if (last > 0) full[last] = '\0';
    if (iid && !w32_guid_equal(iid, &w32_iid_unknown) &&
        !w32_guid_equal(iid, &w32_iid_shell_folder))
        return W32_E_NOINTERFACE;
    struct W32ShellFolder* folder = w32_shell_folder_new(full, 0);
    if (!folder) return W32_E_OUTOFMEMORY;
    *out = folder;
    return W32_S_OK;
}
// WIN32_FIND_DATAW (592 bytes of fields used here).
struct W32EsFindDataW {
    w32_u32 attributes;
    w32_u32 creation_low, creation_high;
    w32_u32 access_low, access_high;
    w32_u32 write_low, write_high;
    w32_u32 size_high;
    w32_u32 size_low;
    w32_u32 reserved0;
    w32_u32 reserved1;
    unsigned short file_name[260];
    unsigned short alternate_name[14];
};
W32_ES_API w32_hresult w32_SHGetDataFromIDListW(void* folder_ptr,
                                                const void* child_pidl,
                                                int format, void* data,
                                                int size) {
    if (!folder_ptr || !child_pidl || !data) return W32_E_POINTER;
    if (format != 1) return W32_E_NOTIMPL; // SHGDFIL_FINDDATA only
    if (size < (int)sizeof(struct W32EsFindDataW))
        return W32_E_INVALIDARG;
    struct W32ShellFolder* folder = (struct W32ShellFolder*)folder_ptr;
    if (folder->vtbl != w32_shell_folder_vtbl) return W32_E_INVALIDARG;
    char child[260], full[260];
    if (!w32_pidl_to_winpath(child_pidl, child, sizeof(child)))
        return W32_E_INVALIDARG;
    if (w32_pidl_is_absolute(child_pidl))
        w32_copy_str(full, sizeof(full), child);
    else
        w32_shell_join(full, sizeof(full), folder->winpath, child);
    char mapped[256];
    w32_map_path(full, mapped, sizeof(mapped));
    struct sagami_stat info;
    if (sagami_stat(mapped, &info) < 0) return W32_ES_HR_WIN32(2);
    struct W32EsFindDataW* find = (struct W32EsFindDataW*)data;
    w32_es_zero(find, (int)sizeof(*find));
    find->attributes = info.type == 2 ? 0x10 : 0x80;
    find->size_low = info.type == 2 ? 0 : info.size;
    // FILETIME fields stay zero: the VFS has no timestamps.
    const char* base = w32_shell_basename(full);
    w32_copy_to_wstr(find->file_name, 260, base[0] ? base : full);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHPathPrepareForWriteW(
    void* hwnd, void* enable_modeless, const unsigned short* path,
    w32_u32 flags) {
    (void)enable_modeless;
    if (!path) return W32_E_INVALIDARG;
    char narrow[260], dir[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    w32_copy_str(dir, sizeof(dir), narrow);
    if (!(flags & 0x4u)) { // SHPPFW_IGNOREFILENAME
        int last = -1;
        for (int i = 0; dir[i]; ++i)
            if (dir[i] == '\\' || dir[i] == '/') last = i;
        if (last == 2) dir[3] = '\0';
        else if (last > 0) dir[last] = '\0';
        else w32_copy_str(dir, sizeof(dir), "C:\\");
    }
    int is_dir = 0;
    if (w32_shell_stat_winpath(dir, &is_dir))
        return is_dir ? W32_S_OK : W32_ES_HR_WIN32(267); // NOT_A_DIRECTORY
    if (flags & 0x1u) // SHPPFW_DIRCREATE
        return w32_shell_create_dirs(dir) ? W32_S_OK
                                          : W32_ES_HR_WIN32(3);
    if (flags & 0x2u) { // SHPPFW_ASKDIRCREATE
        int answer = w32_MessageBoxA(
            hwnd, "The folder does not exist. Create it?",
            "Create Folder", 0x24);
        if (answer != 6) return W32_ES_HR_WIN32(3);
        return w32_shell_create_dirs(dir) ? W32_S_OK
                                          : W32_ES_HR_WIN32(3);
    }
    return W32_ES_HR_WIN32(3); // ERROR_PATH_NOT_FOUND
}
W32_ES_API w32_hresult w32_SHPathPrepareForWriteA(
    void* hwnd, void* enable_modeless, const char* path, w32_u32 flags) {
    if (!path) return W32_E_INVALIDARG;
    unsigned short wide[260];
    w32_copy_to_wstr(wide, 260, path);
    return w32_SHPathPrepareForWriteW(hwnd, enable_modeless, wide, flags);
}
W32_ES_API int w32_SHCreateDirectoryExA(void* hwnd, const char* path,
                                        void* security) {
    (void)security;
    if (!path) return 87;
    int is_dir = 0;
    if (w32_shell_stat_winpath(path, &is_dir))
        return is_dir ? 183 : 80;
    (void)hwnd;
    return w32_shell_create_dirs(path) ? 0 : 3;
}
// shell32 SHGetDiskFreeSpaceEx: the VFS exposes no capacity, so
// this forwards the kernel32 answer (honest failure) unchanged.
W32_ES_API int w32_SHGetDiskFreeSpaceExW(const unsigned short* directory,
                                         w32_u64* free_available,
                                         w32_u64* total,
                                         w32_u64* total_free) {
    return w32_GetDiskFreeSpaceExW(directory, free_available, total,
                                   total_free);
}
W32_ES_API int w32_SHGetDiskFreeSpaceExA(const char* directory,
                                         w32_u64* free_available,
                                         w32_u64* total,
                                         w32_u64* total_free) {
    unsigned short wide[260];
    if (directory) w32_copy_to_wstr(wide, 260, directory);
    return w32_GetDiskFreeSpaceExW(directory ? wide : (unsigned short*)0,
                                   free_available, total, total_free);
}

// ---- IStream (shcore / shlwapi stream helpers) ------------------------
// In-memory stream; file streams load on open and write back on
// Commit and on final Release when opened for writing.
struct W32EsStream {
    void** vtbl;
    int refs;
    unsigned char* data;
    w32_u32 size;
    w32_u32 capacity;
    w32_u32 pos;
    w32_u32 mode; // STGM access bits
    int is_file;
    char winpath[260];
};
static void* w32_es_stream_vtbl[14] __attribute__((used));
W32_ES_HELPER int w32_es_stream_reserve(struct W32EsStream* stream,
                                        w32_u32 needed) {
    if (needed <= stream->capacity) return 1;
    w32_u32 capacity = stream->capacity ? stream->capacity : 256;
    while (capacity < needed) capacity *= 2;
    unsigned char* fresh = (unsigned char*)w32_alloc((int)capacity, 1);
    if (!fresh) return 0;
    if (stream->data && stream->size)
        w32_es_copy(fresh, stream->data, (int)stream->size);
    stream->data = fresh;
    stream->capacity = capacity;
    return 1;
}
W32_ES_HELPER w32_hresult w32_es_stream_flush(
    struct W32EsStream* stream) {
    if (!stream->is_file || (stream->mode & 0x3u) == 0)
        return W32_S_OK; // read-only or memory stream
    char mapped[256];
    w32_map_path(stream->winpath, mapped, sizeof(mapped));
    int fd = sagami_open(mapped, 0100 | 01000); // O_CREAT|O_TRUNC
    if (fd < 0) return W32_ES_HR_WIN32(5);      // ERROR_ACCESS_DENIED
    w32_u32 done = 0;
    while (done < stream->size) {
        int chunk = (int)(stream->size - done);
        if (chunk > 4096) chunk = 4096;
        int wrote = sagami_write(fd, (const char*)stream->data + done,
                                 chunk);
        if (wrote <= 0) break;
        done += (w32_u32)wrote;
    }
    sagami_close(fd);
    return done == stream->size ? W32_S_OK : W32_E_FAIL;
}
W32_ES_API w32_hresult w32_es_stream_query(void* self,
                                              const W32Guid* iid,
                                              void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid) return W32_E_POINTER;
    if (w32_guid_equal(iid, &w32_iid_unknown) ||
        w32_guid_equal(iid, &w32_es_iid_stream) ||
        w32_guid_equal(iid, &w32_es_iid_sequential_stream)) {
        w32_es_com_add_ref(self);
        *out = self;
        return W32_S_OK;
    }
    return W32_E_NOINTERFACE;
}
W32_ES_API w32_u32 w32_es_stream_release(void* self) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    int refs = --stream->refs;
    if (refs <= 0) w32_es_stream_flush(stream);
    return refs > 0 ? (w32_u32)refs : 0;
}
W32_ES_API w32_hresult w32_es_stream_read(void* self, void* buffer,
                                             w32_u32 count,
                                             w32_u32* read_out) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (!buffer && count) return W32_E_POINTER;
    w32_u32 avail = stream->pos < stream->size
                        ? stream->size - stream->pos
                        : 0;
    w32_u32 got = count < avail ? count : avail;
    if (got) w32_es_copy(buffer, stream->data + stream->pos, (int)got);
    stream->pos += got;
    if (read_out) *read_out = got;
    return got == count ? W32_S_OK : W32_S_FALSE;
}
W32_ES_API w32_hresult w32_es_stream_write(void* self,
                                              const void* buffer,
                                              w32_u32 count,
                                              w32_u32* written_out) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (!buffer && count) return W32_E_POINTER;
    if ((stream->mode & 0x3u) == 0 && stream->is_file)
        return (w32_hresult)0x80030005u; // STG_E_ACCESSDENIED
    if (!w32_es_stream_reserve(stream, stream->pos + count))
        return W32_E_OUTOFMEMORY;
    if (stream->pos > stream->size) { // zero-fill the gap
        for (w32_u32 i = stream->size; i < stream->pos; ++i)
            stream->data[i] = 0;
        stream->size = stream->pos;
    }
    if (count) w32_es_copy(stream->data + stream->pos, buffer, (int)count);
    stream->pos += count;
    if (stream->pos > stream->size) stream->size = stream->pos;
    if (written_out) *written_out = count;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_stream_seek(void* self, w32_i64 move,
                                             w32_u32 origin,
                                             w32_u64* new_pos) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    w32_i64 base = origin == 0   ? 0
                   : origin == 1 ? (w32_i64)stream->pos
                   : origin == 2 ? (w32_i64)stream->size
                                 : -1;
    if (base < 0) return W32_E_INVALIDARG;
    w32_i64 at = base + move;
    if (at < 0) return W32_E_INVALIDARG;
    stream->pos = (w32_u32)at;
    if (new_pos) *new_pos = (w32_u64)at;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_stream_set_size(void* self,
                                                 w32_u64 size) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (size > 0x1000000u) return W32_E_OUTOFMEMORY;
    if (!w32_es_stream_reserve(stream, (w32_u32)size))
        return W32_E_OUTOFMEMORY;
    if (size > stream->size)
        for (w32_u32 i = stream->size; i < (w32_u32)size; ++i)
            stream->data[i] = 0;
    stream->size = (w32_u32)size;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_stream_copy_to(void* self, void* dest,
                                                w32_u64 count,
                                                w32_u64* read_out,
                                                w32_u64* written_out) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (!dest) return W32_E_POINTER;
    void** vtbl = *(void***)dest;
    typedef w32_hresult (*WriteFn)(void*, const void*, w32_u32, w32_u32*)
        __attribute__((ms_abi));
    if (!vtbl || !vtbl[4]) return W32_E_INVALIDARG;
    w32_u64 total = 0;
    while (total < count && stream->pos < stream->size) {
        w32_u32 chunk = stream->size - stream->pos;
        if (chunk > count - total) chunk = (w32_u32)(count - total);
        w32_u32 wrote = 0;
        w32_hresult hr = ((WriteFn)vtbl[4])(
            dest, stream->data + stream->pos, chunk, &wrote);
        if (hr < 0) return hr;
        stream->pos += wrote;
        total += wrote;
        if (wrote == 0) break;
    }
    if (read_out) *read_out = total;
    if (written_out) *written_out = total;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_es_stream_commit(void* self, w32_u32 flags) {
    (void)flags;
    return w32_es_stream_flush((struct W32EsStream*)self);
}
W32_ES_API w32_hresult w32_es_stream_stat(void* self, void* stat,
                                             w32_u32 flags) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (!stat) return W32_E_POINTER;
    // STATSTG: name ptr, type, cbSize, 3x FILETIME, mode, locks,
    // CLSID, state bits, reserved = 80 bytes.
    unsigned char* at = (unsigned char*)stat;
    w32_es_zero(at, 80);
    if (!(flags & 0x1u)) { // STATFLAG_NONAME not set
        const char* base = stream->is_file
                               ? w32_shell_basename(stream->winpath)
                               : "";
        *(unsigned short**)at = w32_es_dup_wide(base);
    }
    *(w32_u32*)(at + 8) = 2; // STGTY_STREAM
    *(w32_u64*)(at + 16) = stream->size;
    *(w32_u32*)(at + 48) = stream->mode;
    return W32_S_OK;
}
static struct W32EsStream* w32_es_stream_new(const unsigned char* init,
                                             w32_u32 size);
W32_ES_API w32_hresult w32_es_stream_clone(void* self, void** out) {
    struct W32EsStream* stream = (struct W32EsStream*)self;
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    struct W32EsStream* copy =
        w32_es_stream_new(stream->data, stream->size);
    if (!copy) return W32_E_OUTOFMEMORY;
    copy->pos = stream->pos;
    copy->mode = stream->mode;
    copy->is_file = stream->is_file;
    w32_copy_str(copy->winpath, sizeof(copy->winpath), stream->winpath);
    *out = copy;
    return W32_S_OK;
}
W32_ES_HELPER void w32_es_stream_init_vtbl(void) {
    if (w32_es_stream_vtbl[0]) return;
    for (int i = 0; i < 14; ++i)
        w32_es_stream_vtbl[i] = (void*)w32_es_notimpl_slot;
    w32_es_stream_vtbl[0] = (void*)w32_es_stream_query;
    w32_es_stream_vtbl[1] = (void*)w32_es_com_add_ref;
    w32_es_stream_vtbl[2] = (void*)w32_es_stream_release;
    w32_es_stream_vtbl[3] = (void*)w32_es_stream_read;
    w32_es_stream_vtbl[4] = (void*)w32_es_stream_write;
    w32_es_stream_vtbl[5] = (void*)w32_es_stream_seek;
    w32_es_stream_vtbl[6] = (void*)w32_es_stream_set_size;
    w32_es_stream_vtbl[7] = (void*)w32_es_stream_copy_to;
    w32_es_stream_vtbl[8] = (void*)w32_es_stream_commit;
    // 9 Revert, 10 LockRegion, 11 UnlockRegion stay E_NOTIMPL.
    w32_es_stream_vtbl[12] = (void*)w32_es_stream_stat;
    w32_es_stream_vtbl[13] = (void*)w32_es_stream_clone;
}
static struct W32EsStream* w32_es_stream_new(const unsigned char* init,
                                             w32_u32 size) {
    w32_es_stream_init_vtbl();
    struct W32EsStream* stream =
        (struct W32EsStream*)w32_alloc((int)sizeof(*stream), 1);
    if (!stream) return (struct W32EsStream*)0;
    stream->vtbl = w32_es_stream_vtbl;
    stream->refs = 1;
    stream->mode = 2; // STGM_READWRITE
    if (size) {
        if (!w32_es_stream_reserve(stream, size))
            return (struct W32EsStream*)0;
        if (init) w32_es_copy(stream->data, init, (int)size);
        stream->size = size;
    }
    return stream;
}
W32_ES_API void* w32_SHCreateMemStream(const unsigned char* init,
                                       w32_u32 size) {
    return w32_es_stream_new(init, size);
}
W32_ES_API w32_hresult w32_SHCreateStreamOnFileEx(
    const unsigned short* file, w32_u32 mode, w32_u32 attributes,
    int create, void* template_stream, void** out) {
    (void)attributes;
    (void)template_stream;
    if (!file || !out) return W32_E_POINTER;
    *out = (void*)0;
    char narrow[260], mapped[256];
    w32_es_narrow(narrow, sizeof(narrow), file);
    w32_map_path(narrow, mapped, sizeof(mapped));
    struct sagami_stat info;
    int exists = sagami_stat(mapped, &info) >= 0;
    if (exists && info.type == 2) return W32_ES_HR_WIN32(5);
    if (!exists && !create && !(mode & 0x1000u)) // STGM_CREATE
        return W32_ES_HR_WIN32(2);
    struct W32EsStream* stream = w32_es_stream_new((const unsigned char*)0, 0);
    if (!stream) return W32_E_OUTOFMEMORY;
    stream->is_file = 1;
    stream->mode = mode;
    w32_copy_str(stream->winpath, sizeof(stream->winpath), narrow);
    if (exists && !(mode & 0x1000u)) {
        int fd = sagami_open(mapped, 0);
        if (fd < 0) return W32_ES_HR_WIN32(5);
        if (!w32_es_stream_reserve(stream, info.size ? info.size : 1)) {
            sagami_close(fd);
            return W32_E_OUTOFMEMORY;
        }
        w32_u32 done = 0;
        while (done < info.size) {
            int chunk = (int)(info.size - done);
            if (chunk > 4096) chunk = 4096;
            int got = sagami_read(fd, (char*)stream->data + done, chunk);
            if (got <= 0) break;
            done += (w32_u32)got;
        }
        sagami_close(fd);
        stream->size = done;
    }
    *out = stream;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHCreateStreamOnFileW(
    const unsigned short* file, w32_u32 mode, void** out) {
    return w32_SHCreateStreamOnFileEx(file, mode, 0, 0, (void*)0, out);
}
W32_ES_API w32_hresult w32_SHCreateStreamOnFileA(const char* file,
                                                 w32_u32 mode, void** out) {
    if (!file) return W32_E_POINTER;
    unsigned short wide[260];
    w32_copy_to_wstr(wide, 260, file);
    return w32_SHCreateStreamOnFileW(wide, mode, out);
}
// ole32 stream-on-HGLOBAL over the same object.
W32_ES_API w32_hresult w32_CreateStreamOnHGlobal(void* global,
                                                 int delete_on_release,
                                                 void** out) {
    (void)delete_on_release; // arena heap
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    w32_u32 size = global ? (w32_u32)w32_alloc_size(global) : 0;
    struct W32EsStream* stream =
        w32_es_stream_new((const unsigned char*)global, size);
    if (!stream) return W32_E_OUTOFMEMORY;
    *out = stream;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_GetHGlobalFromStream(void* stream_ptr,
                                                void** global) {
    if (!stream_ptr || !global) return W32_E_POINTER;
    *global = (void*)0;
    struct W32EsStream* stream = (struct W32EsStream*)stream_ptr;
    if (stream->vtbl != w32_es_stream_vtbl) return W32_E_INVALIDARG;
    if (!stream->data) w32_es_stream_reserve(stream, 1);
    *global = stream->data;
    return W32_S_OK;
}
// IStream_* helpers (shlwapi): call through the vtable so they
// work on any IStream, not only ours.
W32_ES_HELPER void* w32_es_stream_slot(void* stream, int slot) {
    if (!stream) return (void*)0;
    void** vtbl = *(void***)stream;
    return vtbl ? vtbl[slot] : (void*)0;
}
W32_ES_API w32_hresult w32_IStream_Read(void* stream, void* buffer,
                                        w32_u32 count) {
    typedef w32_hresult (*ReadFn)(void*, void*, w32_u32, w32_u32*)
        __attribute__((ms_abi));
    ReadFn fn = (ReadFn)w32_es_stream_slot(stream, 3);
    if (!fn) return W32_E_INVALIDARG;
    w32_u32 got = 0;
    w32_hresult hr = fn(stream, buffer, count, &got);
    if (hr < 0) return hr;
    return got == count ? W32_S_OK : W32_S_FALSE;
}
W32_ES_API w32_hresult w32_IStream_Write(void* stream, const void* buffer,
                                         w32_u32 count) {
    typedef w32_hresult (*WriteFn)(void*, const void*, w32_u32, w32_u32*)
        __attribute__((ms_abi));
    WriteFn fn = (WriteFn)w32_es_stream_slot(stream, 4);
    if (!fn) return W32_E_INVALIDARG;
    w32_u32 wrote = 0;
    w32_hresult hr = fn(stream, buffer, count, &wrote);
    if (hr < 0) return hr;
    return wrote == count ? W32_S_OK : W32_S_FALSE;
}
W32_ES_API w32_hresult w32_IStream_Reset(void* stream) {
    typedef w32_hresult (*SeekFn)(void*, w32_i64, w32_u32, w32_u64*)
        __attribute__((ms_abi));
    SeekFn fn = (SeekFn)w32_es_stream_slot(stream, 5);
    if (!fn) return W32_E_INVALIDARG;
    return fn(stream, 0, 0, (w32_u64*)0); // STREAM_SEEK_SET
}
W32_ES_API w32_hresult w32_IStream_Size(void* stream, w32_u64* size) {
    if (!size) return W32_E_POINTER;
    typedef w32_hresult (*StatFn)(void*, void*, w32_u32)
        __attribute__((ms_abi));
    StatFn fn = (StatFn)w32_es_stream_slot(stream, 12);
    if (!fn) return W32_E_INVALIDARG;
    unsigned char stat[80];
    w32_hresult hr = fn(stream, stat, 1); // STATFLAG_NONAME
    if (hr < 0) return hr;
    *size = *(w32_u64*)(stat + 16);
    return W32_S_OK;
}
// WinRT random-access streams: no WinRT runtime here.
W32_ES_API w32_hresult w32_CreateRandomAccessStreamOnFile(
    const unsigned short* file, w32_u32 access, const W32Guid* iid,
    void** out) {
    (void)file; (void)access; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL;
}
W32_ES_API w32_hresult w32_CreateStreamOverRandomAccessStream(
    void* random_access, const W32Guid* iid, void** out) {
    (void)random_access; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL;
}
W32_ES_API w32_hresult w32_CreateRandomAccessStreamOverStream(
    void* stream, w32_u32 options, const W32Guid* iid, void** out) {
    (void)stream; (void)options; (void)iid;
    if (out) *out = (void*)0;
    return W32_E_NOTIMPL;
}

// ---- shcore: scaling ---------------------------------------------------
static int w32_es_dpi_awareness __attribute__((used)) = -1; // unset
W32_ES_API w32_hresult w32_SetProcessDpiAwareness(int awareness) {
    if (awareness < 0 || awareness > 2) return W32_E_INVALIDARG;
    if (w32_es_dpi_awareness >= 0 &&
        w32_es_dpi_awareness != awareness)
        return (w32_hresult)0x80070005u; // E_ACCESSDENIED, as Windows
    w32_es_dpi_awareness = awareness;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_GetProcessDpiAwareness(void* process,
                                                  int* awareness) {
    (void)process; // only this process exists
    if (!awareness) return W32_E_POINTER;
    *awareness = w32_es_dpi_awareness < 0 ? 0 : w32_es_dpi_awareness;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_GetScaleFactorForMonitor(void* monitor,
                                                    int* scale) {
    (void)monitor; // the one display, fixed 96 DPI
    if (!scale) return W32_E_POINTER;
    *scale = 100; // SCALE_100_PERCENT
    return W32_S_OK;
}
W32_ES_API int w32_GetScaleFactorForDevice(int device_type) {
    (void)device_type;
    return 100;
}
W32_ES_API w32_hresult w32_GetDpiForShellUIComponent(int component,
                                                     w32_u32* dpi_x,
                                                     w32_u32* dpi_y) {
    if (component < 0 || component > 2) return W32_E_INVALIDARG;
    if (dpi_x) *dpi_x = 96;
    if (dpi_y) *dpi_y = 96;
    return W32_S_OK;
}
#define W32_ES_SCALE_EVENT_MAX 8
static void* w32_es_scale_events[W32_ES_SCALE_EVENT_MAX]
    __attribute__((used));
W32_ES_API w32_hresult w32_RegisterScaleChangeEvent(void* event,
                                                    unsigned long* cookie) {
    if (!event || !cookie) return W32_E_POINTER;
    for (int i = 0; i < W32_ES_SCALE_EVENT_MAX; ++i) {
        if (w32_es_scale_events[i]) continue;
        w32_es_scale_events[i] = event;
        *cookie = (unsigned long)(i + 1);
        return W32_S_OK; // never signalled: scale is fixed at 100%
    }
    return W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_RevokeScaleChangeEvent(unsigned long cookie) {
    if (cookie < 1 || cookie > W32_ES_SCALE_EVENT_MAX ||
        !w32_es_scale_events[cookie - 1])
        return W32_E_INVALIDARG;
    w32_es_scale_events[cookie - 1] = (void*)0;
    return W32_S_OK;
}

// ---- shcore #162: SHQueueUserWorkItem ---------------------------------
// Identified from the published shcore ordinal list (Wine shcore.spec:
// 162 SHQueueUserWorkItem); signature per Microsoft's SHLWAPI wrapper
// documentation. Single-thread model: like TrySubmitThreadpoolCallback
// the work item runs synchronously before returning TRUE, so the
// callback's effects are real rather than queued-and-lost. Returning
// FALSE (the old unimplemented stub) made Explorer dereference a
// null result during startup (cr2=0x19).
typedef w32_u32 (*W32WorkItemFn)(void*) __attribute__((ms_abi));
W32_ES_API int w32_SHQueueUserWorkItem(W32WorkItemFn callback,
                                       void* context, long priority,
                                       unsigned long tag,
                                       unsigned long* id,
                                       const char* module,
                                       w32_u32 flags) {
    (void)priority; (void)tag; (void)id; (void)module; (void)flags;
    if (!callback) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    callback(context);
    return 1;
}

// ---- shlwapi/shcore: thread reference ---------------------------------
// SHCreateThread runs the thread procedure cooperatively on the
// caller's stack (see w32_coop_run): callback first, COM
// initialised per CTF_COINIT_STA/CTF_COINIT_MTA/CTF_OLEINITIALIZE,
// then the procedure itself. Returns BOOL like the real API.
// Explorer's shell thread spends its life in a message loop, so
// running it inline is where the window comes from; returning
// FALSE (the old behaviour) left Explorer in its Worker Window
// message loop with no shell thread and no window.
W32_ES_API int w32_SHCreateThread(void* start, void* data,
                                  w32_u32 flags, void* callback) {
    print("win32 trace: SHCreateThread flags=");
    print_uint(flags); print("\n");
    if (!start) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    int com = 0;
    if (flags & 0x1000u) { // CTF_COINIT_MTA
        com = w32_CoInitializeEx((void*)0, 0u) >= 0;
    } else if (flags & 0x808u) { // CTF_COINIT_STA | CTF_OLEINITIALIZE
        com = w32_CoInitializeEx((void*)0, 0x2u) >= 0;
    }
    w32_u32 ignored = 0;
    if (callback) w32_coop_run(callback, data, &ignored);
    w32_u32 exit_code = 0;
    int ran = w32_coop_run(start, data, &exit_code);
    if (com) w32_CoUninitialize();
    if (!ran) {
        w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY (depth cap)
        return 0;
    }
    return 1; // TRUE
}
struct W32EsThreadRef {
    void** vtbl;
    int refs;
};
static void* w32_es_threadref_vtbl[3] __attribute__((used));
static void* w32_es_thread_ref __attribute__((used));
W32_ES_API w32_hresult w32_es_threadref_query(void* self,
                                                 const W32Guid* iid,
                                                 void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!iid || !w32_guid_equal(iid, &w32_iid_unknown))
        return W32_E_NOINTERFACE;
    w32_es_com_add_ref(self);
    *out = self;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHCreateThreadRef(void** out) {
    if (!out) return W32_E_POINTER;
    *out = (void*)0;
    if (!w32_es_threadref_vtbl[0]) {
        w32_es_threadref_vtbl[0] = (void*)w32_es_threadref_query;
        w32_es_threadref_vtbl[1] = (void*)w32_es_com_add_ref;
        w32_es_threadref_vtbl[2] = (void*)w32_es_com_release;
    }
    struct W32EsThreadRef* ref =
        (struct W32EsThreadRef*)w32_alloc((int)sizeof(*ref), 1);
    if (!ref) return W32_E_OUTOFMEMORY;
    ref->vtbl = w32_es_threadref_vtbl;
    ref->refs = 1;
    *out = ref;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHSetThreadRef(void* unknown) {
    if (w32_es_thread_ref) {
        void** vtbl = *(void***)w32_es_thread_ref;
        typedef w32_u32 (*ReleaseFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[2]) ((ReleaseFn)vtbl[2])(w32_es_thread_ref);
    }
    w32_es_thread_ref = unknown;
    if (unknown) {
        void** vtbl = *(void***)unknown;
        typedef w32_u32 (*AddRefFn)(void*) __attribute__((ms_abi));
        if (vtbl && vtbl[1]) ((AddRefFn)vtbl[1])(unknown);
    }
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_SHGetThreadRef(void** out) {
    if (!out) return W32_E_POINTER;
    *out = w32_es_thread_ref;
    if (!*out) return W32_E_FAIL;
    void** vtbl = *(void***)w32_es_thread_ref;
    typedef w32_u32 (*AddRefFn)(void*) __attribute__((ms_abi));
    if (vtbl && vtbl[1]) ((AddRefFn)vtbl[1])(w32_es_thread_ref);
    return W32_S_OK;
}
W32_ES_API void w32_SHReleaseThreadRef(void) {
    w32_SHSetThreadRef((void*)0);
}

// ---- shlwapi/shcore: registry helpers ---------------------------------
// Over the in-memory registry in win32_shell.h. US = user/system:
// HKCU first, then HKLM, unless HKCU is ignored.
W32_ES_HELPER int w32_es_reg_get_us(const unsigned short* subkey,
                                    const unsigned short* value,
                                    w32_u32* type, void* data,
                                    w32_u32* size, int ignore_hkcu) {
    void* roots[2] = {W32_HKEY_CURRENT_USER, W32_HKEY_LOCAL_MACHINE};
    int first = ignore_hkcu ? 1 : 0;
    for (int r = first; r < 2; ++r) {
        void* key = (void*)0;
        if (w32_RegOpenKeyExW(roots[r], subkey, 0, 0, &key) != 0)
            continue;
        int status = w32_RegQueryValueExW(key, value, (w32_u32*)0, type,
                                          (unsigned char*)data, size);
        if (status == 0 || status == 234) return status;
    }
    return 2; // ERROR_FILE_NOT_FOUND
}
W32_ES_API int w32_SHRegGetUSValueW(const unsigned short* subkey,
                                    const unsigned short* value,
                                    w32_u32* type, void* data,
                                    w32_u32* size, int ignore_hkcu,
                                    void* default_data,
                                    w32_u32 default_size) {
    if (!subkey || !size) return 87;
    w32_u32 wanted = *size;
    int status = w32_es_reg_get_us(subkey, value, type, data, size,
                                   ignore_hkcu);
    if (status == 2 && default_data) {
        if (wanted < default_size) {
            *size = default_size;
            return 234; // ERROR_MORE_DATA
        }
        if (data) w32_es_copy(data, default_data, (int)default_size);
        *size = default_size;
        return 0;
    }
    return status;
}
W32_ES_API int w32_SHRegGetUSValueA(const char* subkey, const char* value,
                                    w32_u32* type, void* data,
                                    w32_u32* size, int ignore_hkcu,
                                    void* default_data,
                                    w32_u32 default_size) {
    unsigned short sub_w[256], val_w[128];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    return w32_SHRegGetUSValueW(subkey ? sub_w : (unsigned short*)0,
                                value ? val_w : (unsigned short*)0, type,
                                data, size, ignore_hkcu, default_data,
                                default_size);
}
W32_ES_HELPER int w32_es_reg_set_us(const unsigned short* subkey,
                                    const unsigned short* value,
                                    w32_u32 type, const void* data,
                                    w32_u32 size, w32_u32 flags) {
    // SHREGSET_HKCU 1, SHREGSET_HKLM 2, FORCE_HKCU 4, FORCE_HKLM 8.
    void* roots[2] = {W32_HKEY_CURRENT_USER, W32_HKEY_LOCAL_MACHINE};
    int targets[2] = {(flags & 0x5u) != 0, (flags & 0xAu) != 0};
    if (!targets[0] && !targets[1]) targets[0] = 1;
    int status = 0;
    for (int r = 0; r < 2; ++r) {
        if (!targets[r]) continue;
        void* key = (void*)0;
        status = w32_RegCreateKeyExW(roots[r], subkey, 0,
                                     (unsigned short*)0, 0, 0, (void*)0,
                                     &key, (w32_u32*)0);
        if (status != 0) return status;
        status = w32_RegSetValueExW(key, value, 0, type,
                                    (const unsigned char*)data, size);
        if (status != 0) return status;
    }
    return status;
}
W32_ES_API int w32_SHRegSetUSValueW(const unsigned short* subkey,
                                    const unsigned short* value,
                                    w32_u32 type, const void* data,
                                    w32_u32 size, w32_u32 flags) {
    if (!subkey) return 87;
    return w32_es_reg_set_us(subkey, value, type, data, size, flags);
}
W32_ES_API int w32_SHRegSetUSValueA(const char* subkey, const char* value,
                                    w32_u32 type, const void* data,
                                    w32_u32 size, w32_u32 flags) {
    unsigned short sub_w[256], val_w[128];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    return w32_SHRegSetUSValueW(subkey ? sub_w : (unsigned short*)0,
                                value ? val_w : (unsigned short*)0, type,
                                data, size, flags);
}
W32_ES_API int w32_SHRegWriteUSValueW(const unsigned short* subkey,
                                      const unsigned short* value,
                                      w32_u32 type, const void* data,
                                      w32_u32 size, w32_u32 flags) {
    return w32_SHRegSetUSValueW(subkey, value, type, data, size, flags);
}
W32_ES_API int w32_SHRegWriteUSValueA(const char* subkey, const char* value,
                                      w32_u32 type, const void* data,
                                      w32_u32 size, w32_u32 flags) {
    return w32_SHRegSetUSValueA(subkey, value, type, data, size, flags);
}
W32_ES_API int w32_SHRegDeleteUSValueW(const unsigned short* subkey,
                                       const unsigned short* value,
                                       w32_u32 flags) {
    // SHREGDEL_HKCU 1, SHREGDEL_HKLM 2, SHREGDEL_BOTH 3.
    void* roots[2] = {W32_HKEY_CURRENT_USER, W32_HKEY_LOCAL_MACHINE};
    int status = 2;
    for (int r = 0; r < 2; ++r) {
        if (!(flags & (1u << r))) continue;
        void* key = (void*)0;
        if (w32_RegOpenKeyExW(roots[r], subkey, 0, 0, &key) != 0)
            continue;
        int one = w32_RegDeleteValueW(key, value);
        if (one == 0) status = 0;
    }
    return status;
}
W32_ES_API int w32_SHRegDeleteUSValueA(const char* subkey,
                                       const char* value, w32_u32 flags) {
    unsigned short sub_w[256], val_w[128];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    return w32_SHRegDeleteUSValueW(subkey ? sub_w : (unsigned short*)0,
                                   value ? val_w : (unsigned short*)0,
                                   flags);
}
W32_ES_API int w32_SHRegGetIntW(const unsigned short* subkey,
                                const unsigned short* value,
                                int fallback) {
    w32_u32 type = 0, size = 4, data = 0;
    if (w32_es_reg_get_us(subkey, value, &type, &data, &size, 0) != 0)
        return fallback;
    if (type == 4) return (int)data; // REG_DWORD
    if (type == 1 || type == 2) {    // REG_SZ numeric text
        unsigned short wide[32];
        size = sizeof(wide);
        if (w32_es_reg_get_us(subkey, value, &type, wide, &size, 0) != 0)
            return fallback;
        char narrow[32];
        w32_es_narrow(narrow, sizeof(narrow), wide);
        w32_i64 parsed;
        return w32_es_parse_i64(narrow, &parsed) ? (int)parsed : fallback;
    }
    return fallback;
}
W32_ES_API int w32_SHRegGetBoolUSValueW(const unsigned short* subkey,
                                        const unsigned short* value,
                                        int ignore_hkcu, int fallback) {
    unsigned short wide[16];
    w32_u32 type = 0, size = sizeof(wide);
    int status = w32_es_reg_get_us(subkey, value, &type, wide, &size,
                                   ignore_hkcu);
    if (status != 0) {
        w32_u32 data = 0;
        size = 4;
        if (w32_es_reg_get_us(subkey, value, &type, &data, &size,
                              ignore_hkcu) == 0 &&
            type == 4)
            return data != 0;
        return fallback;
    }
    if (type == 4) return (wide[0] | ((w32_u32)wide[1] << 16)) != 0;
    char narrow[16];
    w32_es_narrow(narrow, sizeof(narrow), wide);
    if (w32_streq_ci(narrow, "yes") || w32_streq_ci(narrow, "true") ||
        w32_streq_ci(narrow, "1"))
        return 1;
    if (w32_streq_ci(narrow, "no") || w32_streq_ci(narrow, "false") ||
        w32_streq_ci(narrow, "0"))
        return 0;
    return fallback;
}
W32_ES_API int w32_SHRegGetBoolUSValueA(const char* subkey,
                                        const char* value,
                                        int ignore_hkcu, int fallback) {
    unsigned short sub_w[256], val_w[128];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    return w32_SHRegGetBoolUSValueW(subkey ? sub_w : (unsigned short*)0,
                                    value ? val_w : (unsigned short*)0,
                                    ignore_hkcu, fallback);
}
W32_ES_API int w32_SHRegGetPathW(void* key, const unsigned short* subkey,
                                 const unsigned short* value,
                                 unsigned short* path, w32_u32 flags) {
    (void)flags;
    if (!path) return 87;
    path[0] = 0;
    void* opened = key;
    if (subkey && w32_RegOpenKeyExW(key, subkey, 0, 0, &opened) != 0)
        return 2;
    unsigned short raw[260];
    w32_u32 type = 0, size = sizeof(raw);
    int status = w32_RegQueryValueExW(opened, value, (w32_u32*)0, &type,
                                      (unsigned char*)raw, &size);
    if (status != 0) return status;
    if (type != 1 && type != 2) return 13; // ERROR_INVALID_DATA
    w32_ExpandEnvironmentStringsW(raw, path, 260);
    return 0;
}
W32_ES_API int w32_SHRegGetPathA(void* key, const char* subkey,
                                 const char* value, char* path,
                                 w32_u32 flags) {
    unsigned short sub_w[256], val_w[128], path_w[260];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    int status = w32_SHRegGetPathW(key,
                                   subkey ? sub_w : (unsigned short*)0,
                                   value ? val_w : (unsigned short*)0,
                                   path_w, flags);
    if (status == 0 && path) w32_es_narrow(path, 260, path_w);
    return status;
}
W32_ES_API int w32_SHRegSetPathW(void* key, const unsigned short* subkey,
                                 const unsigned short* value,
                                 const unsigned short* path, w32_u32 flags) {
    (void)flags;
    if (!path) return 87;
    void* opened = key;
    if (subkey) {
        int status = w32_RegCreateKeyExW(key, subkey, 0,
                                         (unsigned short*)0, 0, 0,
                                         (void*)0, &opened, (w32_u32*)0);
        if (status != 0) return status;
    }
    return w32_RegSetValueExW(opened, value, 0, 2, // REG_EXPAND_SZ
                              (const unsigned char*)path,
                              (w32_u32)(w32_wstrlen(path) + 1) * 2);
}
W32_ES_API int w32_SHRegSetPathA(void* key, const char* subkey,
                                 const char* value, const char* path,
                                 w32_u32 flags) {
    unsigned short sub_w[256], val_w[128], path_w[260];
    if (subkey) w32_copy_to_wstr(sub_w, 256, subkey);
    if (value) w32_copy_to_wstr(val_w, 128, value);
    if (path) w32_copy_to_wstr(path_w, 260, path);
    return w32_SHRegSetPathW(key, subkey ? sub_w : (unsigned short*)0,
                             value ? val_w : (unsigned short*)0,
                             path ? path_w : (unsigned short*)0, flags);
}
// USKEY: one open key in each root (either may be absent).
struct W32EsUsKey {
    void* hkcu;
    void* hklm;
};
W32_ES_API int w32_SHRegOpenUSKeyW(const unsigned short* subkey,
                                   w32_u32 access, void* relative,
                                   void** out, int ignore_hkcu) {
    (void)access;
    if (!out) return 87;
    *out = (void*)0;
    struct W32EsUsKey* uskey =
        (struct W32EsUsKey*)w32_alloc((int)sizeof(*uskey), 1);
    if (!uskey) return 8;
    void* bases[2] = {W32_HKEY_CURRENT_USER, W32_HKEY_LOCAL_MACHINE};
    if (relative) {
        struct W32EsUsKey* rel = (struct W32EsUsKey*)relative;
        bases[0] = rel->hkcu;
        bases[1] = rel->hklm;
    }
    void** slots[2] = {&uskey->hkcu, &uskey->hklm};
    for (int r = ignore_hkcu ? 1 : 0; r < 2; ++r) {
        if (!bases[r]) continue;
        void* opened = (void*)0;
        if (w32_RegOpenKeyExW(bases[r], subkey, 0, 0, &opened) == 0)
            *slots[r] = opened;
    }
    if (!uskey->hkcu && !uskey->hklm) return 2;
    *out = uskey;
    return 0;
}
W32_ES_API int w32_SHRegCreateUSKeyW(const unsigned short* subkey,
                                     w32_u32 access, void* relative,
                                     void** out, w32_u32 flags) {
    (void)access;
    if (!out) return 87;
    *out = (void*)0;
    struct W32EsUsKey* uskey =
        (struct W32EsUsKey*)w32_alloc((int)sizeof(*uskey), 1);
    if (!uskey) return 8;
    void* bases[2] = {W32_HKEY_CURRENT_USER, W32_HKEY_LOCAL_MACHINE};
    if (relative) {
        struct W32EsUsKey* rel = (struct W32EsUsKey*)relative;
        bases[0] = rel->hkcu;
        bases[1] = rel->hklm;
    }
    // SHREGSET_FORCE_HKCU 4 / FORCE_HKLM 8 choose the root.
    int root = (flags & 0x8u) ? 1 : 0;
    if (!bases[root]) return 2;
    void* opened = (void*)0;
    int status = w32_RegCreateKeyExW(bases[root], subkey, 0,
                                     (unsigned short*)0, 0, 0, (void*)0,
                                     &opened, (w32_u32*)0);
    if (status != 0) return status;
    if (root == 0) uskey->hkcu = opened;
    else uskey->hklm = opened;
    *out = uskey;
    return 0;
}
W32_ES_API int w32_SHRegCloseUSKey(void* uskey) {
    return uskey ? 0 : 6; // ERROR_INVALID_HANDLE
}
W32_ES_API int w32_SHRegQueryInfoUSKeyW(void* uskey_ptr, w32_u32* subkeys,
                                        w32_u32* max_subkey_len,
                                        w32_u32* values,
                                        w32_u32* max_value_name_len,
                                        int ignore_hkcu) {
    struct W32EsUsKey* uskey = (struct W32EsUsKey*)uskey_ptr;
    if (!uskey) return 6;
    void* key = !ignore_hkcu && uskey->hkcu ? uskey->hkcu : uskey->hklm;
    if (!key) return 2;
    return w32_RegQueryInfoKeyW(key, (unsigned short*)0, (w32_u32*)0,
                                (w32_u32*)0, subkeys, max_subkey_len,
                                (w32_u32*)0, values, max_value_name_len,
                                (w32_u32*)0, (w32_u32*)0, (void*)0);
}
W32_ES_API int w32_SHRegEnumUSKeyW(void* uskey_ptr, w32_u32 index,
                                   unsigned short* name, w32_u32* name_size,
                                   int ignore_hkcu) {
    struct W32EsUsKey* uskey = (struct W32EsUsKey*)uskey_ptr;
    if (!uskey) return 6;
    void* key = !ignore_hkcu && uskey->hkcu ? uskey->hkcu : uskey->hklm;
    if (!key) return 259;
    return w32_RegEnumKeyExW(key, index, name, name_size, (w32_u32*)0,
                             (unsigned short*)0, (w32_u32*)0, (void*)0);
}
W32_ES_API int w32_SHRegEnumUSValueW(void* uskey_ptr, w32_u32 index,
                                     unsigned short* name,
                                     w32_u32* name_size, w32_u32* type,
                                     void* data, w32_u32* data_size,
                                     int ignore_hkcu) {
    struct W32EsUsKey* uskey = (struct W32EsUsKey*)uskey_ptr;
    if (!uskey) return 6;
    void* key = !ignore_hkcu && uskey->hkcu ? uskey->hkcu : uskey->hklm;
    if (!key) return 259;
    return w32_RegEnumValueW(key, index, name, name_size, (w32_u32*)0,
                             type, (unsigned char*)data, data_size);
}
// SHGetValue / SHSetValue family (shlwapi).
W32_ES_API int w32_SHGetValueW(void* key, const unsigned short* subkey,
                               const unsigned short* value, w32_u32* type,
                               void* data, w32_u32* size) {
    void* opened = key;
    if (subkey && w32_RegOpenKeyExW(key, subkey, 0, 0, &opened) != 0)
        return 2;
    return w32_RegQueryValueExW(opened, value, (w32_u32*)0, type,
                                (unsigned char*)data, size);
}
W32_ES_API int w32_SHGetValueA(void* key, const char* subkey,
                               const char* value, w32_u32* type, void* data,
                               w32_u32* size) {
    void* opened = key;
    if (subkey && w32_RegOpenKeyExA(key, subkey, 0, 0, &opened) != 0)
        return 2;
    return w32_RegQueryValueExA(opened, value, (w32_u32*)0, type,
                                (unsigned char*)data, size);
}
W32_ES_API int w32_SHSetValueW(void* key, const unsigned short* subkey,
                               const unsigned short* value, w32_u32 type,
                               const void* data, w32_u32 size) {
    void* opened = key;
    if (subkey) {
        int status = w32_RegCreateKeyExW(key, subkey, 0,
                                         (unsigned short*)0, 0, 0,
                                         (void*)0, &opened, (w32_u32*)0);
        if (status != 0) return status;
    }
    return w32_RegSetValueExW(opened, value, 0, type,
                              (const unsigned char*)data, size);
}
W32_ES_API int w32_SHSetValueA(void* key, const char* subkey,
                               const char* value, w32_u32 type,
                               const void* data, w32_u32 size) {
    void* opened = key;
    if (subkey) {
        int status = w32_RegCreateKeyExA(key, subkey, 0, (char*)0, 0, 0,
                                         (void*)0, &opened, (w32_u32*)0);
        if (status != 0) return status;
    }
    return w32_RegSetValueExA(opened, value, 0, type,
                              (const unsigned char*)data, size);
}
W32_ES_API int w32_SHDeleteValueW(void* key, const unsigned short* subkey,
                                  const unsigned short* value) {
    void* opened = key;
    if (subkey && w32_RegOpenKeyExW(key, subkey, 0, 0, &opened) != 0)
        return 2;
    return w32_RegDeleteValueW(opened, value);
}
W32_ES_API int w32_SHDeleteValueA(void* key, const char* subkey,
                                  const char* value) {
    void* opened = key;
    if (subkey && w32_RegOpenKeyExA(key, subkey, 0, 0, &opened) != 0)
        return 2;
    return w32_RegDeleteValueA(opened, value);
}
W32_ES_API int w32_SHDeleteKeyW(void* key, const unsigned short* subkey) {
    return w32_RegDeleteKeyW(key, subkey);
}
W32_ES_API int w32_SHDeleteKeyA(void* key, const char* subkey) {
    return w32_RegDeleteKeyA(key, subkey);
}
W32_ES_API int w32_SHEnumKeyExW(void* key, w32_u32 index,
                                unsigned short* name, w32_u32* name_size) {
    return w32_RegEnumKeyExW(key, index, name, name_size, (w32_u32*)0,
                             (unsigned short*)0, (w32_u32*)0, (void*)0);
}
W32_ES_API int w32_SHEnumValueW(void* key, w32_u32 index,
                                unsigned short* name, w32_u32* name_size,
                                w32_u32* type, void* data,
                                w32_u32* data_size) {
    return w32_RegEnumValueW(key, index, name, name_size, (w32_u32*)0,
                             type, (unsigned char*)data, data_size);
}
W32_ES_API int w32_SHQueryInfoKeyW(void* key, w32_u32* subkeys,
                                   w32_u32* max_subkey_len, w32_u32* values,
                                   w32_u32* max_value_name_len) {
    return w32_RegQueryInfoKeyW(key, (unsigned short*)0, (w32_u32*)0,
                                (w32_u32*)0, subkeys, max_subkey_len,
                                (w32_u32*)0, values, max_value_name_len,
                                (w32_u32*)0, (w32_u32*)0, (void*)0);
}
W32_ES_API int w32_SHRegGetValueW(void* key, const unsigned short* subkey,
                                  const unsigned short* value,
                                  w32_u32 flags, w32_u32* type, void* data,
                                  w32_u32* size) {
    // SRRF_* type restriction flags are honoured loosely: the
    // value is returned and its type reported either way.
    (void)flags;
    return w32_SHGetValueW(key, subkey, value, type, data, size);
}
W32_ES_API int w32_SHRegGetValueA(void* key, const char* subkey,
                                  const char* value, w32_u32 flags,
                                  w32_u32* type, void* data,
                                  w32_u32* size) {
    (void)flags;
    return w32_SHGetValueA(key, subkey, value, type, data, size);
}

// ---- shlwapi: Path* ----------------------------------------------------
// Narrow cores; wide wrappers round-trip through UTF-8 (the
// runtime's text model), so non-ASCII names survive.
typedef int (*W32EsPathOp)(char* path);
typedef int (*W32EsPathQuery)(const char* path);
W32_ES_HELPER int w32_es_wide_inplace(unsigned short* path,
                                      W32EsPathOp op) {
    if (!path) return 0;
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int result = op(narrow);
    w32_copy_to_wstr(path, 260, narrow);
    return result;
}
W32_ES_HELPER int w32_es_wide_query(const unsigned short* path,
                                    W32EsPathQuery query) {
    if (!path) return 0;
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), path);
    return query(narrow);
}
W32_ES_HELPER int w32_es_path_is_root(const char* path) {
    if (!path || !path[0]) return 0;
    if (path[1] == ':' && (path[2] == '\\' || path[2] == '/') &&
        !path[3])
        return 1;
    if (path[0] == '\\' && path[1] == '\\') {
        // \\server\share\ is a root; \\server\share\dir is not.
        int separators = 0;
        for (int i = 2; path[i]; ++i)
            if (path[i] == '\\' || path[i] == '/') ++separators;
        return separators == 2 && path[w32_strlen(path) - 1] == '\\';
    }
    return (path[0] == '\\' || path[0] == '/') && !path[1];
}
W32_ES_API int w32_PathIsRootA(const char* path) {
    return w32_es_path_is_root(path);
}
W32_ES_API int w32_PathIsRootW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_root);
}
W32_ES_HELPER int w32_es_path_is_unc(const char* path) {
    return path && path[0] == '\\' && path[1] == '\\' && path[2] &&
           path[2] != '\\' && path[2] != '?';
}
W32_ES_API int w32_PathIsUNCA(const char* path) {
    return w32_es_path_is_unc(path);
}
W32_ES_API int w32_PathIsUNCW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_unc);
}
W32_ES_API int w32_PathIsNetworkPathA(const char* path) {
    return w32_es_path_is_unc(path);
}
W32_ES_API int w32_PathIsNetworkPathW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_unc);
}
W32_ES_HELPER int w32_es_path_drive_number(const char* path) {
    if (!path || path[1] != ':') return -1;
    int ch = w32_es_lower((unsigned char)path[0]);
    return ch >= 'a' && ch <= 'z' ? ch - 'a' : -1;
}
W32_ES_API int w32_PathGetDriveNumberA(const char* path) {
    return w32_es_path_drive_number(path);
}
W32_ES_API int w32_PathGetDriveNumberW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_drive_number);
}
W32_ES_API char* w32_PathBuildRootA(char* root, int drive) {
    if (!root || drive < 0 || drive > 25) return (char*)0;
    root[0] = (char)('A' + drive);
    root[1] = ':';
    root[2] = '\\';
    root[3] = '\0';
    return root;
}
W32_ES_API unsigned short* w32_PathBuildRootW(unsigned short* root,
                                              int drive) {
    char narrow[8];
    if (!w32_PathBuildRootA(narrow, drive)) return (unsigned short*)0;
    w32_copy_to_wstr(root, 8, narrow);
    return root;
}
W32_ES_API const char* w32_PathSkipRootA(const char* path) {
    if (!path) return (const char*)0;
    if (path[1] == ':') {
        const char* at = path + 2;
        if (*at == '\\' || *at == '/') ++at;
        return at;
    }
    if (w32_es_path_is_unc(path)) {
        int separators = 0;
        for (int i = 2; path[i]; ++i) {
            if (path[i] == '\\' || path[i] == '/') {
                if (++separators == 2) return path + i + 1;
            }
        }
        return path + w32_strlen(path);
    }
    if (path[0] == '\\' || path[0] == '/') return path + 1;
    return path;
}
W32_ES_API const unsigned short* w32_PathSkipRootW(
    const unsigned short* path) {
    if (!path) return (const unsigned short*)0;
    if (path[1] == ':') {
        const unsigned short* at = path + 2;
        if (*at == '\\' || *at == '/') ++at;
        return at;
    }
    if (path[0] == '\\' && path[1] == '\\') {
        int separators = 0;
        for (int i = 2; path[i]; ++i) {
            if (path[i] == '\\' || path[i] == '/') {
                if (++separators == 2) return path + i + 1;
            }
        }
        return path + w32_wstrlen(path);
    }
    if (path[0] == '\\' || path[0] == '/') return path + 1;
    return path;
}
W32_ES_HELPER int w32_es_path_strip_to_root(char* path) {
    if (!path || !path[0]) return 0;
    if (path[1] == ':') {
        path[2] = '\\';
        path[3] = '\0';
        return 1;
    }
    if (w32_es_path_is_unc(path)) {
        int separators = 0;
        for (int i = 2; path[i]; ++i) {
            if (path[i] == '\\' || path[i] == '/') {
                if (++separators == 2) {
                    path[i + 1] = '\0';
                    return 1;
                }
            }
        }
        int len = w32_strlen(path);
        if (len + 1 < 260) {
            path[len] = '\\';
            path[len + 1] = '\0';
        }
        return 1;
    }
    if (path[0] == '\\' || path[0] == '/') {
        path[1] = '\0';
        return 1;
    }
    return 0;
}
W32_ES_API int w32_PathStripToRootA(char* path) {
    return w32_es_path_strip_to_root(path);
}
W32_ES_API int w32_PathStripToRootW(unsigned short* path) {
    return w32_es_wide_inplace(path, w32_es_path_strip_to_root);
}
W32_ES_HELPER void w32_es_path_root_of(const char* path, char* out,
                                       int cap) {
    w32_copy_str(out, cap, path);
    if (!w32_es_path_strip_to_root(out)) out[0] = '\0';
}
W32_ES_API int w32_PathIsSameRootA(const char* a, const char* b) {
    char root_a[260], root_b[260];
    if (!a || !b) return 0;
    w32_es_path_root_of(a, root_a, sizeof(root_a));
    w32_es_path_root_of(b, root_b, sizeof(root_b));
    return root_a[0] && w32_streq_ci(root_a, root_b);
}
W32_ES_API int w32_PathIsSameRootW(const unsigned short* a,
                                   const unsigned short* b) {
    char narrow_a[512], narrow_b[512];
    w32_es_narrow(narrow_a, sizeof(narrow_a), a);
    w32_es_narrow(narrow_b, sizeof(narrow_b), b);
    return a && b && w32_PathIsSameRootA(narrow_a, narrow_b);
}
W32_ES_HELPER int w32_es_path_add_extension(char* path, const char* ext) {
    if (!path || !ext) return 0;
    const char* existing = w32_PathFindExtensionA(path);
    if (existing && existing[0] == '.') return 0; // already has one
    int len = w32_strlen(path);
    const char* add = ext[0] == '.' ? ext : ext;
    if (ext[0] != '.') {
        if (len + 1 >= 260) return 0;
        path[len++] = '.';
        path[len] = '\0';
    }
    if (len + w32_strlen(add) >= 260) return 0;
    w32_shell_cat(path, 260, add);
    return 1;
}
W32_ES_API int w32_PathAddExtensionA(char* path, const char* ext) {
    return w32_es_path_add_extension(path, ext);
}
W32_ES_API int w32_PathAddExtensionW(unsigned short* path,
                                     const unsigned short* ext) {
    if (!path || !ext) return 0;
    char narrow[1024], ext_narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), path);
    w32_es_narrow(ext_narrow, sizeof(ext_narrow), ext);
    int result = w32_es_path_add_extension(narrow, ext_narrow);
    w32_copy_to_wstr(path, 260, narrow);
    return result;
}
W32_ES_HELPER int w32_es_path_remove_extension(char* path) {
    if (!path) return 0;
    char* ext = w32_PathFindExtensionA(path);
    if (!ext || ext[0] != '.') return 0;
    ext[0] = '\0';
    return 1;
}
W32_ES_API void w32_PathRemoveExtensionA(char* path) {
    w32_es_path_remove_extension(path);
}
W32_ES_API void w32_PathRemoveExtensionW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_remove_extension);
}
W32_ES_API int w32_PathRenameExtensionA(char* path, const char* ext) {
    if (!path || !ext) return 0;
    w32_es_path_remove_extension(path);
    return w32_es_path_add_extension(path, ext);
}
W32_ES_API int w32_PathRenameExtensionW(unsigned short* path,
                                        const unsigned short* ext) {
    if (!path || !ext) return 0;
    char narrow[1024], ext_narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), path);
    w32_es_narrow(ext_narrow, sizeof(ext_narrow), ext);
    int result = w32_PathRenameExtensionA(narrow, ext_narrow);
    w32_copy_to_wstr(path, 260, narrow);
    return result;
}
W32_ES_HELPER int w32_es_path_remove_backslash(char* path) {
    if (!path) return 0;
    int len = w32_strlen(path);
    if (len <= 1 || w32_es_path_is_root(path)) return len;
    if (path[len - 1] == '\\' || path[len - 1] == '/')
        path[--len] = '\0';
    return len;
}
W32_ES_API char* w32_PathRemoveBackslashA(char* path) {
    if (!path) return (char*)0;
    int len = w32_es_path_remove_backslash(path);
    return path + len;
}
W32_ES_API unsigned short* w32_PathRemoveBackslashW(
    unsigned short* path) {
    if (!path) return (unsigned short*)0;
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), path);
    w32_es_path_remove_backslash(narrow);
    w32_copy_to_wstr(path, 260, narrow);
    return path + w32_wstrlen(path);
}
W32_ES_API char* w32_PathAddBackslashA(char* path) {
    if (!path) return (char*)0;
    int len = w32_strlen(path);
    if (len == 0 || path[len - 1] == '\\' || path[len - 1] == '/')
        return path + len;
    if (len + 2 > 260) return (char*)0;
    path[len] = '\\';
    path[len + 1] = '\0';
    return path + len + 1;
}
W32_ES_API void w32_PathStripPathA(char* path) {
    if (!path) return;
    const char* base = w32_shell_basename(path);
    int i = 0;
    while (base[i]) {
        path[i] = base[i];
        ++i;
    }
    path[i] = '\0';
}
W32_ES_HELPER int w32_es_path_is_file_spec(const char* path) {
    if (!path) return 0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') return 0;
    return 1;
}
W32_ES_API int w32_PathIsFileSpecA(const char* path) {
    return w32_es_path_is_file_spec(path);
}
W32_ES_API int w32_PathIsDirectoryEmptyA(const char* path) {
    if (!path) return 0;
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir) || !is_dir) return 0;
    char mapped[256];
    w32_map_path(path, mapped, sizeof(mapped));
    struct sagami_dir_entry entry;
    return sagami_readdir(mapped, 0, &entry) < 0;
}
W32_ES_HELPER int w32_es_path_is_lfn(const char* path) {
    if (!path) return 0;
    const char* base = w32_shell_basename(path);
    const char* dot = w32_PathFindExtensionA(path);
    int name_len = dot && dot[0] == '.' ? (int)(dot - base)
                                        : w32_strlen(base);
    int ext_len = dot && dot[0] == '.' ? w32_strlen(dot + 1) : 0;
    if (name_len > 8 || ext_len > 3) return 1;
    for (int i = 0; base[i]; ++i)
        if (base[i] == ' ' || (unsigned char)base[i] >= 0x80) return 1;
    return 0;
}
W32_ES_API int w32_PathIsLFNFileSpecA(const char* path) {
    return w32_es_path_is_lfn(path);
}
W32_ES_API int w32_PathIsLFNFileSpecW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_lfn);
}
W32_ES_API int w32_PathIsPrefixA(const char* prefix, const char* path) {
    if (!prefix || !path) return 0;
    int len = w32_strlen(prefix);
    while (len > 0 && (prefix[len - 1] == '\\' || prefix[len - 1] == '/'))
        --len;
    for (int i = 0; i < len; ++i)
        if (w32_es_lower((unsigned char)prefix[i]) !=
            w32_es_lower((unsigned char)path[i]))
            return 0;
    return path[len] == '\0' || path[len] == '\\' || path[len] == '/';
}
W32_ES_API int w32_PathIsPrefixW(const unsigned short* prefix,
                                 const unsigned short* path) {
    char narrow_prefix[512], narrow_path[512];
    w32_es_narrow(narrow_prefix, sizeof(narrow_prefix), prefix);
    w32_es_narrow(narrow_path, sizeof(narrow_path), path);
    return prefix && path && w32_PathIsPrefixA(narrow_prefix, narrow_path);
}
W32_ES_API int w32_PathCommonPrefixA(const char* a, const char* b,
                                     char* out) {
    if (!a || !b) return 0;
    int i = 0, last_separator = 0;
    while (a[i] && b[i] &&
           w32_es_lower((unsigned char)a[i]) ==
               w32_es_lower((unsigned char)b[i])) {
        if (a[i] == '\\' || a[i] == '/') last_separator = i;
        ++i;
    }
    int length = (a[i] == '\0' || b[i] == '\0') ? i : last_separator;
    if (out) {
        int copy = length < 259 ? length : 259;
        for (int k = 0; k < copy; ++k) out[k] = a[k];
        out[copy] = '\0';
    }
    return length;
}
W32_ES_API int w32_PathCommonPrefixW(const unsigned short* a,
                                     const unsigned short* b,
                                     unsigned short* out) {
    char narrow_a[512], narrow_b[512], narrow_out[260];
    w32_es_narrow(narrow_a, sizeof(narrow_a), a);
    w32_es_narrow(narrow_b, sizeof(narrow_b), b);
    int length = a && b
                     ? w32_PathCommonPrefixA(narrow_a, narrow_b,
                                             out ? narrow_out : (char*)0)
                     : 0;
    if (out) w32_copy_to_wstr(out, 260, narrow_out);
    return length;
}
// Split a path into components (separators normalised away).
W32_ES_HELPER int w32_es_path_components(const char* path,
                                         char parts[][64], int max_parts,
                                         char* root, int root_cap) {
    w32_es_path_root_of(path, root, root_cap);
    const char* rest = w32_PathSkipRootA(path);
    int count = 0;
    char component[64];
    int ci = 0;
    for (int i = 0;; ++i) {
        char ch = rest[i];
        if (ch == '\\' || ch == '/' || ch == '\0') {
            component[ci] = '\0';
            if (ci > 0 && count < max_parts)
                w32_copy_str(parts[count++], 64, component);
            ci = 0;
            if (ch == '\0') break;
        } else if (ci + 1 < 64) {
            component[ci++] = ch;
        }
    }
    return count;
}
W32_ES_API int w32_PathRelativePathToA(char* out, const char* from,
                                       w32_u32 from_attributes,
                                       const char* to,
                                       w32_u32 to_attributes) {
    (void)to_attributes;
    if (!out || !from || !to) return 0;
    if (!w32_PathIsSameRootA(from, to)) {
        w32_copy_str(out, 260, to);
        return 1;
    }
    char from_parts[32][64], to_parts[32][64], root[260];
    int from_count = w32_es_path_components(from, from_parts, 32, root,
                                            sizeof(root));
    int to_count = w32_es_path_components(to, to_parts, 32, root,
                                          sizeof(root));
    if (!(from_attributes & 0x10u) && from_count > 0)
        --from_count; // from is a file: relative to its folder
    int common = 0;
    while (common < from_count && common < to_count &&
           w32_streq_ci(from_parts[common], to_parts[common]))
        ++common;
    out[0] = '\0';
    for (int i = common; i < from_count; ++i)
        w32_shell_cat(out, 260, out[0] ? "\\.." : "..");
    for (int i = common; i < to_count; ++i) {
        if (out[0]) w32_shell_cat(out, 260, "\\");
        w32_shell_cat(out, 260, to_parts[i]);
    }
    if (!out[0]) w32_copy_str(out, 260, ".");
    return 1;
}
W32_ES_API int w32_PathRelativePathToW(unsigned short* out,
                                       const unsigned short* from,
                                       w32_u32 from_attributes,
                                       const unsigned short* to,
                                       w32_u32 to_attributes) {
    char narrow_out[260], narrow_from[512], narrow_to[512];
    w32_es_narrow(narrow_from, sizeof(narrow_from), from);
    w32_es_narrow(narrow_to, sizeof(narrow_to), to);
    int result = out && from && to
                     ? w32_PathRelativePathToA(narrow_out, narrow_from,
                                               from_attributes, narrow_to,
                                               to_attributes)
                     : 0;
    if (out) w32_copy_to_wstr(out, 260, narrow_out);
    return result;
}
W32_ES_HELPER int w32_es_path_make_pretty(char* path) {
    if (!path) return 0;
    int has_lower = 0, has_upper = 0;
    for (int i = 0; path[i]; ++i) {
        if (path[i] >= 'a' && path[i] <= 'z') has_lower = 1;
        if (path[i] >= 'A' && path[i] <= 'Z') has_upper = 1;
    }
    if (!has_upper || has_lower) return 0;
    for (int i = 0; path[i]; ++i)
        path[i] = (char)w32_es_lower((unsigned char)path[i]);
    if (path[1] == ':')
        path[0] = (char)(path[0] - 'a' + 'A');
    return 1;
}
W32_ES_API int w32_PathMakePrettyA(char* path) {
    return w32_es_path_make_pretty(path);
}
W32_ES_API int w32_PathMakePrettyW(unsigned short* path) {
    return w32_es_wide_inplace(path, w32_es_path_make_pretty);
}
W32_ES_HELPER void w32_es_path_compact(char* out, int cap,
                                       const char* path, int max_chars) {
    int len = w32_strlen(path);
    if (len <= max_chars || max_chars < 5) {
        w32_copy_str(out, cap, path);
        if (max_chars >= 0 && len > max_chars && max_chars + 1 <= cap)
            out[max_chars] = '\0';
        return;
    }
    int head = (max_chars - 3) / 2;
    int tail = max_chars - 3 - head;
    int pos = 0;
    for (int i = 0; i < head && pos + 1 < cap; ++i) out[pos++] = path[i];
    for (int i = 0; i < 3 && pos + 1 < cap; ++i) out[pos++] = '.';
    for (int i = len - tail; i < len && pos + 1 < cap; ++i)
        out[pos++] = path[i];
    out[pos] = '\0';
}
W32_ES_API int w32_PathCompactPathExA(char* out, const char* path,
                                      w32_u32 cap_chars, w32_u32 flags) {
    (void)flags;
    if (!out || !path || cap_chars == 0) return 0;
    w32_es_path_compact(out, 260, path, (int)cap_chars - 1);
    return 1;
}
W32_ES_API int w32_PathCompactPathExW(unsigned short* out,
                                      const unsigned short* path,
                                      w32_u32 cap_chars, w32_u32 flags) {
    char narrow[512], compact[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int result = out && path
                     ? w32_PathCompactPathExA(compact, narrow, cap_chars,
                                              flags)
                     : 0;
    if (out) w32_copy_to_wstr(out, 260, compact);
    return result;
}
W32_ES_API int w32_PathCompactPathA(void* dc, char* path, w32_u32 width) {
    (void)dc; // no font metrics: approximate 8px per character
    if (!path) return 0;
    char compact[260];
    w32_es_path_compact(compact, sizeof(compact), path,
                        (int)(width / 8));
    w32_copy_str(path, 260, compact);
    return 1;
}
W32_ES_API int w32_PathCompactPathW(void* dc, unsigned short* path,
                                    w32_u32 width) {
    (void)dc;
    if (!path) return 0;
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int result = w32_PathCompactPathA((void*)0, narrow, width);
    w32_copy_to_wstr(path, 260, narrow);
    return result;
}
W32_ES_API int w32_PathUnExpandEnvStringsA(const char* path, char* out,
                                           w32_u32 cap) {
    if (!path || !out || cap == 0) return 0;
    static const struct {
        const char* prefix;
        const char* variable;
    } table[] = {
        {"C:\\Windows\\System32", "%SystemRoot%\\System32"},
        {"C:\\Windows", "%SystemRoot%"},
        {"C:\\Temp", "%TEMP%"},
    };
    for (unsigned int i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
        int len = w32_strlen(table[i].prefix);
        int match = 1;
        for (int k = 0; k < len; ++k)
            if (w32_es_lower((unsigned char)path[k]) !=
                w32_es_lower((unsigned char)table[i].prefix[k]))
                match = 0;
        if (match && (path[len] == '\0' || path[len] == '\\')) {
            char joined[260];
            w32_copy_str(joined, sizeof(joined), table[i].variable);
            w32_shell_cat(joined, sizeof(joined), path + len);
            if ((w32_u32)w32_strlen(joined) + 1 > cap) return 0;
            w32_copy_str(out, (int)cap, joined);
            return 1;
        }
    }
    if ((w32_u32)w32_strlen(path) + 1 > cap) return 0;
    w32_copy_str(out, (int)cap, path);
    return 1;
}
W32_ES_API int w32_PathUnExpandEnvStringsW(const unsigned short* path,
                                           unsigned short* out,
                                           w32_u32 cap) {
    char narrow[512], result[260];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int ok = path && out
                 ? w32_PathUnExpandEnvStringsA(narrow, result, 260)
                 : 0;
    if (ok) w32_copy_to_wstr(out, (int)cap, result);
    return ok;
}
W32_ES_HELPER int w32_es_path_undecorate(char* path) {
    if (!path) return 0;
    int len = w32_strlen(path);
    if (len >= 2 && path[0] == '[' && path[len - 1] == ']') {
        for (int i = 1; i < len - 1; ++i) path[i - 1] = path[i];
        path[len - 2] = '\0';
        return 1;
    }
    return 0;
}
W32_ES_API void w32_PathUndecorateA(char* path) {
    w32_es_path_undecorate(path);
}
W32_ES_API void w32_PathUndecorateW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_undecorate);
}
W32_ES_HELPER int w32_es_path_quote_spaces(char* path) {
    if (!path || path[0] == '"') return 0;
    int has_space = 0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == ' ') has_space = 1;
    if (!has_space) return 0;
    int len = w32_strlen(path);
    if (len + 3 > 260) return 0;
    for (int i = len; i >= 0; --i) path[i + 1] = path[i];
    path[0] = '"';
    path[len + 1] = '"';
    path[len + 2] = '\0';
    return 1;
}
W32_ES_API void w32_PathQuoteSpacesA(char* path) {
    w32_es_path_quote_spaces(path);
}
W32_ES_API void w32_PathQuoteSpacesW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_quote_spaces);
}
W32_ES_HELPER int w32_es_path_unquote_spaces(char* path) {
    if (!path || path[0] != '"') return 0;
    int len = w32_strlen(path);
    if (len < 2 || path[len - 1] != '"') return 0;
    for (int i = 1; i < len - 1; ++i) path[i - 1] = path[i];
    path[len - 2] = '\0';
    return 1;
}
W32_ES_API void w32_PathUnquoteSpacesA(char* path) {
    w32_es_path_unquote_spaces(path);
}
W32_ES_API void w32_PathUnquoteSpacesW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_unquote_spaces);
}
W32_ES_API const char* w32_PathGetArgsA(const char* path) {
    if (!path) return (const char*)0;
    int i = 0;
    if (path[0] == '"') {
        i = 1;
        while (path[i] && path[i] != '"') ++i;
        if (path[i] == '"') ++i;
    } else {
        while (path[i] && path[i] != ' ') ++i;
    }
    while (path[i] == ' ') ++i;
    return path + i;
}
W32_ES_API const unsigned short* w32_PathGetArgsW(
    const unsigned short* path) {
    if (!path) return (const unsigned short*)0;
    int i = 0;
    if (path[0] == '"') {
        i = 1;
        while (path[i] && path[i] != '"') ++i;
        if (path[i] == '"') ++i;
    } else {
        while (path[i] && path[i] != ' ') ++i;
    }
    while (path[i] == ' ') ++i;
    return path + i;
}
W32_ES_HELPER int w32_es_path_remove_args(char* path) {
    if (!path) return 0;
    const char* args = w32_PathGetArgsA(path);
    int at = (int)(args - path);
    while (at > 0 && path[at - 1] == ' ') --at;
    path[at] = '\0';
    return 1;
}
W32_ES_API void w32_PathRemoveArgsA(char* path) {
    w32_es_path_remove_args(path);
}
W32_ES_API void w32_PathRemoveArgsW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_remove_args);
}
W32_ES_HELPER int w32_es_path_remove_blanks(char* path) {
    if (!path) return 0;
    int start = 0;
    while (path[start] == ' ') ++start;
    int len = w32_strlen(path);
    while (len > start && path[len - 1] == ' ') --len;
    int i = 0;
    while (start + i < len) {
        path[i] = path[start + i];
        ++i;
    }
    path[i] = '\0';
    return 1;
}
W32_ES_API void w32_PathRemoveBlanksA(char* path) {
    w32_es_path_remove_blanks(path);
}
W32_ES_API void w32_PathRemoveBlanksW(unsigned short* path) {
    w32_es_wide_inplace(path, w32_es_path_remove_blanks);
}
W32_ES_API const char* w32_PathFindNextComponentA(const char* path) {
    if (!path) return (const char*)0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/')
            return path[i + 1] ? path + i + 1 : (const char*)0;
    return (const char*)0;
}
W32_ES_API const unsigned short* w32_PathFindNextComponentW(
    const unsigned short* path) {
    if (!path) return (const unsigned short*)0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/')
            return path[i + 1] ? path + i + 1
                               : (const unsigned short*)0;
    return (const unsigned short*)0;
}
W32_ES_API int w32_PathParseIconLocationA(char* path) {
    if (!path) return 0;
    // "file.dll,-123" -> path truncated at the comma, index -123.
    for (int i = w32_strlen(path) - 1; i >= 0; --i) {
        if (path[i] != ',') continue;
        w32_i64 index;
        if (!w32_es_parse_i64(path + i + 1, &index)) return 0;
        path[i] = '\0';
        return (int)index;
    }
    return 0;
}
W32_ES_API int w32_PathParseIconLocationW(unsigned short* path) {
    if (!path) return 0;
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int index = w32_PathParseIconLocationA(narrow);
    w32_copy_to_wstr(path, 260, narrow);
    return index;
}
W32_ES_HELPER int w32_es_wildcard_match(const char* text,
                                        const char* pattern) {
    // Iterative * / ? matching, case-insensitive.
    const char* star_pattern = (const char*)0;
    const char* star_text = (const char*)0;
    while (*text) {
        if (*pattern == '?' ||
            w32_es_lower((unsigned char)*pattern) ==
                w32_es_lower((unsigned char)*text)) {
            ++text;
            ++pattern;
        } else if (*pattern == '*') {
            star_pattern = ++pattern;
            star_text = text;
        } else if (star_pattern) {
            pattern = star_pattern;
            text = ++star_text;
        } else {
            return 0;
        }
    }
    while (*pattern == '*') ++pattern;
    return *pattern == '\0';
}
W32_ES_API int w32_PathMatchSpecA(const char* file, const char* spec) {
    if (!file || !spec) return 0;
    return w32_es_wildcard_match(w32_shell_basename(file), spec);
}
// Real version of the win32_shell.h stub of the same export;
// register this one for PathMatchSpecW.
W32_ES_API int w32_PathMatchSpecWReal(const unsigned short* file,
                                      const unsigned short* spec) {
    char narrow_file[512], narrow_spec[512];
    w32_es_narrow(narrow_file, sizeof(narrow_file), file);
    w32_es_narrow(narrow_spec, sizeof(narrow_spec), spec);
    return file && spec && w32_PathMatchSpecA(narrow_file, narrow_spec);
}
W32_ES_API w32_hresult w32_PathMatchSpecExA(const char* file,
                                            const char* spec,
                                            w32_u32 flags) {
    if (!file || !spec) return W32_E_INVALIDARG;
    if (!(flags & 0x1u)) // PMSF_MULTIPLE: ';'-separated specs
        return w32_PathMatchSpecA(file, spec) ? W32_S_OK : W32_S_FALSE;
    char one[260];
    int start = 0;
    for (int i = 0;; ++i) {
        if (spec[i] == ';' || spec[i] == '\0') {
            int len = i - start;
            if (len >= (int)sizeof(one)) len = (int)sizeof(one) - 1;
            for (int k = 0; k < len; ++k) one[k] = spec[start + k];
            one[len] = '\0';
            if (len > 0 && w32_PathMatchSpecA(file, one)) return W32_S_OK;
            start = i + 1;
            if (!spec[i]) break;
        }
    }
    return W32_S_FALSE;
}
W32_ES_API w32_hresult w32_PathMatchSpecExW(const unsigned short* file,
                                            const unsigned short* spec,
                                            w32_u32 flags) {
    char narrow_file[512], narrow_spec[512];
    w32_es_narrow(narrow_file, sizeof(narrow_file), file);
    w32_es_narrow(narrow_spec, sizeof(narrow_spec), spec);
    if (!file || !spec) return W32_E_INVALIDARG;
    return w32_PathMatchSpecExA(narrow_file, narrow_spec, flags);
}
W32_ES_HELPER int w32_es_char_type(int ch) {
    // GCT_INVALID 0, LFNCHAR 1, SHORTCHAR 2, WILD 4, SEPARATOR 8.
    if (ch == '\\' || ch == '/') return 8 | 1;
    if (ch == '*' || ch == '?') return 4 | 1;
    if (ch < 0x20 || ch == '<' || ch == '>' || ch == ':' ||
        ch == '"' || ch == '|')
        return 0;
    if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
        (ch >= '0' && ch <= '9') || ch == '.' || ch == '_' ||
        ch == '-' || ch == '$' || ch == '~' || ch == '#' ||
        ch == '%' || ch == '&' || ch == '\'' || ch == '(' ||
        ch == ')' || ch == '@' || ch == '^' || ch == '`' ||
        ch == '{' || ch == '}' || ch >= 0x80)
        return 1 | 2;
    return 1; // LFN only (space, +, ,, ;, =, [, ])
}
W32_ES_API w32_u32 w32_PathGetCharTypeA(unsigned char ch) {
    return (w32_u32)w32_es_char_type(ch);
}
W32_ES_API w32_u32 w32_PathGetCharTypeW(unsigned short ch) {
    return (w32_u32)w32_es_char_type(ch < 0x80 ? ch : 0x80);
}
W32_ES_API int w32_PathIsValidCharA(char ch, w32_u32 flags) {
    int type = w32_es_char_type((unsigned char)ch);
    if (flags == 0) return type != 0; // GCT_INVALID test
    return (type & (int)flags) != 0;
}
W32_ES_API int w32_PathIsValidCharW(unsigned short ch, w32_u32 flags) {
    int type = w32_es_char_type(ch < 0x80 ? ch : 0x80);
    if (flags == 0) return type != 0;
    return (type & (int)flags) != 0;
}
W32_ES_API w32_u32 w32_PathCleanupSpec(const unsigned short* dir,
                                       unsigned short* spec) {
    (void)dir;
    if (!spec) return 0x80000000u; // PCS_FATAL
    char narrow[512], cleaned[512];
    w32_es_narrow(narrow, sizeof(narrow), spec);
    int out = 0;
    w32_u32 result = 0;
    for (int i = 0; narrow[i]; ++i) {
        unsigned char ch = (unsigned char)narrow[i];
        if (ch < 0x80 && w32_es_char_type(ch) == 0) {
            result |= 2; // PCS_REMOVEDCHAR
            continue;
        }
        cleaned[out++] = narrow[i];
    }
    cleaned[out] = '\0';
    w32_copy_to_wstr(spec, 260, cleaned);
    return result;
}
W32_ES_API const char* w32_PathFindSuffixArrayA(
    const char* path, const char* const* suffixes, int count) {
    if (!path || !suffixes) return (const char*)0;
    int len = w32_strlen(path);
    for (int i = 0; i < count; ++i) {
        int suffix_len = w32_strlen(suffixes[i]);
        if (suffix_len > len) continue;
        int match = 1;
        for (int k = 0; k < suffix_len; ++k)
            if (w32_es_lower((unsigned char)path[len - suffix_len + k]) !=
                w32_es_lower((unsigned char)suffixes[i][k]))
                match = 0;
        if (match) return path + len - suffix_len;
    }
    return (const char*)0;
}
W32_ES_API const unsigned short* w32_PathFindSuffixArrayW(
    const unsigned short* path, const unsigned short* const* suffixes,
    int count) {
    if (!path || !suffixes) return (const unsigned short*)0;
    int len = w32_wstrlen(path);
    for (int i = 0; i < count; ++i) {
        int suffix_len = w32_wstrlen(suffixes[i]);
        if (suffix_len > len) continue;
        int match = 1;
        for (int k = 0; k < suffix_len; ++k)
            if (w32_es_lower(path[len - suffix_len + k]) !=
                w32_es_lower(suffixes[i][k]))
                match = 0;
        if (match) return path + len - suffix_len;
    }
    return (const unsigned short*)0;
}
W32_ES_HELPER int w32_es_ext_is(const char* path, const char* ext) {
    const char* at = w32_PathFindExtensionA(path);
    return at && at[0] == '.' && w32_streq_ci(at + 1, ext);
}
W32_ES_HELPER int w32_es_path_is_exe(const char* path) {
    static const char* exts[] = {"exe", "com", "bat", "cmd",
                                 "pif", "scr"};
    if (!path) return 0;
    for (unsigned int i = 0; i < sizeof(exts) / sizeof(exts[0]); ++i)
        if (w32_es_ext_is(path, exts[i])) return 1;
    return 0;
}
W32_ES_API int w32_PathIsExeW(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_exe);
}
W32_ES_API int w32_PathIsExeA(const char* path) {
    return w32_es_path_is_exe(path);
}
W32_ES_HELPER int w32_es_path_is_url(const char* path) {
    if (!path) return 0;
    int i = 0;
    if (!((path[0] >= 'a' && path[0] <= 'z') ||
          (path[0] >= 'A' && path[0] <= 'Z')))
        return 0;
    while (path[i] && path[i] != ':') {
        char ch = path[i];
        int ok = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                 (ch >= '0' && ch <= '9') || ch == '+' || ch == '-' ||
                 ch == '.';
        if (!ok) return 0;
        ++i;
    }
    return path[i] == ':' && i > 1; // drive letters are not URLs
}
W32_ES_API int w32_PathIsURLA(const char* path) {
    return w32_es_path_is_url(path);
}
W32_ES_API int w32_PathIsURLWReal(const unsigned short* path) {
    return w32_es_wide_query(path, w32_es_path_is_url);
}
// Perceived type by extension (also AssocGetPerceivedType).
// PERCEIVED: UNKNOWN -3? values: CUSTOM -3, UNSPECIFIED -2,
// FOLDER -1, UNKNOWN 0, TEXT 1, IMAGE 2, AUDIO 3, VIDEO 4,
// COMPRESSED 5, DOCUMENT 6, SYSTEM 7, APPLICATION 8, GAMEMEDIA 9,
// CONTACTS 10.
W32_ES_HELPER int w32_es_perceived_type(const char* ext,
                                        const char** type_name) {
    static const struct {
        const char* ext;
        int perceived;
        const char* name;
    } table[] = {
        {"txt", 1, "text"}, {"log", 1, "text"}, {"md", 1, "text"},
        {"png", 2, "image"}, {"jpg", 2, "image"}, {"jpeg", 2, "image"},
        {"gif", 2, "image"}, {"bmp", 2, "image"}, {"ico", 2, "image"},
        {"mp3", 3, "audio"}, {"wav", 3, "audio"}, {"ogg", 3, "audio"},
        {"flac", 3, "audio"}, {"mp4", 4, "video"}, {"avi", 4, "video"},
        {"mkv", 4, "video"}, {"mov", 4, "video"},
        {"zip", 5, "compressed"}, {"7z", 5, "compressed"},
        {"rar", 5, "compressed"}, {"gz", 5, "compressed"},
        {"pdf", 6, "document"}, {"doc", 6, "document"},
        {"docx", 6, "document"}, {"xls", 6, "document"},
        {"xlsx", 6, "document"}, {"ppt", 6, "document"},
        {"pptx", 6, "document"}, {"dll", 7, "system"},
        {"sys", 7, "system"}, {"exe", 8, "application"},
        {"com", 8, "application"}, {"bat", 8, "application"},
        {"cmd", 8, "application"}, {"msi", 8, "application"},
    };
    if (ext && ext[0] == '.') ++ext;
    for (unsigned int i = 0; i < sizeof(table) / sizeof(table[0]); ++i) {
        if (ext && w32_streq_ci(ext, table[i].ext)) {
            if (type_name) *type_name = table[i].name;
            return table[i].perceived;
        }
    }
    if (type_name) *type_name = (const char*)0;
    return 0; // PERCEIVED_UNKNOWN
}
W32_ES_API int w32_PathIsContentTypeA(const char* path,
                                      const char* content_type) {
    if (!path || !content_type) return 0;
    const char* name = (const char*)0;
    w32_es_perceived_type(w32_PathFindExtensionA(path), &name);
    if (!name) return 0;
    // content_type like "image/*" or "image/png".
    int i = 0;
    while (name[i] && content_type[i] &&
           w32_es_lower((unsigned char)name[i]) ==
               w32_es_lower((unsigned char)content_type[i]))
        ++i;
    return name[i] == '\0' && content_type[i] == '/';
}
W32_ES_API int w32_PathIsContentTypeW(const unsigned short* path,
                                      const unsigned short* content_type) {
    char narrow_path[512], narrow_type[128];
    w32_es_narrow(narrow_path, sizeof(narrow_path), path);
    w32_es_narrow(narrow_type, sizeof(narrow_type), content_type);
    return path && content_type &&
           w32_PathIsContentTypeA(narrow_path, narrow_type);
}
W32_ES_API int w32_PathFileExistsAndAttributesW(
    const unsigned short* path, w32_u32* attributes) {
    if (!path) return 0;
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int is_dir = 0;
    if (!w32_shell_stat_winpath(narrow, &is_dir)) return 0;
    if (attributes) *attributes = is_dir ? 0x10 : 0x80;
    return 1;
}
W32_ES_API int w32_PathFileExistsAndAttributesA(const char* path,
                                                w32_u32* attributes) {
    if (!path) return 0;
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir)) return 0;
    if (attributes) *attributes = is_dir ? 0x10 : 0x80;
    return 1;
}
W32_ES_API int w32_PathIsSystemFolderA(const char* path,
                                       w32_u32 attributes) {
    (void)attributes;
    if (!path) return 0;
    int is_dir = 0;
    if (!w32_shell_stat_winpath(path, &is_dir) || !is_dir) return 0;
    // A folder with desktop.ini is treated as a system folder.
    char ini[300];
    w32_shell_join(ini, sizeof(ini), path, "desktop.ini");
    return w32_shell_stat_winpath(ini, &is_dir);
}
W32_ES_API int w32_PathIsSystemFolderW(const unsigned short* path,
                                       w32_u32 attributes) {
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), path);
    return path && w32_PathIsSystemFolderA(narrow, attributes);
}
W32_ES_API int w32_PathMakeSystemFolderA(const char* path) {
    (void)path;
    w32_last_error = 120; // folder attributes are not modelled
    return 0;
}
W32_ES_API int w32_PathMakeSystemFolderW(const unsigned short* path) {
    (void)path;
    w32_last_error = 120;
    return 0;
}
W32_ES_API int w32_PathUnmakeSystemFolderA(const char* path) {
    (void)path;
    w32_last_error = 120;
    return 0;
}
W32_ES_API int w32_PathUnmakeSystemFolderW(const unsigned short* path) {
    (void)path;
    w32_last_error = 120;
    return 0;
}
// Search: as given, current directory, then PATH directories,
// with executable extensions appended when none is present.
W32_ES_HELPER int w32_es_path_search(const char* name, char* out,
                                     int cap) {
    static const char* exts[] = {"", ".exe", ".com", ".bat", ".cmd"};
    char dirs[4][260];
    int dir_count = 0;
    w32_copy_str(dirs[dir_count++], 260, "");
    char cwd[260];
    if (w32_GetCurrentDirectoryA(sizeof(cwd), cwd))
        w32_copy_str(dirs[dir_count++], 260, cwd);
    char path_env[512];
    if (w32_GetEnvironmentVariableA("PATH", path_env, sizeof(path_env))) {
        int start = 0;
        for (int i = 0;; ++i) {
            if (path_env[i] == ';' || path_env[i] == '\0') {
                if (i > start && dir_count < 4) {
                    int len = i - start;
                    if (len > 259) len = 259;
                    for (int k = 0; k < len; ++k)
                        dirs[dir_count][k] = path_env[start + k];
                    dirs[dir_count][len] = '\0';
                    ++dir_count;
                }
                start = i + 1;
                if (!path_env[i]) break;
            }
        }
    }
    int has_ext = w32_PathFindExtensionA(name)[0] == '.';
    for (int d = 0; d < dir_count; ++d) {
        for (unsigned int e = 0;
             e < sizeof(exts) / sizeof(exts[0]); ++e) {
            if (has_ext && e > 0) break;
            char candidate[300];
            if (dirs[d][0] && !w32_shell_is_absolute_winpath(name))
                w32_shell_join(candidate, sizeof(candidate), dirs[d],
                               name);
            else
                w32_copy_str(candidate, sizeof(candidate), name);
            w32_shell_cat(candidate, sizeof(candidate), exts[e]);
            int is_dir = 0;
            if (w32_shell_stat_winpath(candidate, &is_dir) && !is_dir) {
                w32_shell_normalise(candidate);
                w32_copy_str(out, cap, candidate);
                return 1;
            }
        }
        if (w32_shell_is_absolute_winpath(name)) break;
    }
    return 0;
}
W32_ES_API int w32_PathSearchAndQualifyA(const char* path, char* out,
                                         w32_u32 cap) {
    if (!path || !out || cap == 0) return 0;
    char found[300];
    if (w32_es_path_search(path, found, sizeof(found))) {
        if ((w32_u32)w32_strlen(found) + 1 > cap) return 0;
        w32_copy_str(out, (int)cap, found);
        return 1;
    }
    // Windows still qualifies a relative path against the cwd.
    if (!w32_shell_is_absolute_winpath(path)) {
        char cwd[260], joined[300];
        w32_GetCurrentDirectoryA(sizeof(cwd), cwd);
        w32_shell_join(joined, sizeof(joined), cwd, path);
        char canon[300];
        w32_shell_canonicalise(joined, canon, sizeof(canon));
        if ((w32_u32)w32_strlen(canon) + 1 > cap) return 0;
        w32_copy_str(out, (int)cap, canon);
        return 1;
    }
    if ((w32_u32)w32_strlen(path) + 1 > cap) return 0;
    w32_copy_str(out, (int)cap, path);
    return 1;
}
W32_ES_API int w32_PathSearchAndQualifyW(const unsigned short* path,
                                         unsigned short* out,
                                         w32_u32 cap) {
    char narrow[512], result[300];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int ok = path && out
                 ? w32_PathSearchAndQualifyA(narrow, result, sizeof(result))
                 : 0;
    if (ok) {
        if ((w32_u32)w32_strlen(result) + 1 > cap) return 0;
        w32_copy_to_wstr(out, (int)cap, result);
    }
    return ok;
}
W32_ES_API int w32_PathFindOnPathA(char* path, const char* const* dirs) {
    if (!path) return 0;
    char found[300];
    if (dirs) {
        for (int i = 0; dirs[i]; ++i) {
            char candidate[300];
            w32_shell_join(candidate, sizeof(candidate), dirs[i], path);
            int is_dir = 0;
            if (w32_shell_stat_winpath(candidate, &is_dir) && !is_dir) {
                w32_copy_str(path, 260, candidate);
                return 1;
            }
        }
        return 0;
    }
    if (!w32_es_path_search(path, found, sizeof(found))) return 0;
    w32_copy_str(path, 260, found);
    return 1;
}
W32_ES_API int w32_PathFindOnPathW(unsigned short* path,
                                   const unsigned short* const* dirs) {
    if (!path) return 0;
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), path);
    int result;
    if (dirs) {
        char narrow_dirs[8][260];
        const char* pointers[9];
        int count = 0;
        while (dirs[count] && count < 8) {
            w32_es_narrow(narrow_dirs[count], 260, dirs[count]);
            pointers[count] = narrow_dirs[count];
            ++count;
        }
        pointers[count] = (const char*)0;
        result = w32_PathFindOnPathA(narrow, pointers);
    } else {
        result = w32_PathFindOnPathA(narrow, (const char* const*)0);
    }
    if (result) w32_copy_to_wstr(path, 260, narrow);
    return result;
}
W32_ES_API int w32_PathResolve(unsigned short* path,
                               const unsigned short* const* dirs,
                               w32_u32 flags) {
    (void)flags; // PRF_* search-order flags
    if (!path) return 0;
    return w32_PathFindOnPathW(path, dirs);
}
W32_ES_API void w32_PathSetDlgItemPathW(void* dialog, int control,
                                        const unsigned short* path) {
    // Compact the path for display, then set the control text.
    unsigned short compact[260];
    if (!path) return;
    w32_PathCompactPathExW(compact, path, 48, 0);
    w32_SetDlgItemTextW(dialog, control, compact);
}
W32_ES_API void w32_PathSetDlgItemPathA(void* dialog, int control,
                                        const char* path) {
    if (!path) return;
    unsigned short wide[260];
    w32_copy_to_wstr(wide, 260, path);
    w32_PathSetDlgItemPathW(dialog, control, wide);
}

// ---- shlwapi: Str* -----------------------------------------------------
W32_ES_HELPER int w32_es_str_compare(const char* a, const char* b, int ci,
                                     int limit) {
    int i = 0;
    while (a[i] && b[i] && (limit < 0 || i < limit)) {
        int ca = (unsigned char)a[i];
        int cb = (unsigned char)b[i];
        if (ci) {
            ca = w32_es_lower(ca);
            cb = w32_es_lower(cb);
        }
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i;
    }
    if (limit >= 0 && i >= limit) return 0;
    if (a[i] == b[i]) return 0;
    return a[i] ? 1 : -1;
}
W32_ES_HELPER int w32_es_wstr_compare(const unsigned short* a,
                                      const unsigned short* b, int ci,
                                      int limit) {
    int i = 0;
    while (a[i] && b[i] && (limit < 0 || i < limit)) {
        int ca = a[i], cb = b[i];
        if (ci) {
            ca = w32_es_lower(ca);
            cb = w32_es_lower(cb);
        }
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i;
    }
    if (limit >= 0 && i >= limit) return 0;
    if (a[i] == b[i]) return 0;
    return a[i] ? 1 : -1;
}
W32_ES_API int w32_StrCmpNA(const char* a, const char* b, int count) {
    return a && b ? w32_es_str_compare(a, b, 0, count) : 0;
}
W32_ES_API int w32_StrCmpNW(const unsigned short* a,
                            const unsigned short* b, int count) {
    return a && b ? w32_es_wstr_compare(a, b, 0, count) : 0;
}
W32_ES_API int w32_StrCmpNIA(const char* a, const char* b, int count) {
    return a && b ? w32_es_str_compare(a, b, 1, count) : 0;
}
W32_ES_API int w32_StrCmpNIW(const unsigned short* a,
                             const unsigned short* b, int count) {
    return a && b ? w32_es_wstr_compare(a, b, 1, count) : 0;
}
W32_ES_API int w32_StrIsIntlEqualA(int ci, const char* a, const char* b,
                                   int count) {
    if (!a || !b) return 0;
    return w32_es_str_compare(a, b, ci, count) == 0;
}
W32_ES_API int w32_StrIsIntlEqualW(int ci, const unsigned short* a,
                                   const unsigned short* b, int count) {
    if (!a || !b) return 0;
    return w32_es_wstr_compare(a, b, ci, count) == 0;
}
// StrCmpLogicalW: digit runs compare by value (Explorer sort).
W32_ES_API int w32_StrCmpLogicalW(const unsigned short* a,
                                  const unsigned short* b) {
    if (!a || !b) return a == b ? 0 : a ? 1 : -1;
    int i = 0, j = 0;
    while (a[i] && b[j]) {
        int a_digit = a[i] >= '0' && a[i] <= '9';
        int b_digit = b[j] >= '0' && b[j] <= '9';
        if (a_digit && b_digit) {
            while (a[i] == '0') ++i;
            while (b[j] == '0') ++j;
            int a_start = i, b_start = j;
            while (a[i] >= '0' && a[i] <= '9') ++i;
            while (b[j] >= '0' && b[j] <= '9') ++j;
            int a_len = i - a_start, b_len = j - b_start;
            if (a_len != b_len) return a_len < b_len ? -1 : 1;
            for (int k = 0; k < a_len; ++k)
                if (a[a_start + k] != b[b_start + k])
                    return a[a_start + k] < b[b_start + k] ? -1 : 1;
            continue;
        }
        int ca = w32_es_lower(a[i]);
        int cb = w32_es_lower(b[j]);
        if (ca != cb) return ca < cb ? -1 : 1;
        ++i;
        ++j;
    }
    if (a[i] == b[j]) return 0;
    return a[i] ? 1 : -1;
}
W32_ES_API char* w32_StrCpyNA(char* dst, const char* src, int count) {
    if (!dst) return (char*)0;
    if (count > 0) w32_copy_str(dst, count, src ? src : "");
    return dst;
}
W32_ES_API unsigned short* w32_StrCpyNW(unsigned short* dst,
                                        const unsigned short* src,
                                        int count) {
    if (!dst) return (unsigned short*)0;
    int i = 0;
    if (src)
        while (src[i] && i + 1 < count) {
            dst[i] = src[i];
            ++i;
        }
    if (count > 0) dst[i] = 0;
    return dst;
}
W32_ES_API char* w32_StrCatNA(char* dst, const char* src, int count) {
    if (!dst) return (char*)0;
    int len = w32_strlen(dst);
    if (count > len) w32_copy_str(dst + len, count - len, src ? src : "");
    return dst;
}
W32_ES_API unsigned short* w32_StrCatNW(unsigned short* dst,
                                        const unsigned short* src,
                                        int count) {
    if (!dst) return (unsigned short*)0;
    int len = w32_wstrlen(dst);
    int i = 0;
    if (src)
        while (src[i] && len + i + 1 < count) {
            dst[len + i] = src[i];
            ++i;
        }
    if (count > 0 && len + i < count) dst[len + i] = 0;
    return dst;
}
W32_ES_API char* w32_StrCatBuffA(char* dst, const char* src, int cap) {
    return w32_StrCatNA(dst, src, cap);
}
W32_ES_API unsigned short* w32_StrCatBuffW(unsigned short* dst,
                                           const unsigned short* src,
                                           int cap) {
    return w32_StrCatNW(dst, src, cap);
}
W32_ES_API char* w32_StrNCatA(char* dst, const char* src, int count) {
    if (!dst) return (char*)0;
    int len = w32_strlen(dst);
    int i = 0;
    if (src)
        while (src[i] && i < count) {
            dst[len + i] = src[i];
            ++i;
        }
    dst[len + i] = '\0';
    return dst;
}
W32_ES_API unsigned short* w32_StrNCatW(unsigned short* dst,
                                        const unsigned short* src,
                                        int count) {
    if (!dst) return (unsigned short*)0;
    int len = w32_wstrlen(dst);
    int i = 0;
    if (src)
        while (src[i] && i < count) {
            dst[len + i] = src[i];
            ++i;
        }
    dst[len + i] = 0;
    return dst;
}
W32_ES_HELPER const char* w32_es_str_chr(const char* text, int ch, int ci,
                                         int reverse) {
    if (!text) return (const char*)0;
    const char* found = (const char*)0;
    for (int i = 0;; ++i) {
        int at = (unsigned char)text[i];
        int want = ch & 0xFF;
        if (ci) {
            at = w32_es_lower(at);
            want = w32_es_lower(want);
        }
        if (at == want) {
            if (!reverse) return text + i;
            found = text + i;
        }
        if (!text[i]) break;
    }
    return found;
}
W32_ES_HELPER const unsigned short* w32_es_wstr_chr(
    const unsigned short* text, int ch, int ci, int reverse) {
    if (!text) return (const unsigned short*)0;
    const unsigned short* found = (const unsigned short*)0;
    for (int i = 0;; ++i) {
        int at = text[i];
        int want = ch;
        if (ci) {
            at = w32_es_lower(at);
            want = w32_es_lower(want);
        }
        if (at == want) {
            if (!reverse) return text + i;
            found = text + i;
        }
        if (!text[i]) break;
    }
    return found;
}
W32_ES_API const char* w32_StrChrIA(const char* text, char ch) {
    return w32_es_str_chr(text, (unsigned char)ch, 1, 0);
}
W32_ES_API const unsigned short* w32_StrChrIW(
    const unsigned short* text, unsigned short ch) {
    return w32_es_wstr_chr(text, ch, 1, 0);
}
W32_ES_API const char* w32_StrRChrA(const char* text, const char* end,
                                    char ch) {
    (void)end;
    return w32_es_str_chr(text, (unsigned char)ch, 0, 1);
}
W32_ES_API const unsigned short* w32_StrRChrW(
    const unsigned short* text, const unsigned short* end,
    unsigned short ch) {
    (void)end;
    return w32_es_wstr_chr(text, ch, 0, 1);
}
W32_ES_API const char* w32_StrRChrIA(const char* text, const char* end,
                                     char ch) {
    (void)end;
    return w32_es_str_chr(text, (unsigned char)ch, 1, 1);
}
W32_ES_API const unsigned short* w32_StrRChrIW(
    const unsigned short* text, const unsigned short* end,
    unsigned short ch) {
    (void)end;
    return w32_es_wstr_chr(text, ch, 1, 1);
}
W32_ES_HELPER const char* w32_es_str_str(const char* text,
                                         const char* needle, int ci,
                                         int reverse) {
    if (!text || !needle || !needle[0]) return text;
    int needle_len = w32_strlen(needle);
    const char* found = (const char*)0;
    for (int i = 0; text[i]; ++i) {
        int match = 1;
        for (int k = 0; k < needle_len; ++k) {
            int ca = (unsigned char)text[i + k];
            int cb = (unsigned char)needle[k];
            if (ci) {
                ca = w32_es_lower(ca);
                cb = w32_es_lower(cb);
            }
            if (ca != cb || !text[i + k]) {
                match = 0;
                break;
            }
        }
        if (match) {
            if (!reverse) return text + i;
            found = text + i;
        }
    }
    return found;
}
W32_ES_HELPER const unsigned short* w32_es_wstr_str(
    const unsigned short* text, const unsigned short* needle, int ci,
    int reverse) {
    if (!text || !needle || !needle[0]) return text;
    int needle_len = w32_wstrlen(needle);
    const unsigned short* found = (const unsigned short*)0;
    for (int i = 0; text[i]; ++i) {
        int match = 1;
        for (int k = 0; k < needle_len; ++k) {
            int ca = text[i + k], cb = needle[k];
            if (ci) {
                ca = w32_es_lower(ca);
                cb = w32_es_lower(cb);
            }
            if (ca != cb || !text[i + k]) {
                match = 0;
                break;
            }
        }
        if (match) {
            if (!reverse) return text + i;
            found = text + i;
        }
    }
    return found;
}
W32_ES_API const char* w32_StrStrIA(const char* text, const char* needle) {
    return w32_es_str_str(text, needle, 1, 0);
}
W32_ES_API const unsigned short* w32_StrStrIW(
    const unsigned short* text, const unsigned short* needle) {
    return w32_es_wstr_str(text, needle, 1, 0);
}
W32_ES_API const char* w32_StrRStrIA(const char* text, const char* end,
                                     const char* needle) {
    (void)end;
    return w32_es_str_str(text, needle, 1, 1);
}
W32_ES_API const unsigned short* w32_StrRStrIW(
    const unsigned short* text, const unsigned short* end,
    const unsigned short* needle) {
    (void)end;
    return w32_es_wstr_str(text, needle, 1, 1);
}
W32_ES_HELPER int w32_es_str_in_set(int ch, const char* set, int ci) {
    for (int i = 0; set[i]; ++i) {
        int at = (unsigned char)set[i];
        if (ci) {
            if (w32_es_lower(ch) == w32_es_lower(at)) return 1;
        } else if (ch == at) {
            return 1;
        }
    }
    return 0;
}
W32_ES_API int w32_StrSpnA(const char* text, const char* set) {
    if (!text || !set) return 0;
    int i = 0;
    while (text[i] && w32_es_str_in_set((unsigned char)text[i], set, 0))
        ++i;
    return i;
}
W32_ES_API int w32_StrSpnW(const unsigned short* text,
                           const unsigned short* set) {
    if (!text || !set) return 0;
    char narrow_text[512], narrow_set[128];
    w32_es_narrow(narrow_text, sizeof(narrow_text), text);
    w32_es_narrow(narrow_set, sizeof(narrow_set), set);
    return w32_StrSpnA(narrow_text, narrow_set);
}
W32_ES_API int w32_StrCSpnA(const char* text, const char* set) {
    if (!text || !set) return 0;
    int i = 0;
    while (text[i] && !w32_es_str_in_set((unsigned char)text[i], set, 0))
        ++i;
    return i;
}
W32_ES_API int w32_StrCSpnW(const unsigned short* text,
                            const unsigned short* set) {
    if (!text || !set) return 0;
    char narrow_text[512], narrow_set[128];
    w32_es_narrow(narrow_text, sizeof(narrow_text), text);
    w32_es_narrow(narrow_set, sizeof(narrow_set), set);
    return w32_StrCSpnA(narrow_text, narrow_set);
}
W32_ES_API int w32_StrCSpnIA(const char* text, const char* set) {
    if (!text || !set) return 0;
    int i = 0;
    while (text[i] && !w32_es_str_in_set((unsigned char)text[i], set, 1))
        ++i;
    return i;
}
W32_ES_API int w32_StrCSpnIW(const unsigned short* text,
                             const unsigned short* set) {
    if (!text || !set) return 0;
    char narrow_text[512], narrow_set[128];
    w32_es_narrow(narrow_text, sizeof(narrow_text), text);
    w32_es_narrow(narrow_set, sizeof(narrow_set), set);
    return w32_StrCSpnIA(narrow_text, narrow_set);
}
W32_ES_API const char* w32_StrPBrkA(const char* text, const char* set) {
    if (!text || !set) return (const char*)0;
    for (int i = 0; text[i]; ++i)
        if (w32_es_str_in_set((unsigned char)text[i], set, 0))
            return text + i;
    return (const char*)0;
}
W32_ES_API const unsigned short* w32_StrPBrkW(
    const unsigned short* text, const unsigned short* set) {
    if (!text || !set) return (const unsigned short*)0;
    for (int i = 0; text[i]; ++i)
        for (int k = 0; set[k]; ++k)
            if (text[i] == set[k]) return text + i;
    return (const unsigned short*)0;
}
W32_ES_HELPER int w32_es_str_to_int_ex(const char* text, w32_u32 flags,
                                       w32_i64* out) {
    if (!text || !out) return 0;
    int i = 0;
    while (text[i] == ' ') ++i;
    int neg = 0;
    if (text[i] == '+' || text[i] == '-') neg = text[i++] == '-';
    w32_u64 value = 0;
    int digits = 0;
    if ((flags & 0x1u) && text[i] == '0' &&
        (text[i + 1] == 'x' || text[i + 1] == 'X')) {
        i += 2;
        while (1) {
            int ch = w32_es_lower((unsigned char)text[i]);
            int digit = ch >= '0' && ch <= '9'   ? ch - '0'
                        : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
                                                 : -1;
            if (digit < 0) break;
            value = value * 16 + (w32_u64)digit;
            ++i;
            ++digits;
        }
    } else {
        while (text[i] >= '0' && text[i] <= '9') {
            value = value * 10 + (w32_u64)(text[i++] - '0');
            ++digits;
        }
    }
    if (!digits || text[i]) return 0;
    *out = neg ? -(w32_i64)value : (w32_i64)value;
    return 1;
}
W32_ES_API int w32_StrToIntExA(const char* text, w32_u32 flags, int* out) {
    w32_i64 value;
    if (!out || !w32_es_str_to_int_ex(text, flags, &value)) return 0;
    *out = (int)value;
    return 1;
}
W32_ES_API int w32_StrToIntExW(const unsigned short* text, w32_u32 flags,
                               int* out) {
    char narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), text);
    return text && w32_StrToIntExA(narrow, flags, out);
}
W32_ES_API int w32_StrToInt64ExA(const char* text, w32_u32 flags,
                                 w32_i64* out) {
    return w32_es_str_to_int_ex(text, flags, out);
}
W32_ES_API int w32_StrToInt64ExW(const unsigned short* text, w32_u32 flags,
                                 w32_i64* out) {
    char narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), text);
    return text && w32_StrToInt64ExA(narrow, flags, out);
}
W32_ES_HELPER void w32_es_format_with_commas(char* out, int cap,
                                             w32_u64 value) {
    char digits[24];
    w32_es_format_u64(digits, sizeof(digits), value);
    int len = w32_strlen(digits);
    int pos = 0;
    for (int i = 0; i < len; ++i) {
        if (i > 0 && (len - i) % 3 == 0 && pos + 1 < cap)
            out[pos++] = ',';
        if (pos + 1 < cap) out[pos++] = digits[i];
    }
    if (cap > 0) out[pos] = '\0';
}
W32_ES_API char* w32_StrFormatByteSize64A(w32_i64 size, char* out,
                                          w32_u32 cap) {
    if (!out || cap == 0) return (char*)0;
    static const char* units[] = {"bytes", "KB", "MB", "GB", "TB"};
    double value = size < 0 ? 0 : (double)size;
    int unit = 0;
    while (value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    char number[32];
    if (unit == 0)
        w32_es_format_with_commas(number, sizeof(number), (w32_u64)size);
    else
        w32_es_format_double(number, sizeof(number), value);
    char joined[64];
    w32_copy_str(joined, sizeof(joined), number);
    w32_shell_cat(joined, sizeof(joined), " ");
    w32_shell_cat(joined, sizeof(joined), units[unit]);
    w32_copy_str(out, (int)cap, joined);
    return out;
}
W32_ES_API w32_hresult w32_StrFormatByteSizeEx(w32_i64 size, int flags,
                                               unsigned short* out,
                                               w32_u32 cap) {
    (void)flags;
    if (!out || cap == 0) return W32_E_INVALIDARG;
    char narrow[64];
    w32_StrFormatByteSize64A(size, narrow, sizeof(narrow));
    if ((w32_u32)w32_strlen(narrow) + 1 > cap)
        return W32_ES_HR_WIN32(122);
    w32_copy_to_wstr(out, (int)cap, narrow);
    return W32_S_OK;
}
W32_ES_API char* w32_StrFormatKBSizeA(w32_i64 size, char* out,
                                      w32_u32 cap) {
    if (!out || cap == 0) return (char*)0;
    char number[32], joined[48];
    w32_es_format_with_commas(number, sizeof(number),
                              size > 0 ? (w32_u64)(size / 1024) : 0);
    w32_copy_str(joined, sizeof(joined), number);
    w32_shell_cat(joined, sizeof(joined), " KB");
    w32_copy_str(out, (int)cap, joined);
    return out;
}
W32_ES_API unsigned short* w32_StrFormatKBSizeW(w32_i64 size,
                                                unsigned short* out,
                                                w32_u32 cap) {
    if (!out || cap == 0) return (unsigned short*)0;
    char narrow[48];
    w32_StrFormatKBSizeA(size, narrow, sizeof(narrow));
    w32_copy_to_wstr(out, (int)cap, narrow);
    return out;
}
W32_ES_API int w32_StrFromTimeIntervalA(char* out, w32_u32 cap,
                                        w32_u32 milliseconds, int digits) {
    if (!out || cap == 0) return 0;
    w32_u32 seconds = milliseconds / 1000;
    struct {
        w32_u32 amount;
        const char* unit;
    } parts[4] = {{seconds / 86400, "day"},
                  {(seconds / 3600) % 24, "hour"},
                  {(seconds / 60) % 60, "minute"},
                  {seconds % 60, "second"}};
    char joined[128];
    joined[0] = '\0';
    int shown = 0;
    int wanted = digits > 0 ? digits : 2;
    for (int i = 0; i < 4 && shown < wanted; ++i) {
        if (!parts[i].amount && shown == 0 && i < 3) continue;
        char number[16];
        w32_es_format_u64(number, sizeof(number), parts[i].amount);
        if (joined[0]) w32_shell_cat(joined, sizeof(joined), " ");
        w32_shell_cat(joined, sizeof(joined), number);
        w32_shell_cat(joined, sizeof(joined), " ");
        w32_shell_cat(joined, sizeof(joined), parts[i].unit);
        if (parts[i].amount != 1) w32_shell_cat(joined, sizeof(joined), "s");
        ++shown;
    }
    if (!joined[0]) w32_copy_str(joined, sizeof(joined), "0 seconds");
    w32_copy_str(out, (int)cap, joined);
    return w32_strlen(out);
}
W32_ES_API int w32_StrFromTimeIntervalW(unsigned short* out, w32_u32 cap,
                                        w32_u32 milliseconds, int digits) {
    if (!out || cap == 0) return 0;
    char narrow[128];
    int length = w32_StrFromTimeIntervalA(narrow, sizeof(narrow),
                                          milliseconds, digits);
    w32_copy_to_wstr(out, (int)cap, narrow);
    return length;
}
W32_ES_HELPER int w32_es_str_trim(char* text, const char* trim_chars) {
    if (!text || !trim_chars) return 0;
    int start = 0;
    while (text[start] &&
           w32_es_str_in_set((unsigned char)text[start], trim_chars, 0))
        ++start;
    int len = w32_strlen(text);
    while (len > start &&
           w32_es_str_in_set((unsigned char)text[len - 1], trim_chars, 0))
        --len;
    int changed = start > 0 || len < w32_strlen(text);
    int i = 0;
    while (start + i < len) {
        text[i] = text[start + i];
        ++i;
    }
    text[i] = '\0';
    return changed;
}
W32_ES_API int w32_StrTrimA(char* text, const char* trim_chars) {
    return w32_es_str_trim(text, trim_chars);
}
W32_ES_API int w32_StrTrimW(unsigned short* text,
                            const unsigned short* trim_chars) {
    if (!text || !trim_chars) return 0;
    char narrow[1024], narrow_trim[64];
    w32_es_narrow(narrow, sizeof(narrow), text);
    w32_es_narrow(narrow_trim, sizeof(narrow_trim), trim_chars);
    int changed = w32_es_str_trim(narrow, narrow_trim);
    w32_copy_to_wstr(text, 512, narrow);
    return changed;
}
W32_ES_API char* w32_StrDupA(const char* text) {
    return text ? w32_es_dup_narrow(text) : (char*)0;
}
W32_ES_API unsigned short* w32_StrDupW(const unsigned short* text) {
    if (!text) return (unsigned short*)0;
    char narrow[1024];
    w32_es_narrow(narrow, sizeof(narrow), text);
    return w32_es_dup_wide(narrow);
}
W32_ES_API w32_hresult w32_SHStrDupA(const char* text, char** out) {
    if (!out) return W32_E_POINTER;
    *out = text ? w32_es_dup_narrow(text) : (char*)0;
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
// STRRET conversion (struct W32StrRet is in win32_shell.h).
W32_ES_HELPER void w32_es_strret_narrow(const struct W32StrRet* strret,
                                        const void* pidl, char* out,
                                        int cap) {
    out[0] = '\0';
    if (!strret) return;
    if (strret->type == 0) { // STRRET_WSTR
        w32_es_narrow(out, cap, strret->value.wide);
    } else if (strret->type == 2) { // STRRET_CSTR
        w32_copy_str(out, cap, strret->value.cstr);
    } else if (strret->type == 1 && pidl) { // STRRET_OFFSET
        // The union holds the byte offset in its low bits.
        unsigned long offset = (unsigned long)strret->value.wide;
        const char* at = (const char*)pidl + offset;
        w32_copy_str(out, cap, at);
    }
}
W32_ES_API w32_hresult w32_StrRetToStrW(struct W32StrRet* strret,
                                        const void* pidl,
                                        unsigned short** out) {
    if (!strret || !out) return W32_E_POINTER;
    char narrow[512];
    w32_es_strret_narrow(strret, pidl, narrow, sizeof(narrow));
    *out = w32_es_dup_wide(narrow);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_StrRetToStrA(struct W32StrRet* strret,
                                        const void* pidl, char** out) {
    if (!strret || !out) return W32_E_POINTER;
    char narrow[512];
    w32_es_strret_narrow(strret, pidl, narrow, sizeof(narrow));
    *out = w32_es_dup_narrow(narrow);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
W32_ES_API w32_hresult w32_StrRetToBufW(struct W32StrRet* strret,
                                        const void* pidl,
                                        unsigned short* buffer,
                                        w32_u32 cap) {
    if (!strret || !buffer) return W32_E_POINTER;
    char narrow[512];
    w32_es_strret_narrow(strret, pidl, narrow, sizeof(narrow));
    w32_copy_to_wstr(buffer, (int)cap, narrow);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_StrRetToBufA(struct W32StrRet* strret,
                                        const void* pidl, char* buffer,
                                        w32_u32 cap) {
    if (!strret || !buffer) return W32_E_POINTER;
    char narrow[512];
    w32_es_strret_narrow(strret, pidl, narrow, sizeof(narrow));
    w32_copy_str(buffer, (int)cap, narrow);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_StrRetToBSTR(struct W32StrRet* strret,
                                        const void* pidl,
                                        unsigned short** out) {
    if (!strret || !out) return W32_E_POINTER;
    char narrow[512];
    w32_es_strret_narrow(strret, pidl, narrow, sizeof(narrow));
    unsigned short wide[512];
    w32_copy_to_wstr(wide, 512, narrow);
    *out = w32_SysAllocString(wide);
    return *out ? W32_S_OK : W32_E_OUTOFMEMORY;
}
// SHAnsiToUnicode / SHUnicodeToAnsi and friends (shlwapi).
W32_ES_API int w32_SHAnsiToUnicode(const char* source,
                                   unsigned short* dest, int cap) {
    if (!source || !dest || cap <= 0) return 0;
    int units = w32_copy_to_wstr(dest, cap, source);
    return units + 1 <= cap ? units + 1 : cap;
}
W32_ES_API int w32_SHUnicodeToAnsi(const unsigned short* source, char* dest,
                                   int cap) {
    if (!source || !dest || cap <= 0) return 0;
    w32_es_narrow(dest, cap, source);
    return w32_strlen(dest) + 1;
}
W32_ES_API int w32_SHAnsiToAnsi(const char* source, char* dest, int cap) {
    if (!source || !dest || cap <= 0) return 0;
    w32_copy_str(dest, cap, source);
    return w32_strlen(dest) + 1;
}
W32_ES_API int w32_SHUnicodeToUnicode(const unsigned short* source,
                                      unsigned short* dest, int cap) {
    if (!source || !dest || cap <= 0) return 0;
    int i = 0;
    while (source[i] && i + 1 < cap) {
        dest[i] = source[i];
        ++i;
    }
    dest[i] = 0;
    return i + 1;
}
W32_ES_API w32_hresult w32_SHLoadIndirectString(
    const unsigned short* source, unsigned short* out, w32_u32 cap,
    void** reserved) {
    (void)reserved;
    if (!source || !out || cap == 0) return W32_E_INVALIDARG;
    if (source[0] != '@') {
        // Not an indirect reference: copied as-is, like Windows.
        if ((w32_u32)w32_wstrlen(source) + 1 > cap)
            return W32_ES_HR_WIN32(122);
        int i = 0;
        while (source[i]) {
            out[i] = source[i];
            ++i;
        }
        out[i] = 0;
        return W32_S_OK;
    }
    // "@dll,-id": only this program's own resources can answer.
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), source);
    const char* comma = w32_es_str_chr(narrow, ',', 0, 1);
    if (!comma) return W32_E_INVALIDARG;
    w32_i64 id;
    if (!w32_es_parse_i64(comma + 1, &id)) return W32_E_INVALIDARG;
    if (id < 0) id = -id;
    if (w32_load_string_w((w32_u32)id, out, (int)cap) <= 0)
        return W32_E_FAIL; // resource not in this program
    return W32_S_OK;
}

// ---- shlwapi: Url* -----------------------------------------------------
W32_ES_HELPER int w32_es_hex_value(int ch) {
    ch = w32_es_lower(ch);
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    return -1;
}
W32_ES_API w32_hresult w32_UrlEscapeA(const char* url, char* out,
                                      w32_u32* cap, w32_u32 flags) {
    if (!url || !cap) return W32_E_POINTER;
    // URL_ESCAPE_SEGMENT_ONLY 0x2000 escapes '/' too.
    char joined[1024];
    int pos = 0;
    const char* hex = "0123456789ABCDEF";
    for (int i = 0; url[i] && pos < 1020; ++i) {
        unsigned char ch = (unsigned char)url[i];
        int safe = (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
                   (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' ||
                   ch == '.' || ch == '~' || ch == ':' || ch == '?' ||
                   ch == '#' || ch == '&' || ch == '=' || ch == '+' ||
                   ch == '@' || ch == '!' || ch == '$' || ch == '\'' ||
                   ch == '(' || ch == ')' || ch == '*' || ch == ',' ||
                   ch == ';' || (ch == '/' && !(flags & 0x2000u));
        if (safe) {
            joined[pos++] = (char)ch;
        } else {
            joined[pos++] = '%';
            joined[pos++] = hex[ch >> 4];
            joined[pos++] = hex[ch & 0xF];
        }
    }
    joined[pos] = '\0';
    w32_u32 needed = (w32_u32)pos + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au; // E_POINTER-ish: buffer too small
    }
    w32_copy_str(out, (int)*cap, joined);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlEscapeW(const unsigned short* url,
                                      unsigned short* out, w32_u32* cap,
                                      w32_u32 flags) {
    char narrow[512], escaped[1024];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(escaped);
    w32_hresult hr = url ? w32_UrlEscapeA(narrow, escaped, &narrow_cap,
                                          flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, escaped);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlUnescapeA(char* url, char* out,
                                        w32_u32* cap, w32_u32 flags) {
    (void)flags; // URL_UNESCAPE_INPLACE 0x100000
    if (!url) return W32_E_POINTER;
    char joined[1024];
    int pos = 0;
    for (int i = 0; url[i] && pos < 1020; ++i) {
        if (url[i] == '%' && w32_es_hex_value(url[i + 1]) >= 0 &&
            w32_es_hex_value(url[i + 2]) >= 0) {
            joined[pos++] = (char)(w32_es_hex_value(url[i + 1]) * 16 +
                                   w32_es_hex_value(url[i + 2]));
            i += 2;
        } else {
            joined[pos++] = url[i];
        }
    }
    joined[pos] = '\0';
    if (flags & 0x100000u) {
        w32_copy_str(url, 1024, joined);
        return W32_S_OK;
    }
    if (!out || !cap) return W32_E_POINTER;
    w32_u32 needed = (w32_u32)pos + 1;
    if (*cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, joined);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlUnescapeWReal(unsigned short* url,
                                        unsigned short* out, w32_u32* cap,
                                        w32_u32 flags) {
    if (!url) return W32_E_POINTER;
    char narrow[512], unescaped[1024];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(unescaped);
    w32_hresult hr = w32_UrlUnescapeA(narrow, unescaped, &narrow_cap,
                                      flags & ~0x100000u);
    if (hr < 0) return hr;
    if (flags & 0x100000u) {
        w32_copy_to_wstr(url, 512, unescaped);
        return W32_S_OK;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, unescaped);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_HELPER void w32_es_url_split(const char* url, char* scheme,
                                    int scheme_cap, const char** rest) {
    scheme[0] = '\0';
    *rest = url;
    for (int i = 0; url[i]; ++i) {
        if (url[i] == ':') {
            int len = i < scheme_cap - 1 ? i : scheme_cap - 1;
            for (int k = 0; k < len; ++k) scheme[k] = url[k];
            scheme[len] = '\0';
            *rest = url + i + 1;
            return;
        }
        if (url[i] == '/' || url[i] == '?' || url[i] == '#') return;
    }
}
W32_ES_API w32_hresult w32_UrlCombineA(const char* base,
                                       const char* relative, char* out,
                                       w32_u32* cap, w32_u32 flags) {
    (void)flags;
    if (!base || !relative || !cap) return W32_E_POINTER;
    char joined[1024];
    char rel_scheme[32];
    const char* rel_rest;
    w32_es_url_split(relative, rel_scheme, sizeof(rel_scheme), &rel_rest);
    if (rel_scheme[0] && w32_strlen(rel_scheme) > 1) {
        w32_copy_str(joined, sizeof(joined), relative);
    } else if (relative[0] == '/' && relative[1] == '/') {
        char scheme[32];
        const char* rest;
        w32_es_url_split(base, scheme, sizeof(scheme), &rest);
        w32_copy_str(joined, sizeof(joined), scheme);
        w32_shell_cat(joined, sizeof(joined), ":");
        w32_shell_cat(joined, sizeof(joined), relative);
    } else if (relative[0] == '/') {
        // Keep scheme and authority of the base.
        const char* authority = base;
        const char* slashes = w32_es_str_str(base, "://", 0, 0);
        int keep;
        if (slashes) {
            const char* path = slashes + 3;
            while (*path && *path != '/') ++path;
            keep = (int)(path - base);
        } else {
            const char* colon = w32_es_str_chr(base, ':', 0, 0);
            keep = colon ? (int)(colon - base) + 1 : 0;
        }
        (void)authority;
        int i = 0;
        while (i < keep && i < 1000) {
            joined[i] = base[i];
            ++i;
        }
        joined[i] = '\0';
        w32_shell_cat(joined, sizeof(joined), relative);
    } else if (relative[0] == '#' || relative[0] == '?') {
        w32_copy_str(joined, sizeof(joined), base);
        for (int i = 0; joined[i]; ++i)
            if (joined[i] == '#' || (relative[0] == '?' && joined[i] == '?'))
                joined[i] = '\0';
        w32_shell_cat(joined, sizeof(joined), relative);
    } else {
        // Replace the last path segment of the base.
        w32_copy_str(joined, sizeof(joined), base);
        int last = -1;
        for (int i = 0; joined[i]; ++i)
            if (joined[i] == '/') last = i;
        if (last >= 0) joined[last + 1] = '\0';
        else w32_shell_cat(joined, sizeof(joined), "/");
        w32_shell_cat(joined, sizeof(joined), relative);
    }
    w32_u32 needed = (w32_u32)w32_strlen(joined) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, joined);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlCombineW(const unsigned short* base,
                                       const unsigned short* relative,
                                       unsigned short* out, w32_u32* cap,
                                       w32_u32 flags) {
    char narrow_base[512], narrow_rel[512], joined[1024];
    w32_es_narrow(narrow_base, sizeof(narrow_base), base);
    w32_es_narrow(narrow_rel, sizeof(narrow_rel), relative);
    w32_u32 narrow_cap = sizeof(joined);
    w32_hresult hr = base && relative
                         ? w32_UrlCombineA(narrow_base, narrow_rel,
                                           joined, &narrow_cap, flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, joined);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlCanonicalizeA(const char* url, char* out,
                                            w32_u32* cap, w32_u32 flags) {
    (void)flags;
    if (!url || !cap) return W32_E_POINTER;
    // Resolve "." and ".." path segments lexically.
    char scheme[32];
    const char* rest;
    w32_es_url_split(url, scheme, sizeof(scheme), &rest);
    char joined[1024];
    joined[0] = '\0';
    if (scheme[0]) {
        w32_copy_str(joined, sizeof(joined), scheme);
        w32_shell_cat(joined, sizeof(joined), ":");
    }
    const char* path = rest;
    if (path[0] == '/' && path[1] == '/') {
        w32_shell_cat(joined, sizeof(joined), "//");
        path += 2;
        int len = w32_strlen(joined);
        while (*path && *path != '/' && len < 1000) {
            joined[len++] = *path++;
            joined[len] = '\0';
        }
    }
    char canon[512];
    w32_shell_canonicalise(path[0] ? path : "/", canon, sizeof(canon));
    for (int i = 0; canon[i]; ++i)
        if (canon[i] == '\\') canon[i] = '/';
    if (canon[0] != '/') w32_shell_cat(joined, sizeof(joined), "/");
    w32_shell_cat(joined, sizeof(joined), canon);
    w32_u32 needed = (w32_u32)w32_strlen(joined) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, joined);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlCanonicalizeW(const unsigned short* url,
                                            unsigned short* out,
                                            w32_u32* cap, w32_u32 flags) {
    char narrow[512], canon[1024];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(canon);
    w32_hresult hr = url ? w32_UrlCanonicalizeA(narrow, canon,
                                                &narrow_cap, flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, canon);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API int w32_UrlIsA(const char* url, int kind) {
    // URLIS_URL 0, OPAQUE 1, NOHISTORY 2, FILEURL 3, APPLIABLE 4,
    // DIRECTORY 5, HASQUERY 6.
    if (!url) return 0;
    char scheme[32];
    const char* rest;
    w32_es_url_split(url, scheme, sizeof(scheme), &rest);
    switch (kind) {
    case 0: return scheme[0] && w32_strlen(scheme) > 1;
    case 1: return scheme[0] && rest[0] != '/';
    case 2: return w32_streq_ci(scheme, "javascript") ||
                   w32_streq_ci(scheme, "vbscript") ||
                   w32_streq_ci(scheme, "about");
    case 3: return w32_streq_ci(scheme, "file");
    case 4: return scheme[0] && w32_strlen(scheme) > 1;
    case 5: {
        int len = w32_strlen(url);
        return len > 0 && url[len - 1] == '/';
    }
    case 6: return w32_es_str_chr(url, '?', 0, 0) != (const char*)0;
    default: return 0;
    }
}
W32_ES_API int w32_UrlIsW(const unsigned short* url, int kind) {
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), url);
    return url && w32_UrlIsA(narrow, kind);
}
W32_ES_API int w32_UrlIsNoHistoryW(const unsigned short* url) {
    return w32_UrlIsW(url, 2);
}
W32_ES_API int w32_UrlIsOpaqueA(const char* url) {
    return w32_UrlIsA(url, 1);
}
W32_ES_API int w32_UrlIsOpaqueW(const unsigned short* url) {
    return w32_UrlIsW(url, 1);
}
W32_ES_API const char* w32_UrlGetLocationA(const char* url) {
    if (!url) return (const char*)0;
    const char* hash = w32_es_str_chr(url, '#', 0, 0);
    return hash ? hash : url + w32_strlen(url);
}
W32_ES_API const unsigned short* w32_UrlGetLocationW(
    const unsigned short* url) {
    if (!url) return (const unsigned short*)0;
    const unsigned short* hash = w32_es_wstr_chr(url, '#', 0, 0);
    return hash ? hash : url + w32_wstrlen(url);
}
W32_ES_API w32_hresult w32_UrlGetPartA(const char* url, char* out,
                                       w32_u32* cap, w32_u32 part,
                                       w32_u32 flags) {
    (void)flags;
    // URL_PART_SCHEME 1, HOSTNAME 2, USERNAME 3, PASSWORD 4,
    // PORT 5, QUERY 6.
    if (!url || !cap) return W32_E_POINTER;
    char scheme[32];
    const char* rest;
    w32_es_url_split(url, scheme, sizeof(scheme), &rest);
    char value[512];
    value[0] = '\0';
    if (part == 1) {
        w32_copy_str(value, sizeof(value), scheme);
    } else if (part == 6) {
        const char* query = w32_es_str_chr(url, '?', 0, 0);
        if (query) w32_copy_str(value, sizeof(value), query + 1);
        for (int i = 0; value[i]; ++i)
            if (value[i] == '#') value[i] = '\0';
    } else if (rest[0] == '/' && rest[1] == '/') {
        const char* authority = rest + 2;
        char host[256];
        int i = 0;
        while (authority[i] && authority[i] != '/' &&
               authority[i] != '?' && authority[i] != '#' && i < 255) {
            host[i] = authority[i];
            ++i;
        }
        host[i] = '\0';
        const char* at = w32_es_str_chr(host, '@', 0, 1);
        const char* hostport = at ? at + 1 : host;
        if (part == 3 && at) {
            int len = (int)(at - host);
            if (len > 255) len = 255;
            for (int k = 0; k < len; ++k) value[k] = host[k];
            value[len] = '\0';
            for (int k = 0; value[k]; ++k)
                if (value[k] == ':') value[k] = '\0';
        } else if (part == 4 && at) {
            const char* colon = w32_es_str_chr(host, ':', 0, 0);
            if (colon && colon < at)
                w32_copy_str(value, sizeof(value), colon + 1);
            for (int k = 0; value[k]; ++k)
                if (value[k] == '@') value[k] = '\0';
        } else if (part == 2 || part == 5) {
            const char* colon = w32_es_str_chr(hostport, ':', 0, 1);
            if (part == 2) {
                int len = colon ? (int)(colon - hostport)
                                : w32_strlen(hostport);
                if (len > 255) len = 255;
                for (int k = 0; k < len; ++k) value[k] = hostport[k];
                value[len] = '\0';
            } else if (colon) {
                w32_copy_str(value, sizeof(value), colon + 1);
            }
        }
    }
    w32_u32 needed = (w32_u32)w32_strlen(value) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, value);
    *cap = needed;
    return value[0] ? W32_S_OK : W32_S_FALSE;
}
W32_ES_API w32_hresult w32_UrlGetPartW(const unsigned short* url,
                                       unsigned short* out, w32_u32* cap,
                                       w32_u32 part, w32_u32 flags) {
    char narrow[512], value[512];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(value);
    w32_hresult hr = url ? w32_UrlGetPartA(narrow, value, &narrow_cap,
                                           part, flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, value);
    *cap = narrow_cap;
    return hr;
}
W32_ES_API w32_hresult w32_UrlHashA(const char* url, unsigned char* hash,
                                    w32_u32 size) {
    if (!url || !hash || size == 0) return W32_E_POINTER;
    // Deterministic FNV-1a spread over the requested bytes. The
    // exact Windows hash is undocumented; equality within a run
    // (the documented use) holds.
    w32_u32 state = 2166136261u;
    for (int i = 0; url[i]; ++i) {
        state ^= (unsigned char)w32_es_lower((unsigned char)url[i]);
        state *= 16777619u;
    }
    for (w32_u32 i = 0; i < size; ++i) {
        state = state * 16777619u ^ (state >> 13);
        hash[i] = (unsigned char)(state >> 24);
    }
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlHashW(const unsigned short* url,
                                    unsigned char* hash, w32_u32 size) {
    char narrow[512];
    w32_es_narrow(narrow, sizeof(narrow), url);
    return url ? w32_UrlHashA(narrow, hash, size) : W32_E_POINTER;
}
W32_ES_API w32_hresult w32_UrlApplySchemeA(const char* url, char* out,
                                           w32_u32* cap, w32_u32 flags) {
    (void)flags;
    if (!url || !cap) return W32_E_POINTER;
    char joined[512];
    char scheme[32];
    const char* rest;
    w32_es_url_split(url, scheme, sizeof(scheme), &rest);
    if (scheme[0] && w32_strlen(scheme) > 1) {
        w32_copy_str(joined, sizeof(joined), url);
    } else if (url[1] == ':') {
        w32_copy_str(joined, sizeof(joined), "file:///");
        w32_shell_cat(joined, sizeof(joined), url);
        for (int i = 0; joined[i]; ++i)
            if (joined[i] == '\\') joined[i] = '/';
    } else {
        w32_copy_str(joined, sizeof(joined), "http://");
        w32_shell_cat(joined, sizeof(joined), url);
    }
    w32_u32 needed = (w32_u32)w32_strlen(joined) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, joined);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlApplySchemeW(const unsigned short* url,
                                           unsigned short* out,
                                           w32_u32* cap, w32_u32 flags) {
    char narrow[512], joined[512];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(joined);
    w32_hresult hr = url ? w32_UrlApplySchemeA(narrow, joined,
                                               &narrow_cap, flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, joined);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlFixupW(const unsigned short* url,
                                     unsigned short* out, w32_u32 cap) {
    if (!url || !out || cap == 0) return W32_E_POINTER;
    w32_u32 needed = cap;
    return w32_UrlApplySchemeW(url, out, &needed, 0);
}
W32_ES_API w32_hresult w32_PathCreateFromUrlA(const char* url, char* out,
                                              w32_u32* cap, w32_u32 flags) {
    (void)flags;
    if (!url || !cap) return W32_E_POINTER;
    const char* at = url;
    if (w32_es_str_str(url, "file:///", 1, 0) == url) at = url + 8;
    else if (w32_es_str_str(url, "file://", 1, 0) == url) at = url + 7;
    else if (w32_es_str_str(url, "file:", 1, 0) == url) at = url + 5;
    else return W32_E_INVALIDARG;
    char decoded[512];
    w32_copy_str(decoded, sizeof(decoded), at);
    w32_u32 decoded_cap = sizeof(decoded);
    char unescaped[512];
    w32_UrlUnescapeA(decoded, unescaped, &decoded_cap, 0);
    for (int i = 0; unescaped[i]; ++i)
        if (unescaped[i] == '/') unescaped[i] = '\\';
    w32_u32 needed = (w32_u32)w32_strlen(unescaped) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, unescaped);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_PathCreateFromUrlW(const unsigned short* url,
                                              unsigned short* out,
                                              w32_u32* cap, w32_u32 flags) {
    char narrow[512], path[512];
    w32_es_narrow(narrow, sizeof(narrow), url);
    w32_u32 narrow_cap = sizeof(path);
    w32_hresult hr = url ? w32_PathCreateFromUrlA(narrow, path,
                                                  &narrow_cap, flags)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, path);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlCreateFromPathA(const char* path, char* out,
                                              w32_u32* cap, w32_u32 flags) {
    (void)flags;
    if (!path || !cap) return W32_E_POINTER;
    char joined[512];
    w32_copy_str(joined, sizeof(joined), "file:///");
    w32_shell_cat(joined, sizeof(joined), path);
    for (int i = 0; joined[i]; ++i)
        if (joined[i] == '\\') joined[i] = '/';
    char escaped[1024];
    w32_u32 escaped_cap = sizeof(escaped);
    w32_UrlEscapeA(joined, escaped, &escaped_cap, 0);
    if (!out || *cap < escaped_cap) {
        *cap = escaped_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_str(out, (int)*cap, escaped);
    *cap = escaped_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_UrlCreateFromPathW(const unsigned short* path,
                                              unsigned short* out,
                                              w32_u32* cap, w32_u32 flags) {
    char narrow[512], url[1024];
    w32_es_narrow(narrow, sizeof(narrow), path);
    w32_u32 narrow_cap = sizeof(url);
    w32_hresult hr = path ? w32_UrlCreateFromPathA(narrow, url,
                                                   &narrow_cap, flags)
                          : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return (w32_hresult)0x8007007Au;
    }
    w32_copy_to_wstr(out, (int)*cap, url);
    *cap = narrow_cap;
    return W32_S_OK;
}

// ---- shlwapi: Assoc* ---------------------------------------------------
W32_ES_HELPER int w32_es_assoc_is_dangerous(const char* assoc) {
    static const char* exts[] = {
        "exe", "com", "bat", "cmd", "scr", "pif", "msi", "msp",
        "js", "jse", "vbs", "vbe", "wsf", "wsh", "ps1", "hta",
        "cpl", "jar", "reg", "lnk", "url", "scf", "gadget",
    };
    if (!assoc) return 0;
    const char* ext = w32_PathFindExtensionA(assoc);
    const char* name = ext && ext[0] == '.' ? ext + 1 : assoc;
    if (name[0] == '.') ++name;
    for (unsigned int i = 0; i < sizeof(exts) / sizeof(exts[0]); ++i)
        if (w32_streq_ci(name, exts[i])) return 1;
    return 0;
}
W32_ES_API int w32_AssocIsDangerous(const unsigned short* assoc) {
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), assoc);
    return assoc && w32_es_assoc_is_dangerous(narrow);
}
W32_ES_API w32_hresult w32_AssocGetPerceivedType(
    const unsigned short* ext, int* perceived, w32_u32* flags,
    unsigned short** type_name) {
    if (!ext || !perceived) return W32_E_POINTER;
    char narrow[64];
    w32_es_narrow(narrow, sizeof(narrow), ext);
    const char* name = (const char*)0;
    *perceived = w32_es_perceived_type(narrow, &name);
    if (flags) *flags = name ? 1 : 0; // PERCEIVEDFLAG_SOFTCODED
    if (type_name) {
        *type_name = name ? w32_es_dup_wide(name) : (unsigned short*)0;
        if (name && !*type_name) return W32_E_OUTOFMEMORY;
    }
    return name ? W32_S_OK : W32_E_FAIL;
}
// Association queries read HKCR\<ext> from the in-memory
// registry. Nothing is seeded, so an unregistered extension
// honestly reports ERROR_NO_ASSOCIATION (1155).
W32_ES_HELPER w32_hresult w32_es_assoc_query_string(
    w32_u32 flags, int query, const char* assoc, const char* extra,
    char* out, w32_u32* cap) {
    (void)flags;
    if (!assoc || !cap) return W32_E_POINTER;
    char ext[64];
    const char* at = w32_PathFindExtensionA(assoc);
    w32_copy_str(ext, sizeof(ext), at && at[0] == '.' ? at : assoc);
    if (ext[0] != '.') {
        char dotted[64];
        w32_copy_str(dotted, sizeof(dotted), ".");
        w32_shell_cat(dotted, sizeof(dotted), ext);
        w32_copy_str(ext, sizeof(ext), dotted);
    }
    unsigned short ext_w[64];
    w32_copy_to_wstr(ext_w, 64, ext);
    void* key = (void*)0;
    if (w32_RegOpenKeyExW(W32_HKEY_CLASSES_ROOT, ext_w, 0, 0, &key) != 0)
        return W32_ES_HR_WIN32(1155);
    // ProgID is the default value of the extension key.
    unsigned short progid[128];
    w32_u32 type = 0, size = sizeof(progid);
    progid[0] = 0;
    w32_RegQueryValueExW(key, (unsigned short*)0, (w32_u32*)0, &type,
                         (unsigned char*)progid, &size);
    char value[512];
    value[0] = '\0';
    if (query == 1 || query == 2) { // COMMAND / EXECUTABLE
        const char* verb = extra && extra[0] ? extra : "open";
        char subkey[256];
        w32_copy_str(subkey, sizeof(subkey), ext);
        w32_shell_cat(subkey, sizeof(subkey), "\\shell\\");
        w32_shell_cat(subkey, sizeof(subkey), verb);
        w32_shell_cat(subkey, sizeof(subkey), "\\command");
        unsigned short subkey_w[256], command[512];
        w32_copy_to_wstr(subkey_w, 256, subkey);
        void* command_key = (void*)0;
        if (w32_RegOpenKeyExW(W32_HKEY_CLASSES_ROOT, subkey_w, 0, 0,
                              &command_key) != 0)
            return W32_ES_HR_WIN32(1155);
        size = sizeof(command);
        if (w32_RegQueryValueExW(command_key, (unsigned short*)0,
                                 (w32_u32*)0, &type,
                                 (unsigned char*)command, &size) != 0)
            return W32_ES_HR_WIN32(1155);
        w32_es_narrow(value, sizeof(value), command);
        if (query == 2) { // executable part only
            char app[512];
            unsigned short* app_w = (unsigned short*)0;
            unsigned short command_w[512];
            w32_copy_to_wstr(command_w, 512, value);
            if (w32_SHEvaluateSystemCommandTemplate(
                    command_w, &app_w, (unsigned short**)0,
                    (unsigned short**)0) >= 0 &&
                app_w) {
                w32_es_narrow(app, sizeof(app), app_w);
                w32_copy_str(value, sizeof(value), app);
            }
        }
    } else if (query == 3) { // FRIENDLYDOCNAME: ProgID default value
        if (!progid[0]) return W32_ES_HR_WIN32(1155);
        void* progid_key = (void*)0;
        if (w32_RegOpenKeyExW(W32_HKEY_CLASSES_ROOT, progid, 0, 0,
                              &progid_key) != 0)
            return W32_ES_HR_WIN32(1155);
        unsigned short friendly[256];
        size = sizeof(friendly);
        if (w32_RegQueryValueExW(progid_key, (unsigned short*)0,
                                 (w32_u32*)0, &type,
                                 (unsigned char*)friendly, &size) != 0)
            return W32_ES_HR_WIN32(1155);
        w32_es_narrow(value, sizeof(value), friendly);
    } else {
        return W32_E_NOTIMPL;
    }
    w32_u32 needed = (w32_u32)w32_strlen(value) + 1;
    if (!out || *cap < needed) {
        *cap = needed;
        return W32_ES_HR_WIN32(122);
    }
    w32_copy_str(out, (int)*cap, value);
    *cap = needed;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_AssocQueryStringA(w32_u32 flags, int query,
                                             const char* assoc,
                                             const char* extra, char* out,
                                             w32_u32* cap) {
    return w32_es_assoc_query_string(flags, query, assoc, extra, out, cap);
}
W32_ES_API w32_hresult w32_AssocQueryStringW(
    w32_u32 flags, int query, const unsigned short* assoc,
    const unsigned short* extra, unsigned short* out, w32_u32* cap) {
    char narrow_assoc[260], narrow_extra[64], value[512];
    w32_es_narrow(narrow_assoc, sizeof(narrow_assoc), assoc);
    w32_es_narrow(narrow_extra, sizeof(narrow_extra), extra);
    w32_u32 narrow_cap = sizeof(value);
    w32_hresult hr = assoc
                         ? w32_es_assoc_query_string(
                               flags, query, narrow_assoc,
                               extra ? narrow_extra : (const char*)0,
                               value, &narrow_cap)
                         : W32_E_POINTER;
    if (hr < 0) {
        if (cap) *cap = narrow_cap;
        return hr;
    }
    if (!out || !cap || *cap < narrow_cap) {
        if (cap) *cap = narrow_cap;
        return W32_ES_HR_WIN32(122);
    }
    w32_copy_to_wstr(out, (int)*cap, value);
    *cap = narrow_cap;
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_AssocQueryKeyW(w32_u32 flags, int query,
                                          const unsigned short* assoc,
                                          const unsigned short* extra,
                                          void** key_out) {
    (void)flags;
    (void)extra;
    if (!assoc || !key_out) return W32_E_POINTER;
    *key_out = (void*)0;
    if (query != 1 && query != 2) return W32_E_NOTIMPL;
    // ASSOCKEY_SHELLEXECCLASS 1 / APP 2: the extension key here.
    char narrow[260];
    w32_es_narrow(narrow, sizeof(narrow), assoc);
    const char* at = w32_PathFindExtensionA(narrow);
    unsigned short ext_w[64];
    w32_copy_to_wstr(ext_w, 64, at && at[0] == '.' ? at : narrow);
    if (w32_RegOpenKeyExW(W32_HKEY_CLASSES_ROOT, ext_w, 0, 0, key_out) !=
        0)
        return W32_ES_HR_WIN32(1155);
    return W32_S_OK;
}
W32_ES_API w32_hresult w32_AssocQueryKeyA(w32_u32 flags, int query,
                                          const char* assoc,
                                          const char* extra, void** key_out) {
    unsigned short assoc_w[260], extra_w[64];
    if (assoc) w32_copy_to_wstr(assoc_w, 260, assoc);
    if (extra) w32_copy_to_wstr(extra_w, 64, extra);
    return w32_AssocQueryKeyW(flags, query,
                              assoc ? assoc_w : (unsigned short*)0,
                              extra ? extra_w : (unsigned short*)0,
                              key_out);
}

// ---- shlwapi: shared memory (single process) ---------------------------
#define W32_ES_SHARED_MAX 16
struct W32EsShared {
    int used;
    int locks;
    w32_u32 size;
    unsigned char* data;
};
static struct W32EsShared w32_es_shared[W32_ES_SHARED_MAX]
    __attribute__((used));
W32_ES_API void* w32_SHAllocShared(const void* data, w32_u32 size,
                                   w32_u32 process_id) {
    (void)process_id; // one process: sharing is with itself
    for (int i = 0; i < W32_ES_SHARED_MAX; ++i) {
        if (w32_es_shared[i].used) continue;
        struct W32EsShared* shared = &w32_es_shared[i];
        shared->data = (unsigned char*)w32_alloc(size ? (int)size : 1, 1);
        if (!shared->data) return (void*)0;
        if (data && size) w32_es_copy(shared->data, data, (int)size);
        shared->used = 1;
        shared->locks = 0;
        shared->size = size;
        return (void*)(unsigned long)(0x5300 + i);
    }
    w32_last_error = 8;
    return (void*)0;
}
W32_ES_HELPER struct W32EsShared* w32_es_shared_of(void* handle) {
    unsigned long value = (unsigned long)handle;
    if (value < 0x5300 || value >= 0x5300 + W32_ES_SHARED_MAX)
        return (struct W32EsShared*)0;
    struct W32EsShared* shared = &w32_es_shared[value - 0x5300];
    return shared->used ? shared : (struct W32EsShared*)0;
}
W32_ES_API void* w32_SHLockShared(void* handle, w32_u32 process_id) {
    (void)process_id;
    struct W32EsShared* shared = w32_es_shared_of(handle);
    if (!shared) {
        w32_last_error = 6;
        return (void*)0;
    }
    ++shared->locks;
    return shared->data;
}
W32_ES_API int w32_SHUnlockShared(void* data) {
    for (int i = 0; i < W32_ES_SHARED_MAX; ++i) {
        if (w32_es_shared[i].used && w32_es_shared[i].data == data) {
            if (w32_es_shared[i].locks > 0) --w32_es_shared[i].locks;
            return 1;
        }
    }
    w32_last_error = 6;
    return 0;
}
W32_ES_API int w32_SHFreeShared(void* handle, w32_u32 process_id) {
    (void)process_id;
    struct W32EsShared* shared = w32_es_shared_of(handle);
    if (!shared) {
        w32_last_error = 6;
        return 0;
    }
    shared->used = 0;
    shared->data = (unsigned char*)0;
    return 1;
}

// ---- reset -------------------------------------------------------------
static __attribute__((used)) void w32_explorer_shell_reset(void) {
    for (int i = 0; i < W32_ES_ICON_CACHE_MAX; ++i)
        w32_es_icon_cache[i].used = 0;
    w32_es_icon_next = 256;
    w32_es_dup_icon_next = 0x8000;
    for (int i = 0; i < W32_ES_LOCALIZED_MAX; ++i)
        w32_es_localized[i].used = 0;
    for (int i = 0; i < W32_ES_SERVICE_MAX; ++i)
        w32_es_services[i].used = 0;
    w32_es_app_id[0] = '\0';
    w32_es_recycle_size = 0;
    w32_es_recycle_items = 0;
    for (int i = 0; i < W32_ES_CHANGE_MAX; ++i)
        w32_es_change_regs[i].used = 0;
    w32_es_change_next_id = 1;
    w32_es_notify_thread_enabled = 1;
    w32_es_notify_suspended = 0;
    w32_es_dpi_awareness = -1;
    for (int i = 0; i < W32_ES_SCALE_EVENT_MAX; ++i)
        w32_es_scale_events[i] = (void*)0;
    w32_es_thread_ref = (void*)0;
    for (int i = 0; i < W32_ES_SHARED_MAX; ++i)
        w32_es_shared[i].used = 0;
    for (int i = 0; i < W32_MAX_WINDOWS; ++i)
        w32_es_window_stores[i] = (struct W32EsPropertyStore*)0;
}

// ---- registration ------------------------------------------------------
// Include after win32_notepad.h, before win32_symbols.h, and call
// w32_explorer_shell_reset() from w32_reset_runtime(). Register
// every W32_ES_API function above under its export name (the
// w32_ prefix stripped), with these DLL assignments:
//   shell32: Shell_GetCachedImageIndexW/A, SHGetStockIconInfo,
//     Shell_GetImageList, SHGetImageList, SHSetLocalizedName,
//     SHGetLocalizedName, SHQueryUserNotificationState,
//     Shell_NotifyIconGetRect, SHEvaluateSystemCommandTemplate,
//     SHEnableServiceObject, Set/GetCurrentProcessExplicitAppUserModelID,
//     SHUpdateRecycleBinIcon, SHQueryRecycleBinW/A,
//     SHEmptyRecycleBinW/A, SHChangeNotifyRegister/Deregister,
//     SHChangeNotifyRegisterThread, SHChangeNotifySuspendResume,
//     SHBindToParent, SHBindToFolderIDListParent,
//     SHGetDataFromIDListW, SHPathPrepareForWriteW/A,
//     SHCreateDirectoryExA, SHGetDiskFreeSpaceExW/A,
//     ExtractIconW/A, SHDefExtractIconW/A,
//     SHCreateItemInKnownFolder, SHCreateItemFromIDList,
//     SHCreateItemWithParent, SHCreateShellItem,
//     SHGetIDListFromObject, SHGetPropertyStoreForWindow,
//     SHGetPropertyStoreFromIDList, SHGetPropertyStoreFromParsingName.
//     Repoint SHCreateItemFromParsingName to
//     w32_SHCreateItemFromParsingNameReal (the win32_notepad.h
//     singleton has null vtable slots).
//   user32: DuplicateIcon (it is a user32 export, not shell32).
//   shcore: SetProcessDpiAwareness, GetProcessDpiAwareness,
//     GetScaleFactorForMonitor, GetScaleFactorForDevice,
//     GetDpiForShellUIComponent, RegisterScaleChangeEvent,
//     RevokeScaleChangeEvent, SHCreateStreamOnFileEx,
//     CreateRandomAccessStreamOnFile,
//     CreateStreamOverRandomAccessStream,
//     CreateRandomAccessStreamOverStream.
//   shlwapi: every Path*/Str*/Url*/Assoc*/SHReg*/SHGetValue*/
//     SHSetValue*/SHDelete*/SHEnum*/SHQueryInfoKeyW/
//     SHCreateStreamOnFileW/A, SHCreateMemStream, IStream_*,
//     SHCreateThread, SHCreateThreadRef, SHSetThreadRef,
//     SHGetThreadRef, SHReleaseThreadRef, SHAllocShared,
//     SHLockShared, SHUnlockShared, SHFreeShared, SHAnsiToUnicode,
//     SHUnicodeToAnsi, SHAnsiToAnsi, SHUnicodeToUnicode,
//     SHStrDupA, SHLoadIndirectString. Register PathIsURLW to
//     w32_PathIsURLWReal and UrlUnescapeW to
//     w32_UrlUnescapeWReal (win32_explorer_kernel2.h already
//     defines the plain names). Repoint PathMatchSpecW to
//     w32_PathMatchSpecWReal (the win32_shell.h stub fails).
//   ole32: CreateStreamOnHGlobal, GetHGlobalFromStream.
//   oleaut32 (name and ordinal): #2 SysAllocString,
//     #3 SysReAllocString, #4 SysAllocStringLen,
//     #5 SysReAllocStringLen, #6 SysFreeString, #7 SysStringLen,
//     #8 VariantInit, #9 VariantClear, #10 VariantCopy,
//     #11 VariantCopyInd, #12 VariantChangeType,
//     #13 VariantTimeToDosDateTime, #14 DosDateTimeToVariantTime,
//     #15 SafeArrayCreate, #16 SafeArrayDestroy,
//     #17 SafeArrayGetDim, #18 SafeArrayGetElemsize,
//     #19 SafeArrayGetUBound, #20 SafeArrayGetLBound,
//     #21 SafeArrayLock, #22 SafeArrayUnlock,
//     #23 SafeArrayAccessData, #24 SafeArrayUnaccessData,
//     #25 SafeArrayGetElement, #26 SafeArrayPutElement,
//     #27 SafeArrayCopy, #147 VariantChangeTypeEx; by name only:
//     SysStringByteLen, SysAllocStringByteLen,
//     SafeArrayCreateVector.
//   propsys: PSCreateMemoryPropertyStore,
//     PSGetNameFromPropertyKey, PSGetPropertyKeyFromName,
//     PSStringFromPropertyKey, PSPropertyKeyFromString,
//     PSGetPropertyDescription, PSGetPropertyDescriptionByName,
//     PSEnumeratePropertyDescriptions, PSRegisterPropertySchema,
//     PSUnregisterPropertySchema, PSRefreshPropertySchema,
//     PropVariantToStringAlloc, PropVariantToStringWithDefault,
//     PropVariantToString, PropVariantToInt32/UInt32/Int64/UInt64,
//     PropVariantToBoolean, PropVariantToDouble,
//     PropVariantToFileTime, InitPropVariantFromString/Int32/
//     UInt32/Int64/UInt64/Boolean/Double/FileTime,
//     PropVariantCompare, PSFormatForDisplay,
//     PSFormatPropertyValue. Repoint
//     PSGetPropertyDescriptionListFromString to
//     w32_PSGetPropertyDescriptionListFromStringReal and
//     PropVariantToStringVectorAlloc to
//     w32_PropVariantToStringVectorAllocReal (win32_notepad.h
//     stubs). PropVariantClear already exists in win32_notepad.h.
//   api-ms-win-* aliases of the same pointers, as imports demand:
//     api-ms-win-shell-shellcom-l1-1-0 (SHCreateItem*,
//     SHGetPropertyStore*, SHBindToParent, SHGetIDListFromObject),
//     api-ms-win-shcore-scaling-l1-1-0 / -l1-1-1 (scaling set),
//     api-ms-win-shcore-stream-l1-1-0 (stream set),
//     api-ms-win-shcore-registry-l1-1-0 (SHReg* set),
//     api-ms-win-shcore-thread-l1-1-0 (SHCreateThread* set).
//     No api-ms-win-shcore-taskpool entry points are provided:
//     their signatures were not certain enough to implement.

// Local console session: not remoteable. Signature per ReactOS
// winsta: BOOL (HANDLE server, ULONG session, PBOOL remoteable).
static W32_API int w32_WinStationIsSessionRemoteable(void* server,
                                                     w32_u32 session,
                                                     int* remoteable) {
    (void)server; (void)session;
    if (!remoteable) return 0;
    *remoteable = 0;
    return 1;
}
static W32_API int w32_WinStationDisconnect(void* server,
                                            w32_u32 session, int wait) {
    (void)server; (void)session; (void)wait;
    return 0; // no remote session to disconnect
}
// shcore ordinal 190: name not in public export lists. Call sites in
// the shell pass a GUID pointer and test the BOOL result, consistent
// with a feature-enabled query; reporting disabled is the honest
// state for features this runtime does not stage.
static W32_API int w32_shcore_ordinal_190(const void* feature_id) {
    (void)feature_id;
    return 0;
}
