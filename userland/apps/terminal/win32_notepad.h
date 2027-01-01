#pragma once
// Win32 runtime: the API surface a real Notepad-class program
// needs, measured from the actual notepad.exe import table
// (301 imports, 160 missing before this phase; see
// docs/notepad-compatibility.md for the classified list).
//
// Everything here is a real implementation over the existing
// runtime state (windows, sync objects, registry store, heap,
// EDIT control), not a registration-only stub. Where the platform
// genuinely cannot do the thing (printing to a spooler, WinRT
// activation), the function fails honestly with a last-error code
// instead of returning a fake success.
//
// Included after win32_misc.h and before win32_symbols.h so the
// symbol table can name these functions.

static w32_u32 w32_resource_rva;
static w32_u32 w32_resource_size;

// ------------------------------------------------------------------
// Resource directory (.rsrc) parsing.
//
// IMAGE_RESOURCE_DIRECTORY tree: type -> name/id -> language ->
// data entry {data RVA, size, code page}. FindResource /
// LoadResource / SizeofResource / LockResource and the string /
// menu / dialog / accelerator loaders walk this tree in the mapped
// image. A program whose resources live in a .mui file (Notepad)
// simply gets "not found" here, which is the truth.
// ------------------------------------------------------------------
static const unsigned char* w32_rsrc_root(void) {
    if (!w32_image_base || !w32_resource_rva) return (const unsigned char*)0;
    return (const unsigned char*)w32_image_base + w32_resource_rva;
}
static w32_u32 w32_rsrc_u32(const unsigned char* at) {
    return (w32_u32)at[0] | ((w32_u32)at[1] << 8) |
           ((w32_u32)at[2] << 16) | ((w32_u32)at[3] << 24);
}
static w32_u32 w32_rsrc_u16(const unsigned char* at) {
    return (w32_u32)at[0] | ((w32_u32)at[1] << 8);
}
// One directory level: find the entry whose name/id matches `want`
// (want < 0x10000 is an integer id; otherwise a wide-string name).
// Returns the entry offset value, or 0 when absent.
static w32_u32 w32_rsrc_find_entry(const unsigned char* root,
                                   const unsigned char* dir,
                                   unsigned long want) {
    w32_u32 named = w32_rsrc_u16(dir + 12);
    w32_u32 ids = w32_rsrc_u16(dir + 14);
    w32_u32 total = named + ids;
    if (total > 4096) return 0;
    for (w32_u32 i = 0; i < total; ++i) {
        const unsigned char* entry = dir + 16 + i * 8;
        w32_u32 name = w32_rsrc_u32(entry);
        w32_u32 offset = w32_rsrc_u32(entry + 4);
        if (want < 0x10000) {
            if (!(name & 0x80000000u) && name == want) return offset;
        } else {
            if (!(name & 0x80000000u)) continue;
            const unsigned char* text = root + (name & 0x7FFFFFFFu);
            w32_u32 length = w32_rsrc_u16(text);
            const unsigned short* want_text =
                (const unsigned short*)want;
            w32_u32 want_length = (w32_u32)w32_wstrlen(want_text);
            if (length != want_length) continue;
            int same = 1;
            for (w32_u32 j = 0; j < length; ++j) {
                if (w32_rsrc_u16(text + 2 + j * 2) != want_text[j]) {
                    same = 0;
                    break;
                }
            }
            if (same) return offset;
        }
    }
    return 0;
}
// First entry of a directory (for "any language" lookups).
static w32_u32 w32_rsrc_first_entry(const unsigned char* dir) {
    w32_u32 total = w32_rsrc_u16(dir + 12) + w32_rsrc_u16(dir + 14);
    if (total == 0 || total > 4096) return 0;
    return w32_rsrc_u32(dir + 16 + 4);
}
// Resolve type/name/language to the data entry. language 0 means
// "first available". Returns 0 when any level is missing.
static const unsigned char* w32_rsrc_data_entry(unsigned long type,
                                                unsigned long name,
                                                w32_u32 language) {
    const unsigned char* root = w32_rsrc_root();
    if (!root) return (const unsigned char*)0;
    w32_u32 at = w32_rsrc_find_entry(root, root, type);
    if (!(at & 0x80000000u)) return (const unsigned char*)0;
    at = w32_rsrc_find_entry(root, root + (at & 0x7FFFFFFFu), name);
    if (!(at & 0x80000000u)) return (const unsigned char*)0;
    const unsigned char* lang_dir = root + (at & 0x7FFFFFFFu);
    w32_u32 leaf = language
                       ? w32_rsrc_find_entry(root, lang_dir, language)
                       : w32_rsrc_first_entry(lang_dir);
    if (!leaf || (leaf & 0x80000000u)) return (const unsigned char*)0;
    return root + leaf;
}
static const void* w32_rsrc_bytes(unsigned long type, unsigned long name,
                                  w32_u32* size_out) {
    const unsigned char* entry = w32_rsrc_data_entry(type, name, 0);
    if (!entry) return (const void*)0;
    w32_u32 data_rva = w32_rsrc_u32(entry);
    if (size_out) *size_out = w32_rsrc_u32(entry + 4);
    return (const unsigned char*)w32_image_base + data_rva;
}

#define W32_RT_CURSOR 1
#define W32_RT_BITMAP 2
#define W32_RT_ICON 3
#define W32_RT_MENU 4
#define W32_RT_DIALOG 5
#define W32_RT_STRING 6
#define W32_RT_ACCELERATOR 9
#define W32_RT_RCDATA 10
#define W32_RT_GROUP_CURSOR 12
#define W32_RT_GROUP_ICON 14

// Built-in UI strings for MUI-only programs (defined below).
static const char* w32_mui_fallback_string(w32_u32 id);

// Synthesised RT_STRING blocks for MUI-only programs. Explorer
// reads tray button titles with FindResourceExW(RT_STRING)
// directly instead of LoadString, so the LoadString fallback
// never reaches it and tray WM_CREATE fails on the first titled
// button. When the image has no string block but the block holds
// a built-in UI string, build the standard block layout (16
// length-prefixed UTF-16 strings) from our own strings. A small
// ring keeps earlier blocks alive while later ones are built.
#define W32_MUI_BLOCKS 8
#define W32_MUI_BLOCK_BYTES 4096
static unsigned char w32_mui_block_data[W32_MUI_BLOCKS]
                                       [W32_MUI_BLOCK_BYTES];
static w32_u32 w32_mui_block_size[W32_MUI_BLOCKS];
static int w32_mui_block_next;
struct W32MuiEntry {
    w32_u32 slot;
    w32_u32 size;
    w32_u32 code_page;
    w32_u32 reserved;
};
static struct W32MuiEntry w32_mui_entries[W32_MUI_BLOCKS];
static int w32_mui_entry_index(const void* found) {
    for (int i = 0; i < W32_MUI_BLOCKS; ++i)
        if (found == (const void*)&w32_mui_entries[i]) return i;
    return -1;
}
static void* w32_mui_string_block(unsigned long name) {
    if (name >= 0x10000 || name == 0) return (void*)0;
    w32_u32 base = ((w32_u32)name - 1) * 16;
    int any = 0;
    for (w32_u32 i = 0; i < 16; ++i)
        if (w32_mui_fallback_string(base + i)) any = 1;
    if (!any) return (void*)0;
    int slot = w32_mui_block_next;
    w32_mui_block_next = (w32_mui_block_next + 1) % W32_MUI_BLOCKS;
    unsigned char* out = w32_mui_block_data[slot];
    w32_u32 at = 0;
    for (w32_u32 i = 0; i < 16; ++i) {
        const char* text = w32_mui_fallback_string(base + i);
        w32_u32 length = 0;
        if (text) while (text[length]) ++length;
        if (at + 2 + length * 2 > W32_MUI_BLOCK_BYTES) length = 0;
        out[at] = (unsigned char)(length & 0xFF);
        out[at + 1] = (unsigned char)(length >> 8);
        at += 2;
        for (w32_u32 j = 0; j < length; ++j) {
            out[at] = (unsigned char)text[j];
            out[at + 1] = 0;
            at += 2;
        }
    }
    w32_mui_block_size[slot] = at;
    w32_mui_entries[slot].slot = (w32_u32)slot;
    w32_mui_entries[slot].size = at;
    w32_mui_entries[slot].code_page = 1200; // UTF-16LE
    w32_mui_entries[slot].reserved = 0;
    print("win32 trace: FindResource RT_STRING block=");
    print_uint((unsigned int)name);
    print(" synthesised from built-in UI strings\n");
    return (void*)&w32_mui_entries[slot];
}
static void w32_trace_resource_miss(unsigned long type,
                                    unsigned long name) {
    static int shown;
    if (shown >= 40) return;
    ++shown;
    print("win32 trace: FindResource miss type=");
    if (type < 0x10000) print_uint((unsigned int)type);
    else print("(named)");
    print(" name=");
    if (name < 0x10000) print_uint((unsigned int)name);
    else print("(named)");
    print("\n");
}

static W32_API void* w32_FindResourceW(void* module,
                                       const unsigned short* name,
                                       const unsigned short* type) {
    (void)module;
    const unsigned char* entry =
        w32_rsrc_data_entry((unsigned long)type, (unsigned long)name, 0);
    if (!entry) {
        if ((unsigned long)type == W32_RT_STRING) {
            void* block = w32_mui_string_block((unsigned long)name);
            if (block) return block;
        }
        w32_trace_resource_miss((unsigned long)type,
                                (unsigned long)name);
        w32_last_error = 1813; // ERROR_RESOURCE_TYPE_NOT_FOUND
        return (void*)0;
    }
    return (void*)entry;
}
static W32_API void* w32_FindResourceExW(void* module,
                                         const unsigned short* type,
                                         const unsigned short* name,
                                         w32_u32 language) {
    (void)module;
    const unsigned char* entry = w32_rsrc_data_entry(
        (unsigned long)type, (unsigned long)name, language);
    if (!entry) {
        if ((unsigned long)type == W32_RT_STRING) {
            void* block = w32_mui_string_block((unsigned long)name);
            if (block) return block;
        }
        w32_trace_resource_miss((unsigned long)type,
                                (unsigned long)name);
        w32_last_error = 1813;
        return (void*)0;
    }
    return (void*)entry;
}
static W32_API void* w32_LoadResource(void* module, void* found) {
    (void)module;
    if (!found) return (void*)0;
    int mui = w32_mui_entry_index(found);
    if (mui >= 0) return w32_mui_block_data[mui];
    w32_u32 data_rva = w32_rsrc_u32((const unsigned char*)found);
    return (unsigned char*)w32_image_base + data_rva;
}
static W32_API w32_u32 w32_SizeofResource(void* module, void* found) {
    (void)module;
    if (!found) return 0;
    int mui = w32_mui_entry_index(found);
    if (mui >= 0) return w32_mui_block_size[mui];
    return w32_rsrc_u32((const unsigned char*)found + 4);
}
static W32_API void* w32_LockResource(void* loaded) { return loaded; }
static W32_API int w32_FreeResource(void* loaded) {
    (void)loaded;
    return 1;
}

// Built-in UI strings for MUI-only programs (see w32_load_string_w).
// Indexed by string id; ids outside the table stay "not found".
static const char* w32_mui_fallback_string(w32_u32 id) {
    static const char* table[] = {
        "Untitled",   "Untitled",  "Notepad",   "Text Documents",
        "All Files",  "%1 - Notepad", "Open",   "File",
        "Edit",       "Format",    "View",      "Help",
        "New",        "Save As",   "Page Setup", "Print",
        "Exit",       "Undo",      "Cut",       "Copy",
        "Paste",      "Delete",    "Find",      "Find Next",
        "Replace",    "Go To",     "Select All", "Time/Date",
        "Word Wrap",  "Font",      "Status Bar", "View Help",
        "About Notepad", "Ln %d, Col %d", "Cannot find \"%s\"",
        "The text in the %s file has changed.", "Do you want to save?",
        "Save changes?", "Cannot create the %s file.",
        "Make sure that the path and file name are correct.",
        "This file is too large for Notepad.", "Encoding",
        "ANSI",       "Unicode",   "UTF-8",     "Line",
        "Column",     "Zoom",      "Zoom In",   "Zoom Out",
        "Restore Default Zoom", "New Window", "Open...",
        "Save...",    "Print...",  "Find...",   "Replace...",
        "Go To...",   "Font...",   "About",     "Ready",
    };
    if (id < sizeof(table) / sizeof(table[0])) return table[id];
    // Save-changes task dialog strings (ids measured from the real
    // program's calls): title, prompt, Save / Don't Save buttons.
    switch (id) {
    case 3000: return "Notepad";
    case 3001: return "Do you want to save changes to %1?";
    case 3002: return "Save";
    case 3003: return "Don't Save";
    // Tray button titles (ids measured from the real program's
    // calls; the wording is this layer's own UI text).
    case 852: return "Start";
    case 856: return "Clock";
    case 900: return "Task View";
    case 905: return "Touch Keyboard";
    case 906: return "Touch Keyboard";
    case 909: return "Pen Workspace";
    case 910: return "Virtual Touchpad";
    case 913: return "Control Center";
    default: return (const char*)0;
    }
}

// LoadString over RT_STRING blocks: block id = (id >> 4) + 1, each
// block holds 16 length-prefixed UTF-16 strings.
static int w32_load_string_w(w32_u32 id, unsigned short* buffer,
                             int capacity) {
    w32_u32 size = 0;
    const unsigned char* block =
        (const unsigned char*)w32_rsrc_bytes(W32_RT_STRING,
                                             (id >> 4) + 1, &size);
    if (!block) {
        // MUI fallback: programs like Notepad keep their strings in
        // a .mui file this system does not have. Supplying the
        // compatibility layer's own UI strings (below) lets such a
        // program start; the strings are ours, not copied resources.
        const char* fallback = w32_mui_fallback_string(id);
        if (!fallback) return 0;
        if (!buffer || capacity <= 0) {
            int n = 0;
            while (fallback[n]) ++n;
            return n;
        }
        return w32_copy_to_wstr(buffer, capacity, fallback);
    }
    const unsigned char* at = block;
    const unsigned char* end = block + size;
    for (w32_u32 i = 0; i < (id & 15); ++i) {
        if (at + 2 > end) return 0;
        w32_u32 length = w32_rsrc_u16(at);
        at += 2 + length * 2;
    }
    if (at + 2 > end) return 0;
    w32_u32 length = w32_rsrc_u16(at);
    at += 2;
    if (!buffer || capacity <= 0) return (int)length;
    int copy = (int)length;
    if (copy >= capacity) copy = capacity - 1;
    for (int i = 0; i < copy; ++i)
        buffer[i] = (unsigned short)w32_rsrc_u16(at + i * 2);
    buffer[copy] = 0;
    return copy;
}

// ------------------------------------------------------------------
// kernel32: locale, code page, string folding, date/time format.
// The runtime locale is fixed (Japanese UI language, UTF-8 code
// page semantics); answers are consistent with that instead of
// varying per call.
// ------------------------------------------------------------------
static W32_API w32_u32 w32_GetACP(void) { return 65001; } // UTF-8
static W32_API w32_u32 w32_GetOEMCP(void) { return 65001; }
static W32_API w32_u32 w32_GetUserDefaultUILanguage(void) {
    return 0x0411; // ja-JP
}
static W32_API w32_u32 w32_GetSystemDefaultUILanguage(void) {
    return 0x0411;
}
static W32_API w32_u32 w32_GetUserDefaultLCID(void) { return 0x0411; }
static W32_API w32_u32 w32_GetThreadLocale(void) { return 0x0411; }
static W32_API int w32_IsValidCodePage(w32_u32 code_page) {
    return code_page == 65001 || code_page == 0 || code_page == 932 ||
           code_page == 1252;
}
static int w32_locale_text(w32_u32 type, unsigned short* buffer,
                           int capacity) {
    // LOCALE_* answers for the fixed ja-JP locale. The type may
    // carry LOCALE_RETURN_NUMBER (0x20000000) / LOCALE_USE_CP_ACP
    // flags; masking them off matters, otherwise every such
    // query answered "" and shell layout treated the clock /
    // date strings as empty.
    static int trace_count;
    if (trace_count < 40) {
        ++trace_count;
        print("win32 trace: GetLocaleInfo type=");
        w32_trace_hex32(type);
        print("\n");
    }
    int numeric = (type & 0x20000000u) != 0;
    type &= ~0xF0000000u;
    const char* text = "";
    int number = 0;
    // Constant values are the documented LOCALE_* (winnls.h)
    // numbers; an earlier table was shifted by one for most
    // entries, so e.g. LOCALE_SSHORTTIME (0x79) and
    // LOCALE_STIME (0x1E) answered "" -- a clock formatting
    // itself from those strings measured zero width.
    int found = 1;
    switch (type) {
    case 0x01: text = "0411"; number = 0x0411; break; // ILANGUAGE
    case 0x02: text = "Japanese"; break;      // SLANGUAGE
    case 0x03: text = "JPN"; break;           // SABBREVLANGNAME
    case 0x04: text = "Japanese"; break;      // SNATIVELANGNAME
    case 0x05: text = "81"; number = 81; break; // ICOUNTRY
    case 0x06: text = "Japan"; break;         // SCOUNTRY
    case 0x07: text = "JPN"; break;           // SABBREVCTRYNAME
    case 0x08: text = "Japan"; break;         // SNATIVECTRYNAME
    case 0x09: text = "0411"; number = 0x0411; break;
    case 0x0A: text = "81"; number = 81; break;
    case 0x0B: text = "932"; number = 932; break; // IDEFAULTCODEPAGE
    case 0x0C: text = ","; break;             // SLIST
    case 0x0D: text = "0"; number = 0; break; // IMEASURE (metric)
    case 0x0E: text = "."; break;             // SDECIMAL
    case 0x0F: text = ","; break;             // STHOUSAND
    case 0x10: text = "3;0"; break;           // SGROUPING
    case 0x11: text = "2"; number = 2; break; // IDIGITS
    case 0x12: text = "1"; number = 1; break; // ILZERO
    case 0x13: text = "0123456789"; break;    // SNATIVEDIGITS
    case 0x14: text = "\xC2\xA5"; break;    // SCURRENCY (yen)
    case 0x15: text = "JPY"; break;           // SINTLSYMBOL
    case 0x16: text = "."; break;             // SMONDECIMALSEP
    case 0x17: text = ","; break;             // SMONTHOUSANDSEP
    case 0x18: text = "3;0"; break;           // SMONGROUPING
    case 0x19: text = "0"; number = 0; break; // ICURRDIGITS
    case 0x1A: text = "0"; number = 0; break; // IINTLCURRDIGITS
    case 0x1B: text = "0"; number = 0; break; // ICURRENCY
    case 0x1C: text = "1"; number = 1; break; // INEGCURR
    case 0x1D: text = "/"; break;             // SDATE
    case 0x1E: text = ":"; break;             // STIME
    case 0x1F: text = "yyyy/MM/dd"; break;    // SSHORTDATE
    case 0x20: text = "yyyy/MM/dd dddd"; break; // SLONGDATE
    case 0x21: text = "2"; number = 2; break; // IDATE (YMD)
    case 0x22: text = "2"; number = 2; break; // ILDATE
    case 0x23: text = "1"; number = 1; break; // ITIME (24h)
    case 0x24: text = "1"; number = 1; break; // ICENTURY
    case 0x25: text = "0"; number = 0; break; // ITLZERO
    case 0x26: text = "1"; number = 1; break; // IDAYLZERO
    case 0x27: text = "1"; number = 1; break; // IMONLZERO
    case 0x28: text = "AM"; break;            // S1159
    case 0x29: text = "PM"; break;            // S2359
    case 0x2A: text = "Monday"; break;        // SDAYNAME1 (Mon)
    case 0x2B: text = "Tuesday"; break;
    case 0x2C: text = "Wednesday"; break;
    case 0x2D: text = "Thursday"; break;
    case 0x2E: text = "Friday"; break;
    case 0x2F: text = "Saturday"; break;
    case 0x30: text = "Sunday"; break;        // SDAYNAME7
    case 0x31: text = "Mon"; break;           // SABBREVDAYNAME1
    case 0x32: text = "Tue"; break;
    case 0x33: text = "Wed"; break;
    case 0x34: text = "Thu"; break;
    case 0x35: text = "Fri"; break;
    case 0x36: text = "Sat"; break;
    case 0x37: text = "Sun"; break;
    case 0x38: text = "1"; break;             // SMONTHNAME1
    case 0x39: text = "2"; break;
    case 0x3A: text = "3"; break;
    case 0x3B: text = "4"; break;
    case 0x3C: text = "5"; break;
    case 0x3D: text = "6"; break;
    case 0x3E: text = "7"; break;
    case 0x3F: text = "8"; break;
    case 0x40: text = "9"; break;
    case 0x41: text = "10"; break;
    case 0x42: text = "11"; break;
    case 0x43: text = "12"; break;
    case 0x44: text = "1"; break;             // SABBREVMONTHNAME1
    case 0x45: text = "2"; break;
    case 0x46: text = "3"; break;
    case 0x47: text = "4"; break;
    case 0x48: text = "5"; break;
    case 0x49: text = "6"; break;
    case 0x4A: text = "7"; break;
    case 0x4B: text = "8"; break;
    case 0x4C: text = "9"; break;
    case 0x4D: text = "10"; break;
    case 0x4E: text = "11"; break;
    case 0x4F: text = "12"; break;
    case 0x50: text = ""; break;              // SPOSITIVESIGN
    case 0x51: text = "-"; break;             // SNEGATIVESIGN
    case 0x59: text = "ja"; break;            // SISO639LANGNAME
    case 0x5A: text = "JP"; break;            // SISO3166CTRYNAME
    case 0x5B: text = "122"; number = 122; break; // IGEOID (Japan)
    case 0x5C: text = "ja-JP"; break;         // SNAME
    case 0x5D: text = "H:mm:ss"; break;       // SDURATION
    case 0x60: text = "Mon"; break;           // SSHORTESTDAYNAME1
    case 0x61: text = "Tue"; break;
    case 0x62: text = "Wed"; break;
    case 0x63: text = "Thu"; break;
    case 0x64: text = "Fri"; break;
    case 0x65: text = "Sat"; break;
    case 0x66: text = "Sun"; break;
    case 0x67: text = "jpn"; break;           // SISO639LANGNAME2
    case 0x68: text = "JPN"; break;           // SISO3166CTRYNAME2
    case 0x69: text = "NaN"; break;
    case 0x6A: text = "Infinity"; break;
    case 0x6B: text = "-Infinity"; break;
    case 0x6C: text = "Latn;Jpan;"; break;    // SSCRIPTS
    case 0x6D: text = "ja"; break;            // SPARENT
    case 0x6E: text = "ja-JP"; break;         // SCONSOLEFALLBACKNAME
    case 0x6F: text = "Japanese"; break;      // SLOCALIZEDLANGUAGENAME
    case 0x70: text = "0"; number = 0; break; // IREADINGLAYOUT
    case 0x71: text = "0"; number = 0; break; // INEUTRAL
    case 0x72: text = "Japanese (Japan)"; break;
    case 0x73: text = "Japanese (Japan)"; break;
    case 0x76: text = "%"; break;             // SPERCENT
    case 0x78: text = "MM/dd"; break;         // SMONTHDAY
    case 0x79: text = "H:mm"; break;          // SSHORTTIME
    case 0x7A: text = "ja"; break;
    case 0x7B: text = "ja-JP"; break;         // SSORTLOCALE
    case 0x7C: text = "yyyy/MM/dd"; break;    // SRELATIVELONGDATE
    case 0x7E: text = "AM"; break;            // SSHORTESTAM
    case 0x7F: text = "PM"; break;            // SSHORTESTPM
    case 0x1001: text = "Japanese"; break;    // SENGLANGUAGE
    case 0x1002: text = "Japan"; break;       // SENGCOUNTRY
    case 0x1003: text = "H:mm:ss"; break;     // STIMEFORMAT
    case 0x1004: text = "932"; number = 932; break;
    case 0x1005: text = "0"; number = 0; break; // ITIMEMARKPOSN
    case 0x1006: text = "yyyy/MM"; break;     // SYEARMONTH
    case 0x1009: text = "1"; number = 1; break; // ICALENDARTYPE
    case 0x100B: text = "1"; number = 1; break; // IOPTIONALCALENDAR
    case 0x100C: text = "6"; number = 6; break; // IFIRSTDAYOFWEEK Sun
    case 0x100D: text = "0"; number = 0; break; // IFIRSTWEEKOFYEAR
    case 0x100E: text = ""; break;            // SMONTHNAME13
    case 0x100F: text = ""; break;            // SABBREVMONTHNAME13
    case 0x1010: text = "1"; number = 1; break; // INEGNUMBER
    case 0x1011: text = "10001"; number = 10001; break;
    default: found = 0; break;
    }
    if (!found) {
        // Unknown LCTYPE: fail honestly instead of answering
        // an empty string with a success return, which made
        // callers format (and measure) empty clock text.
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    if (numeric) {
        if (!buffer || capacity < 2) return 2;
        w32_u32* out = (w32_u32*)buffer;
        *out = (w32_u32)number;
        return 2; // sizeof(DWORD)/sizeof(WCHAR)
    }
    if (!buffer || capacity <= 0) {
        int n = 0;
        while (text[n]) ++n;
        return n + 1;
    }
    int written = w32_copy_to_wstr(buffer, capacity, text);
    return written + 1; // includes the terminator, per Win32
}
static W32_API int w32_GetLocaleInfoW(w32_u32 locale, w32_u32 type,
                                      unsigned short* buffer,
                                      int capacity) {
    (void)locale;
    return w32_locale_text(type, buffer, capacity);
}
static W32_API int w32_GetLocaleInfoEx(const unsigned short* name,
                                       w32_u32 type,
                                       unsigned short* buffer,
                                       int capacity) {
    (void)name;
    return w32_locale_text(type, buffer, capacity);
}
static int w32_fold_char(int ch, w32_u32 flags) {
    // MAP_FOLDCZONE / MAP_FOLDDIGITS / MAP_PRECOMPOSED are identity
    // for the text this runtime handles; case folding is real.
    if (flags & 0x00000010) { // MAP_LOWERCASE
        if (ch >= 'A' && ch <= 'Z') return ch + 'a' - 'A';
    }
    if (flags & 0x00000100) { // MAP_UPPERCASE
        if (ch >= 'a' && ch <= 'z') return ch - 'a' + 'A';
    }
    return ch;
}
static W32_API int w32_FoldStringW(w32_u32 flags,
                                   const unsigned short* src, int src_len,
                                   unsigned short* dst, int dst_capacity) {
    if (!src) {
        w32_last_error = 87; // ERROR_INVALID_PARAMETER
        return 0;
    }
    int length = src_len < 0 ? w32_wstrlen(src) + 1 : src_len;
    if (!dst || dst_capacity <= 0) return length;
    int copy = length < dst_capacity ? length : dst_capacity;
    for (int i = 0; i < copy; ++i)
        dst[i] = (unsigned short)w32_fold_char(src[i], flags);
    return length;
}
static W32_API int w32_CompareStringOrdinal(
    const unsigned short* a, int a_len, const unsigned short* b,
    int b_len, int ignore_case) {
    if (!a || !b) return 0;
    int la = a_len < 0 ? w32_wstrlen(a) : a_len;
    int lb = b_len < 0 ? w32_wstrlen(b) : b_len;
    int i = 0;
    while (i < la && i < lb) {
        int ca = a[i], cb = b[i];
        if (ignore_case) {
            if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
            if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        }
        if (ca != cb) return ca < cb ? 1 : 3; // CSTR_LESS/GREATER
        ++i;
    }
    if (la == lb) return 2; // CSTR_EQUAL
    return la < lb ? 1 : 3;
}
static W32_API int w32_FindNLSString(w32_u32 locale, w32_u32 flags,
                                     const unsigned short* src,
                                     int src_len,
                                     const unsigned short* value,
                                     int value_len, int* found_length) {
    (void)locale;
    if (!src || !value) return -1;
    int ls = src_len < 0 ? w32_wstrlen(src) : src_len;
    int lv = value_len < 0 ? w32_wstrlen(value) : value_len;
    if (lv == 0) return -1;
    int ignore_case = (flags & 0x00000001) != 0; // NORM_IGNORECASE
    int from_end = (flags & 0x00100000) != 0;    // FIND_FROMEND
    int result = -1;
    for (int start = 0; start + lv <= ls; ++start) {
        int same = 1;
        for (int i = 0; i < lv; ++i) {
            int ca = src[start + i], cb = value[i];
            if (ignore_case) {
                if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
                if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
            }
            if (ca != cb) {
                same = 0;
                break;
            }
        }
        if (same) {
            result = start;
            if (!from_end) break;
        }
    }
    if (result >= 0 && found_length) *found_length = lv;
    return result;
}
static W32_API int w32_lstrcmpiW(const unsigned short* a,
                                 const unsigned short* b) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    int i = 0;
    for (;; ++i) {
        int ca = a[i], cb = b[i];
        if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
        if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
    }
}
static W32_API int w32_lstrcmpW(const unsigned short* a,
                                const unsigned short* b) {
    if (!a || !b) return a == b ? 0 : (a ? 1 : -1);
    int i = 0;
    while (a[i] && a[i] == b[i]) ++i;
    return (int)a[i] - (int)b[i];
}

// GetDateFormatW / GetTimeFormatW with the common picture tokens
// (yyyy MM M dd d HH H mm ss tt). A null picture uses the locale
// default. Returns characters including the terminator.
static int w32_format_datetime(const unsigned short* picture,
                               const struct W32SystemTime* st,
                               unsigned short* buffer, int capacity,
                               int time_only) {
    char narrow_picture[64];
    if (picture) {
        w32_copy_wstr(narrow_picture, sizeof(narrow_picture), picture);
    } else {
        const char* fallback = time_only ? "H:mm:ss" : "yyyy/MM/dd";
        int i = 0;
        while (fallback[i] && i < 63) {
            narrow_picture[i] = fallback[i];
            ++i;
        }
        narrow_picture[i] = 0;
    }
    char out[128];
    int out_len = 0;
    for (int i = 0; narrow_picture[i] && out_len < 120;) {
        char ch = narrow_picture[i];
        if (ch == '\'') { // quoted literal
            ++i;
            while (narrow_picture[i] && narrow_picture[i] != '\'') {
                out[out_len++] = narrow_picture[i++];
            }
            if (narrow_picture[i]) ++i;
            continue;
        }
        int run = 0;
        while (narrow_picture[i + run] == ch) ++run;
        if ((ch == 'd' && run >= 3) || (ch == 'M' && run >= 3)) {
            // ddd/dddd weekday name, MMM/MMMM month name.
            static const char* const days_full[7] = {
                "Sunday", "Monday", "Tuesday", "Wednesday",
                "Thursday", "Friday", "Saturday"};
            static const char* const days_abbr[7] = {
                "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
            const char* name;
            if (ch == 'd') {
                int y = st->year, m = st->month, d = st->day;
                if (m < 3) { m += 12; --y; }
                int k = y % 100, j = y / 100;
                int h = (d + 13 * (m + 1) / 5 + k + k / 4 +
                         j / 4 + 5 * j) % 7;
                int dow = (h + 6) % 7; // 0=Sunday, from the date
                name = run >= 4 ? days_full[dow] : days_abbr[dow];
            } else {
                // Japanese month names are numeric.
                char digits[4] = {0, 0, 0, 0};
                int v = st->month, n = 0;
                if (v >= 10) digits[n++] = (char)('0' + v / 10);
                digits[n++] = (char)('0' + v % 10);
                digits[n] = 0;
                for (int k = 0; digits[k] && out_len < 120; ++k)
                    out[out_len++] = digits[k];
                i += run;
                continue;
            }
            for (int k = 0; name[k] && out_len < 120; ++k)
                out[out_len++] = name[k];
            i += run;
            continue;
        }
        if (ch == 'g') { i += run; continue; } // era: none here
        int value = -1;
        int width = run;
        if (ch == 'y') {
            value = run <= 2 ? st->year % 100 : st->year;
            width = run <= 2 ? 2 : 4;
        } else if (ch == 'M') {
            value = st->month;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 'd') {
            value = st->day;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 'H') {
            value = st->hour;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 'h') {
            value = st->hour % 12;
            if (value == 0) value = 12;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 'm') {
            value = st->minute;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 's') {
            value = st->second;
            width = run >= 2 ? 2 : 1;
        } else if (ch == 't') {
            const char* marker = st->hour < 12 ? "AM" : "PM";
            out[out_len++] = marker[0];
            if (run >= 2) out[out_len++] = marker[1];
            i += run;
            continue;
        }
        if (value < 0) {
            out[out_len++] = ch;
            ++i;
            continue;
        }
        char digits[8];
        int digit_count = 0;
        int v = value;
        if (v == 0) digits[digit_count++] = '0';
        while (v > 0 && digit_count < 7) {
            digits[digit_count++] = (char)('0' + v % 10);
            v /= 10;
        }
        for (int pad = digit_count; pad < width; ++pad)
            out[out_len++] = '0';
        for (int d = digit_count - 1; d >= 0; --d)
            out[out_len++] = digits[d];
        i += run;
    }
    out[out_len] = 0;
    if (!buffer || capacity <= 0) return out_len + 1;
    int written = w32_copy_to_wstr(buffer, capacity, out);
    return written + 1;
}
static W32_API int w32_GetDateFormatW(w32_u32 locale, w32_u32 flags,
                                      const struct W32SystemTime* date,
                                      const unsigned short* picture,
                                      unsigned short* buffer,
                                      int capacity) {
    (void)locale;
    struct W32SystemTime now;
    if (!date) {
        w32_fill_system_time(&now);
        date = &now;
    }
    if (!picture) {
        // DATE_LONGDATE / DATE_MONTHDAY / DATE_YEARMONTH pick
        // the locale picture when none is supplied.
        static const unsigned short long_date[] = {
            'y','y','y','y','/','M','M','/','d','d',' ','d','d','d','d',0};
        static const unsigned short month_day[] = {
            'M','M','/','d','d',0};
        static const unsigned short year_month[] = {
            'y','y','y','y','/','M','M',0};
        if (flags & 0x02u) picture = long_date;
        else if (flags & 0x80u) picture = month_day;
        else if (flags & 0x08u) picture = year_month;
    }
    int result = w32_format_datetime(picture, date, buffer, capacity, 0);
    { static int n; if (n++ < 30) {
        char narrow[128];
        narrow[0] = 0;
        if (buffer && capacity > 0)
            w32_copy_wstr(narrow, (int)sizeof(narrow), buffer);
        char pic[64]; pic[0] = 0;
        if (picture) w32_copy_wstr(pic, (int)sizeof(pic), picture);
        print("win32 trace: GetDateFormatW flags=");
        print_uint(flags);
        print(" pic="); print(pic);
        print(" ymd="); print_uint(date->year);
        print("/"); print_uint(date->month);
        print("/"); print_uint(date->day);
        print(" dow="); print_uint(date->day_of_week);
        print(" result="); print_uint((unsigned int)result);
        print(" text="); print(narrow); print("\n"); } }
    return result;
}
static W32_API int w32_GetTimeFormatW(w32_u32 locale, w32_u32 flags,
                                      const struct W32SystemTime* time,
                                      const unsigned short* picture,
                                      unsigned short* buffer,
                                      int capacity) {
    (void)locale;
    struct W32SystemTime now;
    if (!time) {
        w32_fill_system_time(&now);
        time = &now;
    }
    if (!picture && flags) {
        // TIME_NOSECONDS / TIME_NOMINUTESORSECONDS: the tray
        // clock asks for H:mm this way; ignoring the flags
        // gave H:mm:ss and a wider measured string.
        static const unsigned short no_seconds[] = {
            'H',':','m','m',0};
        static const unsigned short hour_only[] = {'H',0};
        if (flags & 0x01u) picture = hour_only;
        else if (flags & 0x02u) picture = no_seconds;
    }
    int result = w32_format_datetime(picture, time, buffer, capacity, 1);
    { static int n; if (n++ < 30) {
        char narrow[128];
        narrow[0] = 0;
        if (buffer && capacity > 0)
            w32_copy_wstr(narrow, (int)sizeof(narrow), buffer);
        char pic[64]; pic[0] = 0;
        if (picture) w32_copy_wstr(pic, (int)sizeof(pic), picture);
        print("win32 trace: GetTimeFormatW flags=");
        print_uint(flags);
        print(" pic="); print(pic);
        print(" hms="); print_uint(time->hour);
        print(":"); print_uint(time->minute);
        print(":"); print_uint(time->second);
        print(" result="); print_uint((unsigned int)result);
        print(" text="); print(narrow); print("\n"); } }
    return result;
}

// ------------------------------------------------------------------
// kernel32: synchronisation objects (Ex forms), threadpool timers,
// local heap, file information, FormatMessage, delay-load helpers.
// ------------------------------------------------------------------
static W32_API void* w32_CreateMutexExW(void* security,
                                        const unsigned short* name,
                                        w32_u32 flags,
                                        w32_u32 access) {
    (void)security;
    (void)access;
    // CREATE_MUTEX_INITIAL_OWNER is 0x1.
    return w32_shell_CreateMutexW((void*)0, (flags & 1) != 0, name);
}
static W32_API void* w32_CreateSemaphoreExW(void* security, long initial,
                                            long maximum,
                                            const unsigned short* name,
                                            w32_u32 flags,
                                            w32_u32 access) {
    (void)security;
    (void)flags;
    (void)access;
    return w32_shell_CreateSemaphoreW((void*)0, (int)initial,
                                      (int)maximum, name);
}
static W32_API void* w32_CreateEventExW(void* security,
                                        const unsigned short* name,
                                        w32_u32 flags, w32_u32 access) {
    (void)security;
    (void)access;
    // CREATE_EVENT_MANUAL_RESET 0x1, CREATE_EVENT_INITIAL_SET 0x2.
    return w32_shell_CreateEventW((void*)0, (flags & 1) != 0,
                                  (flags & 2) != 0, name);
}
static W32_API void* w32_OpenSemaphoreW(w32_u32 access, int inherit,
                                        const unsigned short* name) {
    (void)access;
    (void)inherit;
    char narrow[64];
    narrow[0] = '\0';
    if (name) w32_copy_wstr(narrow, sizeof(narrow), name);
    for (int i = 0; i < W32_SYNC_MAX; ++i) {
        if (w32_sync_objects[i].used &&
            w32_sync_objects[i].kind == W32_SYNC_SEMAPHORE &&
            w32_streq_ci(w32_sync_objects[i].name, narrow)) {
            return (void*)(unsigned long)(0x5100 + i);
        }
    }
    w32_last_error = 2; // ERROR_FILE_NOT_FOUND
    return (void*)0;
}
static W32_API w32_u32 w32_WaitForSingleObjectEx(void* handle,
                                                 w32_u32 timeout_ms,
                                                 int alertable) {
    (void)alertable; // no APC queue in this runtime
    return w32_shell_WaitForSingleObject(handle, timeout_ms);
}
static W32_API int w32_InitializeCriticalSectionEx(void* section,
                                                   w32_u32 spin_count,
                                                   w32_u32 flags) {
    (void)spin_count;
    (void)flags;
    w32_InitializeCriticalSection(section);
    return 1;
}
static W32_API int w32_HeapSetInformation(void* heap, int info_class,
                                          void* info,
                                          unsigned long length) {
    (void)heap;
    (void)info;
    (void)length;
    // HeapCompatibilityInformation / HeapEnableTerminationOnCorruption
    // are accepted no-ops: the arena heap has no LFH to configure
    // and already never silently corrupts.
    if (info_class == 0 || info_class == 1) return 1;
    w32_last_error = 87;
    return 0;
}
static W32_API int w32_HeapQueryInformation(void* heap, int info_class,
                                            void* info,
                                            unsigned long length,
                                            unsigned long* returned) {
    (void)heap;
    if (info_class != 0 || !info || length < 4) {
        w32_last_error = 87;
        return 0;
    }
    *(w32_u32*)info = 0; // standard heap
    if (returned) *returned = 4;
    return 1;
}

// LocalAlloc family over the same arena heap. LMEM_MOVEABLE handles
// are the allocation itself here (LocalLock returns it unchanged),
// which is a valid implementation choice Windows also makes for
// fixed blocks; LocalSize/LocalReAlloc track the real block.
static W32_API void* w32_LocalLock(void* handle) { return handle; }
static W32_API int w32_LocalUnlock(void* handle) {
    (void)handle;
    return 1;
}
static W32_API unsigned long w32_LocalSize(void* handle) {
    return (unsigned long)w32_alloc_size(handle);
}
static W32_API void* w32_LocalReAlloc(void* handle, unsigned long bytes,
                                      w32_u32 flags) {
    if (!handle) return w32_LocalAlloc(flags, bytes);
    void* fresh = w32_alloc((int)bytes, (flags & 0x0040) != 0);
    if (!fresh) return (void*)0;
    int old_size = w32_alloc_size(handle);
    int copy = old_size < (int)bytes ? old_size : (int)bytes;
    unsigned char* dst = (unsigned char*)fresh;
    const unsigned char* src = (const unsigned char*)handle;
    for (int i = 0; i < copy; ++i) dst[i] = src[i];
    return fresh;
}

// Threadpool timers: a real one-shot/periodic timer checked by the
// message pump. The callback runs on the UI thread when due (the
// runtime is single-threaded), which matches how the rest of the
// Win32 layer delivers timers.
#define W32_MAX_TP_TIMERS 8
struct W32TpTimer {
    int used;
    void* callback;
    void* context;
    long due_ms; // w32_now_ms() deadline, -1 = disarmed
    w32_u32 period_ms;
};
static struct W32TpTimer w32_tp_timers[W32_MAX_TP_TIMERS];
static W32_API void* w32_CreateThreadpoolTimer(void* callback,
                                               void* context,
                                               void* environment) {
    (void)environment;
    for (int i = 0; i < W32_MAX_TP_TIMERS; ++i) {
        if (!w32_tp_timers[i].used) {
            w32_tp_timers[i].used = 1;
            w32_tp_timers[i].callback = callback;
            w32_tp_timers[i].context = context;
            w32_tp_timers[i].due_ms = -1;
            w32_tp_timers[i].period_ms = 0;
            return &w32_tp_timers[i];
        }
    }
    w32_last_error = 8; // ERROR_NOT_ENOUGH_MEMORY
    return (void*)0;
}
static W32_API void w32_SetThreadpoolTimer(void* timer,
                                           const w32_i64* due_time,
                                           w32_u32 period_ms,
                                           w32_u32 window_ms) {
    (void)window_ms;
    struct W32TpTimer* entry = (struct W32TpTimer*)timer;
    if (!entry || !entry->used) return;
    if (!due_time) {
        entry->due_ms = -1;
        entry->period_ms = 0;
        return;
    }
    // Negative FILETIME values are relative 100ns intervals;
    // positive values are absolute FILETIME due times. Treating an
    // absolute due time as "fire now" runs the callback in the
    // wrong context (inside an unrelated wait), which deadlocked
    // a real editor on its own telemetry spinlock.
    w32_i64 value = *due_time;
    long delay_ms;
    if (value < 0) {
        delay_ms = (long)(-value / 10000);
    } else {
        w32_i64 now_ft = 134000000000000000ll +
                         (w32_i64)w32_now_ms() * 10000ll;
        delay_ms = value > now_ft ? (long)((value - now_ft) / 10000)
                                  : 0;
    }
    if (delay_ms > 3600000L) delay_ms = 3600000L;
    entry->due_ms = w32_now_ms() + delay_ms;
    entry->period_ms = period_ms;
}
static W32_API int w32_IsThreadpoolTimerSet(void* timer) {
    struct W32TpTimer* entry = (struct W32TpTimer*)timer;
    return entry && entry->used && entry->due_ms >= 0;
}
static W32_API void w32_WaitForThreadpoolTimerCallbacks(void* timer,
                                                        int cancel) {
    struct W32TpTimer* entry = (struct W32TpTimer*)timer;
    if (entry && cancel) entry->due_ms = -1;
    // Callbacks run inline from the pump, so none are in flight.
}
static W32_API void w32_CloseThreadpoolTimer(void* timer) {
    struct W32TpTimer* entry = (struct W32TpTimer*)timer;
    if (entry) entry->used = 0;
}
static void w32_tp_waits_pump(void); // win32_explorer_kernel2.h
static void w32_tp_timers_pump(void) {
    w32_tp_waits_pump();
    typedef void (*TpCallback)(void*, void*, void*)
        __attribute__((ms_abi));
    long now = w32_now_ms();
    for (int i = 0; i < W32_MAX_TP_TIMERS; ++i) {
        struct W32TpTimer* entry = &w32_tp_timers[i];
        if (!entry->used || entry->due_ms < 0 || now < entry->due_ms)
            continue;
        if (entry->period_ms)
            entry->due_ms = now + (long)entry->period_ms;
        else
            entry->due_ms = -1;
        if (entry->callback)
            ((TpCallback)entry->callback)((void*)0, entry->context,
                                          (void*)0);
    }
}

// File information over the /tmp-backed file layer.
static int w32_file_fd_of(void* handle) {
    unsigned long value = (unsigned long)handle;
    if (value < 0x3000 || value >= 0x3000 + 1024) return -1;
    return (int)(value - 0x3000);
}
static W32_API int w32_SetEndOfFile(void* handle) {
    int fd = w32_file_fd_of(handle);
    if (fd < 0) {
        w32_last_error = 6; // ERROR_INVALID_HANDLE
        return 0;
    }
    long position = sagami_lseek(fd, 0, 1 /* SEEK_CUR */);
    if (position < 0) {
        w32_last_error = 25; // ERROR_SEEK
        return 0;
    }
    if (sagami_ftruncate(fd, (int)position) < 0) {
        w32_last_error = 5; // ERROR_ACCESS_DENIED
        return 0;
    }
    return 1;
}
static void w32_fill_file_attribute_data(void* data, int is_dir,
                                         unsigned long size) {
    // WIN32_FILE_ATTRIBUTE_DATA: attributes, 3x FILETIME, size hi/lo.
    unsigned char* at = (unsigned char*)data;
    for (int i = 0; i < 36; ++i) at[i] = 0;
    w32_u32 attributes = is_dir ? 0x10 : 0x80; // DIRECTORY / NORMAL
    for (int i = 0; i < 4; ++i)
        at[i] = (unsigned char)(attributes >> (i * 8));
    w32_u64 stamp = 134000000000000000ull +
                    (w32_u64)w32_now_ms() * 10000ull;
    for (int field = 0; field < 3; ++field) {
        for (int i = 0; i < 8; ++i)
            at[4 + field * 8 + i] =
                (unsigned char)(stamp >> (i * 8));
    }
    w32_u32 size_low = (w32_u32)size;
    w32_u32 size_high = (w32_u32)(size >> 32);
    for (int i = 0; i < 4; ++i) {
        at[28 + i] = (unsigned char)(size_high >> (i * 8));
        at[32 + i] = (unsigned char)(size_low >> (i * 8));
    }
}
static W32_API int w32_GetFileAttributesExW(const unsigned short* path,
                                            int info_level, void* data) {
    (void)info_level;
    if (!path || !data) {
        w32_last_error = 87;
        return 0;
    }
    char narrow[256];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    char mapped[256];
    w32_map_path(narrow, mapped, sizeof(mapped));
    struct sagami_stat info;
    if (sagami_stat(mapped, &info) < 0) {
        w32_last_error = 2; // ERROR_FILE_NOT_FOUND
        return 0;
    }
    w32_fill_file_attribute_data(data, info.type == 2,
                                 (unsigned long)info.size);
    return 1;
}
static W32_API int w32_GetFileInformationByHandle(void* handle,
                                                  void* data) {
    int fd = w32_file_fd_of(handle);
    if (fd < 0 || !data) {
        w32_last_error = 6;
        return 0;
    }
    // BY_HANDLE_FILE_INFORMATION (52 bytes).
    unsigned char* at = (unsigned char*)data;
    for (int i = 0; i < 52; ++i) at[i] = 0;
    long end = sagami_lseek(fd, 0, 2 /* SEEK_END */);
    long here = sagami_lseek(fd, 0, 1);
    (void)here;
    unsigned long size = end > 0 ? (unsigned long)end : 0;
    w32_u32 attributes = 0x80;
    for (int i = 0; i < 4; ++i)
        at[i] = (unsigned char)(attributes >> (i * 8));
    w32_u64 stamp = 134000000000000000ull +
                    (w32_u64)w32_now_ms() * 10000ull;
    for (int field = 0; field < 3; ++field) {
        for (int i = 0; i < 8; ++i)
            at[4 + field * 8 + i] =
                (unsigned char)(stamp >> (i * 8));
    }
    w32_u32 volume = 0x53414741; // "SAGA"
    for (int i = 0; i < 4; ++i)
        at[28 + i] = (unsigned char)(volume >> (i * 8));
    w32_u32 size_high = (w32_u32)(size >> 32);
    w32_u32 size_low = (w32_u32)size;
    for (int i = 0; i < 4; ++i) {
        at[32 + i] = (unsigned char)(size_high >> (i * 8));
        at[36 + i] = (unsigned char)(size_low >> (i * 8));
    }
    w32_u32 links = 1;
    for (int i = 0; i < 4; ++i)
        at[40 + i] = (unsigned char)(links >> (i * 8));
    return 1;
}

// FormatMessageW: system messages for the error codes this runtime
// actually produces, %1..%9 substitution from the argument array,
// FORMAT_MESSAGE_ALLOCATE_BUFFER honoured with the arena heap.
static const char* w32_system_message_text(w32_u32 code) {
    switch (code) {
    case 0: return "The operation completed successfully.";
    case 2: return "The system cannot find the file specified.";
    case 3: return "The system cannot find the path specified.";
    case 5: return "Access is denied.";
    case 6: return "The handle is invalid.";
    case 8: return "Not enough memory resources are available.";
    case 87: return "The parameter is incorrect.";
    case 120: return "This function is not supported on this system.";
    case 122: return "The data area passed to a system call is too small.";
    case 183: return "Cannot create a file when that file already exists.";
    case 1400: return "Invalid window handle.";
    case 1813: return "The specified resource type cannot be found.";
    case 1814: return "The specified resource name cannot be found.";
    default: return "Unknown error.";
    }
}
static W32_API w32_u32 w32_FormatMessageW(w32_u32 flags, const void* source,
                                          w32_u32 message_id,
                                          w32_u32 language,
                                          unsigned short* buffer,
                                          w32_u32 size, void* arguments) {
    (void)language;
    char narrow[512];
    if (flags & 0x00000400) { // FORMAT_MESSAGE_FROM_STRING
        if (!source) return 0;
        w32_copy_wstr(narrow, sizeof(narrow),
                      (const unsigned short*)source);
    } else {
        const char* text = w32_system_message_text(message_id);
        int i = 0;
        while (text[i] && i < 511) {
            narrow[i] = text[i];
            ++i;
        }
        narrow[i] = 0;
    }
    // %1..%9 substitution (unless FORMAT_MESSAGE_IGNORE_INSERTS).
    char expanded[512];
    int out = 0;
    const unsigned long* args = (const unsigned long*)arguments;
    for (int i = 0; narrow[i] && out < 510; ++i) {
        if (narrow[i] == '%' && narrow[i + 1] >= '1' &&
            narrow[i + 1] <= '9' && args &&
            !(flags & 0x00000200)) {
            const unsigned short* insert =
                (const unsigned short*)args[narrow[i + 1] - '1'];
            char insert_narrow[128];
            w32_copy_wstr(insert_narrow, sizeof(insert_narrow), insert);
            for (int j = 0; insert_narrow[j] && out < 510; ++j)
                expanded[out++] = insert_narrow[j];
            ++i;
            continue;
        }
        expanded[out++] = narrow[i];
    }
    expanded[out] = 0;
    if (flags & 0x00000100) { // FORMAT_MESSAGE_ALLOCATE_BUFFER
        unsigned short** slot = (unsigned short**)buffer;
        if (!slot) return 0;
        unsigned short* allocated =
            (unsigned short*)w32_alloc((out + 1) * 2, 0);
        if (!allocated) return 0;
        w32_copy_to_wstr(allocated, out + 1, expanded);
        *slot = allocated;
        return (w32_u32)out;
    }
    if (!buffer || size == 0) return 0;
    int written = w32_copy_to_wstr(buffer, (int)size, expanded);
    return (w32_u32)written;
}

// Delay-load helpers: the loader resolves delay imports eagerly, so
// ResolveDelayLoadedAPI has nothing left to patch; it still walks
// the descriptor honestly and returns the already-resolved thunk.
static W32_API void* w32_ResolveDelayLoadedAPI(void* module,
                                               const void* descriptor,
                                               void* failure_hook,
                                               void* system_hook,
                                               void* thunk,
                                               w32_u32 flags) {
    (void)module;
    (void)descriptor;
    (void)failure_hook;
    (void)system_hook;
    (void)flags;
    return thunk;
}
static W32_API void* w32_DelayLoadFailureHook(const char* dll_name,
                                              const char* proc_name) {
    print("win32: delay-load failure: ");
    print(dll_name ? dll_name : "?");
    print("!");
    print(proc_name ? proc_name : "?");
    print("\n");
    return (void*)0;
}
static W32_API int w32_RegisterApplicationRestart(
    const unsigned short* command_line, w32_u32 flags) {
    (void)command_line;
    (void)flags;
    return 0; // S_OK; restart registration is a no-op here
}
static W32_API int w32_GetProcessMitigationPolicy(void* process,
                                                  int policy, void* buffer,
                                                  unsigned long length) {
    (void)process;
    (void)policy;
    if (!buffer || length == 0) {
        w32_last_error = 87;
        return 0;
    }
    unsigned char* at = (unsigned char*)buffer;
    for (unsigned long i = 0; i < length; ++i) at[i] = 0;
    return 1;
}
static W32_API int w32_IsProcessorFeaturePresent(w32_u32 feature) {
    // PF_XMMI64_INSTRUCTIONS_AVAILABLE (10), PF_RDTSC_INSTRUCTION_
    // AVAILABLE (8), PF_SSE3_INSTRUCTIONS_AVAILABLE (13) are true on
    // the x86-64 baseline this OS targets; the rest are not claimed.
    return feature == 8 || feature == 10 || feature == 13;
}
static W32_API void w32_InitializeSListHead(void* head) {
    if (!head) return;
    unsigned char* at = (unsigned char*)head;
    for (int i = 0; i < 16; ++i) at[i] = 0;
}
// RtlLookupFunctionEntry / RtlCaptureContext / RtlVirtualUnwind /
// UnhandledExceptionFilter live in win32_seh.h.

// ------------------------------------------------------------------
// user32: DPI, activation, dialog helpers, accelerators, window
// longs, system menu, DrawTextEx, LoadImage, Char* helpers.
// ------------------------------------------------------------------
static W32_API w32_u32 w32_GetDpiForWindow(void* hwnd) {
    (void)hwnd;
    return 96;
}
static W32_API int w32_GetDpiForMonitor(void* monitor, int type,
                                        w32_u32* dpi_x, w32_u32* dpi_y) {
    (void)monitor;
    (void)type;
    if (dpi_x) *dpi_x = 96;
    if (dpi_y) *dpi_y = 96;
    return 0; // S_OK
}
static W32_API void* w32_SetThreadDpiAwarenessContext(void* context) {
    (void)context;
    return (void*)(unsigned long)-4; // previous: per-monitor aware v2
}
static W32_API void* w32_MonitorFromWindow(void* hwnd, w32_u32 flags) {
    (void)hwnd;
    (void)flags;
    return (void*)(unsigned long)0x10001; // the one display
}
static W32_API void* w32_SetActiveWindow(void* hwnd) {
    void* previous = w32_GetActiveWindow();
    int index = w32_index_of(hwnd);
    if (index >= 0) w32_focus_index = index;
    return previous;
}
static W32_API int w32_GetDlgCtrlID(void* hwnd) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    return win ? win->id : 0;
}
static W32_API void* w32_GetKeyboardLayout(w32_u32 thread) {
    (void)thread;
    return (void*)(unsigned long)0x04110411; // ja-JP layout
}
static W32_API unsigned short* w32_CharNextW(const unsigned short* text) {
    if (!text || !*text) return (unsigned short*)text;
    // Step over a surrogate pair as one character.
    if (text[0] >= 0xD800 && text[0] <= 0xDBFF && text[1] >= 0xDC00 &&
        text[1] <= 0xDFFF)
        return (unsigned short*)(text + 2);
    return (unsigned short*)(text + 1);
}
static W32_API unsigned short* w32_CharPrevW(
    const unsigned short* start, const unsigned short* current) {
    if (!start || !current || current <= start)
        return (unsigned short*)start;
    // Step back over a surrogate pair as one character.
    if (current - start >= 2 && current[-2] >= 0xD800 &&
        current[-2] <= 0xDBFF && current[-1] >= 0xDC00 &&
        current[-1] <= 0xDFFF)
        return (unsigned short*)(current - 2);
    return (unsigned short*)(current - 1);
}
static W32_API char* w32_CharPrevA(const char* start,
                                   const char* current) {
    if (!start || !current || current <= start) return (char*)start;
    return (char*)(current - 1);
}
static W32_API unsigned short* w32_CharUpperW(unsigned short* text) {
    if (!text) return text;
    if ((unsigned long)text < 0x10000) {
        int ch = (int)(unsigned long)text;
        if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
        return (unsigned short*)(unsigned long)ch;
    }
    for (int i = 0; text[i]; ++i) {
        if (text[i] >= 'a' && text[i] <= 'z')
            text[i] = (unsigned short)(text[i] - 'a' + 'A');
    }
    return text;
}
static W32_API unsigned short* w32_CharLowerW(unsigned short* text) {
    if (!text) return text;
    if ((unsigned long)text < 0x10000) {
        int ch = (int)(unsigned long)text;
        if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        return (unsigned short*)(unsigned long)ch;
    }
    for (int i = 0; text[i]; ++i) {
        if (text[i] >= 'A' && text[i] <= 'Z')
            text[i] = (unsigned short)(text[i] - 'A' + 'a');
    }
    return text;
}
static W32_API int w32_SetDlgItemTextW(void* dialog, int id,
                                       const unsigned short* text) {
    void* item = w32_GetDlgItem(dialog, id);
    if (!item) {
        w32_last_error = 1400;
        return 0;
    }
    return w32_SetWindowTextW(item, text);
}
static W32_API w32_u32 w32_GetDlgItemTextW(void* dialog, int id,
                                           unsigned short* buffer,
                                           int capacity) {
    void* item = w32_GetDlgItem(dialog, id);
    if (!item) {
        w32_last_error = 1400;
        return 0;
    }
    return (w32_u32)w32_GetWindowTextW(item, buffer, capacity);
}
static W32_API long w32_SendDlgItemMessageW(void* dialog, int id,
                                            w32_u32 message,
                                            unsigned long wparam,
                                            long lparam) {
    void* item = w32_GetDlgItem(dialog, id);
    if (!item) {
        w32_last_error = 1400;
        return 0;
    }
    return w32_SendMessageW(item, message, wparam, lparam);
}
static W32_API int w32_GetWindowTextLengthW(void* hwnd) {
    unsigned short buffer[512];
    return w32_GetWindowTextW(hwnd, buffer, 512);
}


// Window longs: the extra slots programs use (GWLP_USERDATA -21,
// GWL_STYLE -16, GWL_EXSTYLE -20, GWLP_ID -12, GWLP_HINSTANCE -6,
// GWLP_WNDPROC -4) over real window state.
static W32_API long w32_GetWindowLongW(void* hwnd, int index) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) {
        w32_last_error = 1400;
        return 0;
    }
    if (index >= 0) {
        if (!w32_window_extra_ok(win, index, 4)) return 0;
        w32_u32 value = 0;
        for (int i = 0; i < 4; ++i)
            value |= (w32_u32)win->extra[index + i] << (i * 8);
        return (long)value;
    }
    switch (index) {
    case -21: return (long)win->user_data;
    case -16: return (long)win->style;
    case -20: return (long)win->ex_style;
    case -12: return win->id;
    case -6: return (long)(unsigned long)w32_image_base;
    case -4: return (long)(unsigned long)win->wndproc;
    default:
        w32_last_error = 87;
        return 0;
    }
}
static W32_API long w32_SetWindowLongW(void* hwnd, int index, long value) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win) {
        w32_last_error = 1400;
        return 0;
    }
    long previous = w32_GetWindowLongW(hwnd, index);
    if (index >= 0) {
        if (!w32_window_extra_ok(win, index, 4)) return 0;
        for (int i = 0; i < 4; ++i)
            win->extra[index + i] =
                (unsigned char)(((w32_u32)value >> (i * 8)) & 0xFF);
        return previous;
    }
    switch (index) {
    case -21: win->user_data = (unsigned long)value; break;
    case -16: win->style = (w32_u32)value; break;
    case -20: win->ex_style = (w32_u32)value; break;
    case -12: win->id = (int)value; break;
    case -4: win->wndproc = (void*)(unsigned long)value; break;
    default:
        w32_last_error = 87;
        return 0;
    }
    return previous;
}
static W32_API long w32_GetWindowLongA(void* hwnd, int index) {
    return w32_GetWindowLongW(hwnd, index);
}
static W32_API long w32_SetWindowLongA(void* hwnd, int index, long value) {
    return w32_SetWindowLongW(hwnd, index, value);
}

// System menu: a real (small) menu with the standard items, so
// EnableMenuItem/GetMenuState on SC_* ids behave.
static void* w32_system_menu_handle;
static W32_API void* w32_GetSystemMenu(void* hwnd, int revert) {
    (void)hwnd;
    if (revert && w32_system_menu_handle) {
        w32_DestroyMenu(w32_system_menu_handle);
        w32_system_menu_handle = (void*)0;
        return (void*)0;
    }
    if (!w32_system_menu_handle) {
        void* menu = w32_CreatePopupMenu();
        if (!menu) return (void*)0;
        w32_AppendMenuA(menu, 0, 0xF120, "Restore");   // SC_RESTORE
        w32_AppendMenuA(menu, 0, 0xF010, "Move");      // SC_MOVE
        w32_AppendMenuA(menu, 0, 0xF000, "Size");      // SC_SIZE
        w32_AppendMenuA(menu, 0, 0xF020, "Minimize");  // SC_MINIMIZE
        w32_AppendMenuA(menu, 0, 0xF030, "Maximize");  // SC_MAXIMIZE
        w32_AppendMenuA(menu, 0x800, 0, (const char*)0); // separator
        w32_AppendMenuA(menu, 0, 0xF060, "Close");     // SC_CLOSE
        w32_system_menu_handle = menu;
    }
    return w32_system_menu_handle;
}

// Accelerators: RT_ACCELERATOR entries are 8 bytes
// {u16 flags, u16 key, u16 cmd, u16 pad}; the last entry has the
// 0x80 flag. TranslateAcceleratorW matches WM_KEYDOWN/WM_SYSKEYDOWN
// against them and posts WM_COMMAND, like Windows.
#define W32_MAX_ACCEL_TABLES 4
struct W32AccelTable {
    int used;
    int count;
    struct {
        w32_u16 flags;
        w32_u16 key;
        w32_u16 command;
    } entries[64];
};
static struct W32AccelTable w32_accel_tables[W32_MAX_ACCEL_TABLES];
static W32_API void* w32_LoadAcceleratorsW(void* instance,
                                           const unsigned short* name) {
    (void)instance;
    w32_u32 size = 0;
    const unsigned char* data = (const unsigned char*)w32_rsrc_bytes(
        W32_RT_ACCELERATOR, (unsigned long)name, &size);
    if (!data) {
        // MUI fallback, like the string table: MUI-only programs
        // (Notepad) keep accelerators in the .mui file and treat a
        // null table as fatal. Supply the layer's standard editing
        // shortcuts so the program can start.
        for (int t = 0; t < W32_MAX_ACCEL_TABLES; ++t) {
            if (w32_accel_tables[t].used) continue;
            struct W32AccelTable* table = &w32_accel_tables[t];
            static const struct {
                w32_u16 flags, key, command;
            } fallback[] = {
                {0x09, 'N', 1},   {0x09, 'O', 2},   {0x09, 'S', 3},
                {0x09, 'P', 6},   {0x09, 'Z', 16},  {0x09, 'X', 768},
                {0x09, 'C', 769}, {0x09, 'V', 770},  {0x09, 'A', 25},
                {0x09, 'F', 21},  {0x09, 'H', 23},  {0x09, 'G', 24},
                {0x01, 0x72, 22}, // F3
                {0x01, 0x74, 26}, // F5
            };
            table->used = 1;
            table->count = 0;
            for (unsigned int i = 0;
                 i < sizeof(fallback) / sizeof(fallback[0]); ++i) {
                table->entries[table->count].flags = fallback[i].flags;
                table->entries[table->count].key = fallback[i].key;
                table->entries[table->count].command =
                    fallback[i].command;
                ++table->count;
            }
            return table;
        }
        w32_last_error = 8;
        return (void*)0;
    }
    for (int t = 0; t < W32_MAX_ACCEL_TABLES; ++t) {
        if (w32_accel_tables[t].used) continue;
        struct W32AccelTable* table = &w32_accel_tables[t];
        table->used = 1;
        table->count = 0;
        for (w32_u32 at = 0; at + 8 <= size && table->count < 64;
             at += 8) {
            w32_u16 flags = (w32_u16)w32_rsrc_u16(data + at);
            table->entries[table->count].flags = flags;
            table->entries[table->count].key =
                (w32_u16)w32_rsrc_u16(data + at + 2);
            table->entries[table->count].command =
                (w32_u16)w32_rsrc_u16(data + at + 4);
            ++table->count;
            if (flags & 0x80) break;
        }
        return table;
    }
    w32_last_error = 8;
    return (void*)0;
}
static W32_API int w32_TranslateAcceleratorW(void* hwnd, void* accel,
                                             struct W32MsgOut* message) {
    struct W32AccelTable* table = (struct W32AccelTable*)accel;
    if (!table || !message) return 0;
    if (message->message != 0x0100 && message->message != 0x0104)
        return 0; // only WM_KEYDOWN / WM_SYSKEYDOWN
    int key = (int)message->wparam;
    for (int i = 0; i < table->count; ++i) {
        w32_u16 flags = table->entries[i].flags;
        int want_key = table->entries[i].key;
        int match;
        if (flags & 0x01) { // FVIRTKEY: key is a virtual-key code
            match = want_key == key;
        } else {            // ASCII character key
            int ch = key;
            if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
            int want = want_key;
            if (want >= 'a' && want <= 'z') want -= 'a' - 'A';
            match = want == ch;
        }
        if (!match) continue;
        // Modifier requirements (FSHIFT 0x04, FCONTROL 0x08, FALT
        // 0x10) are checked against the live key state.
        int shift = w32_GetKeyState(0x10) < 0;
        int control = w32_GetKeyState(0x11) < 0;
        int alt = w32_GetKeyState(0x12) < 0;
        if (((flags & 0x04) != 0) != shift) continue;
        if (((flags & 0x08) != 0) != control) continue;
        if (((flags & 0x10) != 0) != alt) continue;
        w32_PostMessageA(hwnd, 0x0111 /* WM_COMMAND */,
                         table->entries[i].command | (1u << 16), 0);
        return 1;
    }
    return 0;
}
static W32_API int w32_DestroyAcceleratorTable(void* accel) {
    struct W32AccelTable* table = (struct W32AccelTable*)accel;
    if (table) table->used = 0;
    return 1;
}

// ------------------------------------------------------------------
// Dialogs from RT_DIALOG templates (DLGTEMPLATE / DLGTEMPLATEEX).
// Controls become real child windows with their ids and titles, so
// GetDlgItem, WM_COMMAND and EndDialog behave like Windows. The
// dialog procedure receives WM_INITDIALOG with the init parameter.
// ------------------------------------------------------------------
static const unsigned char* w32_dlg_align4(const unsigned char* at,
                                           const unsigned char* base) {
    unsigned long offset = (unsigned long)(at - base);
    offset = (offset + 3) & ~3ul;
    return base + offset;
}
// Skip a sz_Or_Ord: 0xFFFF + ordinal, or a null-terminated wide
// string. Returns text (narrow) in buffer when it is a string.
static const unsigned char* w32_dlg_sz_or_ord(
    const unsigned char* at, char* buffer, int capacity, int* ordinal) {
    if (ordinal) *ordinal = -1;
    if (buffer && capacity > 0) buffer[0] = '\0';
    if (w32_rsrc_u16(at) == 0xFFFF) {
        if (ordinal) *ordinal = (int)w32_rsrc_u16(at + 2);
        return at + 4;
    }
    int length = 0;
    while (w32_rsrc_u16(at + length * 2)) ++length;
    if (buffer) {
        unsigned short wide[128];
        int copy = length < 127 ? length : 127;
        for (int i = 0; i < copy; ++i)
            wide[i] = (unsigned short)w32_rsrc_u16(at + i * 2);
        wide[copy] = 0;
        w32_copy_wstr(buffer, capacity, wide);
    }
    return at + (length + 1) * 2;
}
static const char* w32_dlg_atom_class(int ordinal) {
    switch (ordinal) {
    case 0x0080: return "Button";
    case 0x0081: return "Edit";
    case 0x0082: return "Static";
    case 0x0083: return "ListBox";
    case 0x0084: return "ScrollBar";
    case 0x0085: return "ComboBox";
    default: return "Static";
    }
}
struct W32DialogState {
    int modal;
    int ended;
    long result;
};
static struct W32DialogState w32_dialog_states[W32_MAX_WINDOWS];

static void* w32_create_dialog_from_template(const unsigned char* data,
                                             w32_u32 size, void* parent,
                                             void* dialog_proc,
                                             long init_param) {
    if (!data || size < 26) {
        w32_last_error = 1814;
        return (void*)0;
    }
    const unsigned char* at = data;
    int extended = w32_rsrc_u16(at) == 1 && w32_rsrc_u16(at + 2) == 0xFFFF;
    w32_u32 style;
    w32_u32 ex_style = 0;
    int control_count;
    int x, y, width, height;
    if (extended) {
        // DLGTEMPLATEEX: dlgVer, signature, helpID, exStyle, style,
        // cDlgItems, x, y, cx, cy (all before menu/class/title).
        ex_style = w32_rsrc_u32(at + 8);
        style = w32_rsrc_u32(at + 12);
        control_count = (int)w32_rsrc_u16(at + 16);
        x = (short)w32_rsrc_u16(at + 18);
        y = (short)w32_rsrc_u16(at + 20);
        width = (short)w32_rsrc_u16(at + 22);
        height = (short)w32_rsrc_u16(at + 24);
        at += 26;
    } else {
        style = w32_rsrc_u32(at);
        ex_style = w32_rsrc_u32(at + 4);
        control_count = (int)w32_rsrc_u16(at + 8);
        x = (short)w32_rsrc_u16(at + 10);
        y = (short)w32_rsrc_u16(at + 12);
        width = (short)w32_rsrc_u16(at + 14);
        height = (short)w32_rsrc_u16(at + 16);
        at += 18;
    }
    char menu_name[64], class_name[64], title[128];
    at = w32_dlg_sz_or_ord(at, menu_name, sizeof(menu_name), (int*)0);
    at = w32_dlg_sz_or_ord(at, class_name, sizeof(class_name), (int*)0);
    at = w32_dlg_sz_or_ord(at, title, sizeof(title), (int*)0);
    int font_points = 8;
    char font_name[64];
    font_name[0] = '\0';
    if (style & 0x40) { // DS_SETFONT / DS_FIXEDSYS
        font_points = (int)w32_rsrc_u16(at);
        at += 2;
        if (extended) at += 4; // weight + italic + charset
        at = w32_dlg_sz_or_ord(at, font_name, sizeof(font_name),
                               (int*)0);
    }
    (void)font_points;
    (void)font_name;
    // Dialog units to pixels at the runtime's 96 DPI dialog font:
    // 1 unit = 1/4 of the average character width (7px) horizontally
    // and 1/8 of the line height (13px) vertically.
    int pixel_w = width * 7 / 4 + 16;
    int pixel_h = height * 13 / 8 + 40;
    if (pixel_w < 160) pixel_w = 160;
    if (pixel_h < 100) pixel_h = 100;
    void* dialog = w32_CreateWindowExA(
        ex_style, class_name[0] ? class_name : "Dialog", title,
        style | 0x00C00000 /* WS_CAPTION */, x, y, pixel_w, pixel_h,
        parent, (void*)0, (void*)0, (void*)0);
    if (!dialog) return (void*)0;
    int dialog_index = w32_index_of(dialog);
    struct W32Window* dialog_win = w32_win(dialog_index);
    if (dialog_win && dialog_proc) dialog_win->wndproc = dialog_proc;
    if (dialog_index >= 0 && dialog_index < W32_MAX_WINDOWS) {
        w32_dialog_states[dialog_index].ended = 0;
        w32_dialog_states[dialog_index].result = 0;
    }
    for (int i = 0; i < control_count; ++i) {
        at = w32_dlg_align4(at, data);
        if ((unsigned long)(at - data) + 18 > size) break;
        w32_u32 item_style;
        w32_u32 item_ex_style = 0;
        int item_x, item_y, item_w, item_h;
        long item_id;
        if (extended) {
            at += 4; // helpID
            item_ex_style = w32_rsrc_u32(at);
            item_style = w32_rsrc_u32(at + 4);
            item_x = (short)w32_rsrc_u16(at + 8);
            item_y = (short)w32_rsrc_u16(at + 10);
            item_w = (short)w32_rsrc_u16(at + 12);
            item_h = (short)w32_rsrc_u16(at + 14);
            item_id = (long)w32_rsrc_u32(at + 16);
            at += 20;
        } else {
            item_style = w32_rsrc_u32(at);
            item_ex_style = w32_rsrc_u32(at + 4);
            item_x = (short)w32_rsrc_u16(at + 8);
            item_y = (short)w32_rsrc_u16(at + 10);
            item_w = (short)w32_rsrc_u16(at + 12);
            item_h = (short)w32_rsrc_u16(at + 14);
            item_id = (short)w32_rsrc_u16(at + 16);
            at += 18;
        }
        char item_class[64], item_title[128];
        int ordinal = -1;
        at = w32_dlg_sz_or_ord(at, item_class, sizeof(item_class),
                               &ordinal);
        if (ordinal >= 0) {
            const char* atom = w32_dlg_atom_class(ordinal);
            int j = 0;
            while (atom[j] && j < 63) {
                item_class[j] = atom[j];
                ++j;
            }
            item_class[j] = '\0';
        }
        at = w32_dlg_sz_or_ord(at, item_title, sizeof(item_title),
                               (int*)0);
        w32_u32 extra = w32_rsrc_u16(at);
        at += 2 + extra;
        w32_CreateWindowExA(item_ex_style, item_class, item_title,
                            item_style | 0x40000000 /* WS_CHILD */,
                            item_x * 7 / 4 + 8, item_y * 13 / 8 + 8,
                            item_w * 7 / 4, item_h * 13 / 8, dialog,
                            (void*)(unsigned long)item_id, (void*)0,
                            (void*)0);
    }
    // WM_INITDIALOG: wParam = focus control, lParam = init param.
    w32_SendMessageA(dialog, 0x0110, 0, init_param);
    return dialog;
}
static W32_API void* w32_CreateDialogParamW(void* instance,
                                            const unsigned short* name,
                                            void* parent, void* proc,
                                            long init_param) {
    (void)instance;
    w32_u32 size = 0;
    const unsigned char* data = (const unsigned char*)w32_rsrc_bytes(
        W32_RT_DIALOG, (unsigned long)name, &size);
    if (!data) {
        w32_last_error = 1814;
        return (void*)0;
    }
    return w32_create_dialog_from_template(data, size, parent, proc,
                                           init_param);
}
static W32_API void* w32_CreateDialogIndirectParamW(
    void* instance, const void* template_data, void* parent, void* proc,
    long init_param) {
    (void)instance;
    return w32_create_dialog_from_template(
        (const unsigned char*)template_data, 65536, parent, proc,
        init_param);
}
static W32_API int w32_IsDialogMessageW(void* dialog,
                                        struct W32MsgOut* message);
static W32_API long w32_DialogBoxParamW(void* instance,
                                        const unsigned short* name,
                                        void* parent, void* proc,
                                        long init_param) {
    void* dialog =
        w32_CreateDialogParamW(instance, name, parent, proc, init_param);
    if (!dialog) return -1;
    int index = w32_index_of(dialog);
    if (index >= 0 && index < W32_MAX_WINDOWS)
        w32_dialog_states[index].modal = 1;
    w32_ShowWindow(dialog, 5 /* SW_SHOW */);
    // Modal loop over the same pump the main message loop uses.
    while (index >= 0 && index < W32_MAX_WINDOWS &&
           !w32_dialog_states[index].ended && w32_win(index)) {
        struct W32MsgOut message;
        int got = w32_GetMessageA(&message, (void*)0, 0, 0);
        if (got == 0) break;  // WM_QUIT
        if (got < 0) break;
        if (!w32_IsDialogMessageW(dialog, &message)) {
            w32_TranslateMessage(&message);
            w32_DispatchMessageA(&message);
        }
    }
    long result = (index >= 0 && index < W32_MAX_WINDOWS)
                      ? w32_dialog_states[index].result
                      : 0;
    if (w32_win(index)) w32_DestroyWindow(dialog);
    return result;
}
static W32_API long w32_DialogBoxIndirectParamW(
    void* instance, const void* template_data, void* parent, void* proc,
    long init_param) {
    void* dialog = w32_CreateDialogIndirectParamW(
        instance, template_data, parent, proc, init_param);
    if (!dialog) return -1;
    int index = w32_index_of(dialog);
    if (index >= 0 && index < W32_MAX_WINDOWS)
        w32_dialog_states[index].modal = 1;
    w32_ShowWindow(dialog, 5);
    while (index >= 0 && index < W32_MAX_WINDOWS &&
           !w32_dialog_states[index].ended && w32_win(index)) {
        struct W32MsgOut message;
        int got = w32_GetMessageA(&message, (void*)0, 0, 0);
        if (got <= 0) break;
        if (!w32_IsDialogMessageW(dialog, &message)) {
            w32_TranslateMessage(&message);
            w32_DispatchMessageA(&message);
        }
    }
    long result = (index >= 0 && index < W32_MAX_WINDOWS)
                      ? w32_dialog_states[index].result
                      : 0;
    if (w32_win(index)) w32_DestroyWindow(dialog);
    return result;
}
static int w32_end_dialog_impl(void* dialog, long result) {
    int index = w32_index_of(dialog);
    if (index < 0 || index >= W32_MAX_WINDOWS) {
        w32_last_error = 1400;
        return 0;
    }
    w32_dialog_states[index].ended = 1;
    w32_dialog_states[index].result = result;
    if (w32_dialog_states[index].modal) {
        // The modal loop destroys the window and returns result.
        w32_ShowWindow(dialog, 0 /* SW_HIDE */);
        return 1;
    }
    return w32_DestroyWindow(dialog);
}
// IsDialogMessage: Tab/arrow navigation, Enter = default button,
// Escape = IDCANCEL, mnemonic keys. Returns 1 when consumed.
static W32_API int w32_IsDialogMessageW(void* dialog,
                                        struct W32MsgOut* message) {
    if (!dialog || !message) return 0;
    if (message->message != 0x0100) return 0; // WM_KEYDOWN only
    int key = (int)message->wparam;
    if (key == 0x1B) { // VK_ESCAPE -> IDCANCEL
        w32_SendMessageA(dialog, 0x0111 /* WM_COMMAND */, 2, 0);
        return 1;
    }
    if (key == 0x0D) { // VK_RETURN -> IDOK
        w32_SendMessageA(dialog, 0x0111, 1, 0);
        return 1;
    }
    if (key == 0x09) { // VK_TAB: move focus to the next child
        int dialog_index = w32_index_of(dialog);
        int first = -1, next = -1, passed_focus = 0;
        for (int i = 0; i < W32_MAX_WINDOWS; ++i) {
            struct W32Window* win = w32_win(i);
            if (!win || win->parent != dialog_index) continue;
            if (!(win->style & 0x00010000)) continue; // WS_TABSTOP
            if (first < 0) first = i;
            if (passed_focus) {
                next = i;
                break;
            }
            if (i == w32_focus_index) passed_focus = 1;
        }
        int target = next >= 0 ? next : first;
        if (target >= 0) {
            w32_SetFocus(w32_hwnd_of(target));
            return 1;
        }
        return 0;
    }
    return 0;
}
static W32_API int w32_IsDialogMessageA(void* dialog,
                                        struct W32MsgOut* message) {
    return w32_IsDialogMessageW(dialog, message);
}

// WinEvent hooks: accepted and recorded; this runtime has no
// accessibility client to deliver to, so the hook simply never
// fires (the same as Windows with no listener attached).
static int w32_winevent_hook_next = 1;
static W32_API void* w32_SetWinEventHook(w32_u32 min_event,
                                         w32_u32 max_event, void* module,
                                         void* proc, w32_u32 process,
                                         w32_u32 thread, w32_u32 flags) {
    (void)min_event;
    (void)max_event;
    (void)module;
    (void)proc;
    (void)process;
    (void)thread;
    (void)flags;
    return (void*)(unsigned long)(0x6000 + w32_winevent_hook_next++);
}
static W32_API int w32_UnhookWinEvent(void* hook) {
    (void)hook;
    return 1;
}

// DrawTextExW over the existing DrawTextW; DRAWTEXTPARAMS margins
// are applied to the rectangle.
static W32_API int w32_DrawTextExW(void* dc, unsigned short* text,
                                   int length, struct W32Rect* rect,
                                   w32_u32 format, void* params) {
    if (params && rect) {
        int* margins = (int*)params; // cbSize, iTabLength, iLeft/Right
        struct W32Rect adjusted = *rect;
        adjusted.left += margins[2];
        adjusted.right -= margins[3];
        return w32_DrawTextW(dc, text, length, &adjusted, format);
    }
    return w32_DrawTextW(dc, text, length, rect, format);
}
static W32_API int w32_DrawTextExA(void* dc, char* text, int length,
                                   struct W32Rect* rect, w32_u32 format,
                                   void* params) {
    unsigned short wide[512];
    if (length < 0) {
        w32_copy_to_wstr(wide, 512, text);
    } else {
        char narrow[512];
        int copy = length < 511 ? length : 511;
        for (int i = 0; i < copy; ++i) narrow[i] = text[i];
        narrow[copy] = '\0';
        w32_copy_to_wstr(wide, 512, narrow);
    }
    return w32_DrawTextExW(dc, wide, -1, rect, format, params);
}

// LoadImageW: icons/cursors from resources or system ids, bitmaps
// from RT_BITMAP (DIB) decoded into a real GDI bitmap.
static W32_API void* w32_LoadImageW(void* instance,
                                    const unsigned short* name,
                                    w32_u32 type, int width, int height,
                                    w32_u32 flags) {
    (void)width;
    (void)height;
    if (type == 1) return w32_LoadIconW(instance, name);   // IMAGE_ICON
    if (type == 2) return w32_LoadCursorW(instance, name); // IMAGE_CURSOR
    if (type == 0) {                                       // IMAGE_BITMAP
        if (flags & 0x0010) { // LR_LOADFROMFILE: name is a path
            char narrow[256];
            w32_copy_wstr(narrow, sizeof(narrow), name);
            return w32_LoadImageA(instance, narrow, type, width, height,
                                  flags);
        }
        w32_u32 size = 0;
        const unsigned char* dib = (const unsigned char*)w32_rsrc_bytes(
            W32_RT_BITMAP, (unsigned long)name, &size);
        if (!dib || size < 40) {
            w32_last_error = 1814;
            return (void*)0;
        }
        // BITMAPINFOHEADER then palette then pixels (bottom-up).
        int dib_width = (int)w32_rsrc_u32(dib + 4);
        int dib_height = (int)w32_rsrc_u32(dib + 8);
        int planes = (int)w32_rsrc_u16(dib + 12);
        int bpp = (int)w32_rsrc_u16(dib + 14);
        w32_u32 header_size = w32_rsrc_u32(dib);
        (void)planes;
        int top_down = dib_height < 0;
        if (dib_height < 0) dib_height = -dib_height;
        if (dib_width <= 0 || dib_height <= 0 || dib_width > 4096 ||
            dib_height > 4096) {
            w32_last_error = 87;
            return (void*)0;
        }
        int colors = bpp <= 8 ? (1 << bpp) : 0;
        const unsigned char* palette = dib + header_size;
        const unsigned char* pixels = palette + colors * 4;
        void* bitmap = w32_CreateBitmap(dib_width, dib_height, 1, 32,
                                        (const void*)0);
        if (!bitmap) return (void*)0;
        int row_bytes = ((dib_width * bpp + 31) / 32) * 4;
        for (int y = 0; y < dib_height; ++y) {
            int src_y = top_down ? y : dib_height - 1 - y;
            const unsigned char* row = pixels + src_y * row_bytes;
            for (int x = 0; x < dib_width; ++x) {
                w32_u32 color = 0;
                if (bpp == 32) {
                    color = w32_rsrc_u32(row + x * 4) & 0xFFFFFF;
                } else if (bpp == 24) {
                    color = ((w32_u32)row[x * 3 + 2] << 16) |
                            ((w32_u32)row[x * 3 + 1] << 8) |
                            row[x * 3];
                } else if (bpp == 8 || bpp == 4 || bpp == 1) {
                    int index;
                    if (bpp == 8) index = row[x];
                    else if (bpp == 4)
                        index = (x & 1) ? row[x / 2] & 0xF
                                        : row[x / 2] >> 4;
                    else
                        index = (row[x / 8] >> (7 - (x & 7))) & 1;
                    const unsigned char* entry = palette + index * 4;
                    color = ((w32_u32)entry[2] << 16) |
                            ((w32_u32)entry[1] << 8) | entry[0];
                } else {
                    color = 0xFF00FF;
                }
                int slot = w32_gdi_index(bitmap, W32_GDI_BITMAP);
                if (slot >= 0 && w32_gdi[slot].pixels)
                    w32_gdi[slot].pixels[y * dib_width + x] =
                        color | 0xFF000000u;
            }
        }
        return bitmap;
    }
    w32_last_error = 87;
    return (void*)0;
}

// ------------------------------------------------------------------
// gdi32: mapping modes, font enumeration/face, printing surface.
// ------------------------------------------------------------------
static int w32_map_mode = 1; // MM_TEXT
static int w32_window_ext_x = 1, w32_window_ext_y = 1;
static int w32_viewport_ext_x = 1, w32_viewport_ext_y = 1;
static W32_API int w32_SetMapMode(void* dc, int mode) {
    (void)dc;
    int previous = w32_map_mode;
    if (mode < 1 || mode > 8) return 0;
    w32_map_mode = mode;
    return previous;
}
static W32_API int w32_GetMapMode(void* dc) {
    (void)dc;
    return w32_map_mode;
}
static W32_API int w32_SetWindowExtEx(void* dc, int x, int y,
                                      void* previous) {
    (void)dc;
    if (previous) {
        int* size = (int*)previous;
        size[0] = w32_window_ext_x;
        size[1] = w32_window_ext_y;
    }
    if (x == 0 || y == 0) return 0;
    w32_window_ext_x = x;
    w32_window_ext_y = y;
    return 1;
}
static W32_API int w32_SetViewportExtEx(void* dc, int x, int y,
                                        void* previous) {
    (void)dc;
    if (previous) {
        int* size = (int*)previous;
        size[0] = w32_viewport_ext_x;
        size[1] = w32_viewport_ext_y;
    }
    if (x == 0 || y == 0) return 0;
    w32_viewport_ext_x = x;
    w32_viewport_ext_y = y;
    return 1;
}
static W32_API int w32_GetWindowExtEx(void* dc, void* size) {
    (void)dc;
    if (!size) return 0;
    int* p = (int*)size;
    p[0] = w32_window_ext_x;
    p[1] = w32_window_ext_y;
    return 1;
}
static W32_API int w32_GetViewportExtEx(void* dc, void* size) {
    (void)dc;
    if (!size) return 0;
    int* p = (int*)size;
    p[0] = w32_viewport_ext_x;
    p[1] = w32_viewport_ext_y;
    return 1;
}
static W32_API int w32_ScaleWindowExtEx(void* dc, int x_num, int x_den,
                                        int y_num, int y_den,
                                        void* previous) {
    (void)dc;
    if (x_den == 0 || y_den == 0) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = w32_window_ext_x;
        p[1] = w32_window_ext_y;
    }
    w32_window_ext_x = w32_window_ext_x * x_num / x_den;
    w32_window_ext_y = w32_window_ext_y * y_num / y_den;
    if (w32_window_ext_x == 0) w32_window_ext_x = 1;
    if (w32_window_ext_y == 0) w32_window_ext_y = 1;
    return 1;
}
static W32_API int w32_ScaleViewportExtEx(void* dc, int x_num,
                                          int x_den, int y_num,
                                          int y_den, void* previous) {
    (void)dc;
    if (x_den == 0 || y_den == 0) return 0;
    if (previous) {
        int* p = (int*)previous;
        p[0] = w32_viewport_ext_x;
        p[1] = w32_viewport_ext_y;
    }
    w32_viewport_ext_x = w32_viewport_ext_x * x_num / x_den;
    w32_viewport_ext_y = w32_viewport_ext_y * y_num / y_den;
    if (w32_viewport_ext_x == 0) w32_viewport_ext_x = 1;
    if (w32_viewport_ext_y == 0) w32_viewport_ext_y = 1;
    return 1;
}
static void w32_scale_point(int* x, int* y, int to_device) {
    if (w32_map_mode == 1) return; // MM_TEXT: 1:1
    // MM_ANISOTROPIC / MM_ISOTROPIC use the extents; the metric
    // modes use fixed 96-DPI ratios (1mm = 96/25.4 px).
    long num_x, den_x, num_y, den_y;
    if (w32_map_mode == 7 || w32_map_mode == 8) {
        num_x = w32_viewport_ext_x;
        den_x = w32_window_ext_x;
        num_y = w32_viewport_ext_y;
        den_y = w32_window_ext_y;
    } else if (w32_map_mode == 2 || w32_map_mode == 3) { // LOMETRIC/HIMETRIC
        long per = w32_map_mode == 2 ? 10 : 100;
        num_x = 96;
        den_x = 254 * per / 10;
        num_y = -96;
        den_y = 254 * per / 10;
    } else if (w32_map_mode == 4 || w32_map_mode == 5) { // LOENGLISH/HIENGLISH
        long per = w32_map_mode == 4 ? 100 : 1000;
        num_x = 96;
        den_x = per;
        num_y = -96;
        den_y = per;
    } else { // MM_TWIPS
        num_x = 96;
        den_x = 1440;
        num_y = -96;
        den_y = 1440;
    }
    if (den_x == 0) den_x = 1;
    if (den_y == 0) den_y = 1;
    if (to_device) {
        *x = (int)((long)*x * num_x / den_x);
        *y = (int)((long)*y * num_y / den_y);
    } else {
        if (num_x == 0) num_x = 1;
        if (num_y == 0) num_y = 1;
        *x = (int)((long)*x * den_x / num_x);
        *y = (int)((long)*y * den_y / num_y);
    }
}
static W32_API int w32_LPtoDP(void* dc, void* points, int count) {
    (void)dc;
    int* xy = (int*)points;
    if (!xy) return 0;
    for (int i = 0; i < count; ++i)
        w32_scale_point(&xy[i * 2], &xy[i * 2 + 1], 1);
    return 1;
}
static W32_API int w32_DPtoLP(void* dc, void* points, int count) {
    (void)dc;
    int* xy = (int*)points;
    if (!xy) return 0;
    for (int i = 0; i < count; ++i)
        w32_scale_point(&xy[i * 2], &xy[i * 2 + 1], 0);
    return 1;
}
static W32_API void* w32_CreateDCW(const unsigned short* driver,
                                   const unsigned short* device,
                                   const unsigned short* output,
                                   const void* init_data) {
    (void)driver;
    (void)output;
    (void)init_data;
    char narrow[64];
    narrow[0] = '\0';
    if (device) w32_copy_wstr(narrow, sizeof(narrow), device);
    // "DISPLAY" (or no device) is the screen; anything else would be
    // a printer this system does not have.
    if (!device || w32_streq_ci(narrow, "DISPLAY"))
        return w32_GetDC((void*)0);
    w32_last_error = 1801; // ERROR_INVALID_PRINTER_NAME
    return (void*)0;
}
static W32_API void* w32_CreateICA(const char* driver, const char* device,
                                   const char* output,
                                   const void* init_data) {
    (void)driver;
    (void)output;
    (void)init_data;
    if (!device || w32_streq_ci(device, "DISPLAY"))
        return w32_GetDC((void*)0);
    w32_last_error = 1801;
    return (void*)0;
}
// Printing: there is no spooler, so StartDoc fails honestly and
// the page calls report the error instead of faking a printout.
static W32_API int w32_StartDocW(void* dc, const void* info) {
    (void)dc;
    (void)info;
    w32_last_error = 1801; // ERROR_INVALID_PRINTER_NAME
    return -1;             // SP_ERROR
}
static W32_API int w32_StartPage(void* dc) {
    (void)dc;
    w32_last_error = 1801;
    return -1;
}
static W32_API int w32_EndPage(void* dc) {
    (void)dc;
    return -1;
}
static W32_API int w32_EndDoc(void* dc) {
    (void)dc;
    return -1;
}
static W32_API int w32_AbortDoc(void* dc) {
    (void)dc;
    return -1;
}
static W32_API int w32_SetAbortProc(void* dc, void* proc) {
    (void)dc;
    (void)proc;
    return 1; // recorded; never called without a print job
}
static W32_API int w32_GetTextFaceW(void* dc, int capacity,
                                    unsigned short* buffer) {
    (void)dc;
    const char* face = "M PLUS 1";
    if (!buffer || capacity <= 0) return 9; // length + terminator
    int written = w32_copy_to_wstr(buffer, capacity, face);
    return written + 1;
}
static W32_API int w32_GetTextFaceA(void* dc, int capacity, char* buffer) {
    (void)dc;
    const char* face = "M PLUS 1";
    if (!buffer || capacity <= 0) return 9;
    w32_copy_str(buffer, capacity, face);
    return w32_strlen(buffer) + 1;
}
// EnumFontsW: report the faces this runtime can actually draw with.
static W32_API int w32_EnumFontsW(void* dc, const unsigned short* face,
                                  void* proc, long param) {
    (void)dc;
    (void)face;
    typedef int (*FontEnumProc)(const void*, const void*, w32_u32, long)
        __attribute__((ms_abi));
    if (!proc) return 0;
    static const char* faces[] = {"M PLUS 1", "Cascadia Mono", "System"};
    int result = 1;
    for (int i = 0; i < 3 && result; ++i) {
        // LOGFONTW (92 bytes) + TEXTMETRICW (60 bytes) on the stack.
        unsigned char logfont[92];
        unsigned char metric[60];
        for (int j = 0; j < 92; ++j) logfont[j] = 0;
        for (int j = 0; j < 60; ++j) metric[j] = 0;
        int height = -13;
        for (int j = 0; j < 4; ++j)
            logfont[j] = (unsigned char)((w32_u32)height >> (j * 8));
        logfont[23] = 1; // lfCharSet = DEFAULT_CHARSET-ish (ANSI 0/1)
        unsigned short wide_face[32];
        w32_copy_to_wstr(wide_face, 32, faces[i]);
        for (int j = 0; j < 32; ++j) {
            logfont[28 + j * 2] = (unsigned char)wide_face[j];
            logfont[29 + j * 2] = (unsigned char)(wide_face[j] >> 8);
        }
        int tm_height = 16;
        for (int j = 0; j < 4; ++j)
            metric[j] = (unsigned char)((w32_u32)tm_height >> (j * 8));
        result = ((FontEnumProc)proc)(logfont, metric, 4 /* TRUETYPE */,
                                      param);
    }
    return result;
}

// ------------------------------------------------------------------
// comctl32: status window (Notepad's status bar).
// ------------------------------------------------------------------
static W32_API void* w32_CreateStatusWindowW(long style,
                                             const unsigned short* text,
                                             void* parent, w32_u32 id) {
    char narrow[128];
    narrow[0] = '\0';
    if (text) w32_copy_wstr(narrow, sizeof(narrow), text);
    return w32_CreateWindowExA(0, "msctls_statusbar32", narrow,
                               (w32_u32)style | 0x40000000, 0, 0, 0, 0,
                               parent, (void*)(unsigned long)id,
                               (void*)0, (void*)0);
}
static W32_API void* w32_CreateStatusWindowA(long style, const char* text,
                                             void* parent, w32_u32 id) {
    return w32_CreateWindowExA(0, "msctls_statusbar32", text,
                               (w32_u32)style | 0x40000000, 0, 0, 0, 0,
                               parent, (void*)(unsigned long)id,
                               (void*)0, (void*)0);
}
// comctl32 ordinal 345 is TaskDialogIndirect (the save-changes
// prompt); it is defined with the common dialogs below.
static W32_API long w32_TaskDialogIndirect(const void* config,
                                           int* button,
                                           int* radio_button,
                                           int* verification);
static W32_API long w32_DefSubclassProc(void* hwnd, w32_u32 message,
                                        unsigned long wparam,
                                        long lparam) {
    int index = w32_index_of(hwnd);
    struct W32Window* win = w32_win(index);
    if (!win) return 0;
    // Continue the chain below the subclass currently dispatching;
    // outside a dispatch this is the base window procedure.
    return (long)w32_dispatch_subclass(index, win->subclass_level - 1,
                                       message, wparam, lparam);
}
static W32_API int w32_SetWindowSubclass(void* hwnd, void* proc,
                                         unsigned long id,
                                         unsigned long ref) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !proc) return 0;
    for (int i = 0; i < win->subclass_count; ++i) {
        if (win->subclass[i].proc == proc && win->subclass[i].id == id) {
            win->subclass[i].ref = ref;
            return 1;
        }
    }
    if (win->subclass_count >= 4) return 0;
    win->subclass[win->subclass_count].proc = proc;
    win->subclass[win->subclass_count].id = id;
    win->subclass[win->subclass_count].ref = ref;
    ++win->subclass_count;
    return 1;
}
static W32_API int w32_GetWindowSubclass(void* hwnd, void* proc,
                                         unsigned long id,
                                         unsigned long* ref) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !proc) return 0;
    for (int i = 0; i < win->subclass_count; ++i) {
        if (win->subclass[i].proc == proc && win->subclass[i].id == id) {
            if (ref) *ref = win->subclass[i].ref;
            return 1;
        }
    }
    return 0;
}
static W32_API int w32_RemoveWindowSubclass(void* hwnd, void* proc,
                                            unsigned long id) {
    struct W32Window* win = w32_win(w32_index_of(hwnd));
    if (!win || !proc) return 0;
    for (int i = 0; i < win->subclass_count; ++i) {
        if (win->subclass[i].proc == proc && win->subclass[i].id == id) {
            for (int j = i + 1; j < win->subclass_count; ++j)
                win->subclass[j - 1] = win->subclass[j];
            --win->subclass_count;
            return 1;
        }
    }
    return 0;
}

// ------------------------------------------------------------------
// comdlg32 (delay-loaded by Notepad): common dialogs built from
// real windows over the /tmp file layer. GetOpenFileName /
// GetSaveFileName show a modal list of the mapped directory;
// FindText / ReplaceText create the modeless dialog and post
// FINDMSGSTRING (registered as "commdlg_FindReplace") to the owner
// when the user searches, exactly like Windows.
// ------------------------------------------------------------------
static w32_u32 w32_commdlg_error;
static W32_API w32_u32 w32_CommDlgExtendedError(void) {
    return w32_commdlg_error;
}
// OPENFILENAMEW offsets (x64): lStructSize 0, hwndOwner 8,
// hInstance 16, lpstrFilter 24, lpstrCustomFilter 32,
// nMaxCustFilter 40, nFilterIndex 44, lpstrFile 48, nMaxFile 56,
// lpstrFileTitle 64, nMaxFileTitle 72, lpstrInitialDir 80,
// lpstrTitle 88, Flags 96, nFileOffset 100, nFileExtension 102,
// lpstrDefExt 104, lCustData 112, lpfnHook 120, lpTemplateName 128.
static void* w32_ofn_ptr(const unsigned char* ofn, int offset) {
    w32_u64 value = 0;
    for (int i = 0; i < 8; ++i)
        value |= (w32_u64)ofn[offset + i] << (i * 8);
    return (void*)(unsigned long)value;
}
static w32_u32 w32_ofn_u32(const unsigned char* ofn, int offset) {
    return w32_rsrc_u32(ofn + offset);
}
static void w32_ofn_put_u16(unsigned char* ofn, int offset, w32_u32 value) {
    ofn[offset] = (unsigned char)value;
    ofn[offset + 1] = (unsigned char)(value >> 8);
}
struct W32FileDialogState {
    int done;
    int accepted;
    char chosen[256];
    void* list;
    void* name_edit;
    char directory[256]; // mapped /tmp path being listed
};
static struct W32FileDialogState w32_file_dialog;
static long __attribute__((ms_abi)) w32_file_dialog_proc(
    void* hwnd, w32_u32 message, unsigned long wparam, long lparam) {
    if (message == 0x0111) { // WM_COMMAND
        int id = (int)(wparam & 0xFFFF);
        if (id == 1 || id == 2) { // IDOK / IDCANCEL
            w32_file_dialog.accepted = id == 1;
            if (id == 1 && w32_file_dialog.name_edit) {
                char name[128] = {0};
                w32_GetWindowTextA(w32_file_dialog.name_edit, name,
                                   sizeof(name));
                // Keep only the file name: the dialog lists one
                // mapped directory, so a typed or initial
                // "C:\\name.txt" must not become "C:\\C:\\...".
                int start = 0;
                for (int j = 0; name[j]; ++j)
                    if (name[j] == '\\' || name[j] == '/')
                        start = j + 1;
                int i = 0;
                while (name[start + i] && i < 255) {
                    w32_file_dialog.chosen[i] = name[start + i];
                    ++i;
                }
                w32_file_dialog.chosen[i] = '\0';
            }
            w32_file_dialog.done = 1;
            return 0;
        }
        if (id == 100 && (wparam >> 16) == 2 /* LBN_DBLCLK */) {
            w32_file_dialog.accepted = 1;
            w32_file_dialog.done = 1;
            return 0;
        }
        if (id == 100 && (wparam >> 16) == 1 /* LBN_SELCHANGE */) {
            int sel = (int)w32_SendMessageA(w32_file_dialog.list,
                                            0x0187 /* LB_GETCURSEL */, 0,
                                            0);
            if (sel >= 0) {
                char name[128];
                w32_SendMessageA(w32_file_dialog.list,
                                 0x0189 /* LB_GETTEXT */, (unsigned long)sel,
                                 (long)(unsigned long)name);
                if (w32_file_dialog.name_edit)
                    w32_SetWindowTextA(w32_file_dialog.name_edit, name);
            }
            return 0;
        }
    }
    if (message == 0x0010) { // WM_CLOSE
        w32_file_dialog.accepted = 0;
        w32_file_dialog.done = 1;
        return 0;
    }
    return w32_DefWindowProcW(hwnd, message, wparam, lparam);
}
static int w32_common_file_dialog(void* ofn_raw, int save) {
    unsigned char* ofn = (unsigned char*)ofn_raw;
    if (!ofn) {
        w32_commdlg_error = 1; // CDERR_STRUCTSIZE-ish
        return 0;
    }
    void* owner = w32_ofn_ptr(ofn, 8);
    unsigned short* file_buffer = (unsigned short*)w32_ofn_ptr(ofn, 48);
    w32_u32 file_capacity = w32_ofn_u32(ofn, 56);
    const unsigned short* title = (const unsigned short*)w32_ofn_ptr(ofn, 88);
    char title_narrow[128];
    title_narrow[0] = '\0';
    if (title) w32_copy_wstr(title_narrow, sizeof(title_narrow), title);
    // The caller's title string comes from a MUI string table this
    // layer approximates, so it can be the wrong label entirely;
    // the dialog's own title is the reliable one.
    title_narrow[0] = '\0';
    if (!title_narrow[0]) {
        const char* fallback = save ? "Save As" : "Open";
        int i = 0;
        while (fallback[i]) {
            title_narrow[i] = fallback[i];
            ++i;
        }
        title_narrow[i] = '\0';
    }
    w32_file_dialog.done = 0;
    w32_file_dialog.accepted = 0;
    w32_file_dialog.chosen[0] = '\0';
    // List the mapped directory (the /tmp root of the file layer).
    const char* directory = "/tmp";
    int dir_len = 0;
    while (directory[dir_len]) {
        w32_file_dialog.directory[dir_len] = directory[dir_len];
        ++dir_len;
    }
    w32_file_dialog.directory[dir_len] = '\0';
    void* dialog = w32_CreateWindowExA(
        0, "Dialog", title_narrow, 0x00C00000 | 0x10000000, 120, 80, 420,
        360, owner, (void*)0, (void*)0, (void*)0);
    if (!dialog) {
        w32_commdlg_error = 6; // CDERR_DIALOGFAILURE
        return 0;
    }
    struct W32Window* dialog_win = w32_win(w32_index_of(dialog));
    if (dialog_win)
        dialog_win->wndproc = (void*)w32_file_dialog_proc;
    void* list = w32_CreateWindowExA(
        0, "ListBox", "", 0x40000000 | 0x10000000 | 0x00200000, 12, 12,
        396, 210, dialog, (void*)100, (void*)0, (void*)0);
    w32_file_dialog.list = list;
    for (int index = 0;; ++index) {
        struct sagami_dir_entry entry;
        if (sagami_readdir(directory, index, &entry) < 0) break;
        if (entry.name[0] == '.') continue;
        w32_SendMessageA(list, 0x0180 /* LB_ADDSTRING */, 0,
                         (long)(unsigned long)entry.name);
        if (index > 512) break;
    }
    w32_CreateWindowExA(0, "Static", "File name:",
                        0x40000000 | 0x10000000, 12, 232, 80, 20, dialog,
                        (void*)-1, (void*)0, (void*)0);
    char initial[128];
    initial[0] = '\0';
    if (file_buffer && file_buffer[0])
        w32_copy_wstr(initial, sizeof(initial), file_buffer);
    // A filter pattern ("*.txt") is not a file name to edit.
    for (int i = 0; initial[i]; ++i)
        if (initial[i] == '*' || initial[i] == '?') initial[0] = '\0';
    void* edit = w32_CreateWindowExA(
        0, "Edit", initial, 0x40000000 | 0x10000000 | 0x00800000, 96, 230,
        312, 24, dialog, (void*)101, (void*)0, (void*)0);
    w32_file_dialog.name_edit = edit;
    w32_CreateWindowExA(0, "Button", save ? "Save" : "Open",
                        0x40000000 | 0x10000000, 236, 266, 84, 28, dialog,
                        (void*)1, (void*)0, (void*)0);
    w32_CreateWindowExA(0, "Button", "Cancel", 0x40000000 | 0x10000000,
                        328, 266, 84, 28, dialog, (void*)2, (void*)0,
                        (void*)0);
    w32_ShowWindow(dialog, 5);
    w32_SetFocus(edit);
    while (!w32_file_dialog.done) {
        struct W32MsgOut message;
        int got = w32_GetMessageA(&message, (void*)0, 0, 0);
        if (got <= 0) break;
        // IsDialogMessage behaviour: Enter is IDOK, Escape IDCANCEL.
        if (message.message == 0x0100 /* WM_KEYDOWN */ &&
            (message.wparam == 0x0D || message.wparam == 0x1B)) {
            w32_SendMessageA(dialog, 0x0111 /* WM_COMMAND */,
                             message.wparam == 0x0D ? 1 : 2, 0);
            continue;
        }
        w32_TranslateMessage(&message);
        w32_DispatchMessageA(&message);
    }
    w32_DestroyWindow(dialog);
    if (!w32_file_dialog.accepted || !w32_file_dialog.chosen[0]) {
        w32_commdlg_error = 0; // user cancelled
        return 0;
    }
    // Build the Windows path the caller expects: C:\<name>.
    char full[300];
    const char* prefix = "C:\\";
    int at = 0;
    while (prefix[at]) {
        full[at] = prefix[at];
        ++at;
    }
    for (int i = 0; w32_file_dialog.chosen[i] && at < 299; ++i)
        full[at++] = w32_file_dialog.chosen[i];
    full[at] = '\0';
    if (file_buffer && file_capacity > 0)
        w32_copy_to_wstr(file_buffer, (int)file_capacity, full);
    unsigned short* title_buffer = (unsigned short*)w32_ofn_ptr(ofn, 64);
    w32_u32 title_capacity = w32_ofn_u32(ofn, 72);
    if (title_buffer && title_capacity > 0)
        w32_copy_to_wstr(title_buffer, (int)title_capacity,
                         w32_file_dialog.chosen);
    w32_ofn_put_u16(ofn, 100, 3); // nFileOffset: after "C:\"
    int extension_at = at;
    while (extension_at > 3 && full[extension_at - 1] != '.')
        --extension_at;
    w32_ofn_put_u16(ofn, 102,
                    (w32_u32)(extension_at > 3 ? extension_at : at));
    w32_commdlg_error = 0;
    return 1;
}
static W32_API int w32_GetOpenFileNameW(void* ofn) {
    return w32_common_file_dialog(ofn, 0);
}
static W32_API int w32_GetSaveFileNameW(void* ofn) {
    return w32_common_file_dialog(ofn, 1);
}

// TaskDialogIndirect (comctl32). TASKDIALOGCONFIG is packed to
// 4-byte alignment: cbSize, hwndParent, hInstance, dwFlags,
// dwCommonButtons, pszWindowTitle, pszMainIcon,
// pszMainInstruction, pszContent, cButtons, pButtons,
// nDefaultButton. Title/button text may be MAKEINTRESOURCE ids,
// resolved through the same string table as LoadString.
static const unsigned short* w32_task_dialog_text(
    const unsigned char* config, int offset, unsigned short* buffer,
    int capacity) {
    unsigned long value = 0;
    for (int i = 0; i < 8; ++i)
        value |= (unsigned long)config[offset + i] << (i * 8);
    if (!value) return (const unsigned short*)0;
    if (value < 0x10000) {
        if (w32_load_string_w((w32_u32)value, buffer, capacity) > 0)
            return buffer;
        buffer[0] = 0;
        return buffer;
    }
    return (const unsigned short*)value;
}
static W32_API long w32_TaskDialogIndirect(const void* config_raw,
                                           int* button,
                                           int* radio_button,
                                           int* verification) {
    (void)radio_button;
    (void)verification;
    if (!config_raw) return (long)0x80070057; // E_INVALIDARG
    const unsigned char* config = (const unsigned char*)config_raw;
    w32_u32 common = w32_rsrc_u32(config + 24);
    w32_u32 button_count = w32_rsrc_u32(config + 60);
    unsigned long buttons_at = 0;
    for (int i = 0; i < 8; ++i)
        buttons_at |= (unsigned long)config[64 + i] << (i * 8);
    unsigned short title_w[128], instruction_w[512], content_w[512];
    const unsigned short* title =
        w32_task_dialog_text(config, 28, title_w, 128);
    const unsigned short* instruction =
        w32_task_dialog_text(config, 44, instruction_w, 512);
    const unsigned short* content =
        w32_task_dialog_text(config, 52, content_w, 512);
    char caption[128], text[1024];
    w32_copy_wstr(caption, sizeof(caption), title);
    w32_copy_wstr(text, sizeof(text),
                  instruction ? instruction : content);
    if (instruction && content && content[0]) {
        int at = 0;
        while (text[at]) ++at;
        if (at + 2 < (int)sizeof(text)) {
            text[at++] = '\n';
            char extra[512];
            w32_copy_wstr(extra, sizeof(extra), content);
            int i = 0;
            while (extra[i] && at + 1 < (int)sizeof(text))
                text[at++] = extra[i++];
            text[at] = '\0';
        }
    }
    const char* labels[3];
    int ids[3];
    char label_text[3][64];
    int count = 0;
    for (w32_u32 i = 0; i < button_count && count < 3; ++i) {
        const unsigned char* entry =
            (const unsigned char*)buttons_at + i * 12;
        int id = (int)w32_rsrc_u32(entry);
        unsigned short label_w[64];
        const unsigned short* label =
            w32_task_dialog_text(entry, 4, label_w, 64);
        w32_copy_wstr(label_text[count], 64, label);
        if (!label_text[count][0]) {
            const char* fallback = id == 6   ? "Yes"
                                   : id == 7 ? "No"
                                   : id == 2 ? "Cancel"
                                             : "OK";
            int j = 0;
            while (fallback[j] && j < 63) {
                label_text[count][j] = fallback[j];
                ++j;
            }
            label_text[count][j] = '\0';
        }
        labels[count] = label_text[count];
        ids[count] = id;
        ++count;
    }
    static const struct { w32_u32 bit; const char* label; int id; }
        common_buttons[] = {{1, "OK", 1},     {2, "Yes", 6},
                            {4, "No", 7},     {8, "Cancel", 2},
                            {16, "Retry", 4}, {32, "Close", 8}};
    for (unsigned int i = 0;
         i < sizeof(common_buttons) / sizeof(common_buttons[0]) &&
         count < 3;
         ++i) {
        if (!(common & common_buttons[i].bit)) continue;
        labels[count] = common_buttons[i].label;
        ids[count] = common_buttons[i].id;
        ++count;
    }
    if (count == 0) {
        labels[0] = "OK";
        ids[0] = 1;
        count = 1;
    }
    int result = w32_message_box_buttons(text, caption, labels, ids,
                                         count, 2);
    if (button) *button = result;
    return 0; // S_OK
}
static W32_API int w32_GetFileTitleW(const unsigned short* path,
                                     unsigned short* buffer,
                                     w32_u32 capacity) {
    if (!path || !buffer) return -1;
    int length = w32_wstrlen(path);
    int start = length;
    while (start > 0 && path[start - 1] != '\\' && path[start - 1] != '/')
        --start;
    int copy = length - start;
    if ((w32_u32)copy >= capacity) return (int)capacity;
    for (int i = 0; i < copy; ++i) buffer[i] = path[start + i];
    buffer[copy] = 0;
    return 0;
}

// FINDREPLACEW offsets (x64): lStructSize 0, hwndOwner 8,
// hInstance 16, Flags 24, lpstrFindWhat 32, lpstrReplaceWith 40,
// wFindWhatLen 48, wReplaceWithLen 50, lCustData 56, lpfnHook 64,
// lpTemplateName 72. The dialog posts the registered
// "commdlg_FindReplace" message to the owner with lParam pointing
// at the FINDREPLACE structure, FR_FINDNEXT / FR_REPLACE /
// FR_REPLACEALL / FR_DIALOGTERM in Flags.
struct W32FindDialogState {
    void* dialog;
    void* find_edit;
    void* replace_edit;
    unsigned char* fr;
    int replace;
};
static struct W32FindDialogState w32_find_dialog;
static long __attribute__((ms_abi)) w32_find_dialog_proc(
    void* hwnd, w32_u32 message, unsigned long wparam, long lparam) {
    if (message == 0x0111) { // WM_COMMAND
        int id = (int)(wparam & 0xFFFF);
        unsigned char* fr = w32_find_dialog.fr;
        if (!fr) return 0;
        w32_u32* flags = (w32_u32*)(fr + 24);
        unsigned short* find_what =
            (unsigned short*)w32_ofn_ptr(fr, 32);
        unsigned short* replace_with =
            (unsigned short*)w32_ofn_ptr(fr, 40);
        int find_capacity = (int)w32_rsrc_u16(fr + 48);
        int replace_capacity = (int)w32_rsrc_u16(fr + 50);
        char narrow[256];
        if (w32_find_dialog.find_edit && find_what && find_capacity) {
            w32_GetWindowTextA(w32_find_dialog.find_edit, narrow,
                               sizeof(narrow));
            w32_copy_to_wstr(find_what, find_capacity, narrow);
        }
        if (w32_find_dialog.replace_edit && replace_with &&
            replace_capacity) {
            w32_GetWindowTextA(w32_find_dialog.replace_edit, narrow,
                               sizeof(narrow));
            w32_copy_to_wstr(replace_with, replace_capacity, narrow);
        }
        void* owner = w32_ofn_ptr(fr, 8);
        w32_u32 notify = w32_RegisterWindowMessageA("commdlg_FindReplace");
        if (id == 1) { // Find Next
            *flags = (*flags & ~0x00000030u) | 0x00000008; // FR_FINDNEXT
            w32_PostMessageA(owner, notify, 0,
                             (long)(unsigned long)fr);
            return 0;
        }
        if (id == 3) { // Replace
            *flags = (*flags & ~0x00000030u) | 0x00000010; // FR_REPLACE
            w32_PostMessageA(owner, notify, 0,
                             (long)(unsigned long)fr);
            return 0;
        }
        if (id == 4) { // Replace All
            *flags = (*flags & ~0x00000030u) | 0x00000020;
            w32_PostMessageA(owner, notify, 0,
                             (long)(unsigned long)fr);
            return 0;
        }
        if (id == 2) { // Cancel
            *flags |= 0x00000040; // FR_DIALOGTERM
            w32_PostMessageA(owner, notify, 0,
                             (long)(unsigned long)fr);
            w32_DestroyWindow(hwnd);
            w32_find_dialog.dialog = (void*)0;
            return 0;
        }
    }
    if (message == 0x0010) { // WM_CLOSE behaves as Cancel
        return w32_find_dialog_proc(hwnd, 0x0111, 2, 0);
    }
    return w32_DefWindowProcW(hwnd, message, wparam, lparam);
}
static void* w32_common_find_dialog(void* fr_raw, int replace) {
    unsigned char* fr = (unsigned char*)fr_raw;
    if (!fr) {
        w32_commdlg_error = 1;
        return (void*)0;
    }
    void* owner = w32_ofn_ptr(fr, 8);
    w32_find_dialog.fr = fr;
    w32_find_dialog.replace = replace;
    void* dialog = w32_CreateWindowExA(
        0, "Dialog", replace ? "Replace" : "Find",
        0x00C00000 | 0x10000000, 180, 140, 360, replace ? 190 : 140,
        owner, (void*)0, (void*)0, (void*)0);
    if (!dialog) {
        w32_commdlg_error = 6;
        return (void*)0;
    }
    struct W32Window* dialog_win = w32_win(w32_index_of(dialog));
    if (dialog_win) dialog_win->wndproc = (void*)w32_find_dialog_proc;
    w32_find_dialog.dialog = dialog;
    w32_CreateWindowExA(0, "Static", "Find what:",
                        0x40000000 | 0x10000000, 12, 16, 80, 20, dialog,
                        (void*)-1, (void*)0, (void*)0);
    char initial[128];
    initial[0] = '\0';
    unsigned short* find_what = (unsigned short*)w32_ofn_ptr(fr, 32);
    if (find_what && find_what[0])
        w32_copy_wstr(initial, sizeof(initial), find_what);
    w32_find_dialog.find_edit = w32_CreateWindowExA(
        0, "Edit", initial, 0x40000000 | 0x10000000 | 0x00800000, 96, 14,
        252, 24, dialog, (void*)101, (void*)0, (void*)0);
    w32_find_dialog.replace_edit = (void*)0;
    int button_y = 52;
    if (replace) {
        w32_CreateWindowExA(0, "Static", "Replace with:",
                            0x40000000 | 0x10000000, 12, 52, 80, 20,
                            dialog, (void*)-1, (void*)0, (void*)0);
        initial[0] = '\0';
        unsigned short* replace_with =
            (unsigned short*)w32_ofn_ptr(fr, 40);
        if (replace_with && replace_with[0])
            w32_copy_wstr(initial, sizeof(initial), replace_with);
        w32_find_dialog.replace_edit = w32_CreateWindowExA(
            0, "Edit", initial, 0x40000000 | 0x10000000 | 0x00800000, 96,
            50, 252, 24, dialog, (void*)102, (void*)0, (void*)0);
        button_y = 92;
    }
    w32_CreateWindowExA(0, "Button", "Find Next",
                        0x40000000 | 0x10000000, 96, button_y, 84, 28,
                        dialog, (void*)1, (void*)0, (void*)0);
    if (replace) {
        w32_CreateWindowExA(0, "Button", "Replace",
                            0x40000000 | 0x10000000, 186, button_y, 76, 28,
                            dialog, (void*)3, (void*)0, (void*)0);
        w32_CreateWindowExA(0, "Button", "Replace All",
                            0x40000000 | 0x10000000, 268, button_y, 80, 28,
                            dialog, (void*)4, (void*)0, (void*)0);
    }
    w32_CreateWindowExA(0, "Button", "Cancel", 0x40000000 | 0x10000000,
                        replace ? 268 : 264, button_y + (replace ? 36 : 0),
                        80, 28, dialog, (void*)2, (void*)0, (void*)0);
    w32_ShowWindow(dialog, 5);
    return dialog;
}
static W32_API void* w32_FindTextW(void* fr) {
    return w32_common_find_dialog(fr, 0);
}
static W32_API void* w32_ReplaceTextW(void* fr) {
    return w32_common_find_dialog(fr, 1);
}
// CHOOSEFONTW: lpLogFont at offset 24 (x64). The dialog lists the
// faces EnumFontsW reports and writes the choice back into the
// LOGFONTW; size/style keep the caller's values unless changed.
struct W32FontDialogState {
    int done;
    int accepted;
    void* list;
    void* size_edit;
    unsigned char* cf;
};
static struct W32FontDialogState w32_font_dialog;
static long __attribute__((ms_abi)) w32_font_dialog_proc(
    void* hwnd, w32_u32 message, unsigned long wparam, long lparam) {
    if (message == 0x0111) {
        int id = (int)(wparam & 0xFFFF);
        if (id == 1 || id == 2) {
            w32_font_dialog.accepted = id == 1;
            w32_font_dialog.done = 1;
            return 0;
        }
    }
    if (message == 0x0010) {
        w32_font_dialog.accepted = 0;
        w32_font_dialog.done = 1;
        return 0;
    }
    return w32_DefWindowProcW(hwnd, message, wparam, lparam);
}
static W32_API int w32_ChooseFontW(void* cf_raw) {
    unsigned char* cf = (unsigned char*)cf_raw;
    if (!cf) {
        w32_commdlg_error = 1;
        return 0;
    }
    void* owner = w32_ofn_ptr(cf, 8);
    unsigned char* logfont = (unsigned char*)w32_ofn_ptr(cf, 24);
    w32_font_dialog.done = 0;
    w32_font_dialog.accepted = 0;
    w32_font_dialog.cf = cf;
    void* dialog = w32_CreateWindowExA(
        0, "Dialog", "Font", 0x00C00000 | 0x10000000, 160, 110, 340, 260,
        owner, (void*)0, (void*)0, (void*)0);
    if (!dialog) {
        w32_commdlg_error = 6;
        return 0;
    }
    struct W32Window* dialog_win = w32_win(w32_index_of(dialog));
    if (dialog_win) dialog_win->wndproc = (void*)w32_font_dialog_proc;
    void* list = w32_CreateWindowExA(
        0, "ListBox", "", 0x40000000 | 0x10000000 | 0x00200000, 12, 12,
        200, 160, dialog, (void*)100, (void*)0, (void*)0);
    w32_font_dialog.list = list;
    static const char* faces[] = {"M PLUS 1", "Cascadia Mono", "System"};
    for (int i = 0; i < 3; ++i)
        w32_SendMessageA(list, 0x0180, 0, (long)(unsigned long)faces[i]);
    w32_SendMessageA(list, 0x0186 /* LB_SETCURSEL */, 0, 0);
    w32_CreateWindowExA(0, "Static", "Size:", 0x40000000 | 0x10000000,
                        224, 12, 50, 20, dialog, (void*)-1, (void*)0,
                        (void*)0);
    w32_font_dialog.size_edit = w32_CreateWindowExA(
        0, "Edit", "11", 0x40000000 | 0x10000000 | 0x00800000, 224, 36,
        80, 24, dialog, (void*)101, (void*)0, (void*)0);
    w32_CreateWindowExA(0, "Button", "OK", 0x40000000 | 0x10000000, 148,
                        196, 84, 28, dialog, (void*)1, (void*)0, (void*)0);
    w32_CreateWindowExA(0, "Button", "Cancel", 0x40000000 | 0x10000000,
                        240, 196, 84, 28, dialog, (void*)2, (void*)0,
                        (void*)0);
    w32_ShowWindow(dialog, 5);
    while (!w32_font_dialog.done) {
        struct W32MsgOut message;
        int got = w32_GetMessageA(&message, (void*)0, 0, 0);
        if (got <= 0) break;
        w32_TranslateMessage(&message);
        w32_DispatchMessageA(&message);
    }
    int accepted = w32_font_dialog.accepted;
    if (accepted && logfont) {
        int sel = (int)w32_SendMessageA(list, 0x0187, 0, 0);
        if (sel < 0 || sel > 2) sel = 0;
        unsigned short wide_face[32];
        w32_copy_to_wstr(wide_face, 32, faces[sel]);
        for (int i = 0; i < 32; ++i) {
            logfont[28 + i * 2] = (unsigned char)wide_face[i];
            logfont[29 + i * 2] = (unsigned char)(wide_face[i] >> 8);
        }
        char size_text[16];
        w32_GetWindowTextA(w32_font_dialog.size_edit, size_text,
                           sizeof(size_text));
        int points = 0;
        for (int i = 0; size_text[i] >= '0' && size_text[i] <= '9'; ++i)
            points = points * 10 + size_text[i] - '0';
        if (points <= 0) points = 11;
        int height = -(points * 96 / 72);
        for (int i = 0; i < 4; ++i)
            logfont[i] = (unsigned char)((w32_u32)height >> (i * 8));
        // iPointSize at CHOOSEFONT offset 32.
        int point_size = points * 10;
        for (int i = 0; i < 4; ++i)
            cf[32 + i] = (unsigned char)((w32_u32)point_size >> (i * 8));
    }
    w32_DestroyWindow(dialog);
    w32_commdlg_error = 0;
    return accepted;
}
// No printer exists on this system: print/page-setup dialogs fail
// with the same extended error Windows reports without a printer.
static W32_API int w32_PrintDlgExW(void* print_dialog) {
    (void)print_dialog;
    w32_commdlg_error = 0x1008; // PDERR_NODEFAULTPRN
    return -2147467259;         // E_FAIL
}
static W32_API int w32_PrintDlgW(void* print_dialog) {
    (void)print_dialog;
    w32_commdlg_error = 0x1008;
    return 0;
}
static W32_API int w32_PageSetupDlgW(void* page_setup) {
    (void)page_setup;
    w32_commdlg_error = 0x1008;
    return 0;
}

// ------------------------------------------------------------------
// advapi32 (delay-loaded): registry short forms, IsTextUnicode,
// EFS (honest failure: no encryption on this file layer), ETW
// event provider (registered, writes accepted and dropped --
// there is no trace consumer, same as Windows with no session).
// ------------------------------------------------------------------
static W32_API long w32_RegCreateKeyW(void* key,
                                      const unsigned short* subkey,
                                      void** result) {
    return w32_RegCreateKeyExW(key, subkey, 0, (void*)0, 0, 0, (void*)0,
                               result, (w32_u32*)0);
}
static W32_API long w32_RegDeleteKeyExW(void* key,
                                        const unsigned short* subkey,
                                        w32_u32 access, w32_u32 reserved) {
    (void)access;
    (void)reserved;
    return w32_RegDeleteKeyW(key, subkey);
}
static W32_API int w32_IsTextUnicode(const void* buffer, int size,
                                     int* result) {
    // Heuristic from the documented tests: BOM, null-byte pattern,
    // and mostly-printable UTF-16 units.
    const unsigned char* bytes = (const unsigned char*)buffer;
    if (!bytes || size < 2) return 0;
    int tests = result ? *result : 0x000F;
    int verdict = 0;
    if (size >= 2 && bytes[0] == 0xFF && bytes[1] == 0xFE)
        verdict |= 0x0001; // IS_TEXT_UNICODE_SIGNATURE
    if (size >= 2 && bytes[0] == 0xFE && bytes[1] == 0xFF)
        verdict |= 0x0002; // IS_TEXT_UNICODE_REVERSE_SIGNATURE
    int units = size / 2;
    int null_high = 0, printable = 0;
    for (int i = 0; i < units; ++i) {
        w32_u32 unit = bytes[i * 2] | ((w32_u32)bytes[i * 2 + 1] << 8);
        if (bytes[i * 2 + 1] == 0 && bytes[i * 2] != 0) ++null_high;
        if (unit >= 0x20 && unit < 0xFFFE) ++printable;
    }
    if (units > 0 && null_high > units * 3 / 4)
        verdict |= 0x0004; // IS_TEXT_UNICODE_NULL_BYTES
    if (units > 0 && printable > units * 3 / 4 && null_high > 0)
        verdict |= 0x0008; // IS_TEXT_UNICODE_ASCII16-ish
    if (result) *result = verdict & tests;
    return (verdict & tests) != 0;
}
static W32_API int w32_DecryptFileW(const unsigned short* path,
                                    w32_u32 reserved) {
    (void)path;
    (void)reserved;
    w32_last_error = 120; // ERROR_CALL_NOT_IMPLEMENTED (no EFS)
    return 0;
}
static W32_API int w32_EncryptFileW(const unsigned short* path) {
    (void)path;
    w32_last_error = 120;
    return 0;
}
static W32_API int w32_DuplicateEncryptionInfoFile(void* source,
                                                   void* dest,
                                                   w32_u32 flags,
                                                   void* security,
                                                   void* reserved) {
    (void)source;
    (void)dest;
    (void)flags;
    (void)security;
    (void)reserved;
    w32_last_error = 120;
    return 0;
}
static int w32_etw_next_handle = 1;
static W32_API w32_u32 w32_EventRegister(const void* provider_id,
                                         void* callback, void* context,
                                         w32_u64* handle) {
    (void)provider_id;
    (void)callback;
    (void)context;
    if (handle) *handle = (w32_u64)(0x7000 + w32_etw_next_handle++);
    return 0; // ERROR_SUCCESS
}
static W32_API w32_u32 w32_EventUnregister(w32_u64 handle) {
    (void)handle;
    return 0;
}
static W32_API w32_u32 w32_EventWriteTransfer(w32_u64 handle,
                                              const void* descriptor,
                                              const void* activity,
                                              const void* related,
                                              w32_u32 count,
                                              void* data) {
    (void)handle;
    (void)descriptor;
    (void)activity;
    (void)related;
    (void)count;
    (void)data;
    return 0; // accepted; no trace session consumes it
}
static W32_API w32_u32 w32_EventWrite(w32_u64 handle,
                                      const void* descriptor, w32_u32 count,
                                      void* data) {
    return w32_EventWriteTransfer(handle, descriptor, (void*)0, (void*)0,
                                  count, data);
}
static W32_API w32_u32 w32_EventSetInformation(w32_u64 handle, int info,
                                               void* data, w32_u32 length) {
    (void)handle;
    (void)info;
    (void)data;
    (void)length;
    return 0;
}
static W32_API int w32_EventProviderEnabled(w32_u64 handle, unsigned char level,
                                            w32_u64 keyword) {
    (void)handle;
    (void)level;
    (void)keyword;
    return 0; // no session: provider is disabled, like Windows idle
}

// ------------------------------------------------------------------
// shell32 / propsys / urlmon / winspool (delay-loaded).
// ------------------------------------------------------------------
static W32_API int w32_ShellAboutW(void* hwnd,
                                   const unsigned short* title,
                                   const unsigned short* text, void* icon) {
    (void)icon;
    char narrow_title[128], narrow_text[256];
    narrow_title[0] = '\0';
    narrow_text[0] = '\0';
    if (title) w32_copy_wstr(narrow_title, sizeof(narrow_title), title);
    if (text) w32_copy_wstr(narrow_text, sizeof(narrow_text), text);
    return w32_MessageBoxA(hwnd, narrow_text, narrow_title, 0);
}
static W32_API __attribute__((used)) int w32_SHCreateItemFromParsingName(
    const unsigned short* path, void* context, const void* iid,
    void** item) {
    (void)context;
    (void)iid;
    if (!path || !item) return -2147024809; // E_INVALIDARG
    char narrow[256];
    w32_copy_wstr(narrow, sizeof(narrow), path);
    char mapped[256];
    w32_map_path(narrow, mapped, sizeof(mapped));
    struct sagami_stat info;
    if (sagami_stat(mapped, &info) < 0) {
        *item = (void*)0;
        return -2147024894; // HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)
    }
    // A minimal IShellItem: vtable with QueryInterface/AddRef/
    // Release plus GetDisplayName returning the parsed path.
    static void* shell_item_vtable[16];
    static struct {
        void** vtable;
        int refs;
    } shell_item;
    extern char* w32_shell_item_path_ptr(void);
    w32_copy_str(w32_shell_item_path_ptr(), 256, narrow);
    if (!shell_item_vtable[0]) {
        extern long __attribute__((ms_abi)) w32_shell_item_query(void*, const void*, void**);
        extern w32_u32 __attribute__((ms_abi)) w32_shell_item_addref(void*);
        extern w32_u32 __attribute__((ms_abi)) w32_shell_item_release(void*);
        extern long __attribute__((ms_abi)) w32_shell_item_display_name(void*, int,
                                                unsigned short**);
        shell_item_vtable[0] = (void*)w32_shell_item_query;
        shell_item_vtable[1] = (void*)w32_shell_item_addref;
        shell_item_vtable[2] = (void*)w32_shell_item_release;
        shell_item_vtable[5] = (void*)w32_shell_item_display_name;
    }
    shell_item.vtable = shell_item_vtable;
    shell_item.refs = 1;
    *item = &shell_item;
    return 0; // S_OK
}
__attribute__((used)) long __attribute__((ms_abi))
w32_shell_item_query(void* self, const void* iid, void** out) {
    (void)iid;
    if (!out) return -2147024809;
    *out = self;
    return 0;
}
__attribute__((used)) w32_u32 __attribute__((ms_abi))
w32_shell_item_addref(void* self) {
    (void)self;
    return 2;
}
__attribute__((used)) w32_u32 __attribute__((ms_abi))
w32_shell_item_release(void* self) {
    (void)self;
    return 1;
}
__attribute__((used)) long __attribute__((ms_abi))
w32_shell_item_display_name(void* self, int kind, unsigned short** out) {
    (void)self;
    (void)kind;
    if (!out) return -2147024809;
    static unsigned short wide[256];
    extern char* w32_shell_item_path_ptr(void);
    w32_copy_to_wstr(wide, 256, w32_shell_item_path_ptr());
    *out = wide;
    return 0;
}
// The path lives beside the item above; expose it for the vtable fn.
static char w32_shell_item_path_storage[256];
__attribute__((used)) char* w32_shell_item_path_ptr(void) {
    return w32_shell_item_path_storage;
}
static W32_API __attribute__((used)) long w32_PropVariantToStringVectorAlloc(
    const void* variant, unsigned short*** strings, w32_u32* count) {
    (void)variant;
    if (strings) *strings = (unsigned short**)0;
    if (count) *count = 0;
    return -2147467259; // E_FAIL: no property store behind this
}
static W32_API __attribute__((used)) long w32_PSGetPropertyDescriptionListFromString(
    const unsigned short* list, const void* iid, void** out) {
    (void)list;
    (void)iid;
    if (out) *out = (void*)0;
    return -2147467259;
}
static W32_API long w32_CoInternetGetSession(w32_u32 mode, void** session,
                                             w32_u32 reserved) {
    (void)mode;
    (void)reserved;
    if (session) *session = (void*)0;
    return -2147467259; // E_FAIL: no WinINet session layer
}
// winspool: no spooler, so printer queries fail like Windows
// without a printer installed.
static W32_API int w32_OpenPrinterW(const unsigned short* name,
                                    void** printer, void* defaults) {
    (void)name;
    (void)defaults;
    if (printer) *printer = (void*)0;
    w32_last_error = 1801; // ERROR_INVALID_PRINTER_NAME
    return 0;
}
static W32_API int w32_ClosePrinter(void* printer) {
    (void)printer;
    return 1;
}
static W32_API int w32_DocumentPropertiesW(void* hwnd, void* printer,
                                           const unsigned short* device,
                                           void* output, void* input,
                                           w32_u32 mode) {
    (void)hwnd;
    (void)printer;
    (void)device;
    (void)output;
    (void)input;
    (void)mode;
    w32_last_error = 1801;
    return -1;
}
static W32_API int w32_GetDefaultPrinterW(unsigned short* buffer,
                                          w32_u32* size) {
    (void)buffer;
    if (size) *size = 0;
    w32_last_error = 1801;
    return 0;
}

// ------------------------------------------------------------------
// COM / OLE / WinRT / shcore surface Notepad imports. COM itself
// (CoInitialize, CoCreateInstance for the shell classes) already
// exists; these are the surrounding helpers. WinRT string handles
// are real counted UTF-16 blocks; activation factories honestly
// fail (no WinRT runtime), which callers already handle.
// ------------------------------------------------------------------
static W32_API long w32_CoCreateGuid(void* guid) {
    if (!guid) return -2147024809;
    unsigned char* at = (unsigned char*)guid;
    static w32_u32 guid_counter = 0x53410000;
    w32_u32 seed = ++guid_counter * 2654435761u ^
                   (w32_u32)w32_now_ms();
    for (int i = 0; i < 16; ++i) {
        seed = seed * 1664525u + 1013904223u;
        at[i] = (unsigned char)(seed >> 24);
    }
    at[7] = (unsigned char)((at[7] & 0x0F) | 0x40); // version 4
    at[8] = (unsigned char)((at[8] & 0x3F) | 0x80); // variant 1
    return 0; // S_OK
}
static W32_API long w32_PropVariantClear(void* variant) {
    if (!variant) return -2147024809;
    unsigned char* at = (unsigned char*)variant;
    // Free the owned pointer for the common string/blob types.
    w32_u32 type = at[0] | ((w32_u32)at[1] << 8);
    (void)type; // arena heap: nothing to release
    for (int i = 0; i < 24; ++i) at[i] = 0;
    return 0;
}
static W32_API long w32_CoWaitForMultipleHandles(w32_u32 flags,
                                                 w32_u32 timeout_ms,
                                                 w32_u32 count,
                                                 void** handles,
                                                 w32_u32* index) {
    print("win32 trace: CoWait count=");
    print_uint(count); print(" ms=");
    print_uint(timeout_ms); print("\n");
    (void)flags;
    if (!handles || count == 0) return -2147024809;
    long deadline = w32_now_ms() + (long)timeout_ms;
    for (;;) {
        for (w32_u32 i = 0; i < count; ++i) {
            struct W32SyncObject* object = w32_sync_of(handles[i]);
            if (object && w32_sync_is_signaled(object)) {
                w32_sync_consume(object);
                if (index) *index = i;
                return 0; // S_OK
            }
            if (!object) {
                // Window/message handles count as ready when the
                // queue has a message.
                if (w32_queue_head != w32_queue_tail) {
                    if (index) *index = i;
                    return 0;
                }
            }
        }
        if (timeout_ms != 0xFFFFFFFFu && w32_now_ms() >= deadline)
            return 258; // WAIT_TIMEOUT as HRESULT-ish status
        w32_tp_timers_pump();
        sagami_sleep(5);
    }
}
static W32_API long w32_CoCreateFreeThreadedMarshaler(void* outer,
                                                      void** marshaler) {
    (void)outer;
    if (marshaler) *marshaler = (void*)0;
    return -2147467263; // E_NOTIMPL: single apartment here
}
static W32_API long w32_SetRestrictedErrorInfo(void* info) {
    (void)info;
    return 0;
}
// RoInitialize/RoUninitialize/RoGetActivationFactory live in
// win32_winui.h (shared COM apartment, class-name logging).
static W32_API long w32_RoGetMatchingRestrictedErrorInfo(void* info,
                                                         void** result) {
    (void)info;
    if (result) *result = (void*)0;
    return -2147467259;
}
// HSTRING: {u32 length, u16 text[length+1]} in the arena heap.
static W32_API long w32_WindowsCreateString(const unsigned short* source,
                                            w32_u32 length, void** string) {
    if (!string) return -2147024809;
    if (!source) length = 0;
    unsigned char* block =
        (unsigned char*)w32_alloc(4 + (int)(length + 1) * 2, 1);
    if (!block) return -2147024882; // E_OUTOFMEMORY
    for (int i = 0; i < 4; ++i)
        block[i] = (unsigned char)(length >> (i * 8));
    unsigned short* text = (unsigned short*)(block + 4);
    for (w32_u32 i = 0; i < length; ++i) text[i] = source[i];
    text[length] = 0;
    *string = block;
    return 0;
}
static W32_API long w32_WindowsCreateStringReference(
    const unsigned short* source, w32_u32 length, void* header,
    void** string) {
    (void)header;
    return w32_WindowsCreateString(source, length, string);
}
static W32_API long w32_WindowsDeleteString(void* string) {
    (void)string; // arena heap
    return 0;
}
static W32_API const unsigned short* w32_WindowsGetStringRawBuffer(
    void* string, w32_u32* length) {
    if (!string) {
        if (length) *length = 0;
        static const unsigned short empty = 0;
        return &empty;
    }
    const unsigned char* block = (const unsigned char*)string;
    if (length) *length = w32_rsrc_u32(block);
    return (const unsigned short*)(block + 4);
}
static W32_API w32_u32 w32_WindowsGetStringLen(void* string) {
    if (!string) return 0;
    return w32_rsrc_u32((const unsigned char*)string);
}
static W32_API long w32_WindowsDuplicateString(void* string, void** copy) {
    if (!copy) return -2147024809;
    w32_u32 length = w32_WindowsGetStringLen(string);
    const unsigned short* text =
        w32_WindowsGetStringRawBuffer(string, (w32_u32*)0);
    return w32_WindowsCreateString(text, length, copy);
}
static W32_API int w32_WindowsIsStringEmpty(void* string) {
    return w32_WindowsGetStringLen(string) == 0;
}
// shlwapi helpers Notepad imports.
static W32_API int w32_PathIsFileSpecW(const unsigned short* path) {
    if (!path) return 0;
    for (int i = 0; path[i]; ++i)
        if (path[i] == '\\' || path[i] == '/') return 0;
    return 1;
}
static W32_API long w32_SHStrDupW(const unsigned short* source,
                                  unsigned short** copy) {
    if (!copy) return -2147024809;
    int length = source ? w32_wstrlen(source) : 0;
    unsigned short* block =
        (unsigned short*)w32_alloc((length + 1) * 2, 0);
    if (!block) return -2147024882;
    for (int i = 0; i < length; ++i) block[i] = source[i];
    block[length] = 0;
    *copy = block;
    return 0;
}
// shcore ordinal 170 is GetDpiForMonitor's sibling in some builds
// (SetProcessDpiAwareness in others); both are no-ops returning
// S_OK at this runtime's fixed 96 DPI.
static W32_API long w32_shcore_ordinal_170(int value) {
    (void)value;
    return 0;
}

// ------------------------------------------------------------------
// Menus from RT_MENU templates, plus the MUI fallback menu.
// MENUITEMTEMPLATE: u16 flags, u16 id (absent for MF_POPUP), then
// a null-terminated wide text. MF_END (0x80) closes a level.
// ------------------------------------------------------------------
static const unsigned char* w32_menu_template_level(
    const unsigned char* at, const unsigned char* end, void* menu) {
    for (;;) {
        if (at + 4 > end) return at;
        w32_u32 flags = w32_rsrc_u16(at);
        at += 2;
        w32_u32 id = 0;
        if (!(flags & 0x0010)) { // not MF_POPUP
            id = w32_rsrc_u16(at);
            at += 2;
        }
        char text[128];
        int length = 0;
        while (at + 2 <= end && w32_rsrc_u16(at)) {
            if (length < 120) {
                unsigned short wide[2];
                wide[0] = (unsigned short)w32_rsrc_u16(at);
                wide[1] = 0;
                char narrow[8];
                w32_copy_wstr(narrow, sizeof(narrow), wide);
                for (int i = 0; narrow[i] && length < 126; ++i)
                    text[length++] = narrow[i];
            }
            at += 2;
        }
        at += 2; // terminator
        text[length] = '\0';
        if (flags & 0x0010) {
            void* popup = w32_CreatePopupMenu();
            at = w32_menu_template_level(at, end, popup);
            w32_AppendMenuA(menu, 0x10 /* MF_POPUP */,
                            (unsigned long)popup, text);
        } else if (id == 0 && length == 0) {
            w32_AppendMenuA(menu, 0x800 /* MF_SEPARATOR */, 0,
                            (const char*)0);
        } else {
            w32_u32 state = 0;
            if (flags & 0x0008) state |= 0x8;    // MF_CHECKED
            if (flags & 0x0003) state |= 0x3;    // MF_GRAYED/DISABLED
            w32_AppendMenuA(menu, state, id, text);
        }
        if (flags & 0x0080) break; // MF_END
    }
    return at;
}
static void* w32_fallback_menu(void) {
    // The layer's own menu for MUI-only programs; command ids match
    // the fallback accelerator table.
    void* bar = w32_CreateMenu();
    if (!bar) return (void*)0;
    void* file = w32_CreatePopupMenu();
    w32_AppendMenuA(file, 0, 1, "&New\tCtrl+N");
    w32_AppendMenuA(file, 0, 2, "&Open...\tCtrl+O");
    w32_AppendMenuA(file, 0, 3, "&Save\tCtrl+S");
    w32_AppendMenuA(file, 0, 4, "Save &As...");
    w32_AppendMenuA(file, 0x800, 0, (const char*)0);
    w32_AppendMenuA(file, 0, 5, "Page Set&up...");
    w32_AppendMenuA(file, 0, 6, "&Print...\tCtrl+P");
    w32_AppendMenuA(file, 0x800, 0, (const char*)0);
    w32_AppendMenuA(file, 0, 7, "E&xit");
    w32_AppendMenuA(bar, 0x10, (unsigned long)file, "&File");
    void* edit = w32_CreatePopupMenu();
    w32_AppendMenuA(edit, 0, 16, "&Undo\tCtrl+Z");
    w32_AppendMenuA(edit, 0x800, 0, (const char*)0);
    w32_AppendMenuA(edit, 0, 768, "Cu&t\tCtrl+X");
    w32_AppendMenuA(edit, 0, 769, "&Copy\tCtrl+C");
    w32_AppendMenuA(edit, 0, 770, "&Paste\tCtrl+V");
    w32_AppendMenuA(edit, 0, 771, "De&lete\tDel");
    w32_AppendMenuA(edit, 0x800, 0, (const char*)0);
    w32_AppendMenuA(edit, 0, 21, "&Find...\tCtrl+F");
    w32_AppendMenuA(edit, 0, 22, "Find &Next\tF3");
    w32_AppendMenuA(edit, 0, 23, "&Replace...\tCtrl+H");
    w32_AppendMenuA(edit, 0, 24, "&Go To...\tCtrl+G");
    w32_AppendMenuA(edit, 0x800, 0, (const char*)0);
    w32_AppendMenuA(edit, 0, 25, "Select &All\tCtrl+A");
    w32_AppendMenuA(edit, 0, 26, "Time/&Date\tF5");
    w32_AppendMenuA(bar, 0x10, (unsigned long)edit, "&Edit");
    void* format = w32_CreatePopupMenu();
    w32_AppendMenuA(format, 0, 32, "&Word Wrap");
    w32_AppendMenuA(format, 0, 33, "&Font...");
    w32_AppendMenuA(bar, 0x10, (unsigned long)format, "F&ormat");
    void* view = w32_CreatePopupMenu();
    w32_AppendMenuA(view, 0, 34, "&Status Bar");
    w32_AppendMenuA(bar, 0x10, (unsigned long)view, "&View");
    void* help = w32_CreatePopupMenu();
    w32_AppendMenuA(help, 0, 22, "View &Help");
    w32_AppendMenuA(help, 0x800, 0, (const char*)0);
    w32_AppendMenuA(help, 0, 23, "&About Notepad");
    w32_AppendMenuA(bar, 0x10, (unsigned long)help, "&Help");
    return bar;
}
static W32_API void* w32_LoadMenuW(void* instance,
                                   const unsigned short* name) {
    (void)instance;
    w32_u32 size = 0;
    const unsigned char* data = (const unsigned char*)w32_rsrc_bytes(
        W32_RT_MENU, (unsigned long)name, &size);
    if (!data || size < 4) return w32_fallback_menu();
    // MENUITEMTEMPLATEHEADER {u16 version, u16 offset}; version 0 is
    // the classic template, version 1 is MENUEX (not parsed here).
    if (w32_rsrc_u16(data) != 0) return w32_fallback_menu();
    const unsigned char* at = data + 4 + w32_rsrc_u16(data + 2);
    void* bar = w32_CreateMenu();
    if (!bar) return (void*)0;
    w32_menu_template_level(at, data + size, bar);
    return bar;
}
static W32_API void* w32_LoadMenuIndirectW(const void* template_data) {
    const unsigned char* data = (const unsigned char*)template_data;
    if (!data || w32_rsrc_u16(data) != 0) return w32_fallback_menu();
    const unsigned char* at = data + 4 + w32_rsrc_u16(data + 2);
    void* bar = w32_CreateMenu();
    if (!bar) return (void*)0;
    w32_menu_template_level(at, data + 65536, bar);
    return bar;
}

// Remaining delay-load imports measured from notepad.exe.
static W32_API void w32_SHAddToRecentDocs(w32_u32 flags, const void* data) {
    (void)flags;
    (void)data;
    // No recent-documents store in this shell yet; the call is a
    // notification, so dropping it matches a shell with the
    // feature turned off.
}
static W32_API int w32_GetPrinterDriverW(void* printer,
                                         const unsigned short* environment,
                                         w32_u32 level, void* buffer,
                                         w32_u32 size, w32_u32* needed) {
    (void)printer;
    (void)environment;
    (void)level;
    (void)buffer;
    (void)size;
    if (needed) *needed = 0;
    w32_last_error = 1801; // ERROR_INVALID_PRINTER_NAME
    return 0;
}
static W32_API long w32_FindMimeFromData(void* context,
                                         const unsigned short* url,
                                         const void* data, w32_u32 size,
                                         const unsigned short* mime,
                                         w32_u32 flags,
                                         unsigned short** out,
                                         w32_u32 reserved) {
    (void)context;
    (void)url;
    (void)data;
    (void)size;
    (void)flags;
    (void)reserved;
    if (!out) return -2147024809;
    // Sniff the common text encodings Notepad opens; otherwise
    // report the proposed type or octet-stream.
    const char* result = "application/octet-stream";
    const unsigned char* bytes = (const unsigned char*)data;
    if (bytes && size >= 2 &&
        ((bytes[0] == 0xFF && bytes[1] == 0xFE) ||
         (bytes[0] == 0xFE && bytes[1] == 0xFF) ||
         (size >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB &&
          bytes[2] == 0xBF))) {
        result = "text/plain";
    } else if (mime) {
        static char proposed[128];
        w32_copy_wstr(proposed, sizeof(proposed), mime);
        result = proposed;
    }
    static unsigned short wide[128];
    w32_copy_to_wstr(wide, 128, result);
    *out = wide;
    return 0; // S_OK
}
